#include "rig/RigTypes.hpp"

namespace ets {

const char* toString(RigModel model) {
    switch (model) {
        case RigModel::Unknown: return "Unknown";
        case RigModel::WolfUa3reo: return "UA3REO Wolf";
        case RigModel::IcomIc7300: return "Icom IC-7300";
        case RigModel::YaesuFt991: return "Yaesu FT-991";
        case RigModel::Simulator: return "Simulator";
    }
    return "Invalid";
}

const char* toString(RigMode mode) {
    switch (mode) {
        case RigMode::Unknown: return "-";
        case RigMode::LSB: return "LSB";
        case RigMode::USB: return "USB";
        case RigMode::CW: return "CW";
        case RigMode::CW_R: return "CW-R";
        case RigMode::AM: return "AM";
        case RigMode::FM: return "FM";
        case RigMode::DATA_L: return "DATA-L";
        case RigMode::DATA_U: return "DATA-U";
        case RigMode::RTTY: return "RTTY";
        case RigMode::RTTY_R: return "RTTY-R";
    }
    return "Invalid";
}

const char* toString(RigVfo vfo) {
    switch (vfo) {
        case RigVfo::Unknown: return "-";
        case RigVfo::A: return "A";
        case RigVfo::B: return "B";
    }
    return "Invalid";
}

const char* toString(RigTuner tuner) {
    switch (tuner) {
        case RigTuner::Off: return "OFF";
        case RigTuner::On: return "ON";
        case RigTuner::Tuning: return "TUNING";
    }
    return "Invalid";
}

}  // namespace ets
