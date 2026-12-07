#include "power/BatteryMonitor.hpp"

#include <esp_adc/adc_cali_scheme.h>
#include <esp_log.h>

#include "display/TDisplayS3Pins.hpp"

namespace ets {

namespace {

constexpr const char* kTag = "battery";
constexpr int kSamples = 8;
constexpr float kDividerRatio = 2.0F;

struct CurvePoint {
    float volts;
    uint8_t percent;
};

constexpr CurvePoint kCurve[] = {
    {3.30F, 0}, {3.60F, 10}, {3.70F, 30}, {3.75F, 45}, {3.80F, 55},
    {3.90F, 70}, {4.00F, 82}, {4.10F, 92}, {4.20F, 100},
};

}  // namespace

esp_err_t BatteryMonitor::init() {
    adc_unit_t unit = ADC_UNIT_1;
    esp_err_t err = adc_oneshot_io_to_channel(tdisplays3::kPinBatteryVolt, &unit, &channel_);
    if (err != ESP_OK) {
        return err;
    }
    adc_oneshot_unit_init_cfg_t unitConfig = {};
    unitConfig.unit_id = unit;
    err = adc_oneshot_new_unit(&unitConfig, &unit_);
    if (err != ESP_OK) {
        return err;
    }
    adc_oneshot_chan_cfg_t channelConfig = {};
    channelConfig.atten = ADC_ATTEN_DB_12;
    channelConfig.bitwidth = ADC_BITWIDTH_DEFAULT;
    err = adc_oneshot_config_channel(unit_, channel_, &channelConfig);
    if (err != ESP_OK) {
        return err;
    }
    adc_cali_curve_fitting_config_t caliConfig = {};
    caliConfig.unit_id = unit;
    caliConfig.chan = channel_;
    caliConfig.atten = ADC_ATTEN_DB_12;
    caliConfig.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&caliConfig, &calibration_) != ESP_OK) {
        ESP_LOGW(kTag, "no ADC calibration, battery voltage unavailable");
        calibration_ = nullptr;
    }
    return ESP_OK;
}

std::optional<float> BatteryMonitor::readVolts() {
    if (unit_ == nullptr || calibration_ == nullptr) {
        return std::nullopt;
    }
    int totalMv = 0;
    for (int i = 0; i < kSamples; ++i) {
        int raw = 0;
        int mv = 0;
        if (adc_oneshot_read(unit_, channel_, &raw) != ESP_OK ||
            adc_cali_raw_to_voltage(calibration_, raw, &mv) != ESP_OK) {
            return std::nullopt;
        }
        totalMv += mv;
    }
    return static_cast<float>(totalMv) / kSamples / 1000.0F * kDividerRatio;
}

uint8_t BatteryMonitor::percentFromVolts(float volts) {
    if (volts <= kCurve[0].volts) {
        return 0;
    }
    for (size_t i = 1; i < sizeof(kCurve) / sizeof(kCurve[0]); ++i) {
        if (volts <= kCurve[i].volts) {
            const CurvePoint& a = kCurve[i - 1];
            const CurvePoint& b = kCurve[i];
            const float t = (volts - a.volts) / (b.volts - a.volts);
            return static_cast<uint8_t>(a.percent + t * (b.percent - a.percent) + 0.5F);
        }
    }
    return 100;
}

}  // namespace ets
