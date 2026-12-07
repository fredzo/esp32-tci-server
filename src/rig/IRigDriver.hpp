#pragma once

#include <cstdint>

#include "rig/RigTypes.hpp"

namespace ets {

// Only the rig worker may call these methods (serialized request/response channel).
class IRigDriver {
public:
    virtual ~IRigDriver() = default;
    virtual RigModel model() const = 0;
    // Must be read-only: never keys the transmitter.
    virtual bool probe() = 0;
    virtual RigCapabilities capabilities() const = 0;
    virtual bool refreshState(RigState& state) = 0;
    virtual bool setFrequency(uint64_t hz) = 0;
    virtual bool setMode(RigMode mode) = 0;
    virtual bool setPtt(bool enabled) = 0;
    // Fake TX state for demos; only the simulator implements it, so a real radio is never keyed.
    virtual bool simulateTx(bool enabled) {
        (void)enabled;
        return false;
    }
};

}  // namespace ets
