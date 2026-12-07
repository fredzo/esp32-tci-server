#include <unity.h>

#include <string>
#include <vector>

#include "tci/TciSession.hpp"

using namespace ets;

namespace {

class RecordingOutput final : public ITciOutput {
public:
    void send(const char* text, size_t length) override { lines.emplace_back(text, length); }
    bool contains(const std::string& line) const {
        for (const std::string& l : lines) {
            if (l == line) return true;
        }
        return false;
    }
    std::vector<std::string> lines;
};

class RecordingSink final : public IRigCommandSink {
public:
    bool submit(const RigCommand& command) override {
        commands.push_back(command);
        return accept;
    }
    std::vector<RigCommand> commands;
    bool accept = true;
};

SystemSnapshot simulatedRig(uint64_t hz = 3632000) {
    SystemSnapshot snapshot;
    snapshot.rig.model = RigModel::Simulator;
    snapshot.rig.connected = true;
    snapshot.rig.frequencyHz = hz;
    snapshot.rig.mode = RigMode::LSB;
    snapshot.rig.signalDbm = -73.4F;
    snapshot.capabilities = RigCapabilities::none()
                                .with(RigFeature::SetFrequency)
                                .with(RigFeature::SetMode)
                                .with(RigFeature::SignalStrength);
    return snapshot;
}

TciInputResult feed(TciSession& session, const char* text, const SystemSnapshot& snapshot, RecordingSink& sink,
                    RecordingOutput& out) {
    return session.onText(text, std::char_traits<char>::length(text), snapshot, sink, out);
}

}  // namespace

void setUp() {}
void tearDown() {}

void test_parser_splits_name_and_args_case_insensitively() {
    TciCommand command;
    TEST_ASSERT_TRUE(parseTciCommand(" VFO:0,0,7100000\r\n", command));
    TEST_ASSERT_TRUE(command.is("vfo"));
    TEST_ASSERT_EQUAL_UINT32(3, command.argCount);
    TEST_ASSERT_TRUE(command.args[2] == "7100000");
}

void test_parser_discards_empty_arguments() {
    TciCommand command;
    TEST_ASSERT_TRUE(parseTciCommand("vfo:0,,7100000", command));
    TEST_ASSERT_EQUAL_UINT32(2, command.argCount);
}

void test_parser_rejects_empty_name_and_bad_numbers() {
    TciCommand command;
    TEST_ASSERT_FALSE(parseTciCommand(":0,1", command));
    uint64_t value = 0;
    TEST_ASSERT_FALSE(parseTciUnsigned("-5", value));
    TEST_ASSERT_FALSE(parseTciUnsigned("12a", value));
    TEST_ASSERT_TRUE(parseTciBool("TRUE"));
    TEST_ASSERT_TRUE(parseTciBool("1"));
    TEST_ASSERT_FALSE(parseTciBool("yes"));
}

void test_connect_sends_initialization_then_ready_then_state() {
    TciSession session;
    RecordingOutput out;
    session.onConnected(simulatedRig(), out, 0);
    TEST_ASSERT_TRUE(out.lines.front().rfind("protocol:", 0) == 0);
    TEST_ASSERT_TRUE(out.contains("receive_only:true;"));
    size_t ready = 0;
    size_t vfo = 0;
    for (size_t i = 0; i < out.lines.size(); ++i) {
        if (out.lines[i] == "ready;") ready = i;
        if (out.lines[i] == "vfo:0,0,3632000;") vfo = i;
    }
    TEST_ASSERT_TRUE(ready > 0);
    TEST_ASSERT_TRUE(vfo > ready);
    TEST_ASSERT_TRUE(out.contains("modulation:0,lsb;"));
    TEST_ASSERT_TRUE(out.contains("trx:0,false;"));
}

void test_vfo_read_returns_current_frequency() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    feed(session, "vfo:0,0;", simulatedRig(), sink, out);
    TEST_ASSERT_TRUE(out.contains("vfo:0,0,3632000;"));
    TEST_ASSERT_TRUE(sink.commands.empty());
}

