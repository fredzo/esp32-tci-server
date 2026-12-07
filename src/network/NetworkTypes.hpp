#pragma once

#include <cstdint>

namespace ets {

enum class WifiStatus : uint8_t {
    Stopped,
    NotConfigured,
    Connecting,
    Connected,
    Disconnected,
    Error,
};

inline const char* toString(WifiStatus status) {
    switch (status) {
        case WifiStatus::Stopped: return "stopped";
        case WifiStatus::NotConfigured: return "not configured";
        case WifiStatus::Connecting: return "connecting";
        case WifiStatus::Connected: return "connected";
        case WifiStatus::Disconnected: return "disconnected";
        case WifiStatus::Error: return "error";
    }
    return "invalid";
}

}  // namespace ets
