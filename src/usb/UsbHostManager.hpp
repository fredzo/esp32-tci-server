#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

#include <esp_err.h>
#include <usb/usb_host.h>

#include "usb/Cp210xTransport.hpp"
#include "usb/UsbTypes.hpp"

namespace ets {

// One USB-C port, two roles. With a PC attached (USB-Serial/JTAG sees SOF packets) the port
// stays a device for console/flashing; otherwise USB Host is installed for the radio, which
// disables the console until the next reset.
class UsbHostManager {
public:
    esp_err_t start(IUsbHostListener& listener);

    UsbMode mode() const { return mode_; }
    // VID/PID of the attached device, 0 when none.
    uint16_t vendorId() const { return vid_; }
    uint16_t productId() const { return pid_; }
    IUsbSerialTransport& transport() { return transport_; }

private:
    static void libraryTaskEntry(void* context);
    static void clientTaskEntry(void* context);
    static void onClientEvent(const usb_host_client_event_msg_t* message, void* context);
    void runClient();
    void handleNewDevice(uint8_t address);
    void handleDeviceGone(usb_device_handle_t device);

    IUsbHostListener* listener_ = nullptr;
    std::atomic<UsbMode> mode_{UsbMode::Unknown};
    std::atomic<uint16_t> vid_{0};
    std::atomic<uint16_t> pid_{0};
    usb_host_client_handle_t client_ = nullptr;
    usb_device_handle_t device_ = nullptr;
    // A radio with a built-in hub (IC-7300: TI TUSB2046 + CP2102 + audio codec) reports
    // several devices in one burst.
    static constexpr size_t kMaxPending = 8;
    uint8_t pendingAddresses_[kMaxPending] = {};
    size_t pendingCount_ = 0;
    usb_device_handle_t pendingGone_ = nullptr;
    Cp210xTransport transport_;
};

}  // namespace ets