void test_vfo_set_submits_frequency_command() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    feed(session, "VFO:0,0,7074000;", simulatedRig(), sink, out);
    TEST_ASSERT_EQUAL_UINT32(1, sink.commands.size());
    TEST_ASSERT_EQUAL(RigCommandType::SetFrequency, sink.commands[0].type);
    TEST_ASSERT_TRUE(sink.commands[0].frequencyHz == 7074000);
}

void test_invalid_frequency_becomes_read() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    feed(session, "vfo:0,0,-100;", simulatedRig(), sink, out);
    TEST_ASSERT_TRUE(sink.commands.empty());
    TEST_ASSERT_TRUE(out.contains("vfo:0,0,3632000;"));
}

void test_other_receiver_or_channel_is_ignored() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    feed(session, "vfo:1,0,7000000;vfo:0,1,7000000;", simulatedRig(), sink, out);
    TEST_ASSERT_TRUE(sink.commands.empty());
    TEST_ASSERT_TRUE(out.lines.empty());
}

void test_fragmented_and_concatenated_commands() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    const SystemSnapshot snapshot = simulatedRig();
    feed(session, "vfo:0,0,70", snapshot, sink, out);
    TEST_ASSERT_TRUE(sink.commands.empty());
    feed(session, "74000;dds:0;modulation:0;", snapshot, sink, out);
    TEST_ASSERT_EQUAL_UINT32(1, sink.commands.size());
    TEST_ASSERT_TRUE(sink.commands[0].frequencyHz == 7074000);
    TEST_ASSERT_TRUE(out.contains("dds:0,3632000;"));
    TEST_ASSERT_TRUE(out.contains("modulation:0,lsb;"));
}

void test_overflow_reports_protocol_error_and_recovers() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    const std::string longCommand(TciSession::kInputBufferSize + 10, 'x');
    TEST_ASSERT_EQUAL(TciInputResult::ProtocolError, feed(session, longCommand.c_str(), simulatedRig(), sink, out));
    feed(session, ";vfo:0,0;", simulatedRig(), sink, out);
    TEST_ASSERT_TRUE(out.contains("vfo:0,0,3632000;"));
}

void test_trx_true_never_requests_transmit() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    feed(session, "trx:0,true;", simulatedRig(), sink, out);
    for (const RigCommand& command : sink.commands) {
        TEST_ASSERT_FALSE(command.type == RigCommandType::SetPtt && command.ptt);
    }
    TEST_ASSERT_TRUE(out.contains("trx:0,false;"));
}

void test_frequency_change_is_pushed_on_tick() {
    TciSession session;
    RecordingOutput out;
    session.onConnected(simulatedRig(), out, 0);
    out.lines.clear();
    session.onTick(simulatedRig(), out, 30);
    TEST_ASSERT_TRUE(out.lines.empty());
    session.onTick(simulatedRig(14074000), out, 60);
    TEST_ASSERT_TRUE(out.contains("vfo:0,0,14074000;"));
}

void test_sensors_sent_only_when_enabled_at_interval() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    SystemSnapshot snapshot = simulatedRig();
    session.onConnected(snapshot, out, 0);
    out.lines.clear();
    session.onTick(snapshot, out, 10);
    TEST_ASSERT_TRUE(out.lines.empty());

    feed(session, "rx_sensors_enable:true,500;", snapshot, sink, out);
    session.onTick(snapshot, out, 100);
    TEST_ASSERT_TRUE(out.contains("rx_sensors:0,-73;"));
    TEST_ASSERT_TRUE(out.contains("rx_channel_sensors:0,0,-73;"));

    out.lines.clear();
    snapshot.rig.signalDbm = -60.0F;
    session.onTick(snapshot, out, 400);
    TEST_ASSERT_TRUE(out.lines.empty());
    session.onTick(snapshot, out, 600);
    TEST_ASSERT_TRUE(out.contains("rx_sensors:0,-60;"));
}

