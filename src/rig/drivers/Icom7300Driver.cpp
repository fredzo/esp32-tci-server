#include "rig/drivers/Icom7300Driver.hpp"

#include <memory>

namespace ets {

// TODO(verify): CP210x VID/PID and interface number exposed by the IC-7300 (USB descriptor dump).
// TODO(verify): CI-V USB baud rate setting and controller address to use.
// TODO(verify): CI-V framing (preamble, addresses, terminator, OK/NG replies) from the
//               Icom CI-V reference guide before implementing a CivFrame utility.

Icom7300Driver::Icom7300Driver(IUsbSerialTransport& transport, uint8_t civAddress)
    : transport_(transport), civAddress_(civAddress) {}

RigDriverDescriptor Icom7300Driver::descriptor() {
    RigDriverDescriptor descriptor;
    descriptor.model = RigModel::IcomIc7300;
    descriptor.name = "Icom IC-7300";
    descriptor.factory = [](IUsbSerialTransport& transport) -> std::unique_ptr<IRigDriver> {
        return std::make_unique<Icom7300Driver>(transport);
    };
    return descriptor;
}

bool Icom7300Driver::probe() {
    // TODO(verify): read-only CI-V request (e.g. frequency read) and expected reply format.
    return false;
}

RigCapabilities Icom7300Driver::capabilities() const {
    return RigCapabilities::none();
}

bool Icom7300Driver::refreshState(RigState& state) {
    (void)state;
    // TODO(verify): CI-V read commands for frequency, mode, TX state and S-meter scale.
    return false;
}

bool Icom7300Driver::setFrequency(uint64_t hz) {
    (void)hz;
    // TODO(verify): CI-V frequency set command and BCD encoding.
    return false;
}

bool Icom7300Driver::setMode(RigMode mode) {
    (void)mode;
    // TODO(verify): CI-V mode/filter codes mapping to RigMode.
    return false;
}

bool Icom7300Driver::setPtt(bool enabled) {
    if (enabled) {
        return false;  // Skeleton driver must never key the transmitter.
    }
    // TODO(verify): CI-V TX/RX control command.
    return false;
}

}  // namespace ets
