#include "provisioning.h"

#include <cstdio>
#include <cstring>

#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "esp_wifi_default.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/etharp.h"
#include "lwip/sockets.h"
#include "qrcodegen.h"

#include "net_ntp.h"

namespace tt {
namespace {

constexpr int64_t startup_timeout_us = 10'000'000;
constexpr int64_t ap_event_timeout_us = 1'000'000;
constexpr size_t request_max = 640;
extern const char provision_gzip_start[] asm("_binary_provision_html_gz_start");
extern const char provision_gzip_end[] asm("_binary_provision_html_gz_end");

bool make_qr(ProvisionQr& qr, const char* text, int version)
{
    std::array<uint8_t, qrcodegen_BUFFER_LEN_FOR_VERSION(3)> scratch{};
    std::array<uint8_t, qrcodegen_BUFFER_LEN_FOR_VERSION(3)> encoded{};
    const bool ok = qrcodegen_encodeText(text, scratch.data(), encoded.data(), qrcodegen_Ecc_MEDIUM,
                                         version, version, qrcodegen_Mask_AUTO, true);
    if (ok) {
        qr.size = qrcodegen_getSize(encoded.data());
        for (int y = 0; y < qr.size; ++y) {
            for (int x = 0; x < qr.size; ++x) {
                if (qrcodegen_getModule(encoded.data(), x, y)) {
                    const int bit = x + y * qr.size;
                    qr.modules[bit / 8] |= 1u << (bit % 8);
                }
            }
        }
    }
    wipe_provisioning_password({reinterpret_cast<char*>(scratch.data()), scratch.size()});
    wipe_provisioning_password({reinterpret_cast<char*>(encoded.data()), encoded.size()});
    return ok;
}

void pause_radio()
{
    vTaskDelay(pdMS_TO_TICKS(20));
}

const char* http_status(int status)
{
    switch (status) {
    case 202: return "202 Accepted";
    case 303: return "303 See Other";
    case 400: return "400 Bad Request";
    case 404: return "404 Not Found";
    case 409: return "409 Conflict";
    case 503: return "503 Service Unavailable";
    default: return "200 OK";
    }
}

esp_err_t portal_http(httpd_req_t* req)
{
    auto& portal = *static_cast<Provisioning*>(req->user_ctx);
    const bool get = req->method == HTTP_GET;
    const std::string_view uri = req->uri;
    if (req->content_len > request_max) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "请求过长");
    }
    if (!get && uri.starts_with("/api/prov/connect")) {
        char content_type[40]{};
        if (httpd_req_get_hdr_value_str(req, "Content-Type", content_type, sizeof(content_type)) != ESP_OK ||
            !std::string_view(content_type).starts_with("application/json")) {
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "请使用 JSON 提交网络名和密码");
        }
    }
    std::array<char, request_max> body{};
    size_t received = 0;
    const int64_t deadline = esp_timer_get_time() + 2'000'000;
    while (received < req->content_len) {
        const int size = httpd_req_recv(req, body.data() + received, req->content_len - received);
        if (size <= 0 || esp_timer_get_time() >= deadline) {
            wipe_provisioning_password(body);
            return ESP_FAIL;
        }
        received += size;
    }
    const int64_t now = esp_timer_get_time();
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    if (get && uri.substr(0, uri.find('?')) == "/" && portal.page_opened(now)) {
        httpd_resp_set_type(req, "text/html; charset=utf-8");
        httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
        return httpd_resp_send(req, provision_gzip_start, provision_gzip_end - provision_gzip_start);
    }
    const auto reply = portal.request(get ? "GET" : "POST", uri, {body.data(), received}, now);
    wipe_provisioning_password(body);
    httpd_resp_set_status(req, http_status(reply.status));
    if (reply.status == 303) {
        httpd_resp_set_type(req, "text/plain; charset=utf-8");
        httpd_resp_set_hdr(req, "Location", kProvisionPortal);
    } else {
        httpd_resp_set_type(req, "application/json; charset=utf-8");
    }
    return httpd_resp_send(req, reply.body.data(), reply.body.size());
}

