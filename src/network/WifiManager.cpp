#include "network/WifiManager.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include <esp_check.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_wifi.h>

namespace ets {

namespace {

constexpr const char* kTag = "wifi";

}  // namespace

esp_err_t WifiManager::start(const WifiCredentials& credentials, IWifiListener& listener) {
    listener_ = &listener;

    ESP_RETURN_ON_ERROR(esp_netif_init(), kTag, "netif init");
    const esp_err_t loopErr = esp_event_loop_create_default();
    if (loopErr != ESP_OK && loopErr != ESP_ERR_INVALID_STATE) {
        return loopErr;
    }

    if (!credentials.isConfigured()) {
        notify(WifiStatus::NotConfigured);
        return ESP_OK;
    }

    esp_netif_create_default_wifi_sta();
    const wifi_init_config_t initConfig = WIFI_INIT_CONFIG_DEFAULT();
    ESP_RETURN_ON_ERROR(esp_wifi_init(&initConfig), kTag, "wifi init");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                            &WifiManager::onEvent, this, nullptr),
                        kTag, "wifi handler");
    ESP_RETURN_ON_ERROR(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                            &WifiManager::onEvent, this, nullptr),
                        kTag, "ip handler");

    wifi_config_t wifiConfig = {};
    std::memcpy(wifiConfig.sta.ssid, credentials.ssid.data(),
                std::min(sizeof(wifiConfig.sta.ssid), std::strlen(credentials.ssid.data())));
    std::memcpy(wifiConfig.sta.password, credentials.password.data(),
                std::min(sizeof(wifiConfig.sta.password), std::strlen(credentials.password.data())));

    ESP_RETURN_ON_ERROR(esp_wifi_set_mode(WIFI_MODE_STA), kTag, "set mode");
    const esp_err_t configErr = esp_wifi_set_config(WIFI_IF_STA, &wifiConfig);
    std::memset(&wifiConfig, 0, sizeof(wifiConfig));
    ESP_RETURN_ON_ERROR(configErr, kTag, "set config");

    notify(WifiStatus::Connecting);
    ESP_RETURN_ON_ERROR(esp_wifi_start(), kTag, "wifi start");
    // Modem sleep batches packets on DTIM beacons, adding hundreds of ms of TCI latency.
    return esp_wifi_set_ps(WIFI_PS_NONE);
}

std::optional<int8_t> WifiManager::rssi() const {
    wifi_ap_record_t ap = {};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return std::nullopt;
    }
    return ap.rssi;
}

void WifiManager::onEvent(void* context, esp_event_base_t base, int32_t id, void* data) {
    auto* self = static_cast<WifiManager*>(context);
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        self->notify(WifiStatus::Disconnected);
        // TODO: retry backoff and fallback to configuration access point.
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const auto* event = static_cast<const ip_event_got_ip_t*>(data);
        char ip[16] = {};
        std::snprintf(ip, sizeof(ip), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(kTag, "got IP %s", ip);
        self->notify(WifiStatus::Connected, ip);
    }
}

void WifiManager::notify(WifiStatus status, const char* ipv4) {
    if (listener_ != nullptr) {
        listener_->onWifiStatusChanged(status, ipv4);
    }
}

}  // namespace ets
