#include <unity.h>

#include "rig/drivers/BuiltinDrivers.hpp"

using namespace ets;

namespace {

class NullTransport final : public IUsbSerialTransport {
public:
    bool open() override { return false; }
    void close() override {}
    bool isOpen() const override { return false; }
    size_t write(const uint8_t*, size_t) override { return 0; }
    int read(uint8_t*, size_t, uint32_t) override { return 0; }
    bool configure(const SerialConfig&) override { return false; }
};

constexpr RigFeature kAllFeatures[] = {
    RigFeature::SetFrequency, RigFeature::SetMode, RigFeature::PttControl,
    RigFeature::Split,        RigFeature::SignalStrength, RigFeature::TxPower,
    RigFeature::Swr,          RigFeature::VfoA,    RigFeature::VfoB,
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_none_supports_nothing() {
    const RigCapabilities caps = RigCapabilities::none();
    for (RigFeature feature : kAllFeatures) {
        TEST_ASSERT_FALSE(caps.supports(feature));
    }
}

void test_with_enables_only_requested_feature() {
    for (RigFeature enabled : kAllFeatures) {
        const RigCapabilities caps = RigCapabilities::none().with(enabled);
        for (RigFeature feature : kAllFeatures) {
            TEST_ASSERT_EQUAL(feature == enabled, caps.supports(feature));
        }
    }
}

void test_with_maps_to_named_flags() {
    const RigCapabilities caps =
        RigCapabilities::none().with(RigFeature::PttControl).with(RigFeature::Swr);
    TEST_ASSERT_TRUE(caps.canControlPtt);
    TEST_ASSERT_TRUE(caps.hasSWR);
    TEST_ASSERT_FALSE(caps.canSetFrequency);
}

void test_skeleton_drivers_expose_no_capability_and_never_transmit() {
    RigDriverRegistry registry;
    NullTransport transport;
    registerBuiltinDrivers(registry);

    for (size_t i = 0; i < registry.size(); ++i) {
        std::unique_ptr<IRigDriver> driver = registry.create(registry.at(i)->model, transport);
        TEST_ASSERT_NOT_NULL(driver.get());
        TEST_ASSERT_FALSE(driver->capabilities().canControlPtt);
        if (driver->model() != RigModel::IcomIc7300) {
            for (RigFeature feature : kAllFeatures) {
                TEST_ASSERT_FALSE(driver->capabilities().supports(feature));
            }
        }
        TEST_ASSERT_FALSE(driver->setPtt(true));
        TEST_ASSERT_FALSE(driver->probe());
    }
}

void test_default_rig_state_is_rx_and_disconnected() {
    const RigState state;
    TEST_ASSERT_EQUAL(RigModel::Unknown, state.model);
    TEST_ASSERT_FALSE(state.connected);
    TEST_ASSERT_FALSE(state.transmitting);
    TEST_ASSERT_FALSE(state.signalDbm.has_value());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_none_supports_nothing);
    RUN_TEST(test_with_enables_only_requested_feature);
    RUN_TEST(test_with_maps_to_named_flags);
    RUN_TEST(test_skeleton_drivers_expose_no_capability_and_never_transmit);
    RUN_TEST(test_default_rig_state_is_rx_and_disconnected);
    return UNITY_END();
}
