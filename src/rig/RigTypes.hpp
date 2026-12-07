#pragma once

#include <cstdint>
#include <optional>

namespace ets {

enum class RigModel : uint8_t {
    Unknown,
    WolfUa3reo,
    IcomIc7300,
    YaesuFt991,
    Simulator,
};

enum class RigMode : uint8_t {
    Unknown,
    LSB,
    USB,
    CW,
    CW_R,
    AM,
    FM,
    DATA_L,
    DATA_U,
    RTTY,
    RTTY_R,
};

enum class RigFeature : uint8_t {
    SetFrequency,
    SetMode,
    PttControl,
    Split,
    SignalStrength,
    TxPower,
    Swr,
    VfoA,
    VfoB,
};

// Flags describe what a driver actually implements, not what the radio could do.
struct RigCapabilities {
    bool canSetFrequency = false;
    bool canSetMode = false;
    bool canControlPtt = false;
    bool hasSplit = false;
    bool hasSignalStrength = false;
    bool hasTxPower = false;
    bool hasSWR = false;
    bool hasVfoA = false;
    bool hasVfoB = false;

    static constexpr RigCapabilities none() { return RigCapabilities{}; }

    constexpr bool supports(RigFeature feature) const {
        switch (feature) {
            case RigFeature::SetFrequency: return canSetFrequency;
            case RigFeature::SetMode: return canSetMode;
            case RigFeature::PttControl: return canControlPtt;
            case RigFeature::Split: return hasSplit;
            case RigFeature::SignalStrength: return hasSignalStrength;
            case RigFeature::TxPower: return hasTxPower;
            case RigFeature::Swr: return hasSWR;
            case RigFeature::VfoA: return hasVfoA;
            case RigFeature::VfoB: return hasVfoB;
        }
        return false;
    }

    constexpr RigCapabilities with(RigFeature feature) const {
        RigCapabilities result = *this;
        switch (feature) {
            case RigFeature::SetFrequency: result.canSetFrequency = true; break;
            case RigFeature::SetMode: result.canSetMode = true; break;
            case RigFeature::PttControl: result.canControlPtt = true; break;
            case RigFeature::Split: result.hasSplit = true; break;
            case RigFeature::SignalStrength: result.hasSignalStrength = true; break;
            case RigFeature::TxPower: result.hasTxPower = true; break;
            case RigFeature::Swr: result.hasSWR = true; break;
            case RigFeature::VfoA: result.hasVfoA = true; break;
            case RigFeature::VfoB: result.hasVfoB = true; break;
        }
        return result;
    }
};

enum class RigVfo : uint8_t { Unknown, A, B };
enum class RigTuner : uint8_t { Off, On, Tuning };

// Optional fields stay empty when the driver cannot read them; no value is ever guessed.
struct RigState {
    RigModel model = RigModel::Unknown;
    bool connected = false;
    uint64_t frequencyHz = 0;
    RigMode mode = RigMode::Unknown;
    bool transmitting = false;
    bool split = false;
    std::optional<float> signalDbm;
    std::optional<float> signalRaw;
    std::optional<float> txPowerWatts;
    std::optional<float> swr;

    std::optional<uint8_t> transceiverId;  // e.g. CI-V "read transceiver ID" reply
    RigVfo activeVfo = RigVfo::Unknown;
    std::optional<uint8_t> filterNumber;  // radio filter preset (Icom FIL1..FIL3)
    std::optional<uint32_t> filterWidthHz;
    std::optional<RigTuner> tuner;
    std::optional<bool> squelchOpen;
    std::optional<float> rfPowerPercent;  // TX power setting, not the measured output
    std::optional<float> alc;             // 0..1 = inside the radio's ALC zone
    std::optional<float> compressionDb;
    std::optional<float> drainCurrentA;
};

const char* toString(RigModel model);
const char* toString(RigMode mode);
const char* toString(RigVfo vfo);
const char* toString(RigTuner tuner);

}  // namespace ets
