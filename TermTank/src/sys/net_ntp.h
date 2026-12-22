#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>

#include "esp_err.h"
#include "network_scan.h"

struct esp_netif_obj;

namespace tt {

enum class NetworkClockStatus {
    Off,
    NoSavedNetwork,
    Connecting,
    Connected,
    Syncing,
    Synchronized,
    AuthenticationFailed,
    NetworkNotFound,
    SaveFailed,
    SyncFailed,
    Error,
};

enum class NetworkScanStatus { Idle, Scanning, Ready };

class Provisioning;
class ProvisioningRadio;

class NetworkClock {
public:
    esp_err_t connect(std::string_view ssid, std::string_view password, bool remember);
    esp_err_t connect_saved(bool single_attempt = false);
    esp_err_t forget_network();
    void scan();
    void stop();
    void tick(int64_t now_us, bool time_sync_enabled);

    NetworkClockStatus status() const { return phone_locked_ ? NetworkClockStatus::Off : status_; }
    bool online() const { return !phone_locked_ && link_ == Link::Online; }
    bool synchronized() const { return !phone_locked_ && synchronized_; }
    bool configuration_accepted() const { return !phone_locked_ && configuration_accepted_; }
    bool has_saved_network() const { return saved_ssid()[0] != '\0'; }
    const char* saved_ssid() const { return (phone_locked_ ? phone_saved_ssid_ : saved_ssid_).data(); }
    const char* ssid() const { return phone_locked_ ? "" : ssid_.data(); }
    const char* ip_address() const { return phone_locked_ ? "" : ip_.data(); }
    int rssi() const { return phone_locked_ ? 0 : rssi_; }
    NetworkScanStatus scan_status() const { return phone_locked_ ? NetworkScanStatus::Idle : scan_status_; }
    std::span<const NetworkAccessPoint> access_points() const {
        return phone_locked_ ? std::span<const NetworkAccessPoint>{} : scan_results_.entries();
    }

    static bool valid_credentials(std::string_view ssid, std::string_view password)
    {
        if (ssid.empty() || ssid.size() > 32 || ssid.find('\0') != ssid.npos ||
            password.find('\0') != password.npos) {
            return false;
        }
        if (password.size() != 64) {
            return password.empty() || (password.size() >= 8 && password.size() < 64);
        }
        return password.find_first_not_of("0123456789abcdefABCDEF") == password.npos;
    }

private:
    friend class Provisioning;
    friend class ProvisioningRadio;

    void lock_for_phone() { phone_saved_ssid_ = saved_ssid_; phone_locked_ = true; }
    void unlock_for_phone() { phone_locked_ = false; }
    void stop_radio();
    void scan_radio();
    void tick_radio(int64_t now_us, bool time_sync_enabled);
    esp_err_t connect_saved_radio(bool single_attempt);

    enum class Link { Starting, Ready, Connecting, Associated, Online, Disconnected, AuthenticationFailed, NetworkNotFound };
    enum class ScanEvent { None, Pending, Done, Failed };

    static void station_event(void* context, const char* base, int32_t event, void* data);
    esp_err_t prepare(bool flash_storage);
    esp_err_t start_radio();
    esp_err_t start_connection(bool single_attempt, bool persist_on_ip);
    esp_err_t fail(esp_err_t error, NetworkClockStatus status = NetworkClockStatus::Error);
    esp_err_t save_verified_network();
    void update_scan(Link link, int64_t now_us);
    void cancel_scan();
    void update_sntp(int64_t now_us);
    void stop_sntp();

    esp_netif_obj* station_{};
    void* wifi_events_{};
    void* ip_events_{};
    std::atomic<Link> link_{Link::Starting};
    Link previous_link_ = Link::Starting;
    NetworkClockStatus status_ = NetworkClockStatus::Off;
    NetworkScanStatus scan_status_ = NetworkScanStatus::Idle;
    std::atomic<ScanEvent> scan_event_{ScanEvent::None};
    NetworkScanResults scan_results_;
    unsigned scan_remaining_{};
    int64_t scan_deadline_us_{};
    int64_t next_scan_us_{};
    std::array<char, 33> ssid_{};
    std::array<char, 33> saved_ssid_{};
    std::array<char, 33> phone_saved_ssid_{};
    std::atomic<bool> phone_locked_{};
    bool scan_after_phone_{};
    std::array<char, 16> ip_{};
    int rssi_{};
    int64_t next_poll_us_{};
    int64_t next_connect_us_{};
    int64_t connect_deadline_us_{};
    int64_t sync_deadline_us_{};
    bool single_attempt_{};
    bool retry_join_{};
    bool persist_on_ip_{};
    bool configuration_accepted_{};
    bool initialized_{};
    bool running_{};
    bool sntp_active_{};
    bool synchronized_{};
};

}
