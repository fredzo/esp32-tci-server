#include <unity.h>

#include <memory>

#include "rig/RigDriverRegistry.hpp"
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

class FakeDriver final : public IRigDriver {
public:
    explicit FakeDriver(RigModel model) : model_(model) {}
    RigModel model() const override { return model_; }
    bool probe() override { return false; }
    RigCapabilities capabilities() const override { return RigCapabilities::none(); }
    bool refreshState(RigState&) override { return false; }
    bool setFrequency(uint64_t) override { return false; }
    bool setMode(RigMode) override { return false; }
    bool setPtt(bool) override { return false; }

private:
    RigModel model_;
};

std::unique_ptr<IRigDriver> makeFakeIcom(IUsbSerialTransport&) {
    return std::make_unique<FakeDriver>(RigModel::IcomIc7300);
}

RigDriverDescriptor fakeIcom() {
    return RigDriverDescriptor{RigModel::IcomIc7300, "fake", &makeFakeIcom};
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_empty_registry_finds_nothing() {
    RigDriverRegistry registry;
    NullTransport transport;
    TEST_ASSERT_EQUAL_UINT32(0, registry.size());
    TEST_ASSERT_NULL(registry.find(RigModel::IcomIc7300));
    TEST_ASSERT_NULL(registry.at(0));
    TEST_ASSERT_TRUE(registry.create(RigModel::IcomIc7300, transport) == nullptr);
}

void test_rejects_invalid_descriptors() {
    RigDriverRegistry registry;
    RigDriverDescriptor unknown = fakeIcom();
    unknown.model = RigModel::Unknown;
    RigDriverDescriptor noName = fakeIcom();
    noName.name = nullptr;
    RigDriverDescriptor noFactory = fakeIcom();
    noFactory.factory = nullptr;

    TEST_ASSERT_EQUAL(RegistryResult::InvalidDescriptor, registry.add(unknown));
    TEST_ASSERT_EQUAL(RegistryResult::InvalidDescriptor, registry.add(noName));
    TEST_ASSERT_EQUAL(RegistryResult::InvalidDescriptor, registry.add(noFactory));
    TEST_ASSERT_EQUAL_UINT32(0, registry.size());
}

void test_rejects_duplicate_model() {
    RigDriverRegistry registry;
    TEST_ASSERT_EQUAL(RegistryResult::Ok, registry.add(fakeIcom()));
    TEST_ASSERT_EQUAL(RegistryResult::DuplicateModel, registry.add(fakeIcom()));
    TEST_ASSERT_EQUAL_UINT32(1, registry.size());
}

void test_reports_full_when_capacity_reached() {
    RigDriverRegistry registry;
    for (size_t i = 0; i < RigDriverRegistry::kCapacity; ++i) {
        RigDriverDescriptor descriptor = fakeIcom();
        descriptor.model = static_cast<RigModel>(100 + i);
        TEST_ASSERT_EQUAL(RegistryResult::Ok, registry.add(descriptor));
    }
    TEST_ASSERT_EQUAL(RegistryResult::Full, registry.add(fakeIcom()));
}

void test_create_uses_registered_factory() {
    RigDriverRegistry registry;
    NullTransport transport;
    registry.add(fakeIcom());
    std::unique_ptr<IRigDriver> driver = registry.create(RigModel::IcomIc7300, transport);
    TEST_ASSERT_NOT_NULL(driver.get());
    TEST_ASSERT_EQUAL(RigModel::IcomIc7300, driver->model());
    TEST_ASSERT_TRUE(registry.create(RigModel::YaesuFt991, transport) == nullptr);
}

void test_builtin_drivers_registered_and_created() {
    RigDriverRegistry registry;
    NullTransport transport;
    TEST_ASSERT_TRUE(registerBuiltinDrivers(registry));
    TEST_ASSERT_EQUAL_UINT32(3, registry.size());

    const RigModel models[] = {RigModel::WolfUa3reo, RigModel::IcomIc7300, RigModel::YaesuFt991};
    for (RigModel model : models) {
        std::unique_ptr<IRigDriver> driver = registry.create(model, transport);
        TEST_ASSERT_NOT_NULL(driver.get());
        TEST_ASSERT_EQUAL(model, driver->model());
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_empty_registry_finds_nothing);
    RUN_TEST(test_rejects_invalid_descriptors);
    RUN_TEST(test_rejects_duplicate_model);
    RUN_TEST(test_reports_full_when_capacity_reached);
    RUN_TEST(test_create_uses_registered_factory);
    RUN_TEST(test_builtin_drivers_registered_and_created);
    return UNITY_END();
}
