#include "net_ntp.h"
#include "provisioning.h"

#include <cstdio>
#include <cstring>

#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"

namespace tt {
namespace {

constexpr char tag[] = "termtank-network";
constexpr int64_t poll_interval_us = 1'000'000;
constexpr int64_t retry_interval_us = 10'000'000;
constexpr int64_t connection_timeout_us = 30'000'000;
constexpr int64_t sync_timeout_us = 30'000'000;
constexpr uint32_t sync_interval_ms = 86'400'000;
constexpr unsigned scan_records_per_tick = 8;
constexpr int64_t scan_timeout_us = 8'000'000;
constexpr int64_t scan_retry_us = 250'000;

void log_radio_error(const char* operation, esp_err_t error)
{
    constexpr auto internal = MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT;
    ESP_LOGW(tag, "%s: %s, internal free=%u largest=%u minimum=%u", operation, esp_err_to_name(error),
             unsigned(heap_caps_get_free_size(internal)), unsigned(heap_caps_get_largest_free_block(internal)),
             unsigned(heap_caps_get_minimum_free_size(internal)));
}

}

esp_err_t NetworkClock::prepare(bool flash_storage)
{
    stop_radio();
    if (initialized_) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!station_) {
        esp_err_t result = esp_netif_init();
        if (result == ESP_OK) {
            result = esp_event_loop_create_default();
        }
        if (result != ESP_OK && result != ESP_ERR_INVALID_STATE) {
            return result;
        }

        const esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_STA();
        station_ = esp_netif_new(&config);
        if (!station_) {
            return ESP_ERR_NO_MEM;
        }
        result = esp_netif_attach_wifi_station(station_);
        if (result == ESP_OK) {
            result = esp_wifi_set_default_wifi_sta_handlers();
        }
        if (result != ESP_OK) {
            esp_netif_destroy_default_wifi(station_);
            station_ = nullptr;
            return result;
        }
    }

    const wifi_init_config_t config = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t result = esp_wifi_init(&config);
    if (result == ESP_OK) {
        initialized_ = true;
        result = esp_wifi_set_storage(flash_storage ? WIFI_STORAGE_FLASH : WIFI_STORAGE_RAM);
    }
    return result == ESP_OK ? esp_wifi_set_mode(WIFI_MODE_STA) : result;
}

esp_err_t NetworkClock::connect(std::string_view ssid, std::string_view password, bool remember)
{
    if (phone_locked_) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!valid_credentials(ssid, password)) {
        return ESP_ERR_INVALID_ARG;
    }

    wifi_config_t config{};
    std::memcpy(config.sta.ssid, ssid.data(), ssid.size());
    if (!password.empty()) {
        std::memcpy(config.sta.password, password.data(), password.size());
    }
    config.sta.threshold.authmode = password.empty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA_PSK;
    config.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;

    esp_err_t result = prepare(false);
    if (result == ESP_OK) {
        result = esp_wifi_set_config(WIFI_IF_STA, &config);
    }
    if (result != ESP_OK) {
        return fail(result);
    }
    std::memcpy(ssid_.data(), config.sta.ssid, sizeof(config.sta.ssid));
    return start_connection(true, remember);
}

esp_err_t NetworkClock::connect_saved(bool single_attempt)
{
    return phone_locked_ ? ESP_ERR_INVALID_STATE : connect_saved_radio(single_attempt);
}

esp_err_t NetworkClock::connect_saved_radio(bool single_attempt)
{
    esp_err_t result = prepare(true);
    wifi_config_t config{};
    if (result == ESP_OK) {
        result = esp_wifi_get_config(WIFI_IF_STA, &config);
    }
    if (result != ESP_OK) {
        return fail(result);
    }
    std::memcpy(saved_ssid_.data(), config.sta.ssid, sizeof(config.sta.ssid));
    if (!saved_ssid_[0]) {
        ESP_LOGI(tag, "No saved Wi-Fi network");
        stop_radio();
        status_ = NetworkClockStatus::NoSavedNetwork;
        return ESP_ERR_NOT_FOUND;
    }
    ssid_ = saved_ssid_;
    return start_connection(single_attempt, false);
}

