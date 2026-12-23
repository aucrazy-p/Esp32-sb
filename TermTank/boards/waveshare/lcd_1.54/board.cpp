#include "board_hal.h"
#include "board.h"
#include "prism_motion.h"

#include "render/holo/ChristmasAudio.h"

#include "components/display/pwm_backlight.h"
#include "components/display/st7789/panel.h"
#include "components/i2c_bus.h"
#include "components/power/adc_battery.h"
#include "components/touch/cst816/touch.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_io_i2c.h"
#include "esp_lcd_io_spi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_touch_cst816s.h"
#include "esp_log.h"

namespace tt {
namespace {

constexpr char TAG[] = "termtank-board";
constexpr auto& hardware = boards::lcd_1_54::hardware;
constexpr BoardDimensions size{hardware.width(), hardware.height()};
constexpr spi_host_device_t display_spi = SPI2_HOST;
constexpr gpio_num_t display_clock = GPIO_NUM_38;
constexpr gpio_num_t display_data = GPIO_NUM_39;
constexpr gpio_num_t display_cs = GPIO_NUM_21;
constexpr gpio_num_t display_dc = GPIO_NUM_45;
constexpr gpio_num_t display_reset = GPIO_NUM_40;
constexpr gpio_num_t backlight_pin = GPIO_NUM_46;
constexpr gpio_num_t touch_reset = GPIO_NUM_47;
constexpr gpio_num_t touch_interrupt = GPIO_NUM_48;
constexpr gpio_num_t i2c_data = GPIO_NUM_42;
constexpr gpio_num_t i2c_clock = GPIO_NUM_41;
constexpr gpio_num_t feed_button = GPIO_NUM_0;
constexpr gpio_num_t key_button = GPIO_NUM_4;
constexpr gpio_num_t power_button = GPIO_NUM_5;
constexpr gpio_num_t battery_hold = GPIO_NUM_2;
constexpr gpio_num_t charge_status = GPIO_NUM_3;
constexpr adc_channel_t battery_channel = ADC_CHANNEL_0;  // GPIO1, VBAT / 3
constexpr gpio_num_t amplifier_enable = GPIO_NUM_7;
constexpr display::PwmBacklight backlight{
    .pin = backlight_pin,
    .speed = LEDC_LOW_SPEED_MODE,
    .timer = LEDC_TIMER_0,
    .channel = LEDC_CHANNEL_0,
    .resolution = LEDC_TIMER_10_BIT,
    .frequency = 5'000,
    .clock = LEDC_AUTO_CLK,
};
constexpr uint32_t backlight_max_duty = 1023;

esp_lcd_panel_io_handle_t display_io{};
esp_lcd_panel_handle_t panel{};
i2c_master_bus_handle_t sensor_bus{};
touch::Cst816Touch touch_input;
PrismMotion motion;
uint8_t brightness{};
bool backlight_ready{};
AdcBattery battery_monitor{battery_channel};

esp_err_t init_battery()
{
    gpio_config_t pin{};
    pin.pin_bit_mask = 1ULL << charge_status;
    pin.mode = GPIO_MODE_INPUT;
    pin.pull_up_en = GPIO_PULLUP_ENABLE;
    ESP_RETURN_ON_ERROR(gpio_config(&pin), TAG, "Configure charger status");
    return battery_monitor.init();
}

esp_err_t apply_backlight(uint8_t percent)
{
    return backlight.set_duty(percent * backlight_max_duty / 100);
}

esp_err_t init_display()
{
    spi_bus_config_t bus{};
    bus.mosi_io_num = display_data;
    bus.miso_io_num = GPIO_NUM_NC;
    bus.sclk_io_num = display_clock;
    bus.quadwp_io_num = GPIO_NUM_NC;
    bus.quadhd_io_num = GPIO_NUM_NC;
    bus.data4_io_num = GPIO_NUM_NC;
    bus.data5_io_num = GPIO_NUM_NC;
    bus.data6_io_num = GPIO_NUM_NC;
    bus.data7_io_num = GPIO_NUM_NC;
    bus.max_transfer_sz = size.width * size.height * sizeof(uint16_t);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(display_spi, &bus, SPI_DMA_CH_AUTO), TAG, "Initialize LCD SPI bus");

    esp_lcd_panel_io_spi_config_t io{};
    io.cs_gpio_num = display_cs;
    io.dc_gpio_num = display_dc;
    io.spi_mode = 3;
    io.pclk_hz = 40'000'000;
    io.trans_queue_depth = 1;
    io.lcd_cmd_bits = 8;
    io.lcd_param_bits = 8;
    io.flags.psram_dma_direct = true;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(display_spi), &io, &display_io),
                        TAG, "Initialize LCD SPI panel I/O");

    esp_lcd_panel_dev_config_t config{};
    config.reset_gpio_num = display_reset;
    config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    config.data_endian = LCD_RGB_DATA_ENDIAN_LITTLE;
    config.bits_per_pixel = 16;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(display_io, &config, &panel), TAG, "Create ST7789 panel");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "Reset ST7789");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "Initialize ST7789");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel, true), TAG, "Enable ST7789 color inversion");
    return esp_lcd_panel_disp_on_off(panel, true);
}

