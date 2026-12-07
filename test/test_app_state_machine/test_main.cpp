#include <unity.h>

#include "app/AppStateMachine.hpp"

using namespace ets;

namespace {

AppStateMachine machineIn(AppState target) {
    AppStateMachine machine;
    machine.handle(AppEvent::BootCompleted);
    if (target == AppState::WaitingUsb) return machine;
    if (target == AppState::UsbError) {
        machine.handle(AppEvent::UsbFault);
        return machine;
    }
    machine.handle(AppEvent::UsbDeviceAttached);
    if (target == AppState::UsbEnumerating) return machine;
    machine.handle(AppEvent::UsbEnumerated);
    if (target == AppState::DetectingRig) return machine;
    machine.handle(target == AppState::RigUnsupported ? AppEvent::RigNotRecognized : AppEvent::RigDetected);
    return machine;
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_starts_in_booting() {
    AppStateMachine machine;
    TEST_ASSERT_EQUAL(AppState::Booting, machine.state());
}

void test_booting_only_accepts_boot_completed() {
    AppStateMachine machine;
    const AppTransition rejected = machine.handle(AppEvent::UsbDeviceAttached);
    TEST_ASSERT_FALSE(rejected.accepted);
    TEST_ASSERT_EQUAL(AppState::Booting, machine.state());

    const AppTransition boot = machine.handle(AppEvent::BootCompleted);
    TEST_ASSERT_TRUE(boot.accepted);
    TEST_ASSERT_EQUAL(AppState::Booting, boot.from);
    TEST_ASSERT_EQUAL(AppState::WaitingUsb, boot.to);
}

void test_nominal_path_to_rig_connected() {
    const AppStateMachine machine = machineIn(AppState::RigConnected);
    TEST_ASSERT_EQUAL(AppState::RigConnected, machine.state());
}

void test_unrecognized_rig() {
    const AppStateMachine machine = machineIn(AppState::RigUnsupported);
    TEST_ASSERT_EQUAL(AppState::RigUnsupported, machine.state());
}

void test_late_rig_answer_connects_from_unsupported() {
    AppStateMachine machine = machineIn(AppState::RigUnsupported);
    TEST_ASSERT_TRUE(machine.handle(AppEvent::RigDetected).accepted);
    TEST_ASSERT_EQUAL(AppState::RigConnected, machine.state());
}

void test_enumeration_failure_goes_to_usb_error() {
    AppStateMachine machine = machineIn(AppState::UsbEnumerating);
    machine.handle(AppEvent::UsbEnumerationFailed);
    TEST_ASSERT_EQUAL(AppState::UsbError, machine.state());
}

void test_detach_returns_to_waiting_from_every_post_boot_state() {
    const AppState states[] = {AppState::UsbEnumerating, AppState::DetectingRig, AppState::RigConnected,
                               AppState::RigUnsupported, AppState::UsbError};
    for (AppState state : states) {
        AppStateMachine machine = machineIn(state);
        TEST_ASSERT_EQUAL(state, machine.state());
        TEST_ASSERT_TRUE(machine.handle(AppEvent::UsbDeviceDetached).accepted);
        TEST_ASSERT_EQUAL(AppState::WaitingUsb, machine.state());
    }
}

void test_usb_fault_from_rig_connected() {
    AppStateMachine machine = machineIn(AppState::RigConnected);
    const AppTransition t = machine.handle(AppEvent::UsbFault);
    TEST_ASSERT_TRUE(t.accepted);
    TEST_ASSERT_EQUAL(AppState::RigConnected, t.from);
    TEST_ASSERT_EQUAL(AppState::UsbError, t.to);
}

void test_usb_error_recovery() {
    AppStateMachine machine = machineIn(AppState::UsbError);
    TEST_ASSERT_FALSE(machine.handle(AppEvent::UsbDeviceAttached).accepted);
    TEST_ASSERT_TRUE(machine.handle(AppEvent::UsbRecoveryRequested).accepted);
    TEST_ASSERT_EQUAL(AppState::WaitingUsb, machine.state());
}

void test_rig_communication_lost_restarts_detection() {
    AppStateMachine machine = machineIn(AppState::RigConnected);
    machine.handle(AppEvent::RigCommunicationLost);
    TEST_ASSERT_EQUAL(AppState::DetectingRig, machine.state());
}

void test_invalid_events_are_rejected_without_state_change() {
    AppStateMachine machine = machineIn(AppState::WaitingUsb);
    TEST_ASSERT_FALSE(machine.handle(AppEvent::RigDetected).accepted);
    TEST_ASSERT_FALSE(machine.handle(AppEvent::UsbEnumerated).accepted);
    TEST_ASSERT_FALSE(machine.handle(AppEvent::UsbDeviceDetached).accepted);
    TEST_ASSERT_EQUAL(AppState::WaitingUsb, machine.state());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_starts_in_booting);
    RUN_TEST(test_booting_only_accepts_boot_completed);
    RUN_TEST(test_nominal_path_to_rig_connected);
    RUN_TEST(test_unrecognized_rig);
    RUN_TEST(test_late_rig_answer_connects_from_unsupported);
    RUN_TEST(test_enumeration_failure_goes_to_usb_error);
    RUN_TEST(test_detach_returns_to_waiting_from_every_post_boot_state);
    RUN_TEST(test_usb_fault_from_rig_connected);
    RUN_TEST(test_usb_error_recovery);
    RUN_TEST(test_rig_communication_lost_restarts_detection);
    RUN_TEST(test_invalid_events_are_rejected_without_state_change);
    return UNITY_END();
}