esp_err_t NetworkClock::forget_network()
{
    if (phone_locked_) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t result = prepare(true);
    if (result == ESP_OK) {
        wifi_config_t config{};
        result = esp_wifi_set_config(WIFI_IF_STA, &config);
    }
    if (result != ESP_OK) {
        return fail(result, NetworkClockStatus::SaveFailed);
    }
    saved_ssid_.fill(0);
    stop_radio();
    scan_results_.clear();
    scan_status_ = NetworkScanStatus::Idle;
    status_ = NetworkClockStatus::NoSavedNetwork;
    return ESP_OK;
}

void NetworkClock::station_event(void* context, const char* base, int32_t event, void* data)
{
    auto& network = *static_cast<NetworkClock*>(context);
    if (base == WIFI_EVENT && event == WIFI_EVENT_SCAN_DONE) {
        const auto& scan = *static_cast<wifi_event_sta_scan_done_t*>(data);
        auto pending = ScanEvent::Pending;
        network.scan_event_.compare_exchange_strong(pending, scan.status == 0 ? ScanEvent::Done : ScanEvent::Failed);
        return;
    }
    if (base == WIFI_EVENT && event == WIFI_EVENT_STA_START) {
        network.link_ = Link::Ready;
        return;
    }
    const Link link = network.link_.load();
    if (link == Link::Starting || link == Link::Ready) {
        return;
    }
    if (base == WIFI_EVENT && event == WIFI_EVENT_STA_CONNECTED) {
        network.link_ = Link::Associated;
    } else if (base == WIFI_EVENT && event == WIFI_EVENT_STA_DISCONNECTED) {
        const auto reason = static_cast<wifi_event_sta_disconnected_t*>(data)->reason;
        const bool authentication = reason == WIFI_REASON_AUTH_FAIL || reason == WIFI_REASON_802_1X_AUTH_FAILED ||
                                    reason == WIFI_REASON_HANDSHAKE_TIMEOUT || reason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT;
        network.link_ = authentication ? Link::AuthenticationFailed :
                        reason == WIFI_REASON_NO_AP_FOUND ? Link::NetworkNotFound : Link::Disconnected;
    } else if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP && link == Link::Associated) {
        const auto& info = *static_cast<ip_event_got_ip_t*>(data);
        if (info.esp_netif == network.station_ && info.ip_info.ip.addr != 0) {
            network.link_ = Link::Online;
        }
    } else if (base == IP_EVENT && event == IP_EVENT_STA_LOST_IP && link == Link::Online) {
        network.link_ = Link::Associated;
    }
}

esp_err_t NetworkClock::start_radio()
{
    if (running_) {
        return ESP_OK;
    }
    link_ = Link::Starting;
    esp_err_t result = esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, station_event, this, &wifi_events_);
    if (result == ESP_OK) {
        result = esp_event_handler_instance_register(IP_EVENT, ESP_EVENT_ANY_ID, station_event, this, &ip_events_);
    }
    if (result == ESP_OK) {
        result = esp_wifi_start();
    }
    running_ = result == ESP_OK;
    return result;
}

esp_err_t NetworkClock::start_connection(bool single_attempt, bool persist_on_ip)
{
    const esp_err_t result = start_radio();
    if (result != ESP_OK) {
        return fail(result);
    }
    single_attempt_ = single_attempt;
    retry_join_ = single_attempt && persist_on_ip;
    persist_on_ip_ = persist_on_ip;
    connect_deadline_us_ = esp_timer_get_time() + connection_timeout_us;
    status_ = NetworkClockStatus::Connecting;
    return ESP_OK;
}

esp_err_t NetworkClock::fail(esp_err_t error, NetworkClockStatus status)
{
    if (error != ESP_FAIL) {
        log_radio_error("Wi-Fi setup", error);
    }
    stop_radio();
    status_ = status;
    return error;
}

