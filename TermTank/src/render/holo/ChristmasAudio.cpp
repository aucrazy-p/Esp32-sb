#include "ChristmasAudio.h"

#ifdef TT_HOLO_AUDIO

#include <algorithm>
#include <cmath>

#include "MusicStream.h"
#include "driver/i2s_std.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace tt::holo {
namespace {

constexpr char TAG[] = "xmas-audio";
// Waveshare ESP32-S3-Touch-LCD-1.54 on-board audio wiring (matches official 01_i2s_audio demo).
constexpr auto i2s_port = I2S_NUM_0;
constexpr gpio_num_t mclk_pin = GPIO_NUM_8;
constexpr gpio_num_t bclk_pin = GPIO_NUM_9;
constexpr gpio_num_t ws_pin = GPIO_NUM_10;
constexpr gpio_num_t dout_pin = GPIO_NUM_12;
constexpr uint32_t sample_rate = 48000;
constexpr uint8_t es8311_addr = 0x18;

i2c_master_dev_handle_t codec_dev{};
i2s_chan_handle_t tx_chan{};
gpio_num_t pa_pin = GPIO_NUM_NC;
TaskHandle_t audio_task_handle{};

esp_err_t write_reg(uint8_t reg, uint8_t value)
{
    const uint8_t bytes[2] = {reg, value};
    return i2c_master_transmit(codec_dev, bytes, sizeof(bytes), pdMS_TO_TICKS(100));
}

esp_err_t read_reg(uint8_t reg, uint8_t& value)
{
    return i2c_master_transmit_receive(codec_dev, &reg, 1, &value, 1, pdMS_TO_TICKS(100));
}

// ES8311 register sequence from Waveshare's official es8311.cpp, configured for
// 48 kHz 16-bit I2S slave mode with 12.288 MHz MCLK (256 * Fs) from the MCLK pin.
esp_err_t init_es8311()
{
    ESP_RETURN_ON_ERROR(write_reg(0x00, 0x1F), TAG, "ES8311 reset");
    vTaskDelay(pdMS_TO_TICKS(20));
    ESP_RETURN_ON_ERROR(write_reg(0x00, 0x00), TAG, "ES8311 release reset");
    ESP_RETURN_ON_ERROR(write_reg(0x00, 0x80), TAG, "ES8311 power-on");

    // 0x01: enable all clocks, MCLK from MCLK pin (not SCK), non-inverted.
    ESP_RETURN_ON_ERROR(write_reg(0x01, 0x3F), TAG, "ES8311 clock source");

    uint8_t reg = 0;
    // 0x02: pre_div = 1, pre_multi = 0 for 12.288 MHz -> 48 kHz.
    ESP_RETURN_ON_ERROR(read_reg(0x02, reg), TAG, "read reg 0x02");
    ESP_RETURN_ON_ERROR(write_reg(0x02, static_cast<uint8_t>((reg & 0x07) | ((1 - 1) << 5))), TAG, "reg 0x02");
    ESP_RETURN_ON_ERROR(write_reg(0x03, 0x10), TAG, "reg 0x03");  // fs_mode = 0, adc_osr = 16
    ESP_RETURN_ON_ERROR(write_reg(0x04, 0x10), TAG, "reg 0x04");  // dac_osr = 16
    ESP_RETURN_ON_ERROR(write_reg(0x05, 0x00), TAG, "reg 0x05");  // adc_div = dac_div = 1

    ESP_RETURN_ON_ERROR(read_reg(0x06, reg), TAG, "read reg 0x06");
    reg &= 0xE0;  // keep reserved bits, clear SCLK inversion and divider
    ESP_RETURN_ON_ERROR(write_reg(0x06, static_cast<uint8_t>(reg | (4 - 1))), TAG, "reg 0x06");
    ESP_RETURN_ON_ERROR(read_reg(0x07, reg), TAG, "read reg 0x07");
    ESP_RETURN_ON_ERROR(write_reg(0x07, static_cast<uint8_t>((reg & 0xC0) | 0x00)), TAG, "reg 0x07");
    ESP_RETURN_ON_ERROR(write_reg(0x08, 0xFF), TAG, "reg 0x08");

    // I2S slave mode, 16-bit SDP in and out.
    ESP_RETURN_ON_ERROR(read_reg(0x00, reg), TAG, "read reg 0x00");
    ESP_RETURN_ON_ERROR(write_reg(0x00, static_cast<uint8_t>(reg & 0xBF)), TAG, "slave serial port");
    ESP_RETURN_ON_ERROR(write_reg(0x09, 3 << 2), TAG, "SDP in 16-bit");
    ESP_RETURN_ON_ERROR(write_reg(0x0A, 3 << 2), TAG, "SDP out 16-bit");

    ESP_RETURN_ON_ERROR(write_reg(0x0D, 0x01), TAG, "power up analog");
    ESP_RETURN_ON_ERROR(write_reg(0x0E, 0x02), TAG, "enable analog PGA");
    ESP_RETURN_ON_ERROR(write_reg(0x12, 0x00), TAG, "power up DAC");
    ESP_RETURN_ON_ERROR(write_reg(0x13, 0x10), TAG, "enable HP output");
    ESP_RETURN_ON_ERROR(write_reg(0x1C, 0x6A), TAG, "ADC equalizer bypass");
    ESP_RETURN_ON_ERROR(write_reg(0x37, 0x08), TAG, "DAC equalizer bypass");
    ESP_RETURN_ON_ERROR(write_reg(0x32, 0xFF), TAG, "DAC volume 0 dB");
    ESP_RETURN_ON_ERROR(write_reg(0x31, 0x00), TAG, "DAC unmute");
    return ESP_OK;
}

// Five volume steps: 5%, 15%, 30%, 50%, 70% of full digital amplitude.
// Level 1 (default) is deliberately quiet for prism-covered desk display.
constexpr int volume_gain[6] = {0, 240, 720, 1440, 2400, 3360};

int gain_for(unsigned level)
{
    return volume_gain[level >= 1 && level <= 5 ? level : 1];
}

void audio_task(void*)
{
    MusicStream song;
    int gain = gain_for(ChristmasAudio::instance().level());
    unsigned tone = 0;
    int16_t frames[128 * 2];

    for (;;) {
        const auto& audio = ChristmasAudio::instance();
        const bool muted = audio.paused() || !audio.available();
        const int goal = gain_for(audio.level());
        for (unsigned i = 0; i < 128; ++i) {
            int v;
            if (tone < 16800) {
                // Short chime on first start, matching the upstream music build.
                const int edge = std::min(576, std::min(static_cast<int>(tone), 16799 - static_cast<int>(tone)));
                v = static_cast<int>(4096.f * std::sinf(tone * .1151917353f) * edge / 576.f);
                ++tone;
            } else {
                v = song.next(muted);
            }
            if (gain < goal) ++gain;
            else if (gain > goal) --gain;
            v = std::clamp(v * gain / 4800, -32768, 32767);
            frames[i * 2] = frames[i * 2 + 1] = static_cast<int16_t>(v);
        }
        size_t written = 0;
        const esp_err_t err = i2s_channel_write(tx_chan, frames, sizeof(frames), &written, pdMS_TO_TICKS(200));
        if (err != ESP_OK || written != sizeof(frames)) {
            ESP_LOGW(TAG, "I2S write failed: %s (%u/%u)", esp_err_to_name(err),
                     static_cast<unsigned>(written), static_cast<unsigned>(sizeof(frames)));
        }
    }
}

}  // namespace

