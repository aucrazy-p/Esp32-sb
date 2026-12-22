#pragma once

#include <optional>

#include "core/battery.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"

namespace tt {

// Single-cell boards with a 200 kOhm / 100 kOhm divider on ADC1.
class AdcBattery {
public:
    explicit AdcBattery(adc_channel_t channel) : channel_(channel) {}

    esp_err_t init()
    {
        adc_oneshot_unit_init_cfg_t unit{};
        unit.unit_id = ADC_UNIT_1;
        auto result = adc_oneshot_new_unit(&unit, &adc_);
        if (result != ESP_OK) {
            return result;
        }
        adc_oneshot_chan_cfg_t channel{};
        channel.atten = ADC_ATTEN_DB_12;
        channel.bitwidth = ADC_BITWIDTH_DEFAULT;
        result = adc_oneshot_config_channel(adc_, channel_, &channel);
        if (result == ESP_OK) {
            const adc_cali_curve_fitting_config_t calibration{
                .unit_id = unit.unit_id, .chan = channel_, .atten = channel.atten, .bitwidth = channel.bitwidth,
            };
            result = adc_cali_create_scheme_curve_fitting(&calibration, &calibration_);
        }
        if (result != ESP_OK) {
            adc_oneshot_del_unit(adc_);
            adc_ = nullptr;
        }
        return result;
    }

    std::optional<BatteryStatus> read(bool charging)
    {
        if (!adc_) {
            return std::nullopt;
        }
        constexpr int samples = 16;
        int sum = 0;
        for (int i = 0; i < samples; ++i) {
            int raw;
            if (adc_oneshot_read(adc_, channel_, &raw) != ESP_OK) {
                return std::nullopt;
            }
            sum += raw;
        }
        int mv;
        if (adc_cali_raw_to_voltage(calibration_, sum / samples, &mv) != ESP_OK) {
            return std::nullopt;
        }
        mv *= 3;
        if (mv < 2800 || mv > 4350) {
            previous_mv_ = 0;
            return std::nullopt;
        }
        // The LCD 1.54 factory BSP uses 120 mV steps. Suppress small fluctuations near a boundary.
        if (mv >= previous_mv_ + 30 || mv <= previous_mv_ - 30) {
            previous_mv_ = mv;
        }
        const int voltage = previous_mv_;
        const uint8_t percent = voltage < 3520 ? 1 : voltage < 3640 ? 20 : voltage < 3760 ? 40 :
                                voltage < 3880 ? 60 : voltage < 4000 ? 80 : 100;
        return BatteryStatus{percent, charging, true};
    }

private:
    adc_channel_t channel_;
    adc_oneshot_unit_handle_t adc_{};
    adc_cali_handle_t calibration_{};
    int previous_mv_{};
};

}
