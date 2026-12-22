#include "usb_companion.h"

#include <algorithm>
#include <charconv>
#include <cmath>

#include "core/ecosystem.h"

#ifdef ESP_PLATFORM
#include <cerrno>
#include <unistd.h>

#include "driver/usb_serial_jtag_vfs.h"
#endif

namespace tt {
namespace {

constexpr int64_t busy_timeout_us = 60'000'000;
constexpr int64_t error_life_us = 1'400'000;

}

#ifdef ESP_PLATFORM
void UsbCompanion::init()
{
    usb_serial_jtag_vfs_set_rx_line_endings(ESP_LINE_ENDINGS_LF);
}

void UsbCompanion::poll(int64_t now, bool aquarium_visible, Ecosystem& ecosystem)
{
    char bytes[max_line_bytes];
    size_t size = 0;
    bool disconnected = false;
    // The driverless USB Serial/JTAG VFS may return one byte per read.
    while (size < sizeof(bytes)) {
        const auto received = read(STDIN_FILENO, bytes + size, sizeof(bytes) - size);
        if (received <= 0) {
            disconnected = received < 0 && errno == EIO;
            break;
        }
        size += static_cast<size_t>(received);
    }
    if (size > 0) {
        ingest({bytes, size}, now, aquarium_visible, ecosystem);
    }
    if (disconnected && (length_ || discard_line_)) {
        length_ = 0;
        discard_line_ = false;
    }
    update(now, aquarium_visible, ecosystem);
}
#endif

void UsbCompanion::ingest(std::string_view bytes, int64_t now, bool aquarium_visible, Ecosystem& ecosystem)
{
    for (const unsigned char byte : bytes) {
        if (byte == '\n') {
            std::string_view line{line_.data(), length_};
            if (line.ends_with('\r')) {
                line.remove_suffix(1);
            }
            if (!discard_line_ && line.size() <= max_line_bytes && line.find('\r') == std::string_view::npos) {
                process_line(line, now, aquarium_visible, ecosystem);
            }
            length_ = 0;
            discard_line_ = false;
        } else if (!discard_line_) {
            if (length_ == line_.size() || (byte != '\r' && (byte < ' ' || byte > '~'))) {
                discard_line_ = true;
            } else {
                line_[length_++] = static_cast<char>(byte);
            }
        }
    }
}

#ifdef TT_STRESS_TEST
std::optional<std::string_view> UsbCompanion::take_test_command()
{
    if (!test_command_pending_) {
        return std::nullopt;
    }
    test_command_pending_ = false;
    return std::string_view{test_command_.data(), test_command_length_};
}
#endif

void UsbCompanion::process_line(std::string_view line, int64_t now, bool aquarium_visible, Ecosystem& ecosystem)
{
#ifdef TT_STRESS_TEST
    if (line.starts_with("TT:TEST ")) {
        test_command_length_ = std::min(line.size(), test_command_.size());
        std::copy_n(line.data(), test_command_length_, test_command_.data());
        test_command_pending_ = true;
        return;
    }
#endif
    if (!line.starts_with("TT:")) {
        return;
    }
    last_tt_line_ = now;

    constexpr std::string_view busy_command = "TT:STATE busy";
    constexpr std::string_view busy_prefix = "TT:STATE busy ";
    if (line == "TT:STATE idle") {
        busy_.reset();
    } else if (line == busy_command) {
        busy_ = 1.0f;
    } else if (line.starts_with(busy_prefix)) {
        const auto number = line.substr(busy_prefix.size());
        float value{};
        const char* end = number.data() + number.size();
        const auto [cursor, error] = std::from_chars(number.data(), end, value);
        if (error == std::errc{} && cursor == end && std::isfinite(value) && value >= 0.0f && value <= 1.0f) {
            busy_ = value;
        }
    } else if (aquarium_visible && line == "TT:EVENT success") {
        ecosystem.companion_feed();
    } else if (aquarium_visible && line == "TT:EVENT error") {
        ecosystem.knock_center();
        error_until_ = now + error_life_us;
    }
}

void UsbCompanion::update(int64_t now, bool aquarium_visible, Ecosystem& ecosystem)
{
    if (busy_ && now - last_tt_line_ >= busy_timeout_us) {
        busy_.reset();
    }
    ecosystem.set_companion_busy(aquarium_visible ? busy_ : std::nullopt);
}

}
