#include "rig/drivers/IcomCiv.hpp"

#include <algorithm>
#include <cmath>

namespace ets::civ {

namespace {

// Hamlib ic7300.c IC7300_STR_CAL: dB relative to S9.
constexpr CalibrationPoint kSignalCal[] = {{0, -54}, {10, -48}, {30, -36}, {60, -24},
                                           {90, -12}, {120, 0}, {241, 64}};
// Hamlib ic7300.c IC7300_RFPOWER_METER_CAL (watts).
constexpr CalibrationPoint kPowerCal[] = {{0, 0},    {21, 5},   {43, 10},  {65, 15},  {83, 20},
                                          {95, 25},  {105, 30}, {114, 35}, {124, 40}, {143, 50},
                                          {183, 75}, {213, 100}, {255, 120}};
constexpr CalibrationPoint kSwrCal[] = {{0, 1.0F}, {48, 1.5F}, {80, 2.0F}, {120, 3.0F}, {240, 6.0F}};
constexpr CalibrationPoint kCompCal[] = {{0, 0}, {130, 15}, {241, 30}};
constexpr CalibrationPoint kCurrentCal[] = {{0, 0}, {97, 10}, {146, 15}, {241, 25}};
// Hamlib IC7300_ALC_CAL: 0..120 spans the ALC zone.
constexpr float kAlcZoneTop = 120.0F;
constexpr float kS9Dbm = -73.0F;
constexpr float kLevelMax = 255.0F;

template <size_t N>
float calibrate(const CalibrationPoint (&points)[N], uint16_t raw) {
    return interpolate(points, N, static_cast<float>(raw));
}

}  // namespace

size_t encodeFrame(uint8_t to, uint8_t from, const uint8_t* body, size_t length, uint8_t* out, size_t size) {
    const size_t total = length + 5;
    if (length == 0 || length > kMaxBody || size < total) {
        return 0;
    }
    out[0] = kPreamble;
    out[1] = kPreamble;
    out[2] = to;
    out[3] = from;
    std::copy(body, body + length, out + 4);
    out[total - 1] = kEndOfMessage;
    return total;
}

void FrameParser::reset() {
    state_ = State::Idle;
    length_ = 0;
    overflow_ = false;
}

bool FrameParser::push(uint8_t byte, Frame& frame) {
    switch (state_) {
        case State::Idle:
            if (byte == kPreamble) state_ = State::Preamble;
            return false;
        case State::Preamble:
            if (byte == kPreamble) {
                state_ = State::Body;
                length_ = 0;
                overflow_ = false;
            } else {
                state_ = State::Idle;
            }
            return false;
        case State::Body:
            break;
    }

    if (byte == kPreamble) {
        // Extra preamble bytes are allowed; a preamble inside a frame starts a new one.
        if (length_ > 0) {
            state_ = State::Preamble;
        }
        return false;
    }
    if (byte == kCollision) {
        reset();
        return false;
    }
    if (byte != kEndOfMessage) {
        if (length_ < buffer_.size()) {
            buffer_[length_++] = byte;
        } else {
            overflow_ = true;
        }
        return false;
    }

    const bool complete = !overflow_ && length_ >= 3;
    if (complete) {
        frame.to = buffer_[0];
        frame.from = buffer_[1];
        frame.length = static_cast<uint8_t>(length_ - 2);
        std::copy(buffer_.begin() + 2, buffer_.begin() + static_cast<std::ptrdiff_t>(length_), frame.body.begin());
    }
    reset();
    return complete;
}

std::optional<uint8_t> decodeBcdByte(uint8_t value) {
    const uint8_t high = value >> 4;
    const uint8_t low = value & 0x0F;
    if (high > 9 || low > 9) {
        return std::nullopt;
    }
    return static_cast<uint8_t>(high * 10 + low);
}

std::optional<uint64_t> decodeFrequency(const uint8_t* bcd, size_t length) {
    if (length < kFrequencyBytes) {
        return std::nullopt;
    }
    uint64_t hz = 0;
    for (size_t i = kFrequencyBytes; i-- > 0;) {
        const std::optional<uint8_t> pair = decodeBcdByte(bcd[i]);
        if (!pair) {
            return std::nullopt;
        }
        hz = hz * 100 + *pair;
    }
    return hz;
}

bool encodeFrequency(uint64_t hz, uint8_t out[kFrequencyBytes]) {
    if (hz > 9'999'999'999ULL) {
        return false;
    }
    for (size_t i = 0; i < kFrequencyBytes; ++i) {
        const auto pair = static_cast<uint8_t>(hz % 100);
        out[i] = static_cast<uint8_t>(((pair / 10) << 4) | (pair % 10));
        hz /= 100;
    }
    return true;
}

std::optional<uint16_t> decodeLevel(const uint8_t* data, size_t length) {
    if (length < 2) {
        return std::nullopt;
    }
    const std::optional<uint8_t> high = decodeBcdByte(data[0]);
    const std::optional<uint8_t> low = decodeBcdByte(data[1]);
    if (!high || !low) {
        return std::nullopt;
    }
    const uint16_t value = static_cast<uint16_t>(*high * 100 + *low);
    if (value > 255) {
        return std::nullopt;
    }
    return value;
}

float interpolate(const CalibrationPoint* points, size_t count, float raw) {
    if (raw <= points[0].raw) {
        return points[0].value;
    }
    for (size_t i = 1; i < count; ++i) {
        if (raw <= points[i].raw) {
            const CalibrationPoint& a = points[i - 1];
            const CalibrationPoint& b = points[i];
            return a.value + (raw - a.raw) * (b.value - a.value) / (b.raw - a.raw);
        }
    }
    return points[count - 1].value;
}

float signalDbm(uint16_t raw) { return kS9Dbm + calibrate(kSignalCal, raw); }
float powerWatts(uint16_t raw) { return calibrate(kPowerCal, raw); }
float swr(uint16_t raw) { return calibrate(kSwrCal, raw); }
float alc(uint16_t raw) { return static_cast<float>(raw) / kAlcZoneTop; }
float compressionDb(uint16_t raw) { return calibrate(kCompCal, raw); }
float currentAmps(uint16_t raw) { return calibrate(kCurrentCal, raw); }
float rfPowerPercent(uint16_t raw) { return static_cast<float>(raw) * 100.0F / kLevelMax; }

std::optional<RigMode> decodeMode(uint8_t code, bool dataMode) {
    switch (code) {
        case 0x00: return dataMode ? RigMode::DATA_L : RigMode::LSB;
        case 0x01: return dataMode ? RigMode::DATA_U : RigMode::USB;
        case 0x02: return RigMode::AM;
        case 0x03: return RigMode::CW;
        case 0x04: return RigMode::RTTY;
        case 0x05: return RigMode::FM;
        case 0x07: return RigMode::CW_R;
        case 0x08: return RigMode::RTTY_R;
        default: return std::nullopt;
    }
}

std::optional<uint32_t> filterWidthHz(RigMode mode, uint8_t index) {
    switch (mode) {
        case RigMode::AM:
            if (index > 49) return std::nullopt;
            return (index + 1U) * 200U;
        case RigMode::FM:
        case RigMode::Unknown:
            return std::nullopt;
        default:
            if (index > 40) return std::nullopt;
            return index <= 9 ? (index + 1U) * 50U : 600U + (index - 10U) * 100U;
    }
}

std::optional<uint32_t> fmFilterWidthHz(uint8_t filterNumber) {
    switch (filterNumber) {
        case 1: return 15000;
        case 2: return 10000;
        case 3: return 7000;
        default: return std::nullopt;
    }
}

}  // namespace ets::civ
