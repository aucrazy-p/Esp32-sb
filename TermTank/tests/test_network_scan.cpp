#include <array>
#include <cassert>
#include <string_view>

#include "sys/network_scan.h"

int main()
{
    using tt::NetworkSecurity;
    tt::NetworkScanResults results;
    constexpr std::string_view connected = "Studio";
    results.include("", -9, NetworkSecurity::Open);
    results.include("WEP", -10, NetworkSecurity::Wep);
    results.include(connected, -11, NetworkSecurity::Protected, connected);
    results.include("Cafe", -66, NetworkSecurity::Open);
    results.include("Cafe", -75, NetworkSecurity::Protected);
    results.include("Home", -70, NetworkSecurity::Protected);
    results.include("Home", -52, NetworkSecurity::Protected);
    const auto first = results.entries();
    assert(first.size() == 2);
    assert(first[0].name() == "Home" && first[0].rssi == -52);
    assert(first[1].name() == "Cafe" && first[1].rssi == -66 && first[1].security == NetworkSecurity::Open);

    constexpr std::array<std::string_view, 18> names{
        "AP01", "AP02", "AP03", "AP04", "AP05", "AP06", "AP07", "AP08", "AP09",
        "AP10", "AP11", "AP12", "AP13", "AP14", "AP15", "AP16", "AP17", "AP18"
    };
    for (size_t i = 0; i < names.size(); ++i) {
        results.include(names[i], static_cast<int8_t>(-100 + static_cast<int>(i) * 3), NetworkSecurity::Protected);
    }
    auto full = results.entries();
    assert(full.size() == 16 && full.front().name() == "AP18" && full.back().name() == "AP05");
    results.include("AP01", -35, NetworkSecurity::Open);
    results.include("AP05", -34, NetworkSecurity::Protected);
    results.include("AP18", -32, NetworkSecurity::Open);
    full = results.entries();
    assert(full.size() == 16 && full[0].name() == "AP18" && full[1].name() == "AP05" && full[2].name() == "AP01");
    for (size_t i = 1; i < full.size(); ++i) {
        assert(full[i - 1].rssi >= full[i].rssi);
    }
    assert(tt::signal_bars(-55) == 4 && tt::signal_bars(-56) == 3);
    assert(tt::signal_bars(-67) == 3 && tt::signal_bars(-68) == 2);
    assert(tt::signal_bars(-78) == 2 && tt::signal_bars(-79) == 1);
}
