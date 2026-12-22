#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "esp_http_server.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sys/web_console.h"
#include "sys/web_console_preview.h"

namespace tt {

class ConsoleHttp {
public:
    void update(bool online, int64_t now, WebConsole& console, ConsolePreview& preview);
    bool stopped() const { return !serving_; }

private:
    struct Viewer {
        int socket = -1;
        ConsoleToken token{};
    };

    static esp_err_t send_page(httpd_req_t* request);
    static esp_err_t send_api(httpd_req_t* request);
    static esp_err_t accept_preview(httpd_req_t* request);
    static esp_err_t receive_preview(httpd_req_t* request);
    static void close_session(httpd_handle_t server, int socket);
    static void pump_preview(void* context);
    static void serve(void* context);

    bool start();
    void remove_viewer(int socket);

    WebConsole* console_{};
    ConsolePreview* preview_{};
    httpd_handle_t server_{};
    std::array<Viewer, 3> viewers_{};
    uint8_t* send_buffer_{};
    uint32_t sent_{};
    int64_t retry_at_{};
    std::atomic<bool> online_{};
    std::atomic<bool> serving_{};
    std::atomic<bool> stop_requested_{};
    std::atomic<bool> pump_queued_{};
};

}
