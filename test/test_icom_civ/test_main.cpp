#include <unity.h>

#include <deque>
#include <vector>

#include "rig/drivers/Icom7300Driver.hpp"
#include "rig/drivers/IcomCiv.hpp"

using namespace ets;

namespace {

constexpr uint8_t kRadio = 0x94;

std::vector<uint8_t> frame(uint8_t to, uint8_t from, std::vector<uint8_t> body) {
    std::vector<uint8_t> out = {0xFE, 0xFE, to, from};
    out.insert(out.end(), body.begin(), body.end());
    out.push_back(0xFD);
    return out;
}

// Minimal IC-7300 answering the read commands used by the driver.
class FakeIcom final : public IUsbSerialTransport {
public:
    bool open() override { return true; }
    void close() override {}
    bool isOpen() const override { return true; }
    bool configure(const SerialConfig& config) override {
        baud = config.baudRate;
        return true;
    }

    size_t write(const uint8_t* data, size_t length) override {
        civ::Frame request;
        for (size_t i = 0; i < length; ++i) {
            if (parser_.push(data[i], request)) handle(request);
        }
        return length;
    }

    int read(uint8_t* data, size_t maximum, uint32_t) override {
        size_t count = 0;
        while (count < maximum && !rx.empty()) {
            data[count++] = rx.front();
            rx.pop_front();
        }
        return static_cast<int>(count);
    }

    void reply(std::vector<uint8_t> body) {
        const std::vector<uint8_t> bytes = frame(0xE0, kRadio, std::move(body));
        rx.insert(rx.end(), bytes.begin(), bytes.end());
    }

    bool silent = false;
    bool echo = false;
    bool transmitting = false;
    uint32_t baud = 0;
    std::vector<uint8_t> lastSet;
    std::deque<uint8_t> rx;

private:
    void handle(const civ::Frame& request) {
        if (silent || request.to != kRadio) return;
        if (echo) {
            const std::vector<uint8_t> bytes =
                frame(request.to, request.from, {request.body.begin(), request.body.begin() + request.length});
            rx.insert(rx.end(), bytes.begin(), bytes.end());
        }
        const uint8_t cmd = request.body[0];
        const uint8_t sub = request.length > 1 ? request.body[1] : 0;
        if (cmd == 0x19) reply({0x19, 0x00, 0x94});
        else if (cmd == 0x1C && sub == 0x00) reply({0x1C, 0x00, static_cast<uint8_t>(transmitting)});
        else if (cmd == 0x1C && sub == 0x01) reply({0x1C, 0x01, 0x01});
        else if (cmd == 0x03) reply({0x03, 0x00, 0x40, 0x07, 0x14, 0x00});
        else if (cmd == 0x04) reply({0x04, 0x01, 0x02});
        else if (cmd == 0x1A && sub == 0x06) reply({0x1A, 0x06, 0x01, 0x01});
        else if (cmd == 0x1A && sub == 0x03) reply({0x1A, 0x03, 0x31});
        else if (cmd == 0x14 && sub == 0x0A) reply({0x14, 0x0A, 0x01, 0x28});
        else if (cmd == 0x0F) reply({0x0F, 0x00});
        else if (cmd == 0x15 && sub == 0x02) reply({0x15, 0x02, 0x01, 0x20});
        else if (cmd == 0x15 && sub == 0x01) reply({0x15, 0x01, 0x01});
        else if (cmd == 0x15 && sub == 0x11) reply({0x15, 0x11, 0x02, 0x13});
        else if (cmd == 0x15 && sub == 0x12) reply({0x15, 0x12, 0x00, 0x48});
        else if (cmd == 0x15 && sub == 0x13) reply({0x15, 0x13, 0x00, 0x60});
        else if (cmd == 0x15 && sub == 0x14) reply({0x15, 0x14, 0x01, 0x30});
        else if (cmd == 0x15 && sub == 0x16) reply({0x15, 0x16, 0x00, 0x97});
        else if (cmd == 0x05) {
            lastSet.assign(request.body.begin() + 1, request.body.begin() + request.length);
            reply({0xFB});
        } else reply({0xFA});
    }

