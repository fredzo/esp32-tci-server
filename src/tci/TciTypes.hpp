#pragma once

#include <cstdint>

namespace ets {

enum class TciServerStatus : uint8_t {
    Stopped,
    Listening,
    ClientConnected,
    Error,
};

inline const char* toString(TciServerStatus status) {
    switch (status) {
        case TciServerStatus::Stopped: return "stopped";
        case TciServerStatus::Listening: return "listening";
        case TciServerStatus::ClientConnected: return "client connected";
        case TciServerStatus::Error: return "error";
    }
    return "invalid";
}

}  // namespace ets
