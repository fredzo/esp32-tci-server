#include "display/DisplayModel.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ets {

namespace {

struct Band {
    uint64_t lowHz;
    uint64_t highHz;
    const char* name;
};

constexpr Band kBands[] = {
    {1'800'000, 2'000'000, "160m"},   {3'500'000, 4'000'000, "80m"},    {5'351'500, 5'366'500, "60m"},
    {7'000'000, 7'300'000, "40m"},    {10'100'000, 10'150'000, "30m"},  {14'000'000, 14'350'000, "20m"},
    {18'068'000, 18'168'000, "17m"},  {21'000'000, 21'450'000, "15m"},  {24'890'000, 24'990'000, "12m"},
    {28'000'000, 29'700'000, "10m"},  {50'000'000, 54'000'000, "6m"},
};

}  // namespace

float meterFraction(float dbm) {
    return std::clamp((dbm - kMeterMinDbm) / static_cast<float>(kMeterSpanDb), 0.0F, 1.0F);
}

bool isMeterGraduation(int db) {
    if (db > 54) {
        return (db - 54) % 10 == 0;
    }
    return db % 6 == 0 && db != 6 && db != 18 && db != 30;
}

int meterSegment(int db) {
    int segment = 0;
    for (int edge = 1; edge <= db && edge < kMeterSpanDb; ++edge) {
        segment += isMeterGraduation(edge) ? 1 : 0;
    }
    return std::min(segment, kMeterSegments - 1);
}

void formatSignalUnits(float dbm, char* out, size_t size) {
    const float rounded = std::round(dbm * 10.0F) / 10.0F;
    const float over = rounded - kS9Dbm;
    if (over >= 10.0F) {
        std::snprintf(out, size, "S9+%d", std::min(static_cast<int>(over / 10.0F) * 10, 990));
        return;
    }
    const float fromS0 = rounded - kMeterMinDbm;
    const int units = fromS0 < 6.0F ? 1 : fromS0 >= 54.0F ? 9 : static_cast<int>(fromS0 / 6.0F);
    std::snprintf(out, size, "S%d", units);
}

void formatFrequency(uint64_t hz, char* out, size_t size) {
    std::snprintf(out, size, "%u.%03u.%03u", static_cast<unsigned>(hz / 1'000'000U),
                  static_cast<unsigned>(hz / 1000U % 1000U), static_cast<unsigned>(hz % 1000U));
}

const char* bandName(uint64_t hz) {
    for (const Band& band : kBands) {
        if (hz >= band.lowHz && hz <= band.highHz) {
            return band.name;
        }
    }
    return nullptr;
}

void formatFilterWidth(uint32_t hz, char* out, size_t size) {
    if (hz < 1000) {
        std::snprintf(out, size, "%u", static_cast<unsigned>(hz));
    } else if (hz % 1000 == 0) {
        std::snprintf(out, size, "%uk", static_cast<unsigned>(hz / 1000));
    } else {
        std::snprintf(out, size, "%u.%uk", static_cast<unsigned>(hz / 1000), static_cast<unsigned>(hz % 1000 / 100));
    }
}

void formatUptime(uint64_t ms, char* out, size_t size) {
    const uint64_t seconds = ms / 1000;
    if (seconds >= 3600) {
        std::snprintf(out, size, "%uh%02um", static_cast<unsigned>(seconds / 3600),
                      static_cast<unsigned>(seconds / 60 % 60));
    } else {
        std::snprintf(out, size, "%um%02us", static_cast<unsigned>(seconds / 60), static_cast<unsigned>(seconds % 60));
    }
}

void MeterAnimator::setTarget(std::optional<float> dbm, uint64_t nowMs) {
    if (!dbm) {
        valid_ = false;
        return;
    }
    if (!valid_) {
        display_ = *dbm;
        displayAt_ = nowMs;
        peak_ = *dbm;
        peakAt_ = nowMs;
    }
    valid_ = true;
    target_ = *dbm;
    if (target_ >= peak_ || nowMs - peakAt_ >= kPeakHoldMs) {
        peak_ = target_;
        peakAt_ = nowMs;
    }
}

bool MeterAnimator::update(uint64_t nowMs) {
    const float elapsed = static_cast<float>(nowMs - displayAt_);
    displayAt_ = nowMs;
    bool changed = false;
    if (valid_ && peak_ > target_ && nowMs - peakAt_ >= kPeakHoldMs) {
        peak_ = target_;
        peakAt_ = nowMs;
        changed = true;
    }
    if (display_ == target_) {
        return changed;
    }
    if (display_ < target_) {
        display_ += (target_ - display_) * (1.0F - std::exp(-elapsed / kMeterRiseMs));
    } else {
        display_ = std::max(target_, display_ - elapsed * kMeterFallDbPerSecond / 1000.0F);
    }
    if (std::fabs(display_ - target_) < 0.25F) {
        display_ = target_;
    }
    return true;
}

std::optional<float> MeterAnimator::peak() const {
    if (!valid_) {
        return std::nullopt;
    }
    return peak_;
}

}  // namespace ets