    civ::FrameParser parser_;
};

}  // namespace

void setUp() {}
void tearDown() {}

void test_frequency_bcd_round_trip() {
    uint8_t bcd[5];
    TEST_ASSERT_TRUE(civ::encodeFrequency(14074000, bcd));
    const uint8_t expected[] = {0x00, 0x40, 0x07, 0x14, 0x00};
    TEST_ASSERT_EQUAL_UINT8_ARRAY(expected, bcd, 5);
    TEST_ASSERT_TRUE(civ::decodeFrequency(bcd, 5) == 14074000ULL);
    const uint8_t invalid[] = {0x0A, 0x00, 0x00, 0x00, 0x00};
    TEST_ASSERT_FALSE(civ::decodeFrequency(invalid, 5).has_value());
}

void test_level_is_big_endian_bcd_up_to_255() {
    const uint8_t s9[] = {0x01, 0x20};
    TEST_ASSERT_TRUE(civ::decodeLevel(s9, 2) == 120);
    const uint8_t over[] = {0x02, 0x56};
    TEST_ASSERT_FALSE(civ::decodeLevel(over, 2).has_value());
}

void test_parser_handles_noise_collisions_and_split_input() {
    civ::FrameParser parser;
    civ::Frame out;
    const uint8_t stream[] = {0x55, 0xFE, 0xFE, 0xE0, 0x94, 0xFC, 0xFE, 0xFE, 0xFE,
                              0xE0, 0x94, 0x03, 0x00, 0x40, 0x07, 0x14, 0x00, 0xFD};
    int frames = 0;
    for (uint8_t byte : stream) frames += parser.push(byte, out) ? 1 : 0;
    TEST_ASSERT_EQUAL(1, frames);
    TEST_ASSERT_EQUAL_HEX8(0xE0, out.to);
    TEST_ASSERT_EQUAL_HEX8(0x94, out.from);
    TEST_ASSERT_EQUAL(6, out.length);
    TEST_ASSERT_EQUAL_HEX8(0x03, out.command());
}

void test_meter_calibration_matches_ic7300_tables() {
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -73.0F, civ::signalDbm(120));
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -127.0F, civ::signalDbm(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 100.0F, civ::powerWatts(213));
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 1.5F, civ::swr(48));
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 10.0F, civ::currentAmps(97));
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 15.0F, civ::compressionDb(130));
}

void test_filter_width_mapping() {
    TEST_ASSERT_TRUE(civ::filterWidthHz(RigMode::USB, 0) == 50U);
    TEST_ASSERT_TRUE(civ::filterWidthHz(RigMode::USB, 9) == 500U);
    TEST_ASSERT_TRUE(civ::filterWidthHz(RigMode::USB, 31) == 2700U);
    TEST_ASSERT_TRUE(civ::filterWidthHz(RigMode::AM, 49) == 10000U);
    TEST_ASSERT_FALSE(civ::filterWidthHz(RigMode::USB, 41).has_value());
    TEST_ASSERT_TRUE(civ::fmFilterWidthHz(2) == 10000U);
}

void test_driver_probe_reads_full_state() {
    FakeIcom radio;
    radio.echo = true;
    Icom7300Driver driver(radio);
    TEST_ASSERT_TRUE(driver.probe());
    TEST_ASSERT_EQUAL_UINT32(115200, radio.baud);
    RigState state;
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_TRUE(state.connected);
    TEST_ASSERT_TRUE(state.transceiverId == 0x94);
    TEST_ASSERT_TRUE(state.frequencyHz == 14074000ULL);
    TEST_ASSERT_TRUE(state.mode == RigMode::DATA_U);
    TEST_ASSERT_TRUE(state.filterNumber == 2);
    TEST_ASSERT_TRUE(state.filterWidthHz == 2700U);
    TEST_ASSERT_TRUE(state.tuner == RigTuner::On);
    TEST_ASSERT_TRUE(state.squelchOpen == true);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, -73.0F, *state.signalDbm);
    TEST_ASSERT_FLOAT_WITHIN(0.1F, 50.2F, *state.rfPowerPercent);
    TEST_ASSERT_FALSE(state.transmitting);
    TEST_ASSERT_FALSE(state.txPowerWatts.has_value());
}

