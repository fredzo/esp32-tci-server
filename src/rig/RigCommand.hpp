#pragma once

#include <cstdint>

#include "rig/RigTypes.hpp"

namespace ets {

enum class RigCommandType : uint8_t {
    RefreshState,
    SetFrequency,
    SetMode,
    SetPtt,
    SimulateTx,  // simulator only: real drivers ignore it
};

enum class RigCommandPriority : uint8_t {
    Background,
    User,
    Safety,
};

// POD item for the future serialized rig worker queue.
struct RigCommand {
    RigCommandType type = RigCommandType::RefreshState;
    RigCommandPriority priority = RigCommandPriority::Background;
    uint64_t frequencyHz = 0;
    RigMode mode = RigMode::Unknown;
    bool ptt = false;

    static constexpr RigCommand forceRx() {
        RigCommand command;
        command.type = RigCommandType::SetPtt;
        command.priority = RigCommandPriority::Safety;
        command.ptt = false;
        return command;
    }
};

}  // namespace ets
