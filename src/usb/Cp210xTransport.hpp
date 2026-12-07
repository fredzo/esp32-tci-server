#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>

#include <freertos/FreeRTOS.h>
#include <freertos/stream_buffer.h>
#include <usb/cdc_acm_host.h>

#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Silicon Labs CP210x VCP (IC-7300 built-in USB port) through the ESP-IDF CDC-ACM host driver.
class Cp210xTransport final : public IUsbSerialTransport {
public:
    static constexpr uint16_t kVendorId = 0x10C4;
    static bool isSupported(uint16_t vid, uint16_t pid);

    Cp210xTransport();
    ~Cp210xTransport() override;
    Cp210xTransport(const Cp210xTransport&) = delete;
    Cp210xTransport& operator=(const Cp210xTransport&) = delete;

    // Opens the device that is currently attached; called by UsbHostManager.
    bool attach(uint16_t pid);
    void detach();

    bool open() override { return isOpen(); }
    void close() override {}
    bool isOpen() const override;
    size_t write(const uint8_t* data, size_t length) override;
    int read(uint8_t* data, size_t maximum, uint32_t timeoutMs) override;
    bool configure(const SerialConfig& config) override;

private:
    static bool onData(const uint8_t* data, size_t length, void* context);
    static void onEvent(const cdc_acm_host_dev_event_data_t* event, void* context);

    mutable std::mutex mutex_;
    cdc_acm_dev_hdl_t handle_ = nullptr;
    volatile bool connected_ = false;
    StreamBufferHandle_t rx_ = nullptr;
    // Hex trace of the first chunks after attach, to diagnose CI-V without a console.
    std::atomic<int> traceBudget_{0};
};

}  // namespace ets
