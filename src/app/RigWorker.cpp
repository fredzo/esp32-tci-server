#include "app/RigWorker.hpp"

#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/task.h>

namespace ets {

namespace {

constexpr const char* kTag = "rig";

}  // namespace

esp_err_t RigWorker::start(std::unique_ptr<IRigDriver> driver, IRigWorkerListener* listener) {
    if (queue_ != nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    listener_ = listener;
    driver_ = std::move(driver);
    linkUp_ = driver_ != nullptr;
    queue_ = xQueueCreateStatic(kQueueLength, sizeof(RigCommand), queueBuffer_, &queueStorage_);
    if (driver_ && !driver_->setPtt(false)) {
        ESP_LOGW(kTag, "initial RX command not acknowledged");
    }
    if (xTaskCreate(&RigWorker::taskEntry, "rig_worker", 4096, this, 5, nullptr) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    ESP_LOGI(kTag, "worker started for %s", driver_ ? toString(driver_->model()) : "no radio");
    return ESP_OK;
}

void RigWorker::switchDriver(std::unique_ptr<IRigDriver> driver, bool probe) {
    std::lock_guard<std::mutex> lock(pendingMutex_);
    pending_ = std::move(driver);
    pendingProbe_ = probe;
    hasPending_ = true;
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
        applyPendingDriver();
        retryProbe();
        const int64_t nowUs = esp_timer_get_time();
        const TickType_t wait =
            nowUs >= nextPollUs ? 0 : pdMS_TO_TICKS(static_cast<uint32_t>((nextPollUs - nowUs) / 1000));
        RigCommand command;
        if (xQueueReceive(queue_, &command, wait) == pdTRUE) {
            execute(command);
            // Drain queued tuning steps first so the radio follows a fast VFO knob.
            if (uxQueueMessagesWaiting(queue_) == 0) {
                refresh();
            }
            continue;
        }
        refresh();
        nextPollUs = esp_timer_get_time() + static_cast<int64_t>(kPollPeriodMs) * 1000;
    }
}

void RigWorker::applyPendingDriver() {
    std::unique_ptr<IRigDriver> candidate;
    bool probe = false;
    {
        std::lock_guard<std::mutex> lock(pendingMutex_);
        if (!hasPending_) {
            return;
        }
        candidate = std::move(pending_);
        probe = pendingProbe_;
        hasPending_ = false;
    }
    retry_.reset();
    const RigModel model = candidate ? candidate->model() : RigModel::Unknown;
    if (probe) {
        if (!probeAndActivate(candidate)) {
            ESP_LOGW(kTag, "probe %s: no answer, retrying every %u ms", toString(model),
                     static_cast<unsigned>(kProbeRetryMs));
            if (listener_ != nullptr) {
                listener_->onRigProbeResult(model, false);
            }
            retry_ = std::move(candidate);
            retryAtUs_ = esp_timer_get_time() + static_cast<int64_t>(kProbeRetryMs) * 1000;
        }
        return;
    }
    driver_ = std::move(candidate);
    linkUp_ = true;
    if (driver_ && !driver_->setPtt(false)) {
        ESP_LOGW(kTag, "initial RX command not acknowledged");
    }
    ESP_LOGI(kTag, "active driver: %s", driver_ ? toString(model) : "none");
}

void RigWorker::retryProbe() {
    if (!retry_ || esp_timer_get_time() < retryAtUs_) {
        return;
    }
    if (probeAndActivate(retry_)) {
        return;
    }
    retryAtUs_ = esp_timer_get_time() + static_cast<int64_t>(kProbeRetryMs) * 1000;
}

bool RigWorker::probeAndActivate(std::unique_ptr<IRigDriver>& candidate) {
    if (!candidate || !candidate->probe()) {
        return false;
    }
    const RigModel model = candidate->model();
    ESP_LOGI(kTag, "probe %s: detected", toString(model));
    driver_ = std::move(candidate);
    linkUp_ = true;
    if (!driver_->setPtt(false)) {
        ESP_LOGW(kTag, "initial RX command not acknowledged");
    }
    if (listener_ != nullptr) {
        listener_->onRigProbeResult(model, true);
    }
    ESP_LOGI(kTag, "active driver: %s", toString(model));
    return true;
}

void RigWorker::execute(const RigCommand& command) {
    if (!driver_) {
        return;
    }
    bool ok = false;
    switch (command.type) {
        case RigCommandType::RefreshState:
            ok = true;
            break;
        case RigCommandType::SetFrequency:
            ok = driver_->setFrequency(command.frequencyHz);
            if (ok) ESP_LOGD(kTag, "frequency set to %llu Hz", static_cast<unsigned long long>(command.frequencyHz));
            break;
        case RigCommandType::SetMode:
            ok = driver_->setMode(command.mode);
            break;
        case RigCommandType::SetPtt:
            // Only RX requests reach the driver until remote TX is implemented with its safeguards.
            ok = !command.ptt && driver_->setPtt(false);
            break;
        case RigCommandType::SimulateTx:
            ok = driver_->simulateTx(command.ptt);
            break;
    }
    if (!ok) {
        ESP_LOGW(kTag, "command %d rejected", static_cast<int>(command.type));
    }
}

void RigWorker::refresh() {
    RigState state;
    if (!driver_) {
        store_.setRigState(state, RigCapabilities::none());
        return;
    }
    const bool connected = driver_->refreshState(state);
    if (!connected) {
        state = RigState{};
        state.model = driver_->model();
    }
    if (connected != linkUp_) {
        linkUp_ = connected;
        ESP_LOGW(kTag, "radio link %s", connected ? "restored" : "lost");
        if (listener_ != nullptr) {
            listener_->onRigLinkChanged(connected);
        }
    }
    store_.setRigState(state, driver_->capabilities());
}

}  // namespace ets