void ChristmasAudio::begin(i2c_master_bus_handle_t bus, gpio_num_t pa)
{
    if (available_) return;
    pa_pin = pa;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(i2s_port, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 240;
    if (i2s_new_channel(&chan_cfg, &tx_chan, nullptr) != ESP_OK) {
        ESP_LOGW(TAG, "I2S channel unavailable");
        return;
    }
    i2s_std_config_t std_cfg{
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(sample_rate),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = mclk_pin,
            .bclk = bclk_pin,
            .ws = ws_pin,
            .dout = dout_pin,
            .din = I2S_GPIO_UNUSED,
            .invert_flags = {},
        },
    };
    std_cfg.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
    if (i2s_channel_init_std_mode(tx_chan, &std_cfg) != ESP_OK || i2s_channel_enable(tx_chan) != ESP_OK) {
        ESP_LOGW(TAG, "I2S std mode init failed");
        return;
    }

    i2c_device_config_t dev_cfg{};
    dev_cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    dev_cfg.device_address = es8311_addr;
    dev_cfg.scl_speed_hz = 100'000;
    if (i2c_master_bus_add_device(bus, &dev_cfg, &codec_dev) != ESP_OK || init_es8311() != ESP_OK) {
        ESP_LOGW(TAG, "ES8311 unavailable; Christmas music disabled");
        return;
    }

    available_ = true;
    if (xTaskCreatePinnedToCore(audio_task, "XmasAudio", 4096, nullptr, 2, &audio_task_handle, 0) != pdPASS) {
        ESP_LOGW(TAG, "Audio task creation failed");
        available_ = false;
        return;
    }
    ESP_LOGI(TAG, "Fairy Christmas ready: ES8311 48 kHz 16-bit, volume level %u", level());
}

void ChristmasAudio::set_active(bool active)
{
    if (!available_ || pa_pin == GPIO_NUM_NC || active_ == active) return;
    active_ = active;
    const esp_err_t err = gpio_set_level(pa_pin, active ? 1 : 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Setting PA failed: %s", esp_err_to_name(err));
    }
}

void ChristmasAudio::set_level(unsigned level)
{
    level_ = level >= 1 && level <= 5 ? level : 4;
}

void ChristmasAudio::set_paused(bool paused)
{
    paused_ = paused;
}

bool ChristmasAudio::toggle_pause()
{
    const bool paused = !paused_;
    paused_ = paused;
    return paused;
}

}  // namespace tt::holo

#else

namespace tt::holo {

void ChristmasAudio::set_active(bool) {}
void ChristmasAudio::set_level(unsigned) {}
void ChristmasAudio::set_paused(bool) {}
bool ChristmasAudio::toggle_pause() { return false; }

}  // namespace tt::holo

#endif