esp_err_t NetworkClock::save_verified_network()
{
    wifi_config_t verified{};
    esp_err_t result = esp_wifi_get_config(WIFI_IF_STA, &verified);
    if (result == ESP_OK) {
        // Change only the RAM copy so the driver persists the verified configuration
        // even when it skips writes for unchanged settings.
        wifi_config_t empty{};
        result = esp_wifi_set_config(WIFI_IF_STA, &empty);
    }
    if (result == ESP_OK) {
        result = esp_wifi_set_storage(WIFI_STORAGE_FLASH);
    }
    if (result == ESP_OK) {
        result = esp_wifi_set_config(WIFI_IF_STA, &verified);
    }
    wipe_provisioning_password({reinterpret_cast<char*>(verified.sta.password), sizeof(verified.sta.password)});
    if (result != ESP_OK) {
        return fail(result, NetworkClockStatus::SaveFailed);
    }
    saved_ssid_ = ssid_;
    persist_on_ip_ = false;
    return ESP_OK;
}

void NetworkClock::scan()
{
    if (phone_locked_) {
        scan_after_phone_ = true;
    } else {
        scan_radio();
    }
}

void NetworkClock::scan_radio()
{
    if (scan_status_ == NetworkScanStatus::Scanning) {
        return;
    }
    scan_results_.clear();
    esp_err_t result = initialized_ ? ESP_OK : prepare(true);
    if (result == ESP_OK) {
        result = start_radio();
    }
    if (result != ESP_OK) {
        fail(result);
        scan_status_ = NetworkScanStatus::Ready;
        return;
    }
    scan_deadline_us_ = esp_timer_get_time() + scan_timeout_us;
    next_scan_us_ = 0;
    scan_status_ = NetworkScanStatus::Scanning;
}

void NetworkClock::cancel_scan()
{
    const auto event = scan_event_.exchange(ScanEvent::None);
    if (event == ScanEvent::Pending) {
        esp_wifi_scan_stop();
    }
    if (event != ScanEvent::None) {
        esp_wifi_clear_ap_list();
    }
    scan_remaining_ = 0;
    scan_status_ = NetworkScanStatus::Idle;
}

void NetworkClock::update_scan(Link link, int64_t now_us)
{
    if (scan_status_ != NetworkScanStatus::Scanning) {
        return;
    }
    const auto event = scan_event_.load();
    if (event == ScanEvent::None || event == ScanEvent::Pending) {
        if (now_us >= scan_deadline_us_) {
            log_radio_error("Wi-Fi scan", ESP_ERR_TIMEOUT);
            cancel_scan();
            if (!phone_locked_ && link == Link::Starting && !ssid_[0]) {
                stop_radio();
            }
            scan_status_ = NetworkScanStatus::Ready;
            return;
        }
        if (event == ScanEvent::Pending || now_us < next_scan_us_ ||
            link == Link::Starting || link == Link::Connecting || link == Link::Associated) {
            return;
        }
        scan_event_ = ScanEvent::Pending;
        const esp_err_t result = esp_wifi_scan_start(nullptr, false);
        if (result == ESP_OK) {
            scan_deadline_us_ = now_us + scan_timeout_us;
        } else {
            scan_event_ = ScanEvent::None;
            if (result == ESP_ERR_WIFI_STATE) {
                next_scan_us_ = now_us + scan_retry_us;
            } else {
                log_radio_error("Start Wi-Fi scan", result);
                scan_status_ = NetworkScanStatus::Ready;
            }
        }
        return;
    }

    if (event == ScanEvent::Failed) {
        log_radio_error("Wi-Fi scan", ESP_FAIL);
    } else if (!scan_remaining_) {
        uint16_t total{};
        const auto result = esp_wifi_scan_get_ap_num(&total);
        if (result == ESP_OK) {
            scan_remaining_ = total;
        } else {
            log_radio_error("Count Wi-Fi scan results", result);
        }
    }
    for (unsigned i = 0; i < scan_records_per_tick && scan_remaining_; ++i, --scan_remaining_) {
        wifi_ap_record_t record{};
        const auto result = esp_wifi_scan_get_ap_record(&record);
        if (result != ESP_OK) {
            log_radio_error("Read Wi-Fi scan result", result);
            scan_remaining_ = 0;
            break;
        }
        const auto auth = record.authmode;
        if (auth == WIFI_AUTH_WPA2_ENTERPRISE || auth == WIFI_AUTH_WPA3_ENTERPRISE ||
            auth == WIFI_AUTH_WPA3_ENT_192 || auth == WIFI_AUTH_WPA2_WPA3_ENTERPRISE) {
            continue;
        }
        const auto security = auth == WIFI_AUTH_OPEN ? NetworkSecurity::Open :
                              auth == WIFI_AUTH_WEP ? NetworkSecurity::Wep : NetworkSecurity::Protected;
        scan_results_.include(reinterpret_cast<const char*>(record.ssid), record.rssi, security,
                              link == Link::Online ? ssid_.data() : "");
    }
    if (!scan_remaining_) {
        cancel_scan();
        scan_status_ = NetworkScanStatus::Ready;
    }
}

