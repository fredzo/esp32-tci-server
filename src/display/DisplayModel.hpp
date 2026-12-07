#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/RigStateStore.hpp"

namespace ets {

using StatusLine = std::array<char, 41>;  // 40 visible characters + terminator

struct StatusPage {
    StatusLine title{};
    StatusLine info{};
    StatusLine usb{};
    StatusLine wifi{};
    StatusLine tci{};
    StatusLine frequency{};
    StatusLine modeTx{};
    StatusLine sMeter{};
    bool transmitting = false;
    std::optional<float> signalDbm;
};

// HF S-meter scale (IARU Region 1 Technical Recommendation R.1): S9 = -73 dBm, 6 dB per S unit.
inline constexpr float kS9Dbm = -73.0F;
inline constexpr float kDbPerSUnit = 6.0F;
inline constexpr float kSMeterMinDbm = kS9Dbm - 9.0F * kDbPerSUnit;  // S0
inline constexpr float kSMeterMaxDbm = kS9Dbm + 60.0F;               // S9+60
// Fraction of the bar used by S0..S9; the rest covers S9..S9+60.
inline constexpr float kSMeterS9Fraction = 0.6F;

// Pure formatting: converts a snapshot into display content, no hardware access.
StatusPage buildStatusPage(const SystemSnapshot& snapshot);

void formatSUnits(float dbm, char* out, size_t size);
// 0.0 at S0, kSMeterS9Fraction at S9, 1.0 at S9+60; clamped.
float sMeterFraction(float dbm);

}  // namespace ets
