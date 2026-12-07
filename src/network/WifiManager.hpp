#pragma once

#include <cstdint>
#include <optional>

#include <esp_err.h>
#include <esp_event.h>

#include "config/AppConfig.hpp"
#include "network/NetworkTypes.hpp"

namespace ets {

class IWifiListener {
public:
    virtual ~IWifiListener() = default;
    // ipv4 is empty when no address is assigned. Called from the ESP event loop task.
    virtual void onWifiStatusChanged(WifiStatus status, const char* ipv4) = 0;
};

// Station mode only. TODO: configuration access point + portal, mDNS, retry backoff.
class WifiManager {
public:
    esp_err_t start(const WifiCredentials& credentials, IWifiListener& listener);
    // Signal of the associated access point, empty when not associated.
    std::optional<int8_t> rssi() const;

private:
    static void onEvent(void* context, esp_event_base_t base, int32_t id, void* data);
    void notify(WifiStatus status, const char* ipv4 = "");

    IWifiListener* listener_ = nullptr;
};

}  // namespace ets
