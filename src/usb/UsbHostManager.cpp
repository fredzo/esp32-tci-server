#include "usb/UsbHostManager.hpp"

#include <esp_log.h>

namespace ets {

esp_err_t UsbHostManager::start(IUsbHostListener& listener) {
    listener_ = &listener;
    ESP_LOGW("usb", "USB Host not implemented yet; staying in waiting state");
    return ESP_OK;
}

}  // namespace ets
