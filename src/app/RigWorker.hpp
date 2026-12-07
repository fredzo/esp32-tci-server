#pragma once

#include <cstdint>
#include <memory>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "app/RigStateStore.hpp"
#include "rig/IRigCommandSink.hpp"
#include "rig/IRigDriver.hpp"

namespace ets {

// Only task allowed to talk to the radio driver: commands are executed one at a time.
class RigWorker final : public IRigCommandSink {
public:
    explicit RigWorker(RigStateStore& store) : store_(store) {}
    RigWorker(const RigWorker&) = delete;
    RigWorker& operator=(const RigWorker&) = delete;

    esp_err_t start(std::unique_ptr<IRigDriver> driver);
    bool submit(const RigCommand& command) override;

private:
    static constexpr UBaseType_t kQueueLength = 8;
    // 10 Hz, within the S-meter polling target of CONTEXT.md section 8.
    static constexpr uint32_t kPollPeriodMs = 100;

    static void taskEntry(void* context);
    void run();
    void execute(const RigCommand& command);
    void refresh();

    RigStateStore& store_;
    std::unique_ptr<IRigDriver> driver_;
    QueueHandle_t queue_ = nullptr;
    StaticQueue_t queueStorage_{};
    uint8_t queueBuffer_[kQueueLength * sizeof(RigCommand)]{};
};

}  // namespace ets
