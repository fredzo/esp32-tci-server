#pragma once

#include <cstddef>
#include <cstdint>

namespace ets {

enum class SerialParity : uint8_t { None, Odd, Even };
enum class SerialStopBits : uint8_t { One, OnePointFive, Two };

struct SerialConfig {
    uint32_t baudRate = 0;
    uint8_t dataBits = 8;
    SerialStopBits stopBits = SerialStopBits::One;
    SerialParity parity = SerialParity::None;
};

// Implemented later by CdcAcmTransport / Cp210xTransport on top of ESP-IDF USB Host.
class IUsbSerialTransport {
public:
    virtual ~IUsbSerialTransport() = default;
    virtual bool open() = 0;
    virtual void close() = 0;
    virtual bool isOpen() const = 0;
    virtual size_t write(const uint8_t* data, size_t length) = 0;
    // Returns bytes read, 0 on timeout, negative on transport error.
    virtual int read(uint8_t* data, size_t maximum, uint32_t timeoutMs) = 0;
    virtual bool configure(const SerialConfig& config) = 0;
};

}  // namespace ets
