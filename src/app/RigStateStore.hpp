#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <optional>

#include "app/AppStateMachine.hpp"
#include "network/NetworkTypes.hpp"
#include "rig/RigTypes.hpp"
#include "tci/TciTypes.hpp"
#include "usb/UsbTypes.hpp"

namespace ets {

struct PowerStatus {
    std::optional<float> batteryVolts;
    std::optional<uint8_t> batteryPercent;
    bool externalPower = false;
};

struct SystemSnapshot {
    uint32_t version = 0;
    AppState appState = AppState::Booting;
    RigState rig;
    RigCapabilities capabilities;
    WifiStatus wifi = WifiStatus::Stopped;
    std::array<char, 16> ipv4{};
    std::array<char, 33> ssid{};
    std::optional<int8_t> wifiRssi;
    TciServerStatus tci = TciServerStatus::Stopped;
    uint8_t tciClients = 0;
    UsbMode usbMode = UsbMode::Unknown;
    uint16_t usbVid = 0;
    uint16_t usbPid = 0;
    PowerStatus power;
};

// Central state, written by producers, read as copied snapshots by display and TCI.
class RigStateStore {
public:
    SystemSnapshot snapshot() const;

    void setAppState(AppState state);
    void setRigState(const RigState& rig, const RigCapabilities& capabilities);
    void resetRig();
    void setTransmitting(bool transmitting);
    void setWifi(WifiStatus status, const char* ipv4);
    void setTci(TciServerStatus status, uint8_t clients);
    void setWifiSsid(const char* ssid);
    void setWifiRssi(std::optional<int8_t> rssi);
    void setUsb(UsbMode mode, uint16_t vid, uint16_t pid);
    void setPower(const PowerStatus& power);

private:
    mutable std::mutex mutex_;
    SystemSnapshot state_;
};

}  // namespace ets
