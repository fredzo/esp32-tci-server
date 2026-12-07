#include "rig/drivers/WolfDriver.hpp"

#include <memory>

namespace ets {

// TODO(verify): USB VID/PID and CDC interface layout of the Wolf STM32 virtual COM port,
//               from Wolf firmware sources or a captured USB descriptor dump.
// TODO(verify): which CAT emulation (TS-2000 or FT-450) is active depends on Wolf
//               firmware settings; confirm how to detect it.
// TODO(verify): serial parameters expected by the Wolf CAT port.

WolfDriver::WolfDriver(IUsbSerialTransport& transport) : transport_(transport) {}

RigDriverDescriptor WolfDriver::descriptor() {
    RigDriverDescriptor descriptor;
    descriptor.model = RigModel::WolfUa3reo;
    descriptor.name = "UA3REO Wolf";
    descriptor.factory = [](IUsbSerialTransport& transport) -> std::unique_ptr<IRigDriver> {
        return std::make_unique<WolfDriver>(transport);
    };
    return descriptor;
}

bool WolfDriver::probe() {
    // TODO(verify): read-only TS-2000 identification/state query and expected reply,
    //               from the Kenwood TS-2000 CAT reference and Wolf firmware CAT parser.
    return false;
}

RigCapabilities WolfDriver::capabilities() const {
    return RigCapabilities::none();
}

bool WolfDriver::refreshState(RigState& state) {
    (void)state;
    // TODO(verify): TS-2000 frequency/mode/TX status read commands supported by Wolf.
    return false;
}

bool WolfDriver::setFrequency(uint64_t hz) {
    (void)hz;
    // TODO(verify): TS-2000 frequency set command and accepted range on Wolf.
    return false;
}

bool WolfDriver::setMode(RigMode mode) {
    (void)mode;
    // TODO(verify): TS-2000 mode codes mapping to RigMode.
    return false;
}

bool WolfDriver::setPtt(bool enabled) {
    if (enabled) {
        return false;  // Skeleton driver must never key the transmitter.
    }
    // TODO(verify): TS-2000 RX command accepted by Wolf.
    return false;
}

}  // namespace ets
