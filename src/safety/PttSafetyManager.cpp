#include "safety/PttSafetyManager.hpp"

namespace ets {

const char* toString(RxReason reason) {
    switch (reason) {
        case RxReason::None: return "none";
        case RxReason::SessionLost: return "session lost";
        case RxReason::HeartbeatTimeout: return "heartbeat timeout";
        case RxReason::MaxTxDuration: return "max TX duration";
        case RxReason::UsbError: return "USB error";
        case RxReason::WifiLost: return "Wi-Fi lost";
        case RxReason::ParserError: return "parser error";
        case RxReason::DriverChange: return "driver change";
        case RxReason::TaskFailure: return "task failure";
        case RxReason::Manual: return "manual";
    }
    return "invalid";
}

void PttSafetyManager::configure(const PttSafetyConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    config_ = config;
    if (txActive_ && !config_.isValid()) {
        requestRxLocked(RxReason::Manual);
    }
}

bool PttSafetyManager::isTxActive() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return txActive_;
}

bool PttSafetyManager::notifyTxStarted(uint64_t nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!config_.isValid() || rxPending_) {
        return false;
    }
    if (!txActive_) {
        txStartMs_ = nowMs;
    }
    txActive_ = true;
    lastHeartbeatMs_ = nowMs;
    return true;
}

void PttSafetyManager::notifyTxStopped() {
    std::lock_guard<std::mutex> lock(mutex_);
    txActive_ = false;
}

void PttSafetyManager::heartbeat(uint64_t nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    lastHeartbeatMs_ = nowMs;
}

void PttSafetyManager::requestRx(RxReason reason) {
    std::lock_guard<std::mutex> lock(mutex_);
    requestRxLocked(reason);
}

void PttSafetyManager::requestRxLocked(RxReason reason) {
    // Forcing RX is idempotent, so requests are honoured even when already in RX.
    if (!rxPending_) {
        pendingReason_ = reason;
    }
    rxPending_ = true;
}

PttSafetyDecision PttSafetyManager::poll(uint64_t nowMs) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (txActive_) {
        if (nowMs - txStartMs_ >= config_.maxTxDurationMs) {
            requestRxLocked(RxReason::MaxTxDuration);
        } else if (nowMs - lastHeartbeatMs_ >= config_.heartbeatTimeoutMs) {
            requestRxLocked(RxReason::HeartbeatTimeout);
        }
    }

    PttSafetyDecision decision;
    if (rxPending_) {
        decision.forceRx = true;
        decision.reason = pendingReason_;
        rxPending_ = false;
        pendingReason_ = RxReason::None;
        txActive_ = false;
    }
    return decision;
}

}  // namespace ets
