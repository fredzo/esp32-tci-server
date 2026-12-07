#include "config/DevWifiConfig.hpp"

#include <cstring>

#if __has_include("config/DevWifiSecrets.hpp")
#include "config/DevWifiSecrets.hpp"
#define ETS_HAS_DEV_WIFI_SECRETS 1
#endif

namespace ets {

bool loadDevWifiCredentials(WifiCredentials& out) {
#ifdef ETS_HAS_DEV_WIFI_SECRETS
    out.ssid.fill('\0');
    out.password.fill('\0');
    std::strncpy(out.ssid.data(), dev_wifi::kSsid, out.ssid.size() - 1);
    std::strncpy(out.password.data(), dev_wifi::kPassword, out.password.size() - 1);
    return out.isConfigured();
#else
    (void)out;
    return false;
#endif
}

}  // namespace ets
