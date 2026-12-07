#include <unity.h>


#include "display/DisplayModel.hpp"
#include "rig/drivers/SimulatedRigDriver.hpp"
#include "usb/NullSerialTransport.hpp"

using namespace ets;

void setUp() {}
void tearDown() {}

void test_signal_units_match_nest_format() {
    char text[12];
    formatSignalUnits(-73.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S9", text);
    formatSignalUnits(-79.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S8", text);
    formatSignalUnits(-57.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S9+10", text);
    formatSignalUnits(-140.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S1", text);
}

void test_meter_scale_graduations_and_segments() {
    TEST_ASSERT_TRUE(meterFraction(-200.0F) == 0.0F);
    TEST_ASSERT_TRUE(meterFraction(0.0F) == 1.0F);
    TEST_ASSERT_FALSE(isMeterGraduation(6));  // S1, S3, S5 hidden
    TEST_ASSERT_TRUE(isMeterGraduation(12));
    TEST_ASSERT_TRUE(isMeterGraduation(54));
    TEST_ASSERT_FALSE(isMeterGraduation(60));
    TEST_ASSERT_TRUE(isMeterGraduation(64));
    TEST_ASSERT_EQUAL_INT(0, meterSegment(0));
    TEST_ASSERT_EQUAL_INT(1, meterSegment(12));
    TEST_ASSERT_EQUAL_INT(kMeterSegments - 1, meterSegment(kMeterSpanDb));
}

void test_frequency_band_and_filter_formatting() {
    char text[16];
    formatFrequency(14074000, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("14.074.000", text);
    formatFrequency(3632000, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("3.632.000", text);
    TEST_ASSERT_EQUAL_STRING("20m", bandName(14074000));
    TEST_ASSERT_NULL(bandName(15000000));
    formatFilterWidth(2400, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("2.4k", text);
    formatFilterWidth(500, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("500", text);
}

void test_meter_rises_fast_falls_slowly_and_holds_peak() {
    MeterAnimator meter;
    meter.setTarget(-120.0F, 0);
    meter.setTarget(-60.0F, 0);
    meter.update(300);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -60.0F, meter.display());
    meter.setTarget(-120.0F, 300);
    meter.update(1300);  // 30 dB/s fall
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -90.0F, meter.display());
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -60.0F, *meter.peak());
    meter.update(kPeakHoldMs);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -120.0F, *meter.peak());
    meter.setTarget(std::nullopt, 6000);
    TEST_ASSERT_FALSE(meter.peak().has_value());
}
void test_simulator_starts_at_3632_khz_and_never_transmits() {
    NullSerialTransport transport;
    SimulatedRigDriver driver(transport);
    RigState state;
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_TRUE(state.frequencyHz == 3632000);
    TEST_ASSERT_TRUE(state.connected);
    TEST_ASSERT_FALSE(driver.setPtt(true));
    TEST_ASSERT_TRUE(driver.setPtt(false));
    TEST_ASSERT_FALSE(driver.capabilities().canControlPtt);
}

void test_simulator_validates_frequency_and_bounds_s_meter() {
    NullSerialTransport transport;
    SimulatedRigDriver driver(transport);
    TEST_ASSERT_FALSE(driver.setFrequency(0));
    TEST_ASSERT_FALSE(driver.setFrequency(SimulatedRigDriver::kMaxFrequencyHz + 1));
    TEST_ASSERT_TRUE(driver.setFrequency(7074000));
    RigState state;
    for (int i = 0; i < 500; ++i) {
        driver.refreshState(state);
        TEST_ASSERT_TRUE(state.signalDbm.has_value());
        TEST_ASSERT_TRUE(*state.signalDbm >= SimulatedRigDriver::kMinSignalDbm);
        TEST_ASSERT_TRUE(*state.signalDbm <= SimulatedRigDriver::kMaxSignalDbm);
    }
    TEST_ASSERT_TRUE(state.frequencyHz == 7074000);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_signal_units_match_nest_format);
    RUN_TEST(test_meter_scale_graduations_and_segments);
    RUN_TEST(test_frequency_band_and_filter_formatting);
    RUN_TEST(test_meter_rises_fast_falls_slowly_and_holds_peak);
    RUN_TEST(test_simulator_starts_at_3632_khz_and_never_transmits);
    RUN_TEST(test_simulator_validates_frequency_and_bounds_s_meter);
    return UNITY_END();
}
