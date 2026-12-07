#pragma once

#include <array>
#include <cstdint>

#include "safety/IPttWatchdog.hpp"

namespace ets {

struct WifiCredentials {
    std::array<char, 33> ssid{};      // 802.11 SSID: max 32 bytes
    std::array<char, 65> password{};  // WPA2 passphrase: max 63 chars (64 hex)

    bool isConfigured() const { return ssid[0] != '\0'; }
};

struct AppConfig {
    WifiCredentials wifi;
    uint16_t tciPort = 0;
    PttSafetyConfig ptt;
};

}  // namespace ets
