#include <unity.h>

#include "safety/PttSafetyManager.hpp"

using namespace ets;

namespace {

constexpr PttSafetyConfig kConfig{180000, 5000};

}  // namespace

void setUp() {}
void tearDown() {}

void test_initial_state_is_rx_without_action() {
    PttSafetyManager manager(kConfig);
    TEST_ASSERT_FALSE(manager.isTxActive());
    const PttSafetyDecision decision = manager.poll(0);
    TEST_ASSERT_FALSE(decision.forceRx);
    TEST_ASSERT_EQUAL(RxReason::None, decision.reason);
}

void test_unconfigured_manager_refuses_tx() {
    PttSafetyManager manager;
    TEST_ASSERT_FALSE(manager.notifyTxStarted(0));
    TEST_ASSERT_FALSE(manager.isTxActive());
}

void test_request_rx_is_reported_once() {
    PttSafetyManager manager(kConfig);
    manager.requestRx(RxReason::UsbError);
    const PttSafetyDecision first = manager.poll(10);
    TEST_ASSERT_TRUE(first.forceRx);
    TEST_ASSERT_EQUAL(RxReason::UsbError, first.reason);
    TEST_ASSERT_FALSE(manager.poll(20).forceRx);
}

void test_first_reason_is_kept_until_consumed() {
    PttSafetyManager manager(kConfig);
    manager.requestRx(RxReason::SessionLost);
    manager.requestRx(RxReason::WifiLost);
    TEST_ASSERT_EQUAL(RxReason::SessionLost, manager.poll(0).reason);
}

void test_tx_refused_while_rx_pending() {
    PttSafetyManager manager(kConfig);
    manager.requestRx(RxReason::ParserError);
    TEST_ASSERT_FALSE(manager.notifyTxStarted(0));
    manager.poll(0);
    TEST_ASSERT_TRUE(manager.notifyTxStarted(0));
}

void test_session_lost_during_tx_forces_rx() {
    PttSafetyManager manager(kConfig);
    TEST_ASSERT_TRUE(manager.notifyTxStarted(1000));
    manager.requestRx(RxReason::SessionLost);
    const PttSafetyDecision decision = manager.poll(1001);
    TEST_ASSERT_TRUE(decision.forceRx);
    TEST_ASSERT_EQUAL(RxReason::SessionLost, decision.reason);
    TEST_ASSERT_FALSE(manager.isTxActive());
}

void test_heartbeat_timeout_forces_rx() {
    PttSafetyManager manager(kConfig);
    manager.notifyTxStarted(0);
    manager.heartbeat(4000);
    TEST_ASSERT_FALSE(manager.poll(8999).forceRx);
    const PttSafetyDecision decision = manager.poll(9000);
    TEST_ASSERT_TRUE(decision.forceRx);
    TEST_ASSERT_EQUAL(RxReason::HeartbeatTimeout, decision.reason);
}

void test_max_tx_duration_forces_rx_despite_heartbeats() {
    PttSafetyManager manager(kConfig);
    manager.notifyTxStarted(0);
    for (uint64_t t = 1000; t < 180000; t += 1000) {
        manager.heartbeat(t);
        TEST_ASSERT_FALSE(manager.poll(t).forceRx);
    }
    manager.heartbeat(180000);
    const PttSafetyDecision decision = manager.poll(180000);
    TEST_ASSERT_TRUE(decision.forceRx);
    TEST_ASSERT_EQUAL(RxReason::MaxTxDuration, decision.reason);
}

void test_stopped_tx_does_not_time_out() {
    PttSafetyManager manager(kConfig);
    manager.notifyTxStarted(0);
    manager.notifyTxStopped();
    TEST_ASSERT_FALSE(manager.poll(1000000).forceRx);
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_initial_state_is_rx_without_action);
    RUN_TEST(test_unconfigured_manager_refuses_tx);
    RUN_TEST(test_request_rx_is_reported_once);
    RUN_TEST(test_first_reason_is_kept_until_consumed);
    RUN_TEST(test_tx_refused_while_rx_pending);
    RUN_TEST(test_session_lost_during_tx_forces_rx);
    RUN_TEST(test_heartbeat_timeout_forces_rx);
    RUN_TEST(test_max_tx_duration_forces_rx_despite_heartbeats);
    RUN_TEST(test_stopped_tx_does_not_time_out);
    return UNITY_END();
}
