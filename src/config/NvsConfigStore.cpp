#include "config/NvsConfigStore.hpp"

#include <esp_log.h>
#include <nvs.h>
#include <nvs_flash.h>
#include <sdkconfig.h>

#include "config/DevWifiConfig.hpp"

namespace ets {

namespace {

constexpr const char* kTag = "config";
constexpr const char* kNamespace = "ets_cfg";
constexpr const char* kKeyWifiSsid = "wifi_ssid";
constexpr const char* kKeyWifiPassword = "wifi_pass";

template <size_t N>
void readString(nvs_handle_t handle, const char* key, std::array<char, N>& out) {
    size_t length = out.size();
    if (nvs_get_str(handle, key, out.data(), &length) != ESP_OK) {
        out.fill('\0');
    }
}

}  // namespace

esp_err_t NvsConfigStore::initFlash() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(kTag, "NVS partition reset (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

AppConfig NvsConfigStore::load() const {
    AppConfig config;
    config.tciPort = static_cast<uint16_t>(CONFIG_ETS_TCI_PORT);
    config.ptt.maxTxDurationMs = static_cast<uint32_t>(CONFIG_ETS_PTT_MAX_TX_SECONDS) * 1000U;
    config.ptt.heartbeatTimeoutMs = static_cast<uint32_t>(CONFIG_ETS_PTT_HEARTBEAT_TIMEOUT_MS);

    nvs_handle_t handle = 0;
    if (nvs_open(kNamespace, NVS_READONLY, &handle) == ESP_OK) {
        readString(handle, kKeyWifiSsid, config.wifi.ssid);
        readString(handle, kKeyWifiPassword, config.wifi.password);
        nvs_close(handle);
    }

    if (config.wifi.isConfigured()) {
        ESP_LOGI(kTag, "Wi-Fi credentials loaded from NVS");
    } else if (loadDevWifiCredentials(config.wifi)) {
        ESP_LOGW(kTag, "using development Wi-Fi credentials from DevWifiSecrets.hpp");
    } else {
        ESP_LOGW(kTag, "no Wi-Fi credentials configured");
    }
    return config;
}

}  // namespace ets
