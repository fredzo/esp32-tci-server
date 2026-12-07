#include <unity.h>

#include <cstring>

#include "display/DisplayModel.hpp"
#include "rig/drivers/SimulatedRigDriver.hpp"
#include "usb/NullSerialTransport.hpp"

using namespace ets;

void setUp() {}
void tearDown() {}

void test_s_units_follow_6db_steps_with_s9_at_minus_73() {
    char text[12];
    formatSUnits(-73.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S9", text);
    formatSUnits(-79.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S8", text);
    formatSUnits(-63.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S9+10", text);
    formatSUnits(-140.0F, text, sizeof(text));
    TEST_ASSERT_EQUAL_STRING("S0", text);
}

void test_s_meter_fraction_is_clamped_and_piecewise() {
    TEST_ASSERT_TRUE(sMeterFraction(-200.0F) == 0.0F);
    TEST_ASSERT_TRUE(sMeterFraction(kS9Dbm) == kSMeterS9Fraction);
    TEST_ASSERT_TRUE(sMeterFraction(0.0F) == 1.0F);
    TEST_ASSERT_TRUE(sMeterFraction(-100.0F) < sMeterFraction(-90.0F));
}

void test_status_page_shows_frequency_and_s_meter() {
    SystemSnapshot snapshot;
    snapshot.rig.connected = true;
    snapshot.rig.model = RigModel::Simulator;
    snapshot.rig.frequencyHz = 3632000;
    snapshot.rig.mode = RigMode::LSB;
    snapshot.rig.signalDbm = -63.0F;
    const StatusPage page = buildStatusPage(snapshot);
    TEST_ASSERT_EQUAL_STRING("3632.000 kHz", page.frequency.data());
    TEST_ASSERT_NOT_NULL(std::strstr(page.sMeter.data(), "S9+10"));
    TEST_ASSERT_NOT_NULL(std::strstr(page.modeTx.data(), "RX"));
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
    RUN_TEST(test_s_units_follow_6db_steps_with_s9_at_minus_73);
    RUN_TEST(test_s_meter_fraction_is_clamped_and_piecewise);
    RUN_TEST(test_status_page_shows_frequency_and_s_meter);
    RUN_TEST(test_simulator_starts_at_3632_khz_and_never_transmits);
    RUN_TEST(test_simulator_validates_frequency_and_bounds_s_meter);
    return UNITY_END();
}
