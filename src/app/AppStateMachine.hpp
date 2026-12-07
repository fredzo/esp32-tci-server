#pragma once

#include <cstdint>
#include <optional>

namespace ets {

enum class AppState : uint8_t {
    Booting,
    WaitingUsb,
    UsbEnumerating,
    DetectingRig,
    RigConnected,
    RigUnsupported,
    UsbError,
};

enum class AppEvent : uint8_t {
    BootCompleted,
    UsbDeviceAttached,
    UsbEnumerated,
    UsbEnumerationFailed,
    UsbDeviceDetached,
    RigDetected,
    RigNotRecognized,
    RigCommunicationLost,
    UsbFault,
    UsbRecoveryRequested,
};

struct AppTransition {
    bool accepted = false;
    AppState from = AppState::Booting;
    AppState to = AppState::Booting;
};

std::optional<AppState> nextAppState(AppState current, AppEvent event);

class AppStateMachine {
public:
    AppState state() const { return state_; }
    AppTransition handle(AppEvent event);

private:
    AppState state_ = AppState::Booting;
};

const char* toString(AppState state);
const char* toString(AppEvent event);

}  // namespace ets
