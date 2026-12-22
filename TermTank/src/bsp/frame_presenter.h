#pragma once

#include <cstdint>
#include <optional>

#include "board_profiles.h"
#include "bsp/board_hal.h"
#include "render/canvas_rgb565.h"
#include "esp_timer.h"

#if !CONFIG_FREERTOS_UNICORE
#include <array>
#include <memory>
#include <new>
#include <utility>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#endif

namespace tt {

struct PresentedFrame {
    int64_t start{};
    int64_t draw{};
    int64_t draw_end{};
    int64_t transfer{};
    int64_t end{};
    esp_err_t result{};
};

// The presenter, board and buffers must live for the entire main loop. Call finish() before the next submit().
class FramePresenter {
public:
    FramePresenter(BoardHal& board, Canvas& first, uint16_t* pixels, int width, int height)
        : board_(board), drawing_{&first, pixels}
    {
#if !CONFIG_FREERTOS_UNICORE
        if constexpr (active_board_profile.render.asynchronous_present) {
            spare_ = buffers_[0].allocate(width, height);
            if (spare_.canvas) {
                if constexpr (active_board_profile.render.retain_damage_history) {
                    history_ = buffers_[1].allocate(width, height);
                }
                complete_ = xSemaphoreCreateBinaryStatic(&complete_storage_);
                if (xTaskCreatePinnedToCore(worker_loop, "panel", 4096, this, 3, &worker_, 1) == pdPASS) {
                    return;
                }
            }
            worker_ = nullptr;
            for (auto& buffer : buffers_) {
                buffer.reset();
            }
            spare_ = {};
            history_ = {};
        }
#else
        (void)width;
        (void)height;
#endif
    }

    FramePresenter(const FramePresenter&) = delete;
    FramePresenter& operator=(const FramePresenter&) = delete;
    FramePresenter(FramePresenter&&) = delete;
    FramePresenter& operator=(FramePresenter&&) = delete;

    Canvas& canvas() const { return *drawing_.canvas; }
    const uint16_t* pixels() const { return drawing_.pixels; }

    bool asynchronous() const
    {
#if !CONFIG_FREERTOS_UNICORE
        return active_board_profile.render.asynchronous_present && worker_ != nullptr;
#else
        return false;
#endif
    }

    void submit(bool full, int64_t start, int64_t draw, int64_t draw_end)
    {
        timing_ = {start, draw, draw_end};
        sending_ = drawing_;
        damage_ = full ? nullptr : sending_.canvas;
        pending_ = true;
#if !CONFIG_FREERTOS_UNICORE
        if (asynchronous()) {
            compare_with_ = full ? nullptr : history_.canvas;
            if (!full && !compare_with_) {
                sending_.canvas->damage_after(*spare_.canvas);
            }
            std::swap(drawing_, spare_);
            if (history_.canvas) {
                std::swap(spare_, history_);
            }
            xTaskNotifyGive(worker_);
            return;
        }
#endif
        transfer();
    }

    std::optional<PresentedFrame> finish()
    {
        if (!pending_) {
            return {};
        }
#if !CONFIG_FREERTOS_UNICORE
        if (asynchronous()) {
            xSemaphoreTake(complete_, portMAX_DELAY);
        }
#endif
        pending_ = false;
        return timing_;
    }

private:
    struct Frame {
        Canvas* canvas{};
        uint16_t* pixels{};
    };

    void transfer()
    {
        timing_.transfer = esp_timer_get_time();
#if !CONFIG_FREERTOS_UNICORE
        if (active_board_profile.render.asynchronous_present && compare_with_) {
            sending_.canvas->damage_after(*compare_with_, true);
        }
#endif
        timing_.result = board_.present(sending_.pixels, damage_);
        timing_.end = esp_timer_get_time();
    }

#if !CONFIG_FREERTOS_UNICORE
    struct OwnedFrame {
        std::unique_ptr<uint16_t, decltype(&heap_caps_free)> pixels{nullptr, heap_caps_free};
        std::unique_ptr<Canvas> canvas;

        Frame allocate(int width, int height)
        {
            pixels.reset(static_cast<uint16_t*>(heap_caps_aligned_alloc(CONFIG_ESP32S3_DATA_CACHE_LINE_SIZE,
                static_cast<size_t>(width) * height * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)));
            if (pixels) {
                canvas.reset(new (std::nothrow) Canvas(pixels.get(), width, height, std::nothrow));
                if (canvas && canvas->ready()) {
                    return {canvas.get(), pixels.get()};
                }
            }
            reset();
            return {};
        }

        void reset()
        {
            canvas.reset();
            pixels.reset();
        }
    };

    static void worker_loop(void* context)
    {
        auto& self = *static_cast<FramePresenter*>(context);
        for (;;) {
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            self.transfer();
            xSemaphoreGive(self.complete_);
        }
    }

    static constexpr size_t buffer_count = active_board_profile.render.asynchronous_present
        ? 1 + active_board_profile.render.retain_damage_history : 0;
    std::array<OwnedFrame, buffer_count> buffers_;
    Frame spare_{};
    Frame history_{};
    const Canvas* compare_with_{};
    StaticSemaphore_t complete_storage_{};
    SemaphoreHandle_t complete_{};
    TaskHandle_t worker_{};
#endif
    BoardHal& board_;
    Frame drawing_;
    Frame sending_{};
    const Canvas* damage_{};
    PresentedFrame timing_{};
    bool pending_{};
};

}
