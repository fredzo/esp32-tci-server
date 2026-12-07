#pragma once

#include <mutex>

#include "safety/IPttWatchdog.hpp"

namespace ets {

// Default-constructed instance has an invalid config and therefore refuses any TX.
class PttSafetyManager final : public IPttWatchdog {
public:
    PttSafetyManager() = default;
    explicit PttSafetyManager(const PttSafetyConfig& config) : config_(config) {}

    void configure(const PttSafetyConfig& config);

    bool isTxActive() const override;
    bool notifyTxStarted(uint64_t nowMs) override;
    void notifyTxStopped() override;
    void heartbeat(uint64_t nowMs) override;
    void requestRx(RxReason reason) override;
    PttSafetyDecision poll(uint64_t nowMs) override;

private:
    void requestRxLocked(RxReason reason);

    mutable std::mutex mutex_;
    PttSafetyConfig config_{};
    bool txActive_ = false;
    uint64_t txStartMs_ = 0;
    uint64_t lastHeartbeatMs_ = 0;
    bool rxPending_ = false;
    RxReason pendingReason_ = RxReason::None;
};

}  // namespace ets
