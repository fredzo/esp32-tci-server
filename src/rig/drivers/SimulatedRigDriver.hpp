#pragma once

#include <cstdint>

#include "rig/IRigDriver.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Development radio without hardware: tunable VFO A, random-walk S-meter and fake TX meters while
// simulateTx() is held. Never transmits.
class SimulatedRigDriver final : public IRigDriver {
public:
    static constexpr uint64_t kInitialFrequencyHz = 3632000;
    // Simulator-only tuning range, not taken from any real radio.
    static constexpr uint64_t kMinFrequencyHz = 30000;
    static constexpr uint64_t kMaxFrequencyHz = 60000000;
    static constexpr float kMinSignalDbm = -127.0F;
    static constexpr float kMaxSignalDbm = -13.0F;

    explicit SimulatedRigDriver(IUsbSerialTransport& transport);

    static RigDriverDescriptor descriptor();

    RigModel model() const override { return RigModel::Simulator; }
    bool probe() override { return true; }
    RigCapabilities capabilities() const override;
    bool refreshState(RigState& state) override;
    bool setFrequency(uint64_t hz) override;
    bool setMode(RigMode mode) override;
    bool setPtt(bool enabled) override;
    bool simulateTx(bool enabled) override;

private:
    uint32_t nextRandom();
    float nextSignalDbm();
    float randomUnit();
    void nextTxMeters(RigState& state);

    uint64_t frequencyHz_ = kInitialFrequencyHz;
    RigMode mode_ = RigMode::LSB;
    uint32_t rng_ = 0x2545F491U;
    uint32_t steps_ = 0;
    float levelDbm_ = -85.0F;
    float targetDbm_ = -85.0F;
    bool keyed_ = false;
    float powerW_ = 0.0F;
    float powerTargetW_ = 0.0F;
};

}  // namespace ets
