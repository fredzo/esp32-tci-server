#pragma once

#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>

#include "app/AppStateMachine.hpp"
#include "app/RigStateStore.hpp"
#include "app/RigWorker.hpp"
#include "config/AppConfig.hpp"
#include "config/NvsConfigStore.hpp"
#include "display/DisplayController.hpp"
#include "network/WifiManager.hpp"
#include "power/BatteryMonitor.hpp"
#include "rig/RigDriverRegistry.hpp"
#include "safety/PttSafetyManager.hpp"
#include "tci/TciServer.hpp"
#include "usb/NullSerialTransport.hpp"
#include "usb/UsbHostManager.hpp"

namespace ets {

// Wiring and event routing only; protocol and hardware logic stay in their modules.
class AppController final : public IWifiListener,
                            public ITciSessionListener,
                            public IUsbHostListener,
                            public IRigWorkerListener {
public:
    AppController();
    void start();

    void onWifiStatusChanged(WifiStatus status, const char* ipv4) override;
    void onTciStatusChanged(TciServerStatus status, uint8_t clients) override;
    void onTciClientDisconnected() override;
    void onTciProtocolError() override;
    void onUsbHostEvent(UsbHostEvent event) override;
    void onRigProbeResult(RigModel model, bool detected) override;
    void onRigLinkChanged(bool connected) override;

private:
    static void eventTaskEntry(void* context);
    static void safetyTaskEntry(void* context);
    static void housekeepingTaskEntry(void* context);
    void post(AppEvent event);
    void handle(AppEvent event);
    void runSafety();
    void runHousekeeping();
    std::unique_ptr<IRigDriver> createFallbackDriver();

    NvsConfigStore configStore_;
    AppConfig config_;
    RigStateStore store_;
    AppStateMachine machine_;
    RigDriverRegistry registry_;
    PttSafetyManager safety_;
    RigWorker rigWorker_;
    NullSerialTransport nullTransport_;
    DisplayController display_;
    WifiManager wifi_;
    TciServer tci_;
    UsbHostManager usb_;
    BatteryMonitor battery_;
    QueueHandle_t events_ = nullptr;
    StaticQueue_t eventsStorage_{};
    uint8_t eventsBuffer_[16 * sizeof(AppEvent)]{};
};

}  // namespace ets
