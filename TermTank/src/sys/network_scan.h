#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string_view>

namespace tt {

enum class NetworkSecurity { Open, Protected, Wep };

struct NetworkAccessPoint {
    std::array<char, 33> ssid{};
    int8_t rssi{};
    NetworkSecurity security{};

    std::string_view name() const { return ssid.data(); }
};

constexpr unsigned signal_bars(int rssi)
{
    return rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1;
}

class NetworkScanResults {
public:
    void clear() { size_ = 0; }
    std::span<const NetworkAccessPoint> entries() const { return {entries_.data(), size_}; }

    void remove(std::string_view ssid)
    {
        const auto end = entries_.begin() + size_;
        const auto found = std::find_if(entries_.begin(), end, [ssid](const auto& ap) { return ap.name() == ssid; });
        if (found != end) {
            std::move(found + 1, end, found);
            --size_;
        }
    }

    void include(std::string_view ssid, int8_t rssi, NetworkSecurity security, std::string_view connected = {})
    {
        if (ssid.empty() || ssid.size() > 32 || ssid == connected || security == NetworkSecurity::Wep) {
            return;
        }
        const auto end = entries_.begin() + size_;
        const auto found = std::find_if(entries_.begin(), end, [ssid](const auto& ap) { return ap.name() == ssid; });
        if (found != end) {
            if (rssi <= found->rssi) {
                return;
            }
            std::move(found + 1, end, found);
            --size_;
        }
        const auto position = std::find_if(entries_.begin(), entries_.begin() + size_,
                                           [rssi](const auto& ap) { return rssi > ap.rssi; });
        if (position == entries_.end()) {
            return;
        }
        if (size_ < entries_.size()) {
            ++size_;
        }
        std::move_backward(position, entries_.begin() + size_ - 1, entries_.begin() + size_);
        *position = {};
        std::copy(ssid.begin(), ssid.end(), position->ssid.begin());
        position->rssi = rssi;
        position->security = security;
    }

private:
    std::array<NetworkAccessPoint, 16> entries_{};
    size_t size_{};
};

}
