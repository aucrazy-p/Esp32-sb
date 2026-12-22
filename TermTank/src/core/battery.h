#pragma once

#include <cstdint>

namespace tt {

struct BatteryStatus {
    uint8_t percent;
    bool charging;
    bool estimated{};
};

}
