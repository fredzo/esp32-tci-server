#pragma once

#include <cstdint>

namespace ets {

enum class RxReason : uint8_t {
    None,
    SessionLost,
    HeartbeatTimeout,
    MaxTxDuration,
    UsbError,
    WifiLost,
    ParserError,
    DriverChange,
    TaskFailure,
    Manual,
};

struct PttSafetyConfig {
    uint32_t maxTxDurationMs = 0;
    uint32_t heartbeatTimeoutMs = 0;

    constexpr bool isValid() const { return maxTxDurationMs > 0 && heartbeatTimeoutMs > 0; }
};

struct PttSafetyDecision {
    bool forceRx = false;
    RxReason reason = RxReason::None;
};

// Times are monotonic milliseconds supplied by the caller (testable without hardware).
class IPttWatchdog {
public:
    virtual ~IPttWatchdog() = default;
    virtual bool isTxActive() const = 0;
    // Returns false when TX is refused (invalid config or pending RX request).
    virtual bool notifyTxStarted(uint64_t nowMs) = 0;
    virtual void notifyTxStopped() = 0;
    virtual void heartbeat(uint64_t nowMs) = 0;
    virtual void requestRx(RxReason reason) = 0;
    // Consumes a pending RX request; caller must then command RX on the radio.
    virtual PttSafetyDecision poll(uint64_t nowMs) = 0;
};

const char* toString(RxReason reason);

}  // namespace ets