void NetworkClock::stop_sntp()
{
    if (sntp_active_) {
        esp_netif_sntp_deinit();
        sntp_active_ = false;
    }
    synchronized_ = false;
}

void NetworkClock::stop()
{
    scan_after_phone_ = false;
    if (!phone_locked_) {
        stop_radio();
    }
}

void NetworkClock::stop_radio()
{
    stop_sntp();
    if (wifi_events_) {
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_events_);
        wifi_events_ = nullptr;
    }
    if (ip_events_) {
        esp_event_handler_instance_unregister(IP_EVENT, ESP_EVENT_ANY_ID, ip_events_);
        ip_events_ = nullptr;
    }
    link_ = previous_link_ = Link::Starting;
    ssid_.fill(0);
    ip_.fill(0);
    rssi_ = 0;
    configuration_accepted_ = false;
    persist_on_ip_ = single_attempt_ = retry_join_ = false;
    connect_deadline_us_ = next_poll_us_ = next_connect_us_ = 0;
    if (scan_status_ == NetworkScanStatus::Scanning) {
        cancel_scan();
    }
    if (running_) {
        const esp_err_t result = esp_wifi_stop();
        if (result != ESP_OK && result != ESP_ERR_WIFI_NOT_STARTED && result != ESP_ERR_WIFI_NOT_INIT) {
            ESP_LOGW(tag, "Wi-Fi stop failed: %s", esp_err_to_name(result));
            status_ = NetworkClockStatus::Error;
            return;
        }
        running_ = false;
    }
    if (initialized_) {
        const esp_err_t result = esp_wifi_deinit();
        if (result != ESP_OK && result != ESP_ERR_WIFI_NOT_INIT) {
            ESP_LOGW(tag, "Wi-Fi cleanup failed: %s", esp_err_to_name(result));
            status_ = NetworkClockStatus::Error;
            return;
        }
        initialized_ = false;
    }
    status_ = saved_ssid_[0] ? NetworkClockStatus::Off : NetworkClockStatus::NoSavedNetwork;
}

void NetworkClock::update_sntp(int64_t now_us)
{
    if (!sntp_active_) {
        esp_sntp_set_sync_interval(sync_interval_ms);
        const esp_sntp_config_t config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
        if (esp_netif_sntp_init(&config) != ESP_OK) {
            next_poll_us_ = now_us + retry_interval_us;
            status_ = NetworkClockStatus::SyncFailed;
            return;
        }
        sntp_active_ = true;
        sync_deadline_us_ = now_us + sync_timeout_us;
        status_ = NetworkClockStatus::Syncing;
    }
    if (esp_netif_sntp_sync_wait(0) == ESP_OK) {
        synchronized_ = true;
        status_ = NetworkClockStatus::Synchronized;
    } else if (!synchronized_ && now_us >= sync_deadline_us_) {
        status_ = NetworkClockStatus::SyncFailed;
    }
}

