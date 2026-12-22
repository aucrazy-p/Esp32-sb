// SPDX-FileCopyrightText: 2026 Waveshare
// SPDX-FileCopyrightText: 2021-2026 Espressif Systems (Shanghai) CO LTD
// SPDX-License-Identifier: Apache-2.0
// Modified by TermTank contributors.

#include "bsp/board_hal.h"
#include "board_profiles.h"
#include "bsp/prism_motion.h"
#include "components/display/axs15231b/axs15231b.h"
#include "components/display/pwm_backlight.h"
#include "components/i2c_bus.h"
#include "components/power/adc_battery.h"
#include "components/input/gpio_buttons.h"
#include "components/power/tca9554/tca9554.h"
#include "components/touch/axs15231b/axs15231b.h"

#include <algorithm>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "esp_check.h"
#include "esp_lcd_panel_commands.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace tt {
namespace {

constexpr char TAG[] = "termtank-board";
constexpr BoardDimensions native_panel{active_board_profile.hardware.native_width, active_board_profile.hardware.native_height};
constexpr BoardDimensions landscape{active_board_profile.hardware.width(), active_board_profile.hardware.height()};
constexpr int band_rows = 32;
static_assert(native_panel.height % band_rows == 0);
constexpr uint8_t lcd_reset_mask = 1u << 5;
constexpr uint8_t backlight_enable_mask = 1u << 1;
constexpr uint32_t backlight_inactive_level = 1;
constexpr gpio_num_t feed_button = GPIO_NUM_0;
constexpr gpio_num_t power_button = GPIO_NUM_16;
constexpr display::PwmBacklight backlight{
    .pin = GPIO_NUM_42,
    .speed = LEDC_LOW_SPEED_MODE,
    .timer = LEDC_TIMER_3,
    .channel = LEDC_CHANNEL_1,
    .resolution = LEDC_TIMER_8_BIT,
    .frequency = 50'000,
    .clock = LEDC_USE_RC_FAST_CLK,
};

constexpr display::QspiConfig display_bus{
    .host = SPI3_HOST,
    .cs = GPIO_NUM_9,
    .clock = GPIO_NUM_10,
    .data = {GPIO_NUM_11, GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_14},
    .pclk_hz = 40'000'000,
    .spi_mode = 3,
};
constexpr display::PanelInstruction panel_init[]{
    {LCD_CMD_SLPOUT, 0, 100, {}},
    {LCD_CMD_MADCTL, 1, 0, {0x00}},
    {LCD_CMD_COLMOD, 1, 0, {0x55}},
    {LCD_CMD_SLPOUT, 0, 100, {}},
    {LCD_CMD_DISPON, 0, 100, {}},
};

display::Axs15231b panel;
touch::Axs15231b touch_panel;
i2c_master_bus_handle_t control_bus = nullptr;
Tca9554 expander;
bool backlight_enabled = false;
PrismMotion motion;
AdcBattery battery_monitor{ADC_CHANNEL_3};  // GPIO4, BAT_ADC

esp_err_t init_display_control()
{
    ESP_RETURN_ON_ERROR(init_i2c_bus(I2C_NUM_0, GPIO_NUM_48, GPIO_NUM_47, true, &control_bus),
                        TAG, "Initialize control I2C bus");
    ESP_RETURN_ON_ERROR(expander.init(control_bus, 0x20), TAG, "Attach TCA9554");

    uint8_t levels = 0;
    uint8_t direction = 0;
    ESP_RETURN_ON_ERROR(expander.read_output(&levels), TAG, "Read TCA9554 output");
    ESP_RETURN_ON_ERROR(expander.read_direction(&direction), TAG, "Read TCA9554 direction");
    ESP_RETURN_ON_ERROR(expander.set_levels((levels | lcd_reset_mask) & ~backlight_enable_mask),
                        TAG, "Hold backlight off");
    ESP_RETURN_ON_ERROR(expander.write_direction(direction & ~(lcd_reset_mask | backlight_enable_mask)),
                        TAG, "Configure panel reset and backlight pins");

    return backlight.init();
}

esp_err_t init_display()
{
    ESP_RETURN_ON_ERROR(panel.init_io(display_bus, native_panel.width, band_rows), TAG, "Initialize AXS15231B QSPI");

    // The Waveshare V2 panel resets through the TCA9554. GPIO21 is a tearing signal on this revision.
    vTaskDelay(pdMS_TO_TICKS(30));
    ESP_RETURN_ON_ERROR(expander.set_levels(expander.levels() & ~lcd_reset_mask), TAG, "Assert panel reset");
    vTaskDelay(pdMS_TO_TICKS(250));
    ESP_RETURN_ON_ERROR(expander.set_levels(expander.levels() | lcd_reset_mask), TAG, "Release panel reset");
    vTaskDelay(pdMS_TO_TICKS(30));

    return panel.init_panel(panel_init);
}

esp_err_t init_touch()
{
    i2c_master_bus_handle_t bus{};
    ESP_RETURN_ON_ERROR(init_i2c_bus(I2C_NUM_1, GPIO_NUM_18, GPIO_NUM_17, true, &bus),
                        TAG, "Initialize touch I2C bus");
    return touch_panel.init(bus);
}

}

