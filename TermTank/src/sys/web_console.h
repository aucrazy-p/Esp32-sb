#pragma once

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

#include "core/ecosystem.h"
#include "core/features.h"
#include "core/settings.h"
#include "sys/console_tokens.h"

namespace tt {

class Ecosystem;
class NetworkClock;

struct ConsoleRequest {
    std::string_view method;
    std::string_view path;
    std::string_view body;
    std::string_view token;
};

struct ConsoleResponse {
    int status;
    std::string body;
    uint32_t ticket{};
};

struct ConsoleCreature {
    uint8_t count;
    FishStock stock;
};

struct ConsoleDisplay {
    std::optional<unsigned> local_minutes;
    std::optional<uint8_t> brightness;
};

struct ConsoleStatus {
    const BoardProfile* board;
    const char* version;
    unsigned fps_tenths;
    unsigned heap_free;
    unsigned psram_free;
    unsigned capacity_used;
    unsigned fish_count;
    uint32_t points;
    Settings settings;
    bool simulated;
    bool aquarium_visible;
    ConsoleDisplay display;
    std::array<ConsoleCreature, SPECIES_COUNT> creatures;
    std::array<char, 33> ssid{};
    std::array<char, 16> ip{};
    int rssi{};
};

class WebConsole {
public:
    static constexpr size_t max_path = 96;
    static constexpr size_t max_body = 512;
    static constexpr size_t queue_capacity = 8;

    using Random = void (*)(void*, size_t);
    using SaveTokens = bool (*)(void*, const ConsoleTokens&);

    void init(Random random, void* storage, SaveTokens save_tokens, const Features& features,
              const ConsoleTokens& tokens = {});
    bool available() const { return available_.load(); }
    void set_available(bool available);
    ConsoleResponse request(const ConsoleRequest& request);
    ConsoleResponse wait(uint32_t ticket);
    void apply(int64_t now, Settings& settings, Ecosystem& ecosystem, bool aquarium_visible, bool clear_requested);
    void publish(const BoardProfile& profile, const Ecosystem& ecosystem, const char* version,
                 const Settings& settings, unsigned fps_tenths, unsigned heap_free, unsigned psram_free,
                 bool aquarium_visible, const NetworkClock& network, ConsoleDisplay display, bool simulated = false);
    std::optional<unsigned> pair_code(int64_t now) const;
    bool authorized(std::string_view token) const;
    unsigned paired_count() const;
    void clear_pairings();

private:
    enum class Action { PairStart, Pair, Settings, Unlock, Add, Release, Feed, Tap };
    enum class Result { Ok, Unauthorized, StorageFailed, Unavailable, HiddenAquarium, UnlockRejected, StockRejected, ConfirmRelease };
    enum class SlotState { Free, Queued, Running, Applied, Done, Cancelled };

    struct Command {
        Action action{};
        ConsoleToken token{};
        ConsoleToken challenge{};
        unsigned code{};
        SpeciesId species{};
        bool confirmed{};
        std::array<int, 12> settings{};
    };

    struct Slot {
        uint32_t ticket{};
        SlotState state{};
        Command command{};
        Result result{};
        FishStock stock{};
        ConsoleToken reply{};
        unsigned expires_in{};
    };

    ConsoleResponse enqueue(const Command& command);
    bool authorized_locked(std::string_view token) const;
    bool update_tokens(const ConsoleTokens& tokens);
    ConsoleToken random_token() const;
    void execute(Slot& slot, int64_t now, Settings& settings, Ecosystem& ecosystem, bool aquarium_visible);

    std::atomic<bool> available_{};
    mutable std::mutex mutex_;
    std::condition_variable completed_;
    ConsoleStatus snapshot_{};
    Features features_{};
    ConsoleTokens tokens_{};
    ConsoleToken challenge_{};
    unsigned code_{};
    unsigned attempts_{};
    int64_t expires_at_{};
    Random random_{};
    SaveTokens save_tokens_{};
    void* storage_{};
    std::array<Slot, queue_capacity> slots_{};
    std::array<size_t, queue_capacity> queue_{};
    size_t front_{};
    size_t queued_{};
    uint32_t next_ticket_{};
};

}
