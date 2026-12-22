#include "web_console_preview.h"

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace tt {

namespace {

constexpr int64_t preview_period_us = 100'000;
constexpr unsigned max_token_pixels = 32768;
constexpr unsigned min_run = 3;

class RunEncoder {
public:
    explicit RunEncoder(uint8_t* output) : output_(output) {}

    void push(uint16_t pixel)
    {
        if (count_ && pixel == value_ && count_ < max_token_pixels) {
            ++count_;
            return;
        }
        flush();
        value_ = pixel;
        count_ = 1;
    }

    size_t finish()
    {
        flush();
        close_literal();
        return size_;
    }

private:
    void word(uint16_t value)
    {
        output_[size_++] = static_cast<uint8_t>(value);
        output_[size_++] = static_cast<uint8_t>(value >> 8);
    }

    void close_literal()
    {
        if (literal_) {
            output_[literal_at_] = static_cast<uint8_t>(literal_ - 1);
            output_[literal_at_ + 1] = static_cast<uint8_t>((literal_ - 1) >> 8);
            literal_ = 0;
        }
    }

    void flush()
    {
        if (count_ >= min_run) {
            close_literal();
            word(static_cast<uint16_t>(0x8000u | (count_ - 1)));
            word(value_);
        } else {
            for (unsigned i = 0; i < count_; ++i) {
                if (literal_ == max_token_pixels) {
                    close_literal();
                }
                if (!literal_) {
                    literal_at_ = size_;
                    size_ += 2;
                }
                ++literal_;
                word(value_);
            }
        }
        count_ = 0;
    }

    uint8_t* output_;
    size_t size_{};
    size_t literal_at_{};
    unsigned literal_{};
    unsigned count_{};
    uint16_t value_{};
};

struct Span {
    int first;
    int last;
};

Span source_span(int cell, int origin, int extent, bool mirror)
{
    const int index = mirror ? ConsolePreview::side - 1 - cell : cell;
    const int first = index * extent / ConsolePreview::side;
    const int last = std::max(first + 1, (index + 1) * extent / ConsolePreview::side);
    return {origin + first, origin + last};
}

uint16_t brightest(const uint16_t* pixels, int stride, Span columns, Span rows)
{
    uint16_t red = 0;
    uint16_t green = 0;
    uint16_t blue = 0;
    for (int y = rows.first; y < rows.last; ++y) {
        const auto* row = pixels + static_cast<size_t>(y) * stride;
        for (int x = columns.first; x < columns.last; ++x) {
            const uint16_t pixel = row[x];
            red = std::max<uint16_t>(red, pixel & 0xf800);
            green = std::max<uint16_t>(green, pixel & 0x07e0);
            blue = std::max<uint16_t>(blue, pixel & 0x001f);
        }
    }
    return red | green | blue;
}

}

ConsolePreview::~ConsolePreview()
{
    if (slot_) {
        release_(slot_);
    }
}

bool ConsolePreview::subscribe()
{
    const std::lock_guard lock(mutex_);
    if (!slot_) {
        slot_ = static_cast<uint8_t*>(allocate_(payload_bytes));
        if (!slot_) {
            return false;
        }
        active_.store(true, std::memory_order_relaxed);
    }
    ++subscribers_;
    return true;
}

void ConsolePreview::unsubscribe()
{
    std::unique_lock lock(mutex_);
    if (!subscribers_ || --subscribers_ != 0) {
        return;
    }
    auto* slot = slot_;
    slot_ = nullptr;
    frame_.reset();
    active_.store(false, std::memory_order_relaxed);
    lock.unlock();
    release_(slot);
}

bool ConsolePreview::capture(int64_t now_us, const uint16_t* pixels, const ConsolePreviewLayout& layout)
{
    if (!active()) {
        return false;
    }
    const std::unique_lock lock(mutex_, std::try_to_lock);
    if (!lock || !slot_ || (frame_ && now_us >= captured_us_ && now_us - captured_us_ < preview_period_us)) {
        return false;
    }

    const auto& view = layout.viewport;
    std::array<Span, side> columns;
    for (int x = 0; x < side; ++x) {
        columns[x] = source_span(x, view.x, view.w, layout.mirror_h);
    }
    RunEncoder encoder(slot_);
    for (int y = 0; y < side; ++y) {
        const auto rows = source_span(y, view.y, view.h, layout.mirror_v);
        for (const auto& column : columns) {
            encoder.push(brightest(pixels, layout.width, column, rows));
        }
    }
    const uint32_t sequence = produced() + 1;
    frame_.emplace(sequence, layout, encoder.finish());
    captured_us_ = now_us;
    produced_.store(sequence, std::memory_order_relaxed);
    return true;
}

std::optional<ConsolePreviewFrame> ConsolePreview::copy_after(uint32_t sequence,
                                                              std::span<uint8_t, payload_bytes> output)
{
    const std::lock_guard lock(mutex_);
    if (!frame_ || frame_->sequence == sequence) {
        return std::nullopt;
    }
    std::memcpy(output.data(), slot_, frame_->bytes);
    return frame_;
}

std::string_view ConsolePreview::format_metadata(const ConsolePreviewFrame& frame,
                                                 std::span<char, metadata_bytes> output)
{
    const auto& layout = frame.layout;
    const auto& view = layout.viewport;
    const int size = std::snprintf(output.data(), output.size(),
                                   "{\"seq\":%" PRIu32 ",\"display\":[%d,%d],\"viewport\":[%d,%d,%d,%d],\"mirror\":[%s,%s]}",
                                   frame.sequence, layout.width, layout.height, view.x, view.y, view.w, view.h,
                                   layout.mirror_h ? "true" : "false", layout.mirror_v ? "true" : "false");
    if (size < 0 || static_cast<size_t>(size) >= output.size()) {
        return {};
    }
    return {output.data(), static_cast<size_t>(size)};
}

}
