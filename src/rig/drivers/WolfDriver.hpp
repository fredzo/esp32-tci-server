#pragma once

#include "rig/IRigDriver.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Skeleton only. Planned protocol: Kenwood TS-2000-compatible CAT emulation (see CONTEXT.md).
class WolfDriver final : public IRigDriver {
public:
    explicit WolfDriver(IUsbSerialTransport& transport);

    static RigDriverDescriptor descriptor();

    RigModel model() const override { return RigModel::WolfUa3reo; }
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