BoardInitResult BoardHal::init()
{
    ESP_RETURN_ON_ERROR(init_feed_power_buttons(feed_button, power_button), TAG, "Configure button inputs");
    ESP_RETURN_ON_ERROR(init_display_control(), TAG, "Initialize LCD 3.49 V2 control");
    ESP_RETURN_ON_ERROR(init_display(), TAG, "Initialize LCD 3.49 V2 display");
    const auto result = init_touch();
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Touch unavailable: %s", esp_err_to_name(result));
    }
    motion.init(control_bus);
    if (const auto battery = battery_monitor.init(); battery != ESP_OK) {
        ESP_LOGW(TAG, "Battery monitor unavailable: %s", esp_err_to_name(battery));
    }
    return {ESP_OK, {.touch = result == ESP_OK, .imu = motion.available()}};
}

BoardDimensions BoardHal::dimensions() const
{
    return landscape;
}

TouchSample BoardHal::read_touch()
{
    const auto sample = touch_panel.read();
    if (!sample.pressed) {
        return sample;
    }
    const int native_x = std::clamp(sample.y, 0, native_panel.width - 1);
    const int native_y = std::clamp(native_panel.height - sample.x, 0, native_panel.height - 1);
    const int y = native_panel.width - 1 - native_x;

    static bool logged_contact = false;
    if (!logged_contact) {
        ESP_LOGI(TAG, "AXS15231B first touch at (%d, %d)", native_y, y);
        logged_contact = true;
    }
    return {true, native_y, y};
}

ButtonSample BoardHal::read_buttons()
{
    return {.feed = gpio_get_level(feed_button) == 0, .power = gpio_get_level(power_button) == 0};
}

std::optional<BatteryStatus> BoardHal::read_battery()
{
    // The ETA6098 STAT output drives LED1 and has no MCU input on Rev1.1.
    return battery_monitor.read(false);
}

bool BoardHal::read_prism_tap(bool visible, bool prism)
{
    return motion.read_tap(active_board_profile.hardware, visible, prism);
}

float BoardHal::read_tilt()
{
    return 0.f;
}

esp_err_t BoardHal::present(const uint16_t* pixels, const Canvas*)
{
    ESP_RETURN_ON_ERROR(panel.present(pixels, native_panel, band_rows), TAG, "Present AXS15231B frame");
    if (!backlight_enabled) {
        ESP_RETURN_ON_ERROR(expander.set_levels(expander.levels() | backlight_enable_mask), TAG, "Enable backlight");
        backlight_enabled = true;
    }
    return ESP_OK;
}

esp_err_t BoardHal::set_brightness(uint8_t percent)
{
    ESP_RETURN_ON_FALSE(panel.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
    ESP_RETURN_ON_FALSE(percent <= 100, ESP_ERR_INVALID_ARG, TAG, "Brightness exceeds 100 percent");
    const uint32_t duty = 255 - percent * 255 / 100;
    return backlight.set_duty(duty);
}

esp_err_t BoardHal::set_display_on(bool on)
{
    ESP_RETURN_ON_FALSE(panel.ready(), ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
    return on ? backlight.resume() : backlight.stop(backlight_inactive_level);
}

}
