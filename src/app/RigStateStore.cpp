#include "app/RigStateStore.hpp"

#include <cstring>

namespace ets {

SystemSnapshot RigStateStore::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return state_;
}

void RigStateStore::setAppState(AppState state) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.appState = state;
    ++state_.version;
}

void RigStateStore::setRigState(const RigState& rig, const RigCapabilities& capabilities) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.rig = rig;
    state_.capabilities = capabilities;
    ++state_.version;
}

void RigStateStore::resetRig() {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.rig = RigState{};
    state_.capabilities = RigCapabilities::none();
    ++state_.version;
}

void RigStateStore::setTransmitting(bool transmitting) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.rig.transmitting = transmitting;
    ++state_.version;
}

void RigStateStore::setWifi(WifiStatus status, const char* ipv4) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.wifi = status;
    state_.ipv4.fill('\0');
    if (ipv4 != nullptr) {
        std::strncpy(state_.ipv4.data(), ipv4, state_.ipv4.size() - 1);
    }
    ++state_.version;
}

void RigStateStore::setTci(TciServerStatus status, uint8_t clients) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.tci = status;
    state_.tciClients = clients;
    ++state_.version;
}

void RigStateStore::setWifiSsid(const char* ssid) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.ssid.fill('\0');
    if (ssid != nullptr) {
        std::strncpy(state_.ssid.data(), ssid, state_.ssid.size() - 1);
    }
    ++state_.version;
}

void RigStateStore::setWifiRssi(std::optional<int8_t> rssi) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (state_.wifiRssi != rssi) {
        state_.wifiRssi = rssi;
        ++state_.version;
    }
}

void RigStateStore::setUsb(UsbMode mode, uint16_t vid, uint16_t pid) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.usbMode = mode;
    state_.usbVid = vid;
    state_.usbPid = pid;
    ++state_.version;
}

void RigStateStore::setPower(const PowerStatus& power) {
    std::lock_guard<std::mutex> lock(mutex_);
    state_.power = power;
    ++state_.version;
}

}  // namespace ets