void NetworkClock::tick(int64_t now_us, bool time_sync_enabled)
{
    if (phone_locked_) {
        return;
    }
    if (scan_after_phone_) {
        scan_after_phone_ = false;
        scan_radio();
    }
    tick_radio(now_us, time_sync_enabled);
}

void NetworkClock::tick_radio(int64_t now_us, bool time_sync_enabled)
{
    if (!running_) {
        return;
    }
    const Link link = link_.load();
    const bool link_changed = link != previous_link_;
    previous_link_ = link;
    if (link != Link::Online) {
        stop_sntp();
        ip_[0] = 0;
        rssi_ = 0;
    }
    update_scan(link, now_us);
    if (!ssid_[0]) {
        return;
    }
    if (link != Link::Online) {
        if (link == Link::Associated && !connect_deadline_us_) {
            connect_deadline_us_ = now_us + connection_timeout_us;
        }
        const bool auth_failed = link == Link::AuthenticationFailed;
        const bool not_found = link == Link::NetworkNotFound;
        const bool expired = connect_deadline_us_ && now_us >= connect_deadline_us_;
        const bool disconnected = auth_failed || not_found || link == Link::Disconnected;
        const auto failure = auth_failed ? NetworkClockStatus::AuthenticationFailed :
                             not_found ? NetworkClockStatus::NetworkNotFound : NetworkClockStatus::Error;
        if (single_attempt_ && retry_join_ && disconnected && !not_found && !expired) {
            retry_join_ = false;
            link_ = Link::Ready;
            next_connect_us_ = now_us + 1'000'000;
            return;
        }
        if (single_attempt_ && (disconnected || expired)) {
            fail(ESP_FAIL, failure);
            return;
        }
        if (disconnected || expired) {
            if (expired && !disconnected) {
                link_ = Link::Disconnected;
                esp_wifi_disconnect();
            }
            if (link_changed || expired) {
                next_connect_us_ = now_us + retry_interval_us;
                connect_deadline_us_ = 0;
            }
            status_ = failure;
        } else {
            status_ = NetworkClockStatus::Connecting;
        }
        if ((link == Link::Ready || disconnected) && now_us >= next_connect_us_ &&
            scan_status_ != NetworkScanStatus::Scanning) {
            if (!single_attempt_) {
                connect_deadline_us_ = now_us + connection_timeout_us;
            }
            next_connect_us_ = now_us + retry_interval_us;
            link_ = Link::Connecting;
            status_ = NetworkClockStatus::Connecting;
            if (const auto result = esp_wifi_connect(); result != ESP_OK) {
                log_radio_error("Connect Wi-Fi", result);
                link_ = Link::Disconnected;
                status_ = NetworkClockStatus::Error;
            }
        }
        return;
    }

    if (persist_on_ip_ && save_verified_network() != ESP_OK) {
        return;
    }
    connect_deadline_us_ = 0;
    single_attempt_ = retry_join_ = false;
    if (!configuration_accepted_ || link_changed) {
        scan_results_.remove(ssid_.data());
        configuration_accepted_ = true;
    }
    if (!time_sync_enabled) {
        stop_sntp();
        status_ = NetworkClockStatus::Connected;
    }
    if (!link_changed && now_us < next_poll_us_) {
        return;
    }
    next_poll_us_ = now_us + poll_interval_us;
    esp_netif_ip_info_t info{};
    if (esp_netif_get_ip_info(station_, &info) == ESP_OK) {
        std::snprintf(ip_.data(), ip_.size(), IPSTR, IP2STR(&info.ip));
    }
    wifi_ap_record_t ap{};
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        rssi_ = ap.rssi;
    }
    if (time_sync_enabled) {
        update_sntp(now_us);
    }
}

}
