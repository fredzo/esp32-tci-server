#pragma once

#include <cstdint>
#include <optional>

#include <esp_adc/adc_cali.h>
#include <esp_adc/adc_oneshot.h>
#include <esp_err.h>

namespace ets {

// T-Display-S3 LiPo voltage on GPIO4 (ADC1) through the board's 1:2 divider.
class BatteryMonitor {
public:
    esp_err_t init();
    std::optional<float> readVolts();

    // Above this, no cell is being measured: the board runs from USB 5 V through the charger.
    static constexpr float kExternalPowerVolts = 4.3F;
    // Rough single-cell LiPo open-circuit curve, 3.3 V = empty, 4.2 V = full.
    static uint8_t percentFromVolts(float volts);

private:
    adc_oneshot_unit_handle_t unit_ = nullptr;
    adc_cali_handle_t calibration_ = nullptr;
    adc_channel_t channel_ = ADC_CHANNEL_0;
};

}  // namespace ets