uint16_t dns_word(const uint8_t* bytes)
{
    return (static_cast<uint16_t>(bytes[0]) << 8) | bytes[1];
}

size_t captive_dns_reply(std::span<uint8_t> packet, size_t size)
{
    constexpr std::array<uint8_t, 16> answer{0xc0, 12, 0, 1, 0, 1, 0, 0, 0, 0, 0, 4, 192, 168, 4, 1};
    if (size < 17 || (packet[2] & 0xf8) != 0 || dns_word(packet.data() + 4) != 1) {
        return 0;
    }
    size_t end = 12;
    while (end < size && packet[end]) {
        const uint8_t length = packet[end];
        if (length > 63) {
            return 0;
        }
        end += 1 + length;
    }
    if (end + 5 > size || end + 5 + answer.size() > packet.size()) {
        return 0;
    }
    ++end;
    const bool ipv4 = dns_word(packet.data() + end) == 1 && dns_word(packet.data() + end + 2) == 1;
    end += 4;
    packet[2] = 0x80 | (packet[2] & 1);
    packet[3] = 0;
    std::fill(packet.begin() + 6, packet.begin() + 12, 0);
    if (ipv4) {
        packet[7] = 1;
        std::copy(answer.begin(), answer.end(), packet.begin() + end);
        end += answer.size();
    }
    return end;
}

ProvisionFailure connection_failure(NetworkClockStatus status)
{
    switch (status) {
    case NetworkClockStatus::AuthenticationFailed: return ProvisionFailure::Password;
    case NetworkClockStatus::NetworkNotFound: return ProvisionFailure::NotFound;
    case NetworkClockStatus::Error: return ProvisionFailure::Connection;
    default: return ProvisionFailure::None;
    }
}

}

class ProvisioningRadio {
public:
    explicit ProvisioningRadio(Provisioning& portal) : portal_(portal), network_(*portal.network_) {}

    static void task(void* context)
    {
        auto& portal = *static_cast<Provisioning*>(context);
        {
            ProvisioningRadio radio(portal);
            radio.run();
        }
        portal.closed();
        vTaskDelete(nullptr);
    }

private:
    bool closing()
    {
        const std::lock_guard guard(portal_.mutex_);
        return portal_.session_.state() == ProvisionState::Closing;
    }

    static void ap_event(void* context, const char*, int32_t event, void*)
    {
        auto& radio = *static_cast<ProvisioningRadio*>(context);
        if (event == WIFI_EVENT_AP_START) {
            radio.ap_started_ = true;
        } else if (event == WIFI_EVENT_AP_STOP) {
            radio.ap_started_ = false;
            radio.phones_ = 0;
        } else if (event == WIFI_EVENT_AP_STACONNECTED) {
            if (radio.phones_ < 2) {
                ++radio.phones_;
            }
            ++radio.joins_;
        } else if (event == WIFI_EVENT_AP_STADISCONNECTED && radio.phones_ > 0) {
            --radio.phones_;
        }
    }

    bool start()
    {
        const bool reload_saved = !network_.initialized_ || network_.persist_on_ip_;
        if ((reload_saved && network_.prepare(true) != ESP_OK) ||
            esp_wifi_get_config(WIFI_IF_STA, &original_) != ESP_OK) {
            return false;
        }
        original_ready_ = true;
        std::memcpy(network_.saved_ssid_.data(), original_.sta.ssid, sizeof(original_.sta.ssid));
        if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) {
            return false;
        }

        network_.stop_sntp();
        network_.single_attempt_ = false;
        if (network_.link_ != NetworkClock::Link::Online && network_.running_) {
            network_.link_ = NetworkClock::Link::Ready;
            network_.ssid_.fill(0);
            esp_wifi_disconnect();
        }
        network_.scan_radio();
        const int64_t deadline = esp_timer_get_time() + startup_timeout_us;
        while (network_.scan_status_ == NetworkScanStatus::Scanning && !closing() && esp_timer_get_time() < deadline) {
            network_.tick_radio(esp_timer_get_time(), false);
            pause_radio();
        }
        if (closing() || !network_.running_ || network_.scan_status_ != NetworkScanStatus::Ready) {
            return false;
        }

