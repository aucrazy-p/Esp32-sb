#pragma once

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>

#include "network_scan.h"
#include "provisioning_session.h"

namespace tt {

class NetworkClock;

struct ProvisionQr {
    std::array<uint8_t, (29 * 29 + 7) / 8> modules{};
    uint8_t size{};
    bool dark(int x, int y) const {
        const auto bit = x + y * size;
        return (modules[bit / 8] & (1u << (bit % 8))) != 0;
    }
};

struct ProvisionView {
    ProvisionQr qr;
    ProvisionState state{};
    ProvisionExit reason{};
    ProvisionFailure failure{};
    std::array<char, 14> hotspot{};
    std::array<char, 9> password{};
    std::array<char, 33> target{};
    std::array<char, 16> ip{};
    unsigned phones{};
    int remaining{};
    int elapsed{};
    bool joined{};
    bool associated{};
    bool scanning{};
};

struct ProvisionReply {
    int status;
    std::string body;
};

class Provisioning {
public:
    bool start(NetworkClock& network);
    void tick(int64_t now, bool console_stopped);
    void close();
    bool cancel(std::optional<int64_t> now = std::nullopt);
    bool busy() const { return busy_; }
    ProvisionView view(bool display = true) const;
    bool page_opened(int64_t now);
    ProvisionReply request(std::string_view method, std::string_view uri, std::string_view body, int64_t now);

private:
    friend class ProvisioningRadio;

    struct Data {
        NetworkScanResults networks;
        std::array<char, 9> password{};
        ProvisionQr join_qr;
        ProvisionQr portal_qr;
        std::array<char, 64> pending_password{};
        bool submit_pending{};
        bool refresh_pending{};
    };

    void closed();
    bool launch();

    mutable std::mutex mutex_;
    ProvisionSession session_;
    ProvisionView view_;
    std::unique_ptr<Data> data_;
    NetworkClock* network_{};
    int64_t now_{};
    unsigned trial_revision_{};
    std::atomic<bool> busy_{};
    bool worker_started_{};
};

void wipe_provisioning_password(std::span<char> password);

}
