#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

namespace ets {

// S-meter scale shared with the Nest VFO: linear from S0 (-127 dBm) to S9+60 (-13 dBm).
// HF S units (IARU Region 1 R.1): S9 = -73 dBm, 6 dB per S unit.
inline constexpr float kS9Dbm = -73.0F;
inline constexpr float kMeterMinDbm = -127.0F;
inline constexpr float kMeterMaxDbm = -13.0F;
inline constexpr int kMeterSpanDb = 114;
inline constexpr int kMeterSegments = 12;
inline constexpr float kMeterRiseMs = 40.0F;
inline constexpr float kMeterFallDbPerSecond = 30.0F;
inline constexpr uint32_t kPeakHoldMs = 5000;

// 0 at S0, 1 at S9+60, clamped.
float meterFraction(float dbm);
// `db` counted from S0: S2, S4, S6..S9 every 6 dB, then every 10 dB above S9.
bool isMeterGraduation(int db);
// Color segment index (0..kMeterSegments-1), incremented at each graduation.
int meterSegment(int db);
// "S1".."S9", "S9+10".."S9+60" (tens, floored).
void formatSignalUnits(float dbm, char* out, size_t size);

// "14.074.000" (MHz.kHz.Hz grouping, as on the Nest).
void formatFrequency(uint64_t hz, char* out, size_t size);
// Amateur band name ("20m") or nullptr outside the IARU Region 1 HF/6 m bands.
const char* bandName(uint64_t hz);
// "500", "2.4k", "15k".
void formatFilterWidth(uint32_t hz, char* out, size_t size);
// "1h02m", "3m05s".
void formatUptime(uint64_t ms, char* out, size_t size);

// LED VU-meter behaviour: fast eased rise, linear fall, peak held for kPeakHoldMs.
class MeterAnimator {
public:
    void setTarget(std::optional<float> dbm, uint64_t nowMs);
    // Advances the animation; returns true while the displayed value is changing.
    bool update(uint64_t nowMs);

    bool valid() const { return valid_; }
    float display() const { return display_; }
    std::optional<float> peak() const;

private:
    bool valid_ = false;
    float target_ = kMeterMinDbm;
    float display_ = kMeterMinDbm;
    uint64_t displayAt_ = 0;
    float peak_ = kMeterMinDbm;
    uint64_t peakAt_ = 0;
};

}  // namespace ets