        const esp_netif_config_t config = ESP_NETIF_DEFAULT_WIFI_AP();
        ap_ = esp_netif_new(&config);
        if (!ap_ || esp_netif_attach_wifi_ap(ap_) != ESP_OK ||
            esp_wifi_set_default_wifi_ap_handlers() != ESP_OK ||
            esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, ap_event, this, &ap_events_) != ESP_OK) {
            return false;
        }
        std::array<uint8_t, 6> mac{};
        if (esp_read_mac(mac.data(), ESP_MAC_WIFI_SOFTAP) != ESP_OK) {
            return false;
        }
        std::array<uint8_t, 8> entropy{};
        esp_fill_random(entropy.data(), entropy.size());
        const auto name = provisioning_name(mac);
        auto password = provisioning_password(entropy);
        ProvisionQr join_qr;
        ProvisionQr portal_qr;
        auto join_text = wifi_join_payload(name.data(), password.data());
        const bool codes_ready = make_qr(join_qr, join_text.c_str(), 3) && make_qr(portal_qr, kProvisionPortal, 2);
        wipe_provisioning_password(join_text);
        if (!codes_ready || esp_wifi_stop() != ESP_OK) {
            wipe_provisioning_password(password);
            return false;
        }
        radio_stopped_ = true;
        if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK) {
            wipe_provisioning_password(password);
            return false;
        }
        ap_mode_ = true;
        wifi_config_t ap_config{};
        std::memcpy(ap_config.ap.ssid, name.data(), name.size() - 1);
        ap_config.ap.ssid_len = name.size() - 1;
        std::memcpy(ap_config.ap.password, password.data(), password.size() - 1);
        ap_config.ap.channel = 1;
        ap_config.ap.max_connection = 2;
        ap_config.ap.authmode = WIFI_AUTH_WPA2_PSK;
        const auto configured = esp_wifi_set_config(WIFI_IF_AP, &ap_config);
        wipe_provisioning_password({reinterpret_cast<char*>(ap_config.ap.password), sizeof(ap_config.ap.password)});
        {
            const std::lock_guard guard(portal_.mutex_);
            portal_.view_.hotspot = name;
            portal_.data_->password = password;
            portal_.data_->join_qr = join_qr;
            portal_.data_->portal_qr = portal_qr;
        }
        wipe_provisioning_password(password);
        network_.link_ = NetworkClock::Link::Starting;
        if (configured != ESP_OK || esp_wifi_start() != ESP_OK) {
            return false;
        }
        radio_stopped_ = false;
        const int64_t event_deadline = esp_timer_get_time() + ap_event_timeout_us;
        while (!ap_started_ && !closing() && esp_timer_get_time() < event_deadline) {
            pause_radio();
        }
        if (!ap_started_ || closing() || !start_services()) {
            return false;
        }
        {
            const std::lock_guard guard(portal_.mutex_);
            portal_.data_->networks = network_.scan_results_;
            if (network_.phone_saved_ssid_[0]) {
                portal_.data_->networks.remove(network_.phone_saved_ssid_.data());
            }
            if (!portal_.session_.opened(esp_timer_get_time())) {
                return false;
            }
        }
        set_station(original_);
        return true;
    }

    bool start_services()
    {
        esp_netif_ip_info_t ip{};
        if (esp_netif_get_ip_info(ap_, &ip) != ESP_OK || ip.ip.addr != inet_addr("192.168.4.1")) {
            return false;
        }
        ifreq interface{};
        if (esp_netif_get_netif_impl_name(ap_, interface.ifr_name) != ESP_OK ||
            esp_netif_dhcps_stop(ap_) != ESP_OK ||
            esp_netif_dhcps_option(ap_, ESP_NETIF_OP_SET, ESP_NETIF_CAPTIVEPORTAL_URI,
                                  const_cast<char*>(kProvisionUrl), sizeof(kProvisionUrl) - 1) != ESP_OK) {
            return false;
        }
        esp_netif_dns_info_t dns{};
        dns.ip.u_addr.ip4.addr = ip.ip.addr;
        if (esp_netif_set_dns_info(ap_, ESP_NETIF_DNS_MAIN, &dns) != ESP_OK ||
            esp_netif_dhcps_start(ap_) != ESP_OK) {
            return false;
        }
        dns_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in address{};
        address.sin_family = AF_INET;
        address.sin_port = htons(53);
        address.sin_addr.s_addr = ip.ip.addr;
        if (dns_ < 0 || setsockopt(dns_, SOL_SOCKET, SO_BINDTODEVICE, &interface, sizeof(interface)) != 0 ||
            bind(dns_, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0) {
            return false;
        }
        httpd_config_t config = HTTPD_DEFAULT_CONFIG();
        config.if_name = &interface;
        config.max_open_sockets = 4;
        config.lru_purge_enable = true;
        config.recv_wait_timeout = 1;
        config.send_wait_timeout = 1;
        config.core_id = 1;
        config.stack_size = 5120;
        config.uri_match_fn = httpd_uri_match_wildcard;
        if (httpd_start(&http_, &config) != ESP_OK) {
            return false;
        }
        httpd_uri_t handler{};
        handler.uri = "/*";
        handler.handler = portal_http;
        handler.user_ctx = &portal_;
        handler.method = HTTP_GET;
        if (httpd_register_uri_handler(http_, &handler) != ESP_OK) {
            return false;
        }
        handler.method = HTTP_POST;
        return httpd_register_uri_handler(http_, &handler) == ESP_OK;
    }

    bool set_station(wifi_config_t& config)
    {
        network_.link_ = NetworkClock::Link::Ready;
        network_.previous_link_ = NetworkClock::Link::Ready;
        esp_wifi_disconnect();
        network_.ssid_.fill(0);
        network_.ip_.fill(0);
        network_.rssi_ = 0;
        network_.configuration_accepted_ = false;
        network_.connect_deadline_us_ = 0;
        network_.next_connect_us_ = esp_timer_get_time() + 120'000;
        if (esp_wifi_set_config(WIFI_IF_STA, &config) != ESP_OK) {
            network_.status_ = NetworkClockStatus::Error;
            return false;
        }
        if (!config.sta.ssid[0]) {
            network_.status_ = NetworkClockStatus::NoSavedNetwork;
            return true;
        }
        std::memcpy(network_.ssid_.data(), config.sta.ssid, sizeof(config.sta.ssid));
        network_.status_ = NetworkClockStatus::Connecting;
        return true;
    }

    void service_dns()
    {
        for (unsigned i = 0; i < 4; ++i) {
            std::array<uint8_t, 528> packet{};
            sockaddr_in peer{};
            socklen_t length = sizeof(peer);
            const int received = recvfrom(dns_, packet.data(), 512, MSG_DONTWAIT,
                                          reinterpret_cast<sockaddr*>(&peer), &length);
            if (received <= 0) {
                return;
            }
            if (const size_t answer = captive_dns_reply(packet, received)) {
                sendto(dns_, packet.data(), answer, MSG_DONTWAIT, reinterpret_cast<sockaddr*>(&peer), length);
            }
        }
    }

    bool save_station()
    {
        wifi_config_t verified{};
        bool saved = esp_wifi_get_config(WIFI_IF_STA, &verified) == ESP_OK &&
                     esp_wifi_set_config(WIFI_IF_STA, &original_) == ESP_OK &&
                     esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK;
        if (saved) {
            saved = esp_wifi_set_config(WIFI_IF_STA, &verified) == ESP_OK;
            esp_wifi_set_storage(WIFI_STORAGE_RAM);
        }
        if (saved) {
            std::memcpy(network_.saved_ssid_.data(), verified.sta.ssid, sizeof(verified.sta.ssid));
        }
        wipe_provisioning_password({reinterpret_cast<char*>(verified.sta.password), sizeof(verified.sta.password)});
        return saved;
    }

    void trial_failed(ProvisionFailure failure, int64_t now)
    {
        {
            const std::lock_guard guard(portal_.mutex_);
            if (revision_ == portal_.trial_revision_) {
                portal_.session_.failed(failure, now);
                portal_.view_.associated = false;
            }
        }
        trial_ = false;
        set_station(original_);
    }

    void step(int64_t now)
    {
        bool refresh = false;
        bool submit = false;
        bool restore = false;
        wifi_config_t candidate{};
        {
            const std::lock_guard guard(portal_.mutex_);
            auto& data = *portal_.data_;
            portal_.session_.phones(phones_, joins_.exchange(0), now);
            portal_.session_.advance(now);
            if (portal_.session_.state() == ProvisionState::Closing) {
                return;
            }
            restore = trial_ && (portal_.session_.state() != ProvisionState::Connecting ||
                                 revision_ != portal_.trial_revision_);
            submit = data.submit_pending && portal_.session_.state() == ProvisionState::Connecting;
            refresh = data.refresh_pending && !submit;
            data.refresh_pending = false;
            if (submit) {
                revision_ = portal_.trial_revision_;
                std::memcpy(candidate.sta.ssid, portal_.view_.target.data(), sizeof(candidate.sta.ssid));
                std::memcpy(candidate.sta.password, data.pending_password.data(), sizeof(candidate.sta.password));
                candidate.sta.threshold.authmode = data.pending_password[0] ? WIFI_AUTH_WPA_PSK : WIFI_AUTH_OPEN;
                candidate.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
                wipe_provisioning_password(data.pending_password);
                data.submit_pending = false;
                portal_.view_.scanning = false;
            }
        }

        if (submit) {
            network_.cancel_scan();
            trial_ = set_station(candidate);
            wipe_provisioning_password({reinterpret_cast<char*>(candidate.sta.password), sizeof(candidate.sta.password)});
            if (!trial_) {
                trial_failed(ProvisionFailure::Connection, now);
            }
        } else if (restore) {
            trial_ = false;
            set_station(original_);
        }
        if (refresh) {
            network_.scan_radio();
        }
        network_.tick_radio(now, false);
        if (network_.scan_status_ == NetworkScanStatus::Ready) {
            const std::lock_guard guard(portal_.mutex_);
            if (portal_.view_.scanning && !portal_.data_->refresh_pending) {
                portal_.data_->networks = network_.scan_results_;
                portal_.view_.scanning = false;
            }
        }
        if (!trial_) {
            return;
        }

        const auto link = network_.link_.load();
        if (const auto failure = connection_failure(network_.status_); failure != ProvisionFailure::None) {
            trial_failed(failure, now);
            return;
        }
        {
            const std::lock_guard guard(portal_.mutex_);
            if (revision_ != portal_.trial_revision_ || portal_.session_.state() != ProvisionState::Connecting) {
                return;
            }
            portal_.view_.associated = link == NetworkClock::Link::Associated || link == NetworkClock::Link::Online;
            if (link != NetworkClock::Link::Online || !network_.ip_[0] ||
                !portal_.session_.begin_save(esp_timer_get_time())) {
                return;
            }
        }
        if (!save_station()) {
            trial_failed(ProvisionFailure::Save, esp_timer_get_time());
            return;
        }
        trial_ = false;
        accepted_ = true;
        const std::lock_guard guard(portal_.mutex_);
        if (revision_ == portal_.trial_revision_ && portal_.session_.connected(esp_timer_get_time())) {
            portal_.view_.ip = network_.ip_;
        }
    }

    void shutdown()
    {
        network_.cancel_scan();
        {
            const std::lock_guard guard(portal_.mutex_);
            wipe_provisioning_password(portal_.data_->pending_password);
        }
        if (trial_) {
            network_.link_ = NetworkClock::Link::Ready;
            esp_wifi_disconnect();
        }
        if (http_) {
            while (httpd_stop(http_) != ESP_OK) {
                pause_radio();
            }
        }
        if (dns_ >= 0) {
            close(dns_);
        }
        if (ap_mode_) {
            radio_stopped_ = esp_wifi_stop() == ESP_OK;
            const int64_t deadline = esp_timer_get_time() + ap_event_timeout_us;
            while (ap_started_ && esp_timer_get_time() < deadline) {
                pause_radio();
            }
            wifi_config_t empty{};
            esp_wifi_set_storage(WIFI_STORAGE_RAM);
            esp_wifi_set_config(WIFI_IF_AP, &empty);
            esp_wifi_set_mode(WIFI_MODE_STA);
        }
        if (ap_events_) {
            esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, ap_events_);
        }
        if (ap_) {
            const auto clear_pending_arp = [](void* context) {
                auto* interface = static_cast<netif*>(esp_netif_get_netif_impl(static_cast<esp_netif_t*>(context)));
                etharp_cleanup_netif(interface);
                return ESP_OK;
            };
            while (esp_netif_tcpip_exec(clear_pending_arp, ap_) != ESP_OK) {
                pause_radio();
            }
            esp_netif_destroy_default_wifi(ap_);
        }
        {
            const std::lock_guard guard(portal_.mutex_);
            wipe_provisioning_password(portal_.data_->password);
            portal_.data_->join_qr = {};
            portal_.data_->portal_qr = {};
            portal_.data_->networks = {};
        }
        network_.scan_results_ = {};
        restore_network();
        wipe_provisioning_password({reinterpret_cast<char*>(original_.sta.password), sizeof(original_.sta.password)});
    }

    void restore_network()
    {
        if (!network_.saved_ssid_[0]) {
            network_.stop_radio();
            return;
        }
        if (original_ready_ && radio_stopped_) {
            const bool configured = accepted_ || esp_wifi_set_config(WIFI_IF_STA, &original_) == ESP_OK;
            network_.link_ = network_.previous_link_ = NetworkClock::Link::Starting;
            network_.ssid_ = network_.saved_ssid_;
            network_.ip_.fill(0);
            network_.configuration_accepted_ = false;
            network_.persist_on_ip_ = network_.single_attempt_ = false;
            network_.connect_deadline_us_ = network_.next_connect_us_ = network_.next_poll_us_ = 0;
            if (configured && esp_wifi_set_storage(WIFI_STORAGE_FLASH) == ESP_OK && esp_wifi_start() == ESP_OK) {
                network_.status_ = NetworkClockStatus::Connecting;
                return;
            }
        }
        network_.connect_saved_radio(false);
    }

    void run()
    {
        if (!closing() && !start()) {
            const std::lock_guard guard(portal_.mutex_);
            portal_.session_.close(ProvisionExit::StartFailed);
        }
        while (!closing()) {
            step(esp_timer_get_time());
            if (phones_) {
                service_dns();
            }
            pause_radio();
        }
        shutdown();
    }

    Provisioning& portal_;
    NetworkClock& network_;
    wifi_config_t original_{};
    esp_netif_t* ap_{};
    esp_event_handler_instance_t ap_events_{};
    httpd_handle_t http_{};
    int dns_ = -1;
    unsigned revision_{};
    bool trial_{};
    bool accepted_{};
    bool original_ready_{};
    bool radio_stopped_{};
    bool ap_mode_{};
    std::atomic<bool> ap_started_{};
    std::atomic<unsigned> phones_{};
    std::atomic<unsigned> joins_{};
};

bool Provisioning::launch()
{
    return xTaskCreatePinnedToCore(ProvisioningRadio::task, "tt_provision", 5632, this, 1, nullptr, 1) == pdPASS;
}

}