void test_driver_reads_tx_meters_while_transmitting() {
    FakeIcom radio;
    Icom7300Driver driver(radio);
    TEST_ASSERT_TRUE(driver.probe());
    radio.transmitting = true;
    RigState state;
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_TRUE(state.transmitting);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 100.0F, *state.txPowerWatts);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 1.5F, *state.swr);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 0.5F, *state.alc);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 15.0F, *state.compressionDb);
    TEST_ASSERT_FLOAT_WITHIN(0.01F, 10.0F, *state.drainCurrentA);
}

void test_driver_applies_transceive_frames_and_sets_frequency() {
    FakeIcom radio;
    Icom7300Driver driver(radio);
    TEST_ASSERT_TRUE(driver.probe());
    RigState state;
    TEST_ASSERT_TRUE(driver.refreshState(state));  // consumes the round-robin frequency read
    const std::vector<uint8_t> unsolicited = frame(0x00, kRadio, {0x00, 0x00, 0x20, 0x63, 0x03, 0x00});
    radio.rx.insert(radio.rx.end(), unsolicited.begin(), unsolicited.end());
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_TRUE(state.frequencyHz == 3632000ULL);

    TEST_ASSERT_TRUE(driver.setFrequency(7074000));
    const std::vector<uint8_t> expected = {0x00, 0x40, 0x07, 0x07, 0x00};
    TEST_ASSERT_TRUE(radio.lastSet == expected);
    TEST_ASSERT_FALSE(driver.setFrequency(10));
    TEST_ASSERT_FALSE(driver.setFrequency(Icom7300Driver::kMaxFrequencyHz + 1));
}

void test_driver_is_read_only_and_never_keys() {
    FakeIcom radio;
    Icom7300Driver driver(radio);
    TEST_ASSERT_FALSE(driver.setPtt(true));
    TEST_ASSERT_TRUE(driver.setPtt(false));
    TEST_ASSERT_FALSE(driver.setMode(RigMode::USB));
    TEST_ASSERT_FALSE(driver.capabilities().canControlPtt);
    TEST_ASSERT_FALSE(driver.capabilities().canSetMode);
    TEST_ASSERT_TRUE(radio.rx.empty());
}

void test_driver_reports_lost_link_after_silence() {
    FakeIcom radio;
    Icom7300Driver driver(radio);
    TEST_ASSERT_TRUE(driver.probe());
    radio.silent = true;
    RigState state;
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_TRUE(driver.refreshState(state));
    TEST_ASSERT_FALSE(driver.refreshState(state));
    TEST_ASSERT_FALSE(state.connected);
    radio.silent = false;
    TEST_ASSERT_TRUE(driver.refreshState(state));
}

void test_probe_fails_without_radio() {
    FakeIcom radio;
    radio.silent = true;
    Icom7300Driver driver(radio);
    TEST_ASSERT_FALSE(driver.probe());
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_frequency_bcd_round_trip);
    RUN_TEST(test_level_is_big_endian_bcd_up_to_255);
    RUN_TEST(test_parser_handles_noise_collisions_and_split_input);
    RUN_TEST(test_meter_calibration_matches_ic7300_tables);
    RUN_TEST(test_filter_width_mapping);
    RUN_TEST(test_driver_probe_reads_full_state);
    RUN_TEST(test_driver_reads_tx_meters_while_transmitting);
    RUN_TEST(test_driver_applies_transceive_frames_and_sets_frequency);
    RUN_TEST(test_driver_is_read_only_and_never_keys);
    RUN_TEST(test_driver_reports_lost_link_after_silence);
    RUN_TEST(test_probe_fails_without_radio);
    return UNITY_END();
}
