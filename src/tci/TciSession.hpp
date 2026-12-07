#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/RigStateStore.hpp"
#include "rig/IRigCommandSink.hpp"
#include "tci/TciParser.hpp"

namespace ets {

class ITciOutput {
public:
    virtual ~ITciOutput() = default;
    virtual void send(const char* text, size_t length) = 0;
};

enum class TciInputResult : uint8_t { Ok, ProtocolError };

// Per-client TCI state. Hardware-independent; driven by TciServer from a single task.
// Supported subset: PROTOCOL, DEVICE, RECEIVE_ONLY, TRX_COUNT, CHANNELS_COUNT, MODULATIONS_LIST,
// READY, VFO, DDS, MODULATION, TRX (RX only), RX_SENSORS_ENABLE, RX_SENSORS, RX_CHANNEL_SENSORS,
// DRIVE, SPLIT_ENABLE, TX_SENSORS_ENABLE.
// Extensions (server -> client, sent on change): rig_vfo:0,A|B; rig_filter:0,n,width_hz;
// rig_tuner:0,off|on|tuning; rig_squelch:0,open|closed; and, while transmitting with TX sensors
// enabled, rig_tx_meters:0,po_w,swr,alc,comp_db,id_a; Unknown values are sent as "-".
class TciSession {
public:
    static constexpr size_t kInputBufferSize = 256;
    static constexpr size_t kInfoLineSize = 48;
    // Project default; the TCI 2.1 spec only bounds the interval to 30-1000 ms.
    static constexpr uint32_t kDefaultSensorsIntervalMs = 200;
    static constexpr uint32_t kMinSensorsIntervalMs = 30;
    static constexpr uint32_t kMaxSensorsIntervalMs = 1000;

    void reset();
    void onConnected(const SystemSnapshot& snapshot, ITciOutput& out, uint64_t nowMs);
    TciInputResult onText(const char* data, size_t length, const SystemSnapshot& snapshot,
                          IRigCommandSink& sink, ITciOutput& out);
    // Pushes state changes and sensor readings.
    void onTick(const SystemSnapshot& snapshot, ITciOutput& out, uint64_t nowMs);

    bool sensorsEnabled() const { return sensorsEnabled_; }

private:
    void handle(const TciCommand& command, const SystemSnapshot& snapshot, IRigCommandSink& sink,
                ITciOutput& out);
    void handleFrequency(const TciCommand& command, size_t frequencyArg, const SystemSnapshot& snapshot,
                         IRigCommandSink& sink, ITciOutput& out);
    void sendVfo(const SystemSnapshot& snapshot, ITciOutput& out);
    void sendDds(const SystemSnapshot& snapshot, ITciOutput& out);
    void sendModulation(const SystemSnapshot& snapshot, ITciOutput& out);
    void sendTrx(const SystemSnapshot& snapshot, ITciOutput& out);
    void sendRadioInfo(const RigState& rig, ITciOutput& out);
    void sendIfChanged(size_t slot, const char* line, ITciOutput& out);

    std::array<char, kInputBufferSize> input_{};
    size_t inputLength_ = 0;
    bool discarding_ = false;

    bool stateSent_ = false;
    uint64_t sentFrequencyHz_ = 0;
    RigMode sentMode_ = RigMode::Unknown;
    bool sentTransmitting_ = false;

    bool sensorsEnabled_ = false;
    uint32_t sensorsIntervalMs_ = kDefaultSensorsIntervalMs;
    uint64_t nextSensorsMs_ = 0;
    std::optional<int32_t> sentLevelDbm_;

    std::array<std::array<char, kInfoLineSize>, 7> sentInfo_{};
    bool txSensorsEnabled_ = false;
    uint32_t txSensorsIntervalMs_ = kDefaultSensorsIntervalMs;
    uint64_t nextTxSensorsMs_ = 0;
};

}  // namespace ets
