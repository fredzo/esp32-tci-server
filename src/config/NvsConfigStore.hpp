#pragma once

#include <esp_err.h>

#include "config/AppConfig.hpp"

namespace ets {

class NvsConfigStore {
public:
    esp_err_t initFlash();
    // Kconfig defaults, overridden by NVS values, then optional development Wi-Fi.
    AppConfig load() const;
};

}  // namespace ets
