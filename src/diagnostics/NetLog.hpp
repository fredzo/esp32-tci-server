#pragma once

#include <cstdint>

#include <esp_err.h>

namespace ets {

// Mirrors every log line as a UDP broadcast, so the console can be followed over Wi-Fi while
// the USB port is in host mode. Lines are dropped, never blocked, when the network is down.
// Listen with: python tools/netlog.py. Started only when CONFIG_ETS_NETLOG is enabled.
class NetLog {
public:
    static constexpr uint16_t kPort = 40002;
    static esp_err_t start();
};

}  // namespace ets
