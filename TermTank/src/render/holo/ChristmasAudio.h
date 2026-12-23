#pragma once

#include <atomic>
#include <cstdint>

#ifdef TT_HOLO_AUDIO
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#endif

namespace tt::holo {

// Plays the "Fairy Christmas" IMA ADPCM track through the board's ES8311 codec.
// Enabled only on boards with the ES8311 + NS4150B audio path (lcd_1.54).
// On all other targets and in the desktop simulator the methods are no-ops.
class ChristmasAudio {
public:
    static ChristmasAudio& instance()
    {
        static ChristmasAudio audio;
        return audio;
    }

#ifdef TT_HOLO_AUDIO
    void begin(i2c_master_bus_handle_t bus, gpio_num_t pa_pin);
#endif
    void set_active(bool active);
    void set_level(unsigned level);  // 1..5 -> 12.5%..62.5%
    unsigned level() const { return level_.load(); }
    void set_paused(bool paused);
    bool toggle_pause();
    bool paused() const { return paused_.load(); }
    bool available() const { return available_.load(); }

private:
    ChristmasAudio() = default;

    std::atomic<bool> available_{};
    std::atomic<bool> active_{};
    std::atomic<bool> paused_{};
    std::atomic<unsigned> level_{2};
};

}  // namespace tt::holo
