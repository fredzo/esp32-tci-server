#pragma once

#include <array>
#include <cstdint>
#include <mutex>

#include "app/AppStateMachine.hpp"
#include "network/NetworkTypes.hpp"
#include "rig/RigTypes.hpp"
#include "tci/TciTypes.hpp"

namespace ets {

struct SystemSnapshot {
    uint32_t version = 0;
    AppState appState = AppState::Booting;
    RigState rig;
    RigCapabilities capabilities;
    WifiStatus wifi = WifiStatus::Stopped;
    std::array<char, 16> ipv4{};
    TciServerStatus tci = TciServerStatus::Stopped;
    uint8_t tciClients = 0;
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

private:
    mutable std::mutex mutex_;
    SystemSnapshot state_;
};

}  // namespace ets