void test_radio_info_sent_on_connect_and_on_change() {
    TciSession session;
    RecordingOutput out;
    SystemSnapshot snapshot = simulatedRig();
    snapshot.rig.activeVfo = RigVfo::B;
    snapshot.rig.filterNumber = 2;
    snapshot.rig.filterWidthHz = 2400;
    snapshot.rig.tuner = RigTuner::On;
    snapshot.rig.rfPowerPercent = 49.6F;
    session.onConnected(snapshot, out, 0);
    TEST_ASSERT_TRUE(out.contains("device:Simulator;"));
    TEST_ASSERT_TRUE(out.contains("rig_vfo:0,B;"));
    TEST_ASSERT_TRUE(out.contains("drive:0,50;"));
    TEST_ASSERT_TRUE(out.contains("split_enable:0,false;"));
    TEST_ASSERT_TRUE(out.contains("rig_filter:0,2,2400;"));
    TEST_ASSERT_TRUE(out.contains("rig_tuner:0,on;"));
    TEST_ASSERT_TRUE(out.contains("rig_squelch:0,-;"));

    out.lines.clear();
    snapshot.rig.squelchOpen = false;
    session.onTick(snapshot, out, 50);
    TEST_ASSERT_EQUAL_UINT32(1, out.lines.size());
    TEST_ASSERT_TRUE(out.contains("rig_squelch:0,closed;"));
}

void test_tx_meters_sent_only_when_enabled_and_transmitting() {
    TciSession session;
    RecordingOutput out;
    RecordingSink sink;
    SystemSnapshot snapshot = simulatedRig();
    snapshot.rig.transmitting = true;
    snapshot.rig.txPowerWatts = 87.0F;
    snapshot.rig.swr = 1.25F;
    snapshot.rig.alc = 0.5F;
    snapshot.rig.drainCurrentA = 19.5F;
    session.onConnected(snapshot, out, 0);
    TEST_ASSERT_FALSE(out.contains("rig_tx_meters:0,87.0,1.25,0.50,-,19.5;"));

    feed(session, "tx_sensors_enable:true,100;", snapshot, sink, out);
    session.onTick(snapshot, out, 10);
    TEST_ASSERT_TRUE(out.contains("rig_tx_meters:0,87.0,1.25,0.50,-,19.5;"));

    out.lines.clear();
    snapshot.rig.transmitting = false;
    session.onTick(snapshot, out, 200);
    TEST_ASSERT_TRUE(out.contains("trx:0,false;"));
    for (const std::string& line : out.lines) {
        TEST_ASSERT_TRUE(line.rfind("rig_tx_meters", 0) != 0);
    }
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_parser_splits_name_and_args_case_insensitively);
    RUN_TEST(test_parser_discards_empty_arguments);
    RUN_TEST(test_parser_rejects_empty_name_and_bad_numbers);
    RUN_TEST(test_connect_sends_initialization_then_ready_then_state);
    RUN_TEST(test_vfo_read_returns_current_frequency);
    RUN_TEST(test_vfo_set_submits_frequency_command);
    RUN_TEST(test_invalid_frequency_becomes_read);
    RUN_TEST(test_other_receiver_or_channel_is_ignored);
    RUN_TEST(test_fragmented_and_concatenated_commands);
    RUN_TEST(test_overflow_reports_protocol_error_and_recovers);
    RUN_TEST(test_trx_true_never_requests_transmit);
    RUN_TEST(test_frequency_change_is_pushed_on_tick);
    RUN_TEST(test_sensors_sent_only_when_enabled_at_interval);
    RUN_TEST(test_radio_info_sent_on_connect_and_on_change);
    RUN_TEST(test_tx_meters_sent_only_when_enabled_and_transmitting);
    return UNITY_END();
}
