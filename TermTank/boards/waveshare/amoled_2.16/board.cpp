// SPDX-FileCopyrightText: 2025 Waveshare
// SPDX-FileCopyrightText: 2023-2025 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#include "bsp/board_hal.h"
#include "board_profiles.h"
#include "bsp/prism_motion.h"
#include "components/display/co5300/co5300.h"
#include "components/i2c_bus.h"
#include "components/input/gpio_buttons.h"
#include "components/power/axp2101.h"
#include "components/power/reset_gpio.h"
#include "components/touch/cst92xx/cst92xx.h"

#include <algorithm>
#include <array>

#include "esp_check.h"
#include "esp_log.h"

namespace tt {
namespace {

constexpr char TAG[] = "termtank-board";
constexpr const auto& hardware = active_board_profile.hardware;
constexpr BoardDimensions panel_size{hardware.width(), hardware.height()};
constexpr display::Co5300Geometry geometry{panel_size, 0, true};
constexpr auto lcd_reset = GPIO_NUM_39;
constexpr auto touch_reset = GPIO_NUM_40;
constexpr auto feed_button = GPIO_NUM_18;
constexpr auto power_button = GPIO_NUM_16;
constexpr gpio_num_t touch_interrupt = GPIO_NUM_11;
constexpr display::QspiConfig display_bus{
    .host = SPI2_HOST,
    .cs = GPIO_NUM_12,
    .clock = GPIO_NUM_38,
    .data = {GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_6, GPIO_NUM_7},
    .pclk_hz = 40'000'000,
#if !CONFIG_FREERTOS_UNICORE
    .affinity = ESP_INTR_CPU_AFFINITY_1,
#endif
};
constexpr display::PanelInstruction panel_init[]{
    {LCD_CMD_MADCTL, 1, 0, {0x00}},
    {LCD_CMD_COLMOD, 1, 0, {0x55}},
    {LCD_CMD_SLPOUT, 0, 600, {}},
    {0xFE, 1, 0, {0x20}},
    {0x19, 1, 0, {0x10}},
    {0x1C, 1, 0, {0xA0}},
    {0xFE, 1, 0, {0x00}},
    {0xC4, 1, 0, {0x80}},
    {LCD_CMD_COLMOD, 1, 0, {0x55}},
    {0x35, 1, 0, {0x00}},
    {0x53, 1, 0, {0x20}},
    {0x51, 1, 0, {0xFF}},
    {0x63, 1, 0, {0xFF}},
    {LCD_CMD_CASET, 4, 0, {0x00, 0x00, 0x01, 0xDF}},
    {LCD_CMD_RASET, 4, 0, {0x00, 0x00, 0x01, 0xDF}},
    {LCD_CMD_MADCTL, 1, 0, {0x00}},
    {LCD_CMD_DISPON, 0, 600, {}},
    {LCD_CMD_DISPON, 0, 0, {}},
};

display::Co5300 panel;
touch::Cst92xx touch_panel;
PrismMotion motion;
Axp2101 pmic;

esp_err_t init_touch(i2c_master_bus_handle_t* bus)
{
    ESP_RETURN_ON_ERROR(init_i2c_bus(I2C_NUM_1, GPIO_NUM_14, GPIO_NUM_15, false, bus),
                        TAG, "Initialize board I2C bus");
    return touch_panel.init(*bus, touch_interrupt, touch_reset);
}

}

BoardInitResult BoardHal::init()
{
    ESP_RETURN_ON_ERROR(init_feed_power_buttons(feed_button, power_button), TAG, "Configure button inputs");
    ESP_RETURN_ON_ERROR(panel.init_io(display_bus, geometry), TAG, "Initialize CO5300 QSPI");
    ESP_RETURN_ON_ERROR(reset_active_low(lcd_reset, 150), TAG, "Reset CO5300");
    ESP_RETURN_ON_ERROR(panel.init_panel(panel_init), TAG, "Initialize CO5300 AMOLED");

    i2c_master_bus_handle_t bus{};
    const auto result = init_touch(&bus);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Touch unavailable: %s", esp_err_to_name(result));
    }
    motion.init(bus);
    pmic.init(bus);
    return {ESP_OK, {.touch = result == ESP_OK, .imu = motion.available()}};
}

BoardDimensions BoardHal::dimensions() const
{
    return panel_size;
}

TouchSample BoardHal::read_touch()
{
    auto sample = touch_panel.read();
    if (!sample.pressed) {
        return sample;
    }
    const auto raw = sample;
    sample.x = std::clamp(panel_size.height - raw.y, 0, panel_size.width - 1);
    sample.y = std::clamp(raw.x, 0, panel_size.height - 1);
    return sample;
}

ButtonSample BoardHal::read_buttons()
{
    return {.feed = gpio_get_level(feed_button) == 0, .power = gpio_get_level(power_button) != 0};
}

std::optional<BatteryStatus> BoardHal::read_battery()
{
    return pmic.read_battery();
}

bool BoardHal::read_prism_tap(bool visible, bool prism)
{
    return motion.read_tap(hardware, visible, prism);
}

float BoardHal::read_tilt()
{
    return motion.read_tilt();
}

esp_err_t BoardHal::present(const uint16_t* pixels, const Canvas* canvas)
{
    static std::array<PixelRect, geometry.window_capacity()> windows;
    return panel.present(geometry, windows, pixels, canvas);
}

esp_err_t BoardHal::set_brightness(uint8_t percent)
{
    return panel.set_brightness(percent);
}

esp_err_t BoardHal::set_display_on(bool on)
{
    return panel.set_display_on(on);
}

}
