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

// The single USB-C port is either the PC console (device) or the radio port (host).
enum class UsbMode : uint8_t {
    Unknown,
    Device,
    Host,
};

class IUsbHostListener {
public:
    virtual ~IUsbHostListener() = default;
    // Called from the USB host client task.
    virtual void onUsbHostEvent(UsbHostEvent event) = 0;
};

const char* toString(UsbMode mode);

}  // namespace ets
