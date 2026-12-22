#include "sys/web_console_http.h"

#include <algorithm>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "mdns.h"
#include "sys/web_console.h"

namespace tt {
namespace {

extern const char page_start[] asm("_binary_console_html_gz_start");
extern const char page_end[] asm("_binary_console_html_gz_end");

constexpr uint16_t console_port = 80;
constexpr int64_t discovery_retry_us = 5'000'000;

bool advertise_console()
{
    auto result = mdns_init();
    if (result == ESP_OK) {
        result = mdns_hostname_set("termtank");
        if (result == ESP_OK) {
            result = mdns_service_add("TermTank", "_http", "_tcp", console_port, nullptr, 0);
        }
        if (result == ESP_OK) {
            ESP_LOGI("web_console", "mDNS advertising termtank.local");
            return true;
        }
        mdns_free();
    }
    ESP_LOGW("web_console", "mDNS startup failed: %s", esp_err_to_name(result));
    return false;
}

const char* response_status(int status)
{
    switch (status) {
    case 200: return HTTPD_200;
    case 400: return HTTPD_400;
    case 401: return "401 Unauthorized";
    case 404: return HTTPD_404;
    case 409: return "409 Conflict";
    default: return "503 Service Unavailable";
    }
}

}

esp_err_t ConsoleHttp::send_page(httpd_req_t* request)
{
    const auto& transport = *static_cast<ConsoleHttp*>(httpd_get_global_user_ctx(request->handle));
    if (!transport.console_->available()) {
        return ESP_FAIL;
    }
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(request, "Cache-Control", "no-cache");
    return httpd_resp_send(request, page_start, page_end - page_start);
}

esp_err_t ConsoleHttp::send_api(httpd_req_t* request)
{
    if (request->content_len > WebConsole::max_body) {
        httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Request too large");
        return ESP_FAIL;
    }
    auto& console = *static_cast<WebConsole*>(request->user_ctx);
    char body[WebConsole::max_body];
    size_t received = 0;
    while (received < request->content_len) {
        if (!console.available()) {
            return ESP_FAIL;
        }
        const int read = httpd_req_recv(request, body + received, request->content_len - received);
        if (read <= 0) {
            return ESP_FAIL;
        }
        received += read;
    }
    char authorization[sizeof("Bearer ") + ConsoleToken{}.size()]{};
    constexpr std::string_view prefix = "Bearer ";
    std::string_view token;
    if (httpd_req_get_hdr_value_str(request, "Authorization", authorization, sizeof(authorization)) == ESP_OK &&
        std::string_view{authorization}.starts_with(prefix)) {
        token = std::string_view{authorization}.substr(prefix.size());
    }
    auto response = console.request({request->method == HTTP_GET ? "GET" : "POST",
                                     request->uri, {body, received}, token});
    if (response.ticket) {
        response = console.wait(response.ticket);
    }
    httpd_resp_set_status(request, response_status(response.status));
    httpd_resp_set_type(request, "application/json; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, response.body.data(), response.body.size());
}

namespace {

std::string_view trim(std::string_view value)
{
    const auto begin = value.find_first_not_of(" \t");
    if (begin == value.npos) {
        return {};
    }
    return value.substr(begin, value.find_last_not_of(" \t") - begin + 1);
}

ConsoleToken protocol_token(std::string_view header)
{
    ConsoleToken token{};
    bool protocol = false;
    while (!header.empty()) {
        const auto end = header.find(',');
        const auto part = trim(header.substr(0, end));
        protocol |= part == "termtank";
        if (part.starts_with("bearer.") && part.size() == 7 + token.size()) {
            std::ranges::copy(part.substr(7), token.begin());
        }
        header.remove_prefix(end == header.npos ? header.size() : end + 1);
    }
    return protocol ? token : ConsoleToken{};
}

}

esp_err_t ConsoleHttp::accept_preview(httpd_req_t* request)
{
    auto& transport = *static_cast<ConsoleHttp*>(request->user_ctx);
    char protocols[96]{};
    ConsoleToken token{};
    if (httpd_req_get_hdr_value_str(request, "Sec-WebSocket-Protocol", protocols, sizeof(protocols)) == ESP_OK) {
        token = protocol_token(protocols);
    }
    if (!transport.console_->available() || !transport.console_->authorized({token.data(), token.size()})) {
        httpd_resp_set_status(request, "401 Unauthorized");
        httpd_resp_sendstr(request, "Pairing required");
        return ESP_FAIL;
    }
    const auto free_viewer = std::ranges::find(transport.viewers_, -1, &Viewer::socket);
    if (free_viewer != transport.viewers_.end()) {
        if (!transport.send_buffer_) {
            transport.send_buffer_ = static_cast<uint8_t*>(
                heap_caps_malloc(ConsolePreview::payload_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        }
        if (transport.send_buffer_ && transport.preview_->subscribe()) {
            *free_viewer = {httpd_req_to_sockfd(request), token};
            return ESP_OK;
        }
        if (!transport.preview_->active()) {
            heap_caps_free(transport.send_buffer_);
            transport.send_buffer_ = nullptr;
        }
    }
    httpd_resp_set_status(request, "503 Service Unavailable");
    httpd_resp_sendstr(request, "Preview unavailable");
    return ESP_FAIL;
}

esp_err_t ConsoleHttp::receive_preview(httpd_req_t* request)
{
    return request->method == HTTP_GET ? ESP_OK : ESP_FAIL;
}

void ConsoleHttp::remove_viewer(int socket)
{
    const auto viewer = std::ranges::find(viewers_, socket, &Viewer::socket);
    if (viewer == viewers_.end()) {
        return;
    }
    *viewer = {};
    preview_->unsubscribe();
    if (!preview_->active()) {
        heap_caps_free(send_buffer_);
        send_buffer_ = nullptr;
    }
}

void ConsoleHttp::close_session(httpd_handle_t server, int socket)
{
    auto& transport = *static_cast<ConsoleHttp*>(httpd_get_global_user_ctx(server));
    transport.remove_viewer(socket);
    close(socket);
}

void ConsoleHttp::pump_preview(void* context)
{
    auto& transport = *static_cast<ConsoleHttp*>(context);
    if (transport.online_ && transport.send_buffer_) {
        const auto frame = transport.preview_->copy_after(transport.sent_,
            std::span<uint8_t, ConsolePreview::payload_bytes>(transport.send_buffer_, ConsolePreview::payload_bytes));
        if (frame) {
            transport.sent_ = frame->sequence;
            std::array<char, ConsolePreview::metadata_bytes> metadata{};
            const auto text = ConsolePreview::format_metadata(*frame, metadata);
            for (const auto& viewer : transport.viewers_) {
                const int socket = viewer.socket;
                if (socket < 0) {
                    continue;
                }
                httpd_ws_frame_t ws{};
                ws.type = HTTPD_WS_TYPE_TEXT;
                ws.payload = reinterpret_cast<uint8_t*>(metadata.data());
                ws.len = text.size();
                const bool authorized = transport.console_->authorized({viewer.token.data(), viewer.token.size()});
                const auto result = authorized && httpd_ws_get_fd_info(transport.server_, socket) == HTTPD_WS_CLIENT_WEBSOCKET
                    ? httpd_ws_send_frame_async(transport.server_, socket, &ws) : ESP_FAIL;
                ws.type = HTTPD_WS_TYPE_BINARY;
                ws.payload = transport.send_buffer_;
                ws.len = frame->bytes;
                if (result != ESP_OK || httpd_ws_send_frame_async(transport.server_, socket, &ws) != ESP_OK) {
                    transport.remove_viewer(socket);
                    httpd_sess_trigger_close(transport.server_, socket);
                }
            }
        }
    }
    transport.pump_queued_ = false;
}

bool ConsoleHttp::start()
{
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = console_port;
    config.stack_size = 6144;
    config.core_id = 1;
    config.task_priority = 2;
    config.max_open_sockets = 5;
    config.lru_purge_enable = true;
    config.recv_wait_timeout = 1;
    config.send_wait_timeout = 1;
    config.uri_match_fn = httpd_uri_match_wildcard;
    config.global_user_ctx = this;
    config.global_user_ctx_free_fn = [](void*) {};
    config.close_fn = close_session;
    if (auto err = httpd_start(&server_, &config); err != ESP_OK) {
        ESP_LOGW("web_console", "HTTP server startup failed: %s", esp_err_to_name(err));
        return false;
    }

    httpd_uri_t route{};
    route.method = HTTP_GET;
    route.handler = send_page;
    route.uri = "/";
    auto result = httpd_register_uri_handler(server_, &route);
    if (result == ESP_OK) {
        route = {};
        route.uri = "/api/preview";
        route.method = HTTP_GET;
        route.handler = receive_preview;
        route.user_ctx = this;
        route.is_websocket = true;
        route.supported_subprotocol = "termtank";
        route.ws_pre_handshake_cb = accept_preview;
        result = httpd_register_uri_handler(server_, &route);
    }
    if (result == ESP_OK) {
        route = {};
        route.uri = "/api/*";
        route.method = HTTP_GET;
        route.handler = send_api;
        route.user_ctx = console_;
        result = httpd_register_uri_handler(server_, &route);
    }
    if (result == ESP_OK) {
        route.method = HTTP_POST;
        result = httpd_register_uri_handler(server_, &route);
    }
    if (result != ESP_OK) {
        ESP_LOGW("web_console", "HTTP route registration failed: %s", esp_err_to_name(result));
        httpd_stop(server_);
        server_ = nullptr;
        return false;
    }
    ESP_LOGI("web_console", "HTTP server listening");
    return true;
}

void ConsoleHttp::serve(void* context)
{
    auto& transport = *static_cast<ConsoleHttp*>(context);
    uint32_t scheduled = 0;
    bool discovery_active = false;
    int64_t start_retry_at = 0;
    int64_t discovery_retry_at = 0;
    transport.sent_ = 0;
    while (transport.online_ && !transport.stop_requested_) {
        const int64_t now = esp_timer_get_time();
        if (!transport.server_ && now >= start_retry_at && !transport.start()) {
            start_retry_at = now + discovery_retry_us;
        }
        if (transport.server_) {
            if (!discovery_active && now >= discovery_retry_at) {
                discovery_active = advertise_console();
                discovery_retry_at = now + discovery_retry_us;
            }
            const auto sequence = transport.preview_->produced();
            if (transport.preview_->active() && sequence != scheduled && !transport.pump_queued_.exchange(true)) {
                if (httpd_queue_work(transport.server_, pump_preview, &transport) == ESP_OK) {
                    scheduled = sequence;
                } else {
                    transport.pump_queued_ = false;
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(transport.preview_->active() ? 35 : 100));
    }

    if (discovery_active) {
        mdns_free();
    }
    if (transport.server_) {
        while (httpd_stop(transport.server_) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        transport.server_ = nullptr;
    }
    transport.pump_queued_ = false;
    transport.serving_ = false;
    vTaskDelete(nullptr);
}

void ConsoleHttp::update(bool online, int64_t now, WebConsole& console, ConsolePreview& preview)
{
    online_ = online;
    if (!online) {
        if (serving_) {
            stop_requested_ = true;
        }
        return;
    }
    if (now < retry_at_ || serving_.exchange(true)) {
        return;
    }
    stop_requested_ = false;
    console_ = &console;
    preview_ = &preview;
    if (xTaskCreatePinnedToCore(serve, "tt_console", 3072, this, 1, nullptr, 1) != pdPASS) {
        serving_ = false;
        retry_at_ = now + discovery_retry_us;
        ESP_LOGW("web_console", "Cannot start server task");
    }
}

}
