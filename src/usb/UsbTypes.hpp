#pragma once

#include <cstdint>

namespace ets {

enum class UsbHostEvent : uint8_t {
    DeviceAttached,
    Enumerated,
    EnumerationFailed,
    DeviceDetached,
    Fault,
};

class IUsbHostListener {
public:
    virtual ~IUsbHostListener() = default;
    virtual void onUsbHostEvent(UsbHostEvent event) = 0;
};

}  // namespace ets
