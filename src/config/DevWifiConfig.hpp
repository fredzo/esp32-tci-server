#pragma once

#include "config/AppConfig.hpp"

namespace ets {

// Development-only fallback; values come from the git-ignored src/config/DevWifiSecrets.hpp:
//   namespace ets::dev_wifi {
//   inline constexpr const char* kSsid = "...";
//   inline constexpr const char* kPassword = "...";
//   }
bool loadDevWifiCredentials(WifiCredentials& out);

}  // namespace ets
