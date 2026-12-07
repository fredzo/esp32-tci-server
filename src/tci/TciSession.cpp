#include "tci/TciSession.hpp"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "app/Version.hpp"

namespace ets {

namespace {

constexpr const char* kProtocolVersion = "2.1";

template <typename... Args>
void sendf(ITciOutput& out, const char* fmt, Args... args) {
    char line[96];
    const int length = std::snprintf(line, sizeof(line), fmt, args...);
    if (length > 0 && static_cast<size_t>(length) < sizeof(line)) {
        out.send(line, static_cast<size_t>(length));
    }
}

void sendText(ITciOutput& out, const char* text) {
    out.send(text, std::char_traits<char>::length(text));
}

void formatOptional(char* text, size_t size, std::optional<float> value, const char* fmt) {
    if (value) {
        std::snprintf(text, size, fmt, static_cast<double>(*value));
    } else {
        std::snprintf(text, size, "-");
    }
}

// Single receiver (0) and single channel (A = 0) in this version.
bool isReceiverZero(const TciCommand& command) {
    uint64_t receiver = 0;
    return command.argCount >= 1 && parseTciUnsigned(command.args[0], receiver) && receiver == 0;
}

}  // namespace

void TciSession::reset() {
    *this = TciSession{};
}

void TciSession::onConnected(const SystemSnapshot& snapshot, ITciOutput& out, uint64_t nowMs) {
    reset();
    sendf(out, "protocol:%s,%s;", kProjectName, kProtocolVersion);
    sendf(out, "device:%s;", kProjectName);
    sendf(out, "receive_only:%s;", snapshot.capabilities.canControlPtt ? "false" : "true");
    sendText(out, "trx_count:1;");
    sendText(out, "channels_count:1;");
    sendText(out, "modulations_list:am,lsb,usb,cw,nfm,digl,digu;");
    sendText(out, "ready;");
    onTick(snapshot, out, nowMs);
}

void TciSession::sendIfChanged(size_t slot, const char* line, ITciOutput& out) {
    std::array<char, kInfoLineSize>& sent = sentInfo_[slot];
    if (std::strncmp(sent.data(), line, sent.size()) == 0) {
        return;
    }
    std::snprintf(sent.data(), sent.size(), "%s", line);
    sendText(out, line);
}

// Radio details beyond the TCI 2.1 VFO model. Standard commands are used where the spec has one
// (DEVICE, DRIVE, SPLIT_ENABLE); the rest are "rig_" extensions. "-" means unknown.
void TciSession::sendRadioInfo(const RigState& rig, ITciOutput& out) {
    char line[kInfoLineSize];
    char a[12];
    char b[12];
    std::snprintf(line, sizeof(line), "device:%s;", toString(rig.model));
    sendIfChanged(0, line, out);
    std::snprintf(line, sizeof(line), "rig_vfo:0,%s;", toString(rig.activeVfo));
    sendIfChanged(1, line, out);
    if (rig.rfPowerPercent) {
        std::snprintf(line, sizeof(line), "drive:0,%ld;", std::lround(*rig.rfPowerPercent));
        sendIfChanged(2, line, out);
    }
    std::snprintf(line, sizeof(line), "split_enable:0,%s;", rig.split ? "true" : "false");
    sendIfChanged(3, line, out);
    formatOptional(a, sizeof(a), rig.filterNumber ? std::optional<float>(*rig.filterNumber) : std::nullopt, "%.0f");
    formatOptional(b, sizeof(b), rig.filterWidthHz ? std::optional<float>(*rig.filterWidthHz) : std::nullopt, "%.0f");
    std::snprintf(line, sizeof(line), "rig_filter:0,%s,%s;", a, b);
    sendIfChanged(4, line, out);
    const char* tuner = !rig.tuner                      ? "-"
                        : *rig.tuner == RigTuner::On     ? "on"
                        : *rig.tuner == RigTuner::Tuning ? "tuning"
                                                         : "off";
    std::snprintf(line, sizeof(line), "rig_tuner:0,%s;", tuner);
    sendIfChanged(5, line, out);
    std::snprintf(line, sizeof(line), "rig_squelch:0,%s;",
                  !rig.squelchOpen ? "-" : *rig.squelchOpen ? "open" : "closed");
    sendIfChanged(6, line, out);
}

TciInputResult TciSession::onText(const char* data, size_t length, const SystemSnapshot& snapshot,
                                  IRigCommandSink& sink, ITciOutput& out) {
    TciInputResult result = TciInputResult::Ok;
    for (size_t i = 0; i < length; ++i) {
        const char c = data[i];
        if (c == ';') {
            if (!discarding_) {
                TciCommand command;
                if (parseTciCommand(std::string_view(input_.data(), inputLength_), command)) {
                    handle(command, snapshot, sink, out);
                }
            }
            inputLength_ = 0;
            discarding_ = false;
        } else if (discarding_) {
            continue;
        } else if (inputLength_ < input_.size()) {
            input_[inputLength_++] = c;
        } else {
            inputLength_ = 0;
            discarding_ = true;
            result = TciInputResult::ProtocolError;
        }
    }
    return result;
}

void TciSession::handle(const TciCommand& command, const SystemSnapshot& snapshot, IRigCommandSink& sink,
                        ITciOutput& out) {
    if (command.is("vfo")) {
        uint64_t channel = 0;
        if (!isReceiverZero(command) || command.argCount < 2 || !parseTciUnsigned(command.args[1], channel) ||
            channel != 0) {
            return;
        }
        handleFrequency(command, 2, snapshot, sink, out);
    } else if (command.is("dds")) {
        if (isReceiverZero(command)) {
            handleFrequency(command, 1, snapshot, sink, out);
        }
    } else if (command.is("modulation")) {
        if (!isReceiverZero(command)) {
            return;
        }
        if (command.argCount >= 2 && snapshot.capabilities.canSetMode) {
            const RigMode mode = fromTciModulation(command.args[1]);
            if (mode != RigMode::Unknown) {
                RigCommand rigCommand;
                rigCommand.type = RigCommandType::SetMode;
                rigCommand.priority = RigCommandPriority::User;
                rigCommand.mode = mode;
                if (sink.submit(rigCommand)) {
                    return;
                }
            }
        }
        sendModulation(snapshot, out);
    } else if (command.is("trx")) {
        if (!isReceiverZero(command)) {
            return;
        }
        // Remote TX is not supported yet: only RX requests are forwarded.
        if (command.argCount >= 2 && !parseTciBool(command.args[1])) {
            sink.submit(RigCommand::forceRx());
        }
        sendTrx(snapshot, out);
    } else if (command.is("rx_sensors_enable")) {
        if (command.argCount < 1) {
            return;
        }
        sensorsEnabled_ = parseTciBool(command.args[0]);
        sensorsIntervalMs_ = kDefaultSensorsIntervalMs;
        uint64_t interval = 0;
        if (command.argCount >= 2 && parseTciUnsigned(command.args[1], interval)) {
            sensorsIntervalMs_ = static_cast<uint32_t>(
                std::clamp<uint64_t>(interval, kMinSensorsIntervalMs, kMaxSensorsIntervalMs));
        }
        nextSensorsMs_ = 0;
        sentLevelDbm_.reset();
    } else if (command.is("tx_sensors_enable")) {
        if (command.argCount < 1) {
            return;
        }
        txSensorsEnabled_ = parseTciBool(command.args[0]);
        txSensorsIntervalMs_ = kDefaultSensorsIntervalMs;
        uint64_t interval = 0;
        if (command.argCount >= 2 && parseTciUnsigned(command.args[1], interval)) {
            txSensorsIntervalMs_ = static_cast<uint32_t>(
                std::clamp<uint64_t>(interval, kMinSensorsIntervalMs, kMaxSensorsIntervalMs));
        }
        nextTxSensorsMs_ = 0;
    }
}

void TciSession::handleFrequency(const TciCommand& command, size_t frequencyArg, const SystemSnapshot& snapshot,
                                 IRigCommandSink& sink, ITciOutput& out) {
    uint64_t hz = 0;
    // An unparsable value turns a set request into a read request (TCI 2.1, section 4.7).
    if (command.argCount > frequencyArg && parseTciUnsigned(command.args[frequencyArg], hz) && hz > 0 &&
        snapshot.capabilities.canSetFrequency) {
        RigCommand rigCommand;
        rigCommand.type = RigCommandType::SetFrequency;
        rigCommand.priority = RigCommandPriority::User;
        rigCommand.frequencyHz = hz;
        if (sink.submit(rigCommand)) {
            return;
        }
    }
    if (command.is("dds")) {
        sendDds(snapshot, out);
    } else {
        sendVfo(snapshot, out);
    }
}

void TciSession::onTick(const SystemSnapshot& snapshot, ITciOutput& out, uint64_t nowMs) {
    const RigState& rig = snapshot.rig;
    if (!rig.connected) {
        stateSent_ = false;
        sentInfo_ = {};
        return;
    }
    if (!stateSent_ || rig.frequencyHz != sentFrequencyHz_) {
        sendVfo(snapshot, out);
        sendDds(snapshot, out);
    }
    if (!stateSent_ || rig.mode != sentMode_) {
        sendModulation(snapshot, out);
    }
    if (!stateSent_ || rig.transmitting != sentTransmitting_) {
        sendTrx(snapshot, out);
    }
    stateSent_ = true;
    sendRadioInfo(rig, out);

    if (txSensorsEnabled_ && rig.transmitting && nowMs >= nextTxSensorsMs_) {
        char po[12];
        char swr[12];
        char alc[12];
        char comp[12];
        char id[12];
        formatOptional(po, sizeof(po), rig.txPowerWatts, "%.1f");
        formatOptional(swr, sizeof(swr), rig.swr, "%.2f");
        formatOptional(alc, sizeof(alc), rig.alc, "%.2f");
        formatOptional(comp, sizeof(comp), rig.compressionDb, "%.1f");
        formatOptional(id, sizeof(id), rig.drainCurrentA, "%.1f");
        sendf(out, "rig_tx_meters:0,%s,%s,%s,%s,%s;", po, swr, alc, comp, id);
        nextTxSensorsMs_ = nowMs + txSensorsIntervalMs_;
    }

    if (sensorsEnabled_ && rig.signalDbm.has_value() && nowMs >= nextSensorsMs_) {
        const auto level = static_cast<int32_t>(std::lround(*rig.signalDbm));
        if (level != sentLevelDbm_) {
            sendf(out, "rx_sensors:0,%" PRId32 ";", level);
            sendf(out, "rx_channel_sensors:0,0,%" PRId32 ";", level);
            sentLevelDbm_ = level;
        }
        nextSensorsMs_ = nowMs + sensorsIntervalMs_;
    }
}

void TciSession::sendVfo(const SystemSnapshot& snapshot, ITciOutput& out) {
    if (snapshot.rig.connected) {
        sendf(out, "vfo:0,0,%" PRIu64 ";", snapshot.rig.frequencyHz);
        sentFrequencyHz_ = snapshot.rig.frequencyHz;
    }
}

void TciSession::sendDds(const SystemSnapshot& snapshot, ITciOutput& out) {
    if (snapshot.rig.connected) {
        sendf(out, "dds:0,%" PRIu64 ";", snapshot.rig.frequencyHz);
        sentFrequencyHz_ = snapshot.rig.frequencyHz;
    }
}

void TciSession::sendModulation(const SystemSnapshot& snapshot, ITciOutput& out) {
    const char* name = toTciModulation(snapshot.rig.mode);
    if (snapshot.rig.connected && name != nullptr) {
        sendf(out, "modulation:0,%s;", name);
    }
    sentMode_ = snapshot.rig.mode;
}

void TciSession::sendTrx(const SystemSnapshot& snapshot, ITciOutput& out) {
    if (snapshot.rig.connected) {
        sendf(out, "trx:0,%s;", snapshot.rig.transmitting ? "true" : "false");
        sentTransmitting_ = snapshot.rig.transmitting;
    }
}

}  // namespace ets
