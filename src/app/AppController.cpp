#include "app/AppController.hpp"

#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/task.h>

#include "diagnostics/Diagnostics.hpp"
#include "rig/drivers/BuiltinDrivers.hpp"
#include "rig/drivers/SimulatedRigDriver.hpp"
#include "sdkconfig.h"

namespace ets {

namespace {

constexpr const char* kTag = "app";
constexpr UBaseType_t kEventQueueLength = 16;
constexpr TickType_t kSafetyPeriod = pdMS_TO_TICKS(100);

uint64_t nowMs() {
    return static_cast<uint64_t>(esp_timer_get_time() / 1000);
}

}  // namespace

AppController::AppController() : rigWorker_(store_), display_(store_), tci_(store_, rigWorker_) {}

void AppController::start() {
    logBootBanner();

    events_ = xQueueCreateStatic(kEventQueueLength, sizeof(AppEvent), eventsBuffer_, &eventsStorage_);

    if (configStore_.initFlash() != ESP_OK) {
        ESP_LOGE(kTag, "NVS init failed, using defaults");
    }
    config_ = configStore_.load();
    safety_.configure(config_.ptt);

    if (!registerBuiltinDrivers(registry_)) {
        ESP_LOGE(kTag, "driver registration incomplete");
    }
    for (size_t i = 0; i < registry_.size(); ++i) {
        ESP_LOGI(kTag, "driver registered: %s", registry_.at(i)->name);
    }

    if (display_.start() != ESP_OK) {
        ESP_LOGE(kTag, "display init failed");
    }

    xTaskCreate(&AppController::eventTaskEntry, "app_events", 4096, this, 5, nullptr);
    xTaskCreate(&AppController::safetyTaskEntry, "ptt_safety", 3072, this, 6, nullptr);

    if (wifi_.start(config_.wifi, *this) != ESP_OK) {
        ESP_LOGE(kTag, "Wi-Fi start failed");
        store_.setWifi(WifiStatus::Error, "");
    }
    if (tci_.start(config_.tciPort, *this) != ESP_OK) {
        ESP_LOGE(kTag, "TCI server start failed");
    }
    if (usb_.start(*this) != ESP_OK) {
        post(AppEvent::UsbFault);
    }

    post(AppEvent::BootCompleted);
    startSimulatedRig();
}

void AppController::startSimulatedRig() {
#if CONFIG_ETS_RIG_SIMULATOR
    // Development only: stands in for USB detection until the USB Host layer exists.
    if (registry_.add(SimulatedRigDriver::descriptor()) != RegistryResult::Ok ||
        rigWorker_.start(registry_.create(RigModel::Simulator, nullTransport_)) != ESP_OK) {
        ESP_LOGE(kTag, "simulated radio start failed");
    }
#endif
}

void AppController::post(AppEvent event) {
    if (xQueueSend(events_, &event, 0) != pdTRUE) {
        ESP_LOGE(kTag, "event queue full, dropping %s", toString(event));
        safety_.requestRx(RxReason::TaskFailure);
    }
}

void AppController::eventTaskEntry(void* context) {
    auto* self = static_cast<AppController*>(context);
    AppEvent event;
    for (;;) {
        if (xQueueReceive(self->events_, &event, portMAX_DELAY) == pdTRUE) {
            self->handle(event);
        }
    }
}

void AppController::handle(AppEvent event) {
    const AppTransition transition = machine_.handle(event);
    if (!transition.accepted) {
        ESP_LOGW(kTag, "event %s ignored in state %s", toString(event), toString(transition.from));
        return;
    }
    ESP_LOGI(kTag, "%s -> %s (%s)", toString(transition.from), toString(transition.to), toString(event));

    if (event == AppEvent::UsbFault || event == AppEvent::UsbEnumerationFailed) {
        safety_.requestRx(RxReason::UsbError);
    } else if (transition.from == AppState::RigConnected) {
        safety_.requestRx(RxReason::DriverChange);
    }
    if (transition.to != AppState::RigConnected) {
        store_.resetRig();
    }
    store_.setAppState(transition.to);
}

void AppController::safetyTaskEntry(void* context) {
    static_cast<AppController*>(context)->runSafety();
}

void AppController::runSafety() {
    for (;;) {
        const PttSafetyDecision decision = safety_.poll(nowMs());
        if (decision.forceRx) {
            ESP_LOGW(kTag, "fail-safe RX requested: %s", toString(decision.reason));
            if (!rigWorker_.submit(RigCommand::forceRx())) {
                ESP_LOGE(kTag, "fail-safe RX could not be queued");
            }
        }
        vTaskDelay(kSafetyPeriod);
    }
}

void AppController::onWifiStatusChanged(WifiStatus status, const char* ipv4) {
    store_.setWifi(status, ipv4);
    if (status == WifiStatus::Disconnected || status == WifiStatus::Error) {
        safety_.requestRx(RxReason::WifiLost);
    }
}

void AppController::onTciStatusChanged(TciServerStatus status, uint8_t clients) {
    store_.setTci(status, clients);
}

void AppController::onTciClientDisconnected() {
    safety_.requestRx(RxReason::SessionLost);
}

void AppController::onTciProtocolError() {
    safety_.requestRx(RxReason::ParserError);
}

void AppController::onUsbHostEvent(UsbHostEvent event) {
    switch (event) {
        case UsbHostEvent::DeviceAttached: post(AppEvent::UsbDeviceAttached); break;
        case UsbHostEvent::Enumerated: post(AppEvent::UsbEnumerated); break;
        case UsbHostEvent::EnumerationFailed: post(AppEvent::UsbEnumerationFailed); break;
        case UsbHostEvent::DeviceDetached: post(AppEvent::UsbDeviceDetached); break;
        case UsbHostEvent::Fault: post(AppEvent::UsbFault); break;
    }
}

}  // namespace ets
