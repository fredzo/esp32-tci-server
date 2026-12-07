#pragma once

#include "usb/IUsbSerialTransport.hpp"

namespace ets {

// Transport for drivers that need no hardware (simulator, tests).
class NullSerialTransport final : public IUsbSerialTransport {
public:
    bool open() override { return false; }
    void close() override {}
    bool isOpen() const override { return false; }
    size_t write(const uint8_t*, size_t) override { return 0; }
    int read(uint8_t*, size_t, uint32_t) override { return -1; }
    bool configure(const SerialConfig&) override { return false; }
};

}  // namespace ets
