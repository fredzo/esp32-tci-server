#pragma once

#include "rig/RigCommand.hpp"

namespace ets {

// Entry point of the serialized rig worker. Must not block.
class IRigCommandSink {
public:
    virtual ~IRigCommandSink() = default;
    virtual bool submit(const RigCommand& command) = 0;
};

}  // namespace ets
