#pragma once

#include "rig/IRigDriver.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Skeleton only. Planned protocol: ASCII Yaesu CAT terminated by ';' on the Enhanced COM port.
class YaesuFt991Driver final : public IRigDriver {
public:
    explicit YaesuFt991Driver(IUsbSerialTransport& transport);

    static RigDriverDescriptor descriptor();

    RigModel model() const override { return RigModel::YaesuFt991; }
    bool probe() override;
    RigCapabilities capabilities() const override;
    bool refreshState(RigState& state) override;
    bool setFrequency(uint64_t hz) override;
    bool setMode(RigMode mode) override;
    bool setPtt(bool enabled) override;

private:
    [[maybe_unused]] IUsbSerialTransport& transport_;
};

}  // namespace ets
