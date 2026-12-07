#pragma once

#include <esp_err.h>

#include "usb/UsbTypes.hpp"

namespace ets {

// Placeholder. Next increment: ESP-IDF USB Host library, CDC-ACM and CP210x transports.
// TODO(verify): the T-Display-S3 USB-C port is used by USB-Serial/JTAG for console/flash;
//               confirm how host mode, VBUS supply and console coexist on this board.
class UsbHostManager {
public:
    esp_err_t start(IUsbHostListener& listener);

private:
    IUsbHostListener* listener_ = nullptr;
};

}  // namespace ets
