#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>

#include "render/canvas_rgb565.h"

namespace tt {

struct ConsolePreviewLayout {
    int width;
    int height;
    PixelRect viewport;
    bool mirror_h{};
    bool mirror_v{};
};

struct ConsolePreviewFrame {
    uint32_t sequence;
    ConsolePreviewLayout layout;
    size_t bytes;
};

class ConsolePreview {
public:
    static constexpr int side = 240;
    static constexpr size_t frame_bytes = side * side * sizeof(uint16_t);
    // Little-endian u16 tokens: bit 15 set means a run of (low 15 bits + 1) copies of the next
    // pixel; clear means (value + 1) literal pixels follow. Runs shorter than 3 stay literal,
    // so a frame never exceeds the raw size plus one trailing literal header.
    static constexpr size_t payload_bytes = frame_bytes + 2 * (side * side / 32768 + 2);
    static constexpr size_t metadata_bytes = 128;

    using Allocate = void* (*)(size_t);
    using Release = void (*)(void*);

    explicit ConsolePreview(Allocate allocate = std::malloc, Release release = std::free)
        : allocate_(allocate), release_(release)
    {
    }

    ~ConsolePreview();

    bool subscribe();
    void unsubscribe();
    bool active() const { return active_.load(std::memory_order_relaxed); }
    uint32_t produced() const { return produced_.load(std::memory_order_relaxed); }
    bool capture(int64_t now_us, const uint16_t* pixels, const ConsolePreviewLayout& layout);
    std::optional<ConsolePreviewFrame> copy_after(uint32_t sequence, std::span<uint8_t, payload_bytes> output);

    static std::string_view format_metadata(const ConsolePreviewFrame& frame,
                                            std::span<char, metadata_bytes> output);

private:
    Allocate allocate_;
    Release release_;
    std::mutex mutex_;
    std::atomic<bool> active_{};
    std::atomic<uint32_t> produced_{};
    size_t subscribers_{};
    uint8_t* slot_{};
    int64_t captured_us_{};
    std::optional<ConsolePreviewFrame> frame_;
};

}
