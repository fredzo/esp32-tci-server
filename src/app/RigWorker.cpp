#include "app/RigWorker.hpp"

#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/task.h>

namespace ets {

namespace {

constexpr const char* kTag = "rig";

}  // namespace

esp_err_t RigWorker::start(std::unique_ptr<IRigDriver> driver) {
    if (!driver || queue_ != nullptr) {
        return ESP_ERR_INVALID_ARG;
    }
    driver_ = std::move(driver);
    queue_ = xQueueCreateStatic(kQueueLength, sizeof(RigCommand), queueBuffer_, &queueStorage_);
    if (!driver_->setPtt(false)) {
        ESP_LOGW(kTag, "initial RX command not acknowledged");
    }
    if (xTaskCreate(&RigWorker::taskEntry, "rig_worker", 4096, this, 5, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(kTag, "worker started for %s", toString(driver_->model()));
    return ESP_OK;
}

bool RigWorker::submit(const RigCommand& command) {
    if (queue_ == nullptr) {
        return false;
    }
    const BaseType_t sent = command.priority == RigCommandPriority::Safety
                                ? xQueueSendToFront(queue_, &command, 0)
                                : xQueueSendToBack(queue_, &command, 0);
    return sent == pdTRUE;
}

void RigWorker::taskEntry(void* context) {
    static_cast<RigWorker*>(context)->run();
}

void RigWorker::run() {
    int64_t nextPollUs = 0;
    for (;;) {
        const int64_t nowUs = esp_timer_get_time();
        const TickType_t wait =
            nowUs >= nextPollUs ? 0 : pdMS_TO_TICKS(static_cast<uint32_t>((nextPollUs - nowUs) / 1000));
        RigCommand command;
        if (xQueueReceive(queue_, &command, wait) == pdTRUE) {
            execute(command);
            refresh();
            continue;
        }
        refresh();
        nextPollUs = esp_timer_get_time() + static_cast<int64_t>(kPollPeriodMs) * 1000;
    }
}

void RigWorker::execute(const RigCommand& command) {
    bool ok = false;
    switch (command.type) {
        case RigCommandType::RefreshState:
            ok = true;
            break;
        case RigCommandType::SetFrequency:
            ok = driver_->setFrequency(command.frequencyHz);
            if (ok) ESP_LOGI(kTag, "frequency set to %llu Hz", static_cast<unsigned long long>(command.frequencyHz));
            break;
        case RigCommandType::SetMode:
            ok = driver_->setMode(command.mode);
            break;
        case RigCommandType::SetPtt:
            // Only RX requests reach the driver until remote TX is implemented with its safeguards.
            ok = !command.ptt && driver_->setPtt(false);
            break;
    }
    if (!ok) {
        ESP_LOGW(kTag, "command %d rejected", static_cast<int>(command.type));
    }
}

void RigWorker::refresh() {
    RigState state;
    if (!driver_->refreshState(state)) {
        state = RigState{};
        state.model = driver_->model();
    }
    store_.setRigState(state, driver_->capabilities());
}

}  // namespace ets
