#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "rig/RigTypes.hpp"

// Icom CI-V framing and value conversions. Sources: Hamlib rigs/icom (icom_defs.h, frame.c,
// icom.c, ic7300.c) and the IC-7300 CI-V reference; see THIRD_PARTY_NOTICES.
namespace ets::civ {

inline constexpr uint8_t kPreamble = 0xFE;
inline constexpr uint8_t kEndOfMessage = 0xFD;
inline constexpr uint8_t kCollision = 0xFC;
inline constexpr uint8_t kOk = 0xFB;
inline constexpr uint8_t kNg = 0xFA;
inline constexpr uint8_t kControllerAddress = 0xE0;
inline constexpr uint8_t kBroadcastAddress = 0x00;

inline constexpr uint8_t kCmdTransceiveFrequency = 0x00;
inline constexpr uint8_t kCmdTransceiveMode = 0x01;
inline constexpr uint8_t kCmdReadFrequency = 0x03;
inline constexpr uint8_t kCmdReadMode = 0x04;
inline constexpr uint8_t kCmdSetFrequency = 0x05;
inline constexpr uint8_t kCmdSplit = 0x0F;
inline constexpr uint8_t kCmdLevel = 0x14;
inline constexpr uint8_t kCmdMeter = 0x15;
inline constexpr uint8_t kCmdReadId = 0x19;
inline constexpr uint8_t kCmdExtended = 0x1A;
inline constexpr uint8_t kCmdTransmit = 0x1C;

inline constexpr uint8_t kSubLevelRfPower = 0x0A;
inline constexpr uint8_t kSubMeterSquelch = 0x01;
inline constexpr uint8_t kSubMeterSignal = 0x02;
inline constexpr uint8_t kSubMeterPower = 0x11;
inline constexpr uint8_t kSubMeterSwr = 0x12;
inline constexpr uint8_t kSubMeterAlc = 0x13;
inline constexpr uint8_t kSubMeterComp = 0x14;
inline constexpr uint8_t kSubMeterCurrent = 0x16;
inline constexpr uint8_t kSubExtFilterWidth = 0x03;
inline constexpr uint8_t kSubExtDataMode = 0x06;
inline constexpr uint8_t kSubTransmitState = 0x00;
inline constexpr uint8_t kSubTransmitTuner = 0x01;

inline constexpr size_t kFrequencyBytes = 5;
inline constexpr size_t kMaxBody = 24;  // command + sub-command + data
inline constexpr size_t kMaxFrame = kMaxBody + 5;

struct Frame {
    uint8_t to = 0;
    uint8_t from = 0;
    uint8_t length = 0;  // bytes in body
    std::array<uint8_t, kMaxBody> body{};

    uint8_t command() const { return length > 0 ? body[0] : 0; }
};

// Returns the encoded length, 0 if the output buffer is too small or the body empty/too long.
size_t encodeFrame(uint8_t to, uint8_t from, const uint8_t* body, size_t length, uint8_t* out, size_t size);

// Byte-stream reassembly: tolerates noise, partial frames and collisions.
class FrameParser {
public:
    // Returns true when `frame` holds a complete frame.
    bool push(uint8_t byte, Frame& frame);
    void reset();

private:
    enum class State : uint8_t { Idle, Preamble, Body };
    State state_ = State::Idle;
    std::array<uint8_t, kMaxBody + 2> buffer_{};
    size_t length_ = 0;
    bool overflow_ = false;
};

// 10 BCD digits, least significant byte first (e.g. 14.074.000 Hz = 00 40 07 14 00).
std::optional<uint64_t> decodeFrequency(const uint8_t* bcd, size_t length);
bool encodeFrequency(uint64_t hz, uint8_t out[kFrequencyBytes]);

std::optional<uint8_t> decodeBcdByte(uint8_t value);
// Level/meter values: 2 BCD bytes, most significant first, 0000..0255.
std::optional<uint16_t> decodeLevel(const uint8_t* data, size_t length);

struct CalibrationPoint {
    float raw;
    float value;
};

// Linear interpolation, clamped to the first/last point.
float interpolate(const CalibrationPoint* points, size_t count, float raw);

float signalDbm(uint16_t raw);
float powerWatts(uint16_t raw);
float swr(uint16_t raw);
float alc(uint16_t raw);
float compressionDb(uint16_t raw);
float currentAmps(uint16_t raw);
float rfPowerPercent(uint16_t raw);

std::optional<RigMode> decodeMode(uint8_t code, bool dataMode);
// Width from the 1A 03 index (SSB/CW/RTTY/AM) or from the filter number in FM.
std::optional<uint32_t> filterWidthHz(RigMode mode, uint8_t widthIndex);
std::optional<uint32_t> fmFilterWidthHz(uint8_t filterNumber);

}  // namespace ets::civ