esp_err_t init_touch()
{
    esp_lcd_panel_io_i2c_config_t io{};
    io.dev_addr = ESP_LCD_TOUCH_IO_I2C_CST816S_ADDRESS;
    io.control_phase_bytes = 1;
    io.lcd_cmd_bits = 8;
    io.scl_speed_hz = 400'000;
    io.flags.disable_control_phase = true;
    io.transaction_timeout_ms = 12;
    esp_lcd_panel_io_handle_t touch_io{};
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(sensor_bus, &io, &touch_io), TAG, "Initialize touch I2C panel I/O");

    esp_lcd_touch_config_t config{};
    config.x_max = size.width;
    config.y_max = size.height;
    config.rst_gpio_num = touch_reset;
    config.int_gpio_num = touch_interrupt;
    esp_lcd_touch_handle_t handle{};
    auto result = esp_lcd_touch_new_i2c_cst816s(touch_io, &config, &handle);
    if (result == ESP_OK) {
        result = touch_input.attach(handle);
        if (result != ESP_OK) {
            esp_lcd_touch_del(handle);
        }
    }
    if (result != ESP_OK) {
        esp_lcd_panel_io_del(touch_io);
    }
    return result;
}

esp_err_t power_off()
{
    return gpio_set_level(battery_hold, 0);
}

}

BoardInitResult BoardHal::init()
{
    ESP_RETURN_ON_ERROR(gpio_set_level(battery_hold, 1), TAG, "Set battery hold high");
    ESP_RETURN_ON_ERROR(gpio_set_direction(battery_hold, GPIO_MODE_OUTPUT), TAG, "Enable battery hold output");
    ESP_RETURN_ON_ERROR(gpio_set_level(amplifier_enable, 0), TAG, "Set amplifier enable low");
    ESP_RETURN_ON_ERROR(gpio_set_direction(amplifier_enable, GPIO_MODE_OUTPUT), TAG, "Disable amplifier");

    gpio_config_t buttons{};
    buttons.pin_bit_mask = (1ULL << feed_button) | (1ULL << key_button) | (1ULL << power_button);
    buttons.mode = GPIO_MODE_INPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&buttons), TAG, "Configure button inputs");

    ESP_RETURN_ON_ERROR(backlight.init(), TAG, "Initialize LCD backlight");
    ESP_RETURN_ON_ERROR(init_display(), TAG, "Initialize LCD display");

    auto result = init_i2c_bus(I2C_NUM_0, i2c_clock, i2c_data, false, &sensor_bus);
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Touch and IMU unavailable: %s", esp_err_to_name(result));
        return {ESP_OK, {}, power_off};
    }
    result = init_touch();
    if (result != ESP_OK) {
        ESP_LOGW(TAG, "Touch unavailable: %s", esp_err_to_name(result));
    }
    motion.init(sensor_bus);
    holo::ChristmasAudio::instance().begin(sensor_bus, amplifier_enable);
    if (const auto battery = init_battery(); battery != ESP_OK) {
        ESP_LOGW(TAG, "Battery monitor unavailable: %s", esp_err_to_name(battery));
    }
    return {ESP_OK, {.touch = result == ESP_OK, .imu = motion.available()}, power_off};
}

BoardDimensions BoardHal::dimensions() const
{
    return size;
}

TouchSample BoardHal::read_touch()
{
    return touch_input.read(size);
}

ButtonSample BoardHal::read_buttons()
{
    return {.feed = gpio_get_level(feed_button) == 0,
            .power = gpio_get_level(power_button) == 0,
            .key = gpio_get_level(key_button) == 0};
}

std::optional<BatteryStatus> BoardHal::read_battery()
{
    return battery_monitor.read(gpio_get_level(charge_status) == 0);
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
    ESP_RETURN_ON_FALSE(panel, ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
    ESP_RETURN_ON_FALSE(pixels, ESP_ERR_INVALID_ARG, TAG, "Missing RGB565 frame");
    ESP_RETURN_ON_ERROR(display::present_st7789(panel, display_io, size.width, size.height, pixels,
                                               backlight_ready ? canvas : nullptr), TAG, "Transfer LCD frame");
    if (!backlight_ready) {
        ESP_RETURN_ON_ERROR(apply_backlight(brightness), TAG, "Enable backlight after the first frame");
        backlight_ready = true;
    }
    return ESP_OK;
}

esp_err_t BoardHal::set_brightness(uint8_t percent)
{
    ESP_RETURN_ON_FALSE(panel, ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
    ESP_RETURN_ON_FALSE(percent <= 100, ESP_ERR_INVALID_ARG, TAG, "Brightness exceeds 100 percent");
    brightness = percent;
    return backlight_ready ? apply_backlight(brightness) : ESP_OK;
}

esp_err_t BoardHal::set_display_on(bool on)
{
    ESP_RETURN_ON_FALSE(panel, ESP_ERR_INVALID_STATE, TAG, "Display unavailable");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel, on), TAG, "Set ST7789 output");
    if (!on) {
        ESP_RETURN_ON_ERROR(apply_backlight(0), TAG, "Turn off LCD backlight");
        backlight_ready = false;
    }
    return ESP_OK;
}

}
