#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace tt {

class Ecosystem;

class UsbCompanion {
public:
#ifdef ESP_PLATFORM
    void init();
    void poll(int64_t now, bool aquarium_visible, Ecosystem& ecosystem);
#endif
    void ingest(std::string_view bytes, int64_t now, bool aquarium_visible, Ecosystem& ecosystem);
    void update(int64_t now, bool aquarium_visible, Ecosystem& ecosystem);
    int64_t error_until() const { return error_until_; }
#ifdef TT_STRESS_TEST
    std::optional<std::string_view> take_test_command();
#endif

private:
    static constexpr size_t max_line_bytes = 64;

    void process_line(std::string_view line, int64_t now, bool aquarium_visible, Ecosystem& ecosystem);

    std::array<char, max_line_bytes + 1> line_{};
    size_t length_{};
    bool discard_line_{};
    std::optional<float> busy_;
    int64_t last_tt_line_{};
    int64_t error_until_{};
#ifdef TT_STRESS_TEST
    std::array<char, max_line_bytes> test_command_{};
    size_t test_command_length_{};
    bool test_command_pending_{};
#endif
};

}
