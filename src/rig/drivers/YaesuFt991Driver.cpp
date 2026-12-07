#include "rig/drivers/YaesuFt991Driver.hpp"

#include <memory>

namespace ets {

// TODO(verify): CP210x VID/PID and which interface number is the Enhanced (CAT) COM port
//               on the FT-991/FT-991A composite device (USB descriptor dump).
// TODO(verify): CAT baud rate menu setting and serial parameters.

YaesuFt991Driver::YaesuFt991Driver(IUsbSerialTransport& transport) : transport_(transport) {}

RigDriverDescriptor YaesuFt991Driver::descriptor() {
    RigDriverDescriptor descriptor;
    descriptor.model = RigModel::YaesuFt991;
    descriptor.name = "Yaesu FT-991";
    descriptor.factory = [](IUsbSerialTransport& transport) -> std::unique_ptr<IRigDriver> {
        return std::make_unique<YaesuFt991Driver>(transport);
    };
    return descriptor;
}

bool YaesuFt991Driver::probe() {
    // TODO(verify): read-only identification command and expected ID reply,
    //               from the FT-991 CAT Operation Reference Manual.
    return false;
}

RigCapabilities YaesuFt991Driver::capabilities() const {
    return RigCapabilities::none();
}

bool YaesuFt991Driver::refreshState(RigState& state) {
    (void)state;
    // TODO(verify): CAT read commands for frequency, mode, TX state and meter scales.
    return false;
}

bool YaesuFt991Driver::setFrequency(uint64_t hz) {
    (void)hz;
    // TODO(verify): CAT frequency set command format and digit count.
    return false;
}

bool YaesuFt991Driver::setMode(RigMode mode) {
    (void)mode;
    // TODO(verify): CAT mode codes mapping to RigMode.
    return false;
}

bool YaesuFt991Driver::setPtt(bool enabled) {
    if (enabled) {
        return false;  // Skeleton driver must never key the transmitter.
    }
    // TODO(verify): CAT RX command.
    return false;
}

}  // namespace ets
