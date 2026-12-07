#include "rig/drivers/SimulatedRigDriver.hpp"

#include <algorithm>
#include <memory>

namespace ets {

SimulatedRigDriver::SimulatedRigDriver(IUsbSerialTransport& transport) {
    (void)transport;
}

RigDriverDescriptor SimulatedRigDriver::descriptor() {
    RigDriverDescriptor descriptor;
    descriptor.model = RigModel::Simulator;
    descriptor.name = "Simulator";
    descriptor.factory = [](IUsbSerialTransport& transport) -> std::unique_ptr<IRigDriver> {
        return std::make_unique<SimulatedRigDriver>(transport);
    };
    return descriptor;
}

RigCapabilities SimulatedRigDriver::capabilities() const {
    return RigCapabilities::none()
        .with(RigFeature::SetFrequency)
        .with(RigFeature::SetMode)
        .with(RigFeature::SignalStrength)
        .with(RigFeature::VfoA);
}

bool SimulatedRigDriver::refreshState(RigState& state) {
    state = RigState{};
    state.model = RigModel::Simulator;
    state.connected = true;
    state.frequencyHz = frequencyHz_;
    state.mode = mode_;
    state.transmitting = keyed_;
    state.signalDbm = nextSignalDbm();
    state.activeVfo = RigVfo::A;
    // Fixed simulated settings so every display page has content in development mode.
    state.filterNumber = 2;
    state.filterWidthHz = 2400;
    state.tuner = RigTuner::Off;
    state.squelchOpen = true;
    state.rfPowerPercent = 100.0F;
    if (keyed_) {
        nextTxMeters(state);
    }
    return true;
}

bool SimulatedRigDriver::setFrequency(uint64_t hz) {
    if (hz < kMinFrequencyHz || hz > kMaxFrequencyHz) {
        return false;
    }
    frequencyHz_ = hz;
    return true;
}

bool SimulatedRigDriver::setMode(RigMode mode) {
    if (mode == RigMode::Unknown) {
        return false;
    }
    mode_ = mode;
    return true;
}

bool SimulatedRigDriver::setPtt(bool enabled) {
    if (!enabled) {
        keyed_ = false;
    }
    return !enabled;
}

bool SimulatedRigDriver::simulateTx(bool enabled) {
    keyed_ = enabled;
    powerW_ = 0.0F;
    return true;
}

float SimulatedRigDriver::randomUnit() {
    return static_cast<float>(nextRandom() % 1001U) / 1000.0F;
}

// Voice-like output: the power follows random syllable peaks and the other meters track it.
void SimulatedRigDriver::nextTxMeters(RigState& state) {
    if (steps_ % 6 == 0) {
        powerTargetW_ = 15.0F + randomUnit() * 85.0F;
    }
    powerW_ += (powerTargetW_ - powerW_) * 0.5F;
    const float load = powerW_ / 100.0F;
    state.txPowerWatts = powerW_;
    state.swr = 1.15F + randomUnit() * 0.35F;
    state.alc = load * 1.15F * (0.9F + randomUnit() * 0.2F);
    state.compressionDb = load * 18.0F * (0.8F + randomUnit() * 0.4F);
    state.drainCurrentA = 3.5F + powerW_ * 0.18F;
}

uint32_t SimulatedRigDriver::nextRandom() {
    rng_ ^= rng_ << 13;
    rng_ ^= rng_ >> 17;
    rng_ ^= rng_ << 5;
    return rng_;
}

float SimulatedRigDriver::nextSignalDbm() {
    if (steps_++ % 20 == 0) {
        targetDbm_ = -121.0F + static_cast<float>(nextRandom() % 79U);  // S1 .. S9+25
    }
    const float noise = static_cast<float>(static_cast<int>(nextRandom() % 5U) - 2);
    levelDbm_ += (targetDbm_ - levelDbm_) * 0.3F + noise;
    levelDbm_ = std::clamp(levelDbm_, kMinSignalDbm, kMaxSignalDbm);
    return levelDbm_;
}

}  // namespace ets
