#include "app/AppStateMachine.hpp"

namespace ets {

std::optional<AppState> nextAppState(AppState current, AppEvent event) {
    if (current == AppState::Booting) {
        if (event == AppEvent::BootCompleted) {
            return AppState::WaitingUsb;
        }
        return std::nullopt;
    }

    // Common USB-level transitions valid in every post-boot state.
    if (event == AppEvent::UsbDeviceDetached && current != AppState::WaitingUsb) {
        return AppState::WaitingUsb;
    }
    if (event == AppEvent::UsbFault && current != AppState::UsbError) {
        return AppState::UsbError;
    }

    switch (current) {
        case AppState::WaitingUsb:
            if (event == AppEvent::UsbDeviceAttached) return AppState::UsbEnumerating;
            break;
        case AppState::UsbEnumerating:
            if (event == AppEvent::UsbEnumerated) return AppState::DetectingRig;
            if (event == AppEvent::UsbEnumerationFailed) return AppState::UsbError;
            break;
        case AppState::DetectingRig:
            if (event == AppEvent::RigDetected) return AppState::RigConnected;
            if (event == AppEvent::RigNotRecognized) return AppState::RigUnsupported;
            break;
        case AppState::RigConnected:
            if (event == AppEvent::RigCommunicationLost) return AppState::DetectingRig;
            break;
        case AppState::RigUnsupported:
            // The worker keeps probing: the radio may be switched on after the USB cable.
            if (event == AppEvent::RigDetected) return AppState::RigConnected;
            break;
        case AppState::UsbError:
            if (event == AppEvent::UsbRecoveryRequested) return AppState::WaitingUsb;
            break;
        case AppState::Booting:
            break;
    }
    return std::nullopt;
}

AppTransition AppStateMachine::handle(AppEvent event) {
    AppTransition transition;
    transition.from = state_;
    transition.to = state_;
    const std::optional<AppState> next = nextAppState(state_, event);
    if (next.has_value()) {
        transition.accepted = true;
        transition.to = *next;
        state_ = *next;
    }
    return transition;
}

const char* toString(AppState state) {
    switch (state) {
        case AppState::Booting: return "starting";
        case AppState::WaitingUsb: return "no device";
        case AppState::UsbEnumerating: return "enumerating";
        case AppState::DetectingRig: return "detecting radio";
        case AppState::RigConnected: return "radio connected";
        case AppState::RigUnsupported: return "unsupported device";
        case AppState::UsbError: return "USB error";
    }
    return "invalid";
}

const char* toString(AppEvent event) {
    switch (event) {
        case AppEvent::BootCompleted: return "BootCompleted";
        case AppEvent::UsbDeviceAttached: return "UsbDeviceAttached";
        case AppEvent::UsbEnumerated: return "UsbEnumerated";
        case AppEvent::UsbEnumerationFailed: return "UsbEnumerationFailed";
        case AppEvent::UsbDeviceDetached: return "UsbDeviceDetached";
        case AppEvent::RigDetected: return "RigDetected";
        case AppEvent::RigNotRecognized: return "RigNotRecognized";
        case AppEvent::RigCommunicationLost: return "RigCommunicationLost";
        case AppEvent::UsbFault: return "UsbFault";
        case AppEvent::UsbRecoveryRequested: return "UsbRecoveryRequested";
    }
    return "invalid";
}

}  // namespace ets
