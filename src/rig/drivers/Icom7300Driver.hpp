#pragma once

#include <cstdint>

#include "rig/IRigDriver.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Skeleton only. Planned protocol: binary Icom CI-V over the radio's CP210x USB serial port.
class Icom7300Driver final : public IRigDriver {
public:
    // CONTEXT.md states 0x94 as the usual default; must stay configurable.
    // TODO(verify): confirm against the Icom IC-7300 CI-V reference guide.
    static constexpr uint8_t kDefaultCivAddress = 0x94;

    explicit Icom7300Driver(IUsbSerialTransport& transport, uint8_t civAddress = kDefaultCivAddress);

    static RigDriverDescriptor descriptor();

    RigModel model() const override { return RigModel::IcomIc7300; }
    bool probe() override;
    RigCapabilities capabilities() const override;
    bool refreshState(RigState& state) override;
    bool setFrequency(uint64_t hz) override;
    bool setMode(RigMode mode) override;
    bool setPtt(bool enabled) override;

    uint8_t civAddress() const { return civAddress_; }

private:
    [[maybe_unused]] IUsbSerialTransport& transport_;
    uint8_t civAddress_;
};

}  // namespace ets
