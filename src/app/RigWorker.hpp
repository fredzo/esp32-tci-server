#pragma once

#include <cstdint>
#include <memory>
#include <mutex>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "app/RigStateStore.hpp"
#include "rig/IRigCommandSink.hpp"
#include "rig/IRigDriver.hpp"

namespace ets {

class IRigWorkerListener {
public:
    virtual ~IRigWorkerListener() = default;
    // Called from the rig worker task.
    virtual void onRigProbeResult(RigModel model, bool detected) = 0;
    virtual void onRigLinkChanged(bool connected) = 0;
};

// Only task allowed to talk to the radio driver: commands are executed one at a time.
class RigWorker final : public IRigCommandSink {
public:
    explicit RigWorker(RigStateStore& store) : store_(store) {}
    RigWorker(const RigWorker&) = delete;
    RigWorker& operator=(const RigWorker&) = delete;

    // `driver` may be null (no radio); `listener` may be null.
    esp_err_t start(std::unique_ptr<IRigDriver> driver, IRigWorkerListener* listener);
    // Replaces the driver from the worker task. With `probe`, the new driver is only kept if
    // probe() succeeds; otherwise the current one stays active.
    void switchDriver(std::unique_ptr<IRigDriver> driver, bool probe);
    bool submit(const RigCommand& command) override;

private:
    static constexpr UBaseType_t kQueueLength = 8;
    // 10 Hz, within the S-meter polling target of CONTEXT.md section 8.
    static constexpr uint32_t kPollPeriodMs = 100;
    static constexpr uint32_t kProbeRetryMs = 3000;

    static void taskEntry(void* context);
    void run();
    void applyPendingDriver();
    void retryProbe();
    bool probeAndActivate(std::unique_ptr<IRigDriver>& candidate);
    void execute(const RigCommand& command);
    void refresh();

    RigStateStore& store_;
    IRigWorkerListener* listener_ = nullptr;
    std::unique_ptr<IRigDriver> driver_;
    std::mutex pendingMutex_;
    std::unique_ptr<IRigDriver> pending_;
    bool hasPending_ = false;
    bool pendingProbe_ = false;
    // Radio that did not answer its probe yet; probed again every kProbeRetryMs.
    std::unique_ptr<IRigDriver> retry_;
    int64_t retryAtUs_ = 0;
    bool linkUp_ = false;
    QueueHandle_t queue_ = nullptr;
    StaticQueue_t queueStorage_{};
    uint8_t queueBuffer_[kQueueLength * sizeof(RigCommand)]{};
};

}  // namespace ets
