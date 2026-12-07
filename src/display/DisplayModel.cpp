#include "display/DisplayModel.hpp"

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdio>

#include "app/Version.hpp"

namespace ets {

namespace {

template <typename... Args>
void format(StatusLine& line, const char* fmt, Args... args) {
    std::snprintf(line.data(), line.size(), fmt, args...);
}

}  // namespace

void formatSUnits(float dbm, char* out, size_t size) {
    if (dbm >= kS9Dbm + 0.5F) {
        std::snprintf(out, size, "S9+%d", static_cast<int>(std::lround(dbm - kS9Dbm)));
        return;
    }
    const int units = static_cast<int>(std::floor((dbm - kSMeterMinDbm) / kDbPerSUnit));
    std::snprintf(out, size, "S%d", std::clamp(units, 0, 9));
}

float sMeterFraction(float dbm) {
    if (dbm <= kS9Dbm) {
        const float f = (dbm - kSMeterMinDbm) / (kS9Dbm - kSMeterMinDbm) * kSMeterS9Fraction;
        return std::max(f, 0.0F);
    }
    const float f = kSMeterS9Fraction + (dbm - kS9Dbm) / (kSMeterMaxDbm - kS9Dbm) * (1.0F - kSMeterS9Fraction);
    return std::min(f, 1.0F);
}

StatusPage buildStatusPage(const SystemSnapshot& snapshot) {
    StatusPage page;
    const RigState& rig = snapshot.rig;

    format(page.title, "%s", kProjectName);
    format(page.info, "FW v%s  Radio: %s", kFirmwareVersion,
           rig.model == RigModel::Unknown ? "-" : toString(rig.model));
    format(page.usb, "USB : %s", toString(snapshot.appState));
    format(page.wifi, "WiFi: %s %s", toString(snapshot.wifi), snapshot.ipv4.data());
    format(page.tci, "TCI : %s (%u)", toString(snapshot.tci), static_cast<unsigned>(snapshot.tciClients));

    if (rig.connected && rig.frequencyHz > 0) {
        format(page.frequency, "%" PRIu64 ".%03" PRIu64 " kHz", rig.frequencyHz / 1000U, rig.frequencyHz % 1000U);
        format(page.modeTx, "%-6s %s", toString(rig.mode), rig.transmitting ? "TX" : "RX");
    } else {
        format(page.frequency, "--- kHz");
        format(page.modeTx, "-      %s", rig.transmitting ? "TX" : "RX");
    }
    page.transmitting = rig.transmitting;

    if (rig.connected && rig.signalDbm.has_value()) {
        char units[12];
        formatSUnits(*rig.signalDbm, units, sizeof(units));
        format(page.sMeter, "S-meter %-6s %4d dBm", units, static_cast<int>(std::lround(*rig.signalDbm)));
        page.signalDbm = rig.signalDbm;
    } else {
        format(page.sMeter, "S-meter -");
    }
    return page;
}

}  // namespace ets
