#include "rig/drivers/Icom7300Driver.hpp"

#include <memory>

namespace ets {

namespace {

constexpr uint32_t kReadSliceMs = 10;
constexpr size_t kMaxBytesPerTransaction = 1024;  // bounds the time spent on a transceive flood
constexpr uint8_t kSlowItemsPerRefresh = 2;

}  // namespace

Icom7300Driver::Icom7300Driver(IUsbSerialTransport& transport, uint8_t civAddress)
    : transport_(transport), civAddress_(civAddress) {
    cache_.model = RigModel::IcomIc7300;
}

RigDriverDescriptor Icom7300Driver::descriptor() {
    RigDriverDescriptor descriptor;
    descriptor.model = RigModel::IcomIc7300;
    descriptor.name = "Icom IC-7300";
    descriptor.factory = [](IUsbSerialTransport& transport) -> std::unique_ptr<IRigDriver> {
        return std::make_unique<Icom7300Driver>(transport);
    };
    return descriptor;
}

bool Icom7300Driver::transact(const uint8_t* body, size_t length, bool matchSub, civ::Frame& reply) {
    uint8_t request[civ::kMaxFrame];
    const size_t size = civ::encodeFrame(civAddress_, civ::kControllerAddress, body, length, request, sizeof(request));
    if (size == 0 || !transport_.isOpen() || transport_.write(request, size) != size) {
        return false;
    }

    uint8_t buffer[64];
    uint32_t idleMs = 0;
    size_t received = 0;
    while (idleMs < kReplyTimeoutMs && received < kMaxBytesPerTransaction) {
        const int count = transport_.read(buffer, sizeof(buffer), kReadSliceMs);
        if (count < 0) {
            return false;
        }
        if (count == 0) {
            idleMs += kReadSliceMs;
            continue;
        }
        received += static_cast<size_t>(count);
        for (int i = 0; i < count; ++i) {
            civ::Frame frame;
            if (!parser_.push(buffer[i], frame) || frame.from != civAddress_) {
                continue;  // incomplete, our own echo, or another station
            }
            const uint8_t command = frame.command();
            if (command == civ::kCmdTransceiveFrequency || command == civ::kCmdTransceiveMode) {
                handleUnsolicited(frame);
                continue;
            }
            if (frame.to != civ::kControllerAddress) {
                continue;
            }
            // Bytes after the reply are dropped; the next poll re-reads that state anyway.
            if (command == civ::kNg) {
                return false;
            }
            if (command == civ::kOk ||
                (command == body[0] && (!matchSub || (frame.length >= 2 && frame.body[1] == body[1])))) {
                reply = frame;
                parser_.reset();
                return true;
            }
        }
    }
    return false;
}

bool Icom7300Driver::query(uint8_t command, civ::Frame& reply) {
    return transact(&command, 1, false, reply) && reply.command() == command;
}

bool Icom7300Driver::query(uint8_t command, uint8_t sub, civ::Frame& reply) {
    const uint8_t body[] = {command, sub};
    return transact(body, sizeof(body), true, reply) && reply.command() == command;
}

bool Icom7300Driver::readMeter(uint8_t sub, uint16_t& raw) {
    civ::Frame reply;
    if (!query(civ::kCmdMeter, sub, reply)) {
        return false;
    }
    const std::optional<uint16_t> value = civ::decodeLevel(reply.body.data() + 2, reply.length - 2U);
    if (!value) {
        return false;
    }
    raw = *value;
    return true;
}

void Icom7300Driver::handleUnsolicited(const civ::Frame& frame) {
    if (frame.command() == civ::kCmdTransceiveFrequency) {
        const std::optional<uint64_t> hz = civ::decodeFrequency(frame.body.data() + 1, frame.length - 1U);
        if (hz) cache_.frequencyHz = *hz;
    } else if (frame.length >= 2) {
        applyMode(frame.body[1], frame.length >= 3 ? frame.body[2] : 0);
    }
}

void Icom7300Driver::applyMode(uint8_t code, uint8_t filter) {
    modeCode_ = code;
    if (filter >= 1 && filter <= 3) {
        cache_.filterNumber = filter;
    } else {
        cache_.filterNumber.reset();
    }
    updateMode();
}

void Icom7300Driver::updateMode() {
    cache_.mode = civ::decodeMode(modeCode_, dataMode_).value_or(RigMode::Unknown);
    if (cache_.mode == RigMode::FM) {
        cache_.filterWidthHz = cache_.filterNumber ? civ::fmFilterWidthHz(*cache_.filterNumber) : std::nullopt;
    }
}

void Icom7300Driver::markFailure() {
    if (failures_ < kLostAfterFailures) {
        ++failures_;
    }
}

bool Icom7300Driver::probe() {
    SerialConfig serial;
    serial.baudRate = kBaudRate;
    if (!transport_.isOpen() || !transport_.configure(serial)) {
        return false;
    }
    parser_.reset();
    bool found = false;
    for (int attempt = 0; attempt < 3 && !found; ++attempt) {
        found = poll(SlowItem::Identity);
    }
    if (!found) {
        return false;
    }
    failures_ = 0;
    cache_.connected = true;
    pollTransmitState();
    for (uint8_t item = 0; item < static_cast<uint8_t>(SlowItem::Count); ++item) {
        poll(static_cast<SlowItem>(item));
    }
    pollFastMeters();
    return true;
}

RigCapabilities Icom7300Driver::capabilities() const {
    return RigCapabilities::none()
        .with(RigFeature::SetFrequency)
        .with(RigFeature::Split)
        .with(RigFeature::SignalStrength)
        .with(RigFeature::TxPower)
        .with(RigFeature::Swr);
}

bool Icom7300Driver::pollTransmitState() {
    civ::Frame reply;
    if (!query(civ::kCmdTransmit, civ::kSubTransmitState, reply) || reply.length < 3) {
        return false;
    }
    cache_.transmitting = reply.body[2] == 0x01;
    return true;
}

void Icom7300Driver::pollFastMeters() {
    uint16_t raw = 0;
    if (cache_.transmitting) {
        if (readMeter(civ::kSubMeterPower, raw)) cache_.txPowerWatts = civ::powerWatts(raw);
        if (readMeter(civ::kSubMeterSwr, raw)) cache_.swr = civ::swr(raw);
        if (readMeter(civ::kSubMeterAlc, raw)) cache_.alc = civ::alc(raw);
        if (readMeter(civ::kSubMeterComp, raw)) cache_.compressionDb = civ::compressionDb(raw);
        if (readMeter(civ::kSubMeterCurrent, raw)) cache_.drainCurrentA = civ::currentAmps(raw);
        return;
    }
    if (readMeter(civ::kSubMeterSignal, raw)) {
        cache_.signalRaw = raw;
        cache_.signalDbm = civ::signalDbm(raw);
    }
    civ::Frame reply;
    if (query(civ::kCmdMeter, civ::kSubMeterSquelch, reply) && reply.length >= 3) {
        cache_.squelchOpen = reply.body[reply.length - 1] != 0;
    }
}

bool Icom7300Driver::poll(SlowItem item) {
    civ::Frame reply;
    switch (item) {
        case SlowItem::Frequency: {
            if (!query(civ::kCmdReadFrequency, reply)) return false;
            const std::optional<uint64_t> hz = civ::decodeFrequency(reply.body.data() + 1, reply.length - 1U);
            if (hz) cache_.frequencyHz = *hz;
            return hz.has_value();
        }
        case SlowItem::Mode:
            if (!query(civ::kCmdReadMode, reply) || reply.length < 2) return false;
            applyMode(reply.body[1], reply.length >= 3 ? reply.body[2] : 0);
            return true;
        case SlowItem::DataMode:
            if (!query(civ::kCmdExtended, civ::kSubExtDataMode, reply) || reply.length < 3) return false;
            dataMode_ = reply.body[2] != 0;
            updateMode();
            return true;
        case SlowItem::FilterWidth: {
            if (cache_.mode == RigMode::FM) {
                return true;  // 1A 03 is not available in FM; width follows the filter number.
            }
            if (!query(civ::kCmdExtended, civ::kSubExtFilterWidth, reply) || reply.length < 3) return false;
            const std::optional<uint8_t> index = civ::decodeBcdByte(reply.body[2]);
            cache_.filterWidthHz = index ? civ::filterWidthHz(cache_.mode, *index) : std::nullopt;
            return index.has_value();
        }
        case SlowItem::Tuner:
            if (!query(civ::kCmdTransmit, civ::kSubTransmitTuner, reply) || reply.length < 3) return false;
            switch (reply.body[2]) {
                case 0x00: cache_.tuner = RigTuner::Off; break;
                case 0x01: cache_.tuner = RigTuner::On; break;
                case 0x02: cache_.tuner = RigTuner::Tuning; break;
                default: cache_.tuner.reset(); break;
            }
            return true;
        case SlowItem::RfPower: {
            if (!query(civ::kCmdLevel, civ::kSubLevelRfPower, reply)) return false;
            const std::optional<uint16_t> raw = civ::decodeLevel(reply.body.data() + 2, reply.length - 2U);
            if (raw) cache_.rfPowerPercent = civ::rfPowerPercent(*raw);
            return raw.has_value();
        }
        case SlowItem::Split:
            if (!query(civ::kCmdSplit, reply) || reply.length < 2) return false;
            cache_.split = reply.body[1] == 0x01;
            return true;
        case SlowItem::Current: {
            uint16_t raw = 0;
            if (cache_.transmitting || !readMeter(civ::kSubMeterCurrent, raw)) return cache_.transmitting;
            cache_.drainCurrentA = civ::currentAmps(raw);
            return true;
        }
        case SlowItem::Identity:
            if (!query(civ::kCmdReadId, 0x00, reply) || reply.length < 3) return false;
            cache_.transceiverId = reply.body[2];
            return true;
        case SlowItem::Count:
            break;
    }
    return false;
}

bool Icom7300Driver::refreshState(RigState& state) {
    if (pollTransmitState()) {
        failures_ = 0;
        pollFastMeters();
        for (uint8_t i = 0; i < kSlowItemsPerRefresh; ++i) {
            poll(static_cast<SlowItem>(slowIndex_));
            slowIndex_ = static_cast<uint8_t>((slowIndex_ + 1) % static_cast<uint8_t>(SlowItem::Count));
        }
    } else {
        markFailure();
    }
    cache_.connected = failures_ < kLostAfterFailures;
    state = cache_;
    return cache_.connected;
}

bool Icom7300Driver::setFrequency(uint64_t hz) {
    if (hz < kMinFrequencyHz || hz > kMaxFrequencyHz) {
        return false;
    }
    uint8_t body[1 + civ::kFrequencyBytes] = {civ::kCmdSetFrequency};
    civ::encodeFrequency(hz, body + 1);
    civ::Frame reply;
    if (!transact(body, sizeof(body), false, reply) || reply.command() != civ::kOk) {
        return false;
    }
    cache_.frequencyHz = hz;
    return true;
}

bool Icom7300Driver::setMode(RigMode mode) {
    (void)mode;
    return false;  // Read-only by design.
}

bool Icom7300Driver::setPtt(bool enabled) {
    // This driver never keys the radio, so RX requests are already satisfied; sending 1C 00 00
    // would also unkey a transmission started locally on the radio.
    return !enabled;
}

}  // namespace ets
