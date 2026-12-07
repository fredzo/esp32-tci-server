#include "display/DisplayController.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <driver/gpio.h>
#include <esp_check.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_system.h>
#include <esp_timer.h>

#include "app/Version.hpp"
#include "display/TDisplayS3Pins.hpp"

namespace ets {

namespace {

constexpr const char* kTag = "display";
constexpr TickType_t kLoopPeriod = pdMS_TO_TICKS(20);

// Palette shared with the Nest VFO.
constexpr uint32_t kBackground = 0x050a10;
constexpr uint32_t kHeaderBackground = 0x0b1520;
constexpr uint32_t kDivider = 0x1c2a36;
constexpr uint32_t kTrack = 0x1a2633;
constexpr uint32_t kCyan = 0x39d9ef;
constexpr uint32_t kWhite = 0xebf4fa;
constexpr uint32_t kMuted = 0x778d9b;
constexpr uint32_t kDim = 0x354858;
constexpr uint32_t kAmber = 0xf6be43;
constexpr uint32_t kGreen = 0x4ade80;
constexpr uint32_t kRed = 0xf05a50;
constexpr uint32_t kViolet = 0xb070ff;
constexpr uint32_t kOnBadge = 0x08121a;

// Waterfall colors, one per S-meter graduation interval (no green).
constexpr uint32_t kSegmentColors[kMeterSegments] = {
    0x0a1a6b, 0x12309e, 0x1a4fd0, 0x2a74ea, 0x4f9cf2, 0x8fbfe0,
    0xe6e07a, 0xf5d63a, 0xf8b230, 0xf68a2a, 0xf05a28, 0xe0242a,
};

constexpr int kBarX = 10;
constexpr int kBarWidth = 300;

int dbToBarX(float db) {
    return kBarX + static_cast<int>(std::lround(std::clamp(db, 0.0F, static_cast<float>(kMeterSpanDb)) * kBarWidth /
                                                 kMeterSpanDb));
}

const std::array<uint8_t, kBarWidth>& barSegments() {
    static const std::array<uint8_t, kBarWidth> segments = [] {
        std::array<uint8_t, kBarWidth> result{};
        for (int px = 0; px < kBarWidth; ++px) {
            result[px] = static_cast<uint8_t>(meterSegment((px * kMeterSpanDb) / kBarWidth));
        }
        return result;
    }();
    return segments;
}

bool tciOnline(TciServerStatus status) {
    return status == TciServerStatus::Listening || status == TciServerStatus::ClientConnected;
}

const char* rigTitle(const RigState& rig) {
    if (!rig.connected) {
        return "NO RADIO";
    }
    switch (rig.model) {
        case RigModel::IcomIc7300: return "IC-7300";
        case RigModel::Simulator: return "SIMULATOR";
        default: return toString(rig.model);
    }
}

int badge(Canvas& canvas, int x, int y, const char* text, uint32_t background, uint32_t foreground) {
    const int width = Canvas::textWidth(kFontBody, text) + 10;
    canvas.fillRounded(x, y, width, 18, 4, background);
    canvas.text(kFontBody, x + 5, y + 2, text, foreground);
    return x + width;
}

void labelValue(Canvas& canvas, int x, int valueX, int y, const char* label, const char* value,
                uint32_t color = kWhite) {
    canvas.text(kFontSmall, x, y + 3, label, kMuted);
    canvas.text(kFontBody, valueX, y, value, color);
}

void meterRow(Canvas& canvas, int y, const char* label, std::optional<float> fraction, const char* value,
              uint32_t color) {
    constexpr int kX = 58;
    constexpr int kWidth = 176;
    canvas.text(kFontBody, 8, y, label, kMuted);
    canvas.fillRounded(kX, y + 3, kWidth, 12, 3, kTrack);
    if (fraction) {
        const int filled = static_cast<int>(std::lround(std::clamp(*fraction, 0.0F, 1.0F) * kWidth));
        if (filled > 0) {
            canvas.fillRounded(kX, y + 3, filled, 12, 3, color);
        }
    }
    canvas.textRight(kFontBody, 312, y, value, fraction ? kWhite : kMuted);
}

}  // namespace

void DisplayController::HeapCapsDeleter::operator()(uint16_t* p) const {
    heap_caps_free(p);
}

esp_err_t DisplayController::start() {
    const size_t frameBytes = static_cast<size_t>(panel_.width()) * panel_.height() * sizeof(uint16_t);
    frame_.reset(static_cast<uint16_t*>(heap_caps_malloc(frameBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)));
    if (!frame_) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(panel_.init(frameBytes), kTag, "panel init");
    frameLock_ = xSemaphoreCreateMutex();
    if (frameLock_ == nullptr) {
        return ESP_ERR_NO_MEM;
    }

    const gpio_config_t button = {
        .pin_bit_mask = 1ULL << tdisplays3::kPinButtonBoot,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&button), kTag, "button");

    render(store_.snapshot());
    panel_.setBacklight(true);

    if (xTaskCreate(&DisplayController::taskEntry, "display", 4096, this, 2, &task_) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void DisplayController::taskEntry(void* context) {
    static_cast<DisplayController*>(context)->run();
}

void DisplayController::run() {
    uint32_t lastVersion = UINT32_MAX;
    int64_t lastSecond = -1;
    for (;;) {
        const SystemSnapshot snapshot = store_.snapshot();
        const uint64_t nowMs = static_cast<uint64_t>(esp_timer_get_time() / 1000);
        bool dirty = handleButton(snapshot, nowMs);
        if (const int requested = requestedPage_.exchange(-1); requested >= 0) {
            page_ = static_cast<Page>(requested);
            autoMeters_ = false;
            dirty = true;
        }
        // MAIN follows the TX state; any other page chosen by the user is left alone.
        if (snapshot.rig.transmitting != wasTransmitting_) {
            wasTransmitting_ = snapshot.rig.transmitting;
            if (wasTransmitting_ && page_ == Page::Main) {
                page_ = Page::Meters;
                autoMeters_ = true;
                dirty = true;
            } else if (!wasTransmitting_ && autoMeters_) {
                autoMeters_ = false;
                page_ = Page::Main;
                dirty = true;
            }
        }
        if (snapshot.version != lastVersion) {
            lastVersion = snapshot.version;
            dirty = true;
        }
        meter_.setTarget(snapshot.rig.connected ? snapshot.rig.signalDbm : std::nullopt, nowMs);
        dirty = meter_.update(nowMs) || dirty;
        const int64_t second = static_cast<int64_t>(nowMs / 1000);
        if (page_ == Page::System && second != lastSecond) {
            dirty = true;
        }
        lastSecond = second;
        if (dirty) {
            render(snapshot);
        }
        vTaskDelay(kLoopPeriod);
    }
}

bool DisplayController::buttonChanged() {
    const bool level = gpio_get_level(static_cast<gpio_num_t>(tdisplays3::kPinButtonBoot)) != 0;
    if (level == buttonLevel_) {
        buttonStable_ = 0;
        return false;
    }
    if (++buttonStable_ < 2) {
        return false;
    }
    buttonStable_ = 0;
    buttonLevel_ = level;
    return true;
}

// Short press: next page on release. Long press on the simulator: TX until the button is released.
bool DisplayController::handleButton(const SystemSnapshot& snapshot, uint64_t nowMs) {
    bool pageChanged = false;
    if (buttonChanged()) {
        if (!buttonLevel_) {
            pressedAtMs_ = nowMs;
            longPress_ = false;
        } else if (!longPress_) {
            page_ = static_cast<Page>((static_cast<int>(page_) + 1) % static_cast<int>(Page::Count));
            autoMeters_ = false;
            pageChanged = true;
        }
    }
    if (!buttonLevel_ && !longPress_ && nowMs - pressedAtMs_ >= kLongPressMs &&
        snapshot.rig.model == RigModel::Simulator) {
        longPress_ = true;
    }
    const bool wantTx = !buttonLevel_ && longPress_;
    if (wantTx != simulatedTx_) {
        RigCommand command;
        command.type = RigCommandType::SimulateTx;
        command.priority = RigCommandPriority::User;
        command.ptt = wantTx;
        if (rigSink_.submit(command)) {
            simulatedTx_ = wantTx;
        }
    }
    return pageChanged;
}

void DisplayController::showPage(int index) {
    if (index >= 0 && index < kPageCount) {
        requestedPage_ = index;
    }
}

esp_err_t DisplayController::visitFrame(FrameVisitor visitor, void* context) {
    if (frameLock_ == nullptr) {
        return ESP_ERR_INVALID_STATE;
    }
    xSemaphoreTake(frameLock_, portMAX_DELAY);
    const esp_err_t err = visitor(frame_.get(), panel_.width(), panel_.height(), context);
    xSemaphoreGive(frameLock_);
    return err;
}

void DisplayController::render(const SystemSnapshot& snapshot) {
    xSemaphoreTake(frameLock_, portMAX_DELAY);
    Canvas canvas(frame_.get(), panel_.width(), panel_.height());
    canvas.fill(0, 0, panel_.width(), panel_.height(), kBackground);
    drawHeader(canvas, snapshot);
    switch (page_) {
        case Page::Main: drawMain(canvas, snapshot); break;
        case Page::Rig: drawRig(canvas, snapshot); break;
        case Page::Meters: drawMeters(canvas, snapshot); break;
        case Page::System: drawSystem(canvas, snapshot); break;
        case Page::Count: break;
    }
    if (panel_.drawBitmap(0, 0, panel_.width(), panel_.height(), frame_.get()) != ESP_OK) {
        ESP_LOGW(kTag, "frame push failed");
    }
    xSemaphoreGive(frameLock_);
}

void DisplayController::drawHeader(Canvas& canvas, const SystemSnapshot& snapshot) {
    canvas.fill(0, 0, panel_.width(), 22, kHeaderBackground);
    canvas.fill(0, 22, panel_.width(), 1, kDivider);
    canvas.text(kFontBody, 8, 2, rigTitle(snapshot.rig), snapshot.rig.connected ? kCyan : kMuted);

    constexpr int kPages = static_cast<int>(Page::Count);
    for (int i = 0; i < kPages; ++i) {
        const bool active = i == static_cast<int>(page_);
        canvas.fillRounded(147 + i * 10, 8, 6, 6, 3, active ? kCyan : kDim);
    }

    // Right to left: battery, external power, Wi-Fi, USB.
    int x = 314;
    const PowerStatus& power = snapshot.power;
    const uint32_t batteryColor = !power.batteryPercent         ? kMuted
                                  : *power.batteryPercent < 15 ? kRed
                                  : *power.batteryPercent < 30 ? kAmber
                                                               : kGreen;
    canvas.fill(x, 9, 2, 5, kMuted);
    x -= 22;
    canvas.fillRounded(x, 5, 22, 13, 2, kMuted);
    canvas.fill(x + 1, 6, 20, 11, kHeaderBackground);
    if (power.batteryPercent) {
        const int level = std::max(1, *power.batteryPercent * 18 / 100);
        canvas.fill(x + 2, 7, level, 9, batteryColor);
        char percent[8];
        std::snprintf(percent, sizeof(percent), "%u%%", static_cast<unsigned>(*power.batteryPercent));
        x = canvas.textRight(kFontSmall, x - 3, 4, percent, kWhite);
    }
    if (power.externalPower) {
        x -= kIconBolt.width + 3;
        canvas.mask(kIconBolt, x, 3, kAmber);
    }

    x -= kIconWifiDot.width + 8;
    const bool wifiUp = snapshot.wifi == WifiStatus::Connected;
    const int rssi = snapshot.wifiRssi.value_or(-127);
    const int bars = !wifiUp ? 0 : rssi >= -55 ? 3 : rssi >= -67 ? 2 : rssi >= -78 ? 1 : 0;
    canvas.mask(kIconWifiDot, x, 4, wifiUp ? kWhite : kRed);
    canvas.mask(kIconWifiArc1, x, 4, bars >= 1 ? kWhite : kDim);
    canvas.mask(kIconWifiArc2, x, 4, bars >= 2 ? kWhite : kDim);
    canvas.mask(kIconWifiArc3, x, 4, bars >= 3 ? kWhite : kDim);

    if (snapshot.usbMode == UsbMode::Device) {
        x -= kIconPc.width + 6;
        canvas.mask(kIconPc, x, 3, kCyan);
    } else {
        x -= kIconUsb.width + 6;
        const bool radio = snapshot.usbMode == UsbMode::Host && snapshot.appState == AppState::RigConnected;
        const bool device = snapshot.usbMode == UsbMode::Host && snapshot.appState != AppState::WaitingUsb;
        canvas.mask(kIconUsb, x, 3, radio ? kGreen : device ? kAmber : kDim);
    }
}

void DisplayController::drawMain(Canvas& canvas, const SystemSnapshot& snapshot) {
    const RigState& rig = snapshot.rig;
    char text[32];

    // Status row: mode, filter, VFO, band, RX/TX.
    int x = badge(canvas, 8, 28, toString(rig.mode), kAmber, kOnBadge) + 8;
    if (rig.filterNumber || rig.filterWidthHz) {
        char width[8] = "";
        if (rig.filterWidthHz) {
            formatFilterWidth(*rig.filterWidthHz, width, sizeof(width));
        }
        std::snprintf(text, sizeof(text), "FIL%u %s", static_cast<unsigned>(rig.filterNumber.value_or(0)), width);
        if (!rig.filterNumber) {
            std::snprintf(text, sizeof(text), "%s", width);
        }
        x = canvas.text(kFontBody, x, 30, text, kMuted) + 9;
    }
    if (rig.activeVfo != RigVfo::Unknown) {
        std::snprintf(text, sizeof(text), "VFO %s", toString(rig.activeVfo));
        canvas.text(kFontBody, x, 30, text, kMuted);
    }
    int right = 312;
    if (rig.connected) {
        const char* state = rig.transmitting ? "TX" : "RX";
        const int width = Canvas::textWidth(kFontBody, state) + 10;
        right -= width;
        badge(canvas, right, 28, state, rig.transmitting ? kRed : kGreen, kOnBadge);
        if (rig.tuner == RigTuner::Tuning) {
            right -= Canvas::textWidth(kFontBody, "TUNE") + 16;
            badge(canvas, right, 28, "TUNE", kViolet, kOnBadge);
        }
        right -= 8;
    }
    if (const char* band = rig.connected ? bandName(rig.frequencyHz) : nullptr) {
        canvas.textRight(kFontBody, right, 30, band, kCyan);
    }

    // Frequency.
    if (rig.connected) {
        formatFrequency(rig.frequencyHz, text, sizeof(text));
    } else {
        std::snprintf(text, sizeof(text), "--.---.---");
    }
    const int frequencyWidth = Canvas::textWidth(kFontFrequency, text);
    canvas.text(kFontFrequency, (panel_.width() - frequencyWidth) / 2, 52, text, rig.connected ? kWhite : kDim);

    // S-meter text.
    if (meter_.valid()) {
        formatSignalUnits(meter_.display(), text, sizeof(text));
        x = canvas.text(kFontLarge, 8, 92, text, kWhite) + 10;
        std::snprintf(text, sizeof(text), "%6.1f dBm", static_cast<double>(*rig.signalDbm));
        canvas.text(kFontBody, x, 95, text, kCyan);
        std::snprintf(text, sizeof(text), "PEAK ");
        formatSignalUnits(*meter_.peak(), text + 5, sizeof(text) - 5);
        canvas.textRight(kFontBody, 312, 95, text, kViolet);
    } else {
        canvas.text(kFontLarge, 8, 92, "S-", kDim);
        canvas.text(kFontBody, 8 + 3 * kFontLarge.advance, 95, "  --.- dBm", kDim);
    }

    // Horizontal S-meter: waterfall segments, ticks, labels, violet peak marker.
    constexpr int kBarY = 118;
    constexpr int kBarHeight = 12;
    const int filledX = meter_.valid() ? dbToBarX(meter_.display() - kMeterMinDbm) : kBarX;
    const auto& segments = barSegments();
    for (int px = 0; px < kBarWidth; ++px) {
        const bool filled = kBarX + px < filledX;
        canvas.fill(kBarX + px, kBarY, 1, kBarHeight, filled ? kSegmentColors[segments[px]] : kTrack);
    }
    for (int db = 0; db <= kMeterSpanDb; ++db) {
        const bool edge = db == 0 || db == kMeterSpanDb;
        if (edge || isMeterGraduation(db)) {
            const int tickX = std::min(dbToBarX(static_cast<float>(db)), kBarX + kBarWidth - 1);
            if (!edge) {
                canvas.fill(tickX, kBarY, 1, kBarHeight, kBackground);
            }
            canvas.fill(tickX, kBarY + kBarHeight + 1, 1, 4, db > 54 ? kAmber : kMuted);
        }
    }
    struct Label {
        int db;
        const char* text;
    };
    constexpr Label kLabels[] = {{0, "0"},    {12, "2"},   {24, "4"},    {36, "6"},   {42, "7"},   {48, "8"},   {54, "9"},
                                 {64, "+10"}, {74, "+20"}, {84, "+30"}, {94, "+40"}, {104, "+50"}, {114, "+60"}};
    // Right to left so each label can be nudged left of its right neighbour instead of overlapping it.
    // +50 and +60 sit with their tick between the digit and the trailing 0, using the right margin.
    int nextLabelX = panel_.width() + 2;
    for (int i = static_cast<int>(std::size(kLabels)) - 1; i >= 0; --i) {
        const Label& label = kLabels[i];
        const int width = Canvas::textWidth(kFontSmall, label.text);
        const int tickX = std::min(dbToBarX(static_cast<float>(label.db)), kBarX + kBarWidth - 1);
        const int preferredX = label.db >= 104 ? tickX - 2 * kFontSmall.advance : tickX - width / 2;
        const int labelX = std::min(preferredX, nextLabelX - width - 2);
        canvas.text(kFontSmall, labelX, kBarY + kBarHeight + 5, label.text, label.db > 54 ? kAmber : kWhite);
        nextLabelX = labelX;
    }
    if (const auto peak = meter_.peak()) {
        const int peakX = dbToBarX(*peak - kMeterMinDbm);
        canvas.fill(std::min(peakX, kBarX + kBarWidth - 3), kBarY - 2, 3, kBarHeight + 4, kViolet);
    }

    // Footer: TCI status and IP.
    canvas.fill(0, 151, panel_.width(), 1, kDivider);
    x = canvas.text(kFontBody, 8, 153, "TCI ", kMuted);
    const bool online = tciOnline(snapshot.tci);
    x = canvas.text(kFontBody, x, 153, online ? "ONLINE" : "OFFLINE", online ? kGreen : kRed);
    if (snapshot.tciClients > 0) {
        std::snprintf(text, sizeof(text), " %u client%s", static_cast<unsigned>(snapshot.tciClients),
                      snapshot.tciClients > 1 ? "s" : "");
        canvas.text(kFontBody, x, 153, text, kMuted);
    }
    canvas.textRight(kFontBody, 312, 153, snapshot.ipv4[0] != '\0' ? snapshot.ipv4.data() : "no IP", kMuted);
}

void DisplayController::drawRig(Canvas& canvas, const SystemSnapshot& snapshot) {
    const RigState& rig = snapshot.rig;
    char text[32];
    constexpr int kLeft = 8;
    constexpr int kRight = 166;
    constexpr int kValue = 48;
    constexpr int kRow = 22;
    constexpr int kTop = 30;

    labelValue(canvas, kLeft, kLeft + kValue, kTop, "MODEL", rig.connected ? toString(rig.model) : "-");
    if (rig.transceiverId) {
        std::snprintf(text, sizeof(text), "%02Xh", static_cast<unsigned>(*rig.transceiverId));
    } else {
        std::snprintf(text, sizeof(text), "-");
    }
    labelValue(canvas, kLeft, kLeft + kValue, kTop + kRow, "ID", text);
    labelValue(canvas, kLeft, kLeft + kValue, kTop + 2 * kRow, "VFO", toString(rig.activeVfo));
    if (rig.connected) {
        formatFrequency(rig.frequencyHz, text, sizeof(text));
    } else {
        std::snprintf(text, sizeof(text), "-");
    }
    labelValue(canvas, kLeft, kLeft + kValue, kTop + 3 * kRow, "FREQ", text);
    labelValue(canvas, kLeft, kLeft + kValue, kTop + 4 * kRow, "MODE", toString(rig.mode), kAmber);
    if (rig.filterWidthHz) {
        char width[8];
        formatFilterWidth(*rig.filterWidthHz, width, sizeof(width));
        std::snprintf(text, sizeof(text), "FIL%u %s", static_cast<unsigned>(rig.filterNumber.value_or(0)), width);
    } else if (rig.filterNumber) {
        std::snprintf(text, sizeof(text), "FIL%u", static_cast<unsigned>(*rig.filterNumber));
    } else {
        std::snprintf(text, sizeof(text), "-");
    }
    labelValue(canvas, kLeft, kLeft + kValue, kTop + 5 * kRow, "FILTER", text);

    if (rig.connected) {
        labelValue(canvas, kRight, kRight + kValue, kTop, "STATE", rig.transmitting ? "TX" : "RX",
                   rig.transmitting ? kRed : kGreen);
    } else {
        labelValue(canvas, kRight, kRight + kValue, kTop, "STATE", "-");
    }
    labelValue(canvas, kRight, kRight + kValue, kTop + kRow, "TUNER", rig.tuner ? toString(*rig.tuner) : "-",
               rig.tuner == RigTuner::Tuning ? kViolet : kWhite);
    labelValue(canvas, kRight, kRight + kValue, kTop + 2 * kRow, "SQL",
               !rig.squelchOpen ? "-" : *rig.squelchOpen ? "OPEN" : "CLOSED", rig.squelchOpen == true ? kGreen : kWhite);
    if (rig.rfPowerPercent) {
        std::snprintf(text, sizeof(text), "%.0f%%", static_cast<double>(*rig.rfPowerPercent));
    } else {
        std::snprintf(text, sizeof(text), "-");
    }
    labelValue(canvas, kRight, kRight + kValue, kTop + 3 * kRow, "RF PWR", text);
    labelValue(canvas, kRight, kRight + kValue, kTop + 4 * kRow, "SPLIT", rig.connected ? (rig.split ? "ON" : "OFF") : "-");
    labelValue(canvas, kRight, kRight + kValue, kTop + 5 * kRow, "LINK", rig.connected ? "ONLINE" : "OFFLINE",
               rig.connected ? kGreen : kRed);
}

void DisplayController::drawMeters(Canvas& canvas, const SystemSnapshot& snapshot) {
    const RigState& rig = snapshot.rig;
    const bool tx = rig.connected && rig.transmitting;
    char text[16];
    constexpr int kTop = 30;
    constexpr int kRow = 24;

    const auto show = [&](std::optional<float> value) { return rig.connected ? value : std::nullopt; };

    std::optional<float> po = show(rig.txPowerWatts);
    std::snprintf(text, sizeof(text), po ? "%.0f W" : "- W", po ? static_cast<double>(*po) : 0.0);
    meterRow(canvas, kTop, "Po", po ? std::optional<float>(*po / 100.0F) : std::nullopt, text, tx ? kCyan : kDim);

    std::optional<float> swr = show(rig.swr);
    std::snprintf(text, sizeof(text), swr ? "%.1f" : "-", swr ? static_cast<double>(*swr) : 0.0);
    const uint32_t swrColor = !tx ? kDim : !swr || *swr <= 1.5F ? kGreen : *swr <= 2.5F ? kAmber : kRed;
    meterRow(canvas, kTop + kRow, "SWR", swr ? std::optional<float>((*swr - 1.0F) / 4.0F) : std::nullopt, text,
             swrColor);

    std::optional<float> alc = show(rig.alc);
    std::snprintf(text, sizeof(text), alc ? "%.0f%%" : "-", alc ? static_cast<double>(*alc * 100.0F) : 0.0);
    meterRow(canvas, kTop + 2 * kRow, "ALC", alc, text, !tx ? kDim : alc && *alc > 1.0F ? kRed : kAmber);

    std::optional<float> comp = show(rig.compressionDb);
    std::snprintf(text, sizeof(text), comp ? "%.0f dB" : "- dB", comp ? static_cast<double>(*comp) : 0.0);
    meterRow(canvas, kTop + 3 * kRow, "COMP", comp ? std::optional<float>(*comp / 30.0F) : std::nullopt, text,
             tx ? kViolet : kDim);

    std::optional<float> id = show(rig.drainCurrentA);
    std::snprintf(text, sizeof(text), id ? "%.1f A" : "- A", id ? static_cast<double>(*id) : 0.0);
    meterRow(canvas, kTop + 4 * kRow, "Id", id ? std::optional<float>(*id / 25.0F) : std::nullopt, text,
             tx ? kCyan : kDim);

    canvas.fill(0, 151, panel_.width(), 1, kDivider);
    if (tx) {
        canvas.text(kFontBody, 8, 153, "TRANSMITTING", kRed);
    } else {
        canvas.text(kFontBody, 8, 153, rig.connected ? "RX - TX meters live during TX" : "no radio", kMuted);
    }
}

void DisplayController::drawSystem(Canvas& canvas, const SystemSnapshot& snapshot) {
    char text[48];
    constexpr int kValue = 64;
    constexpr int kRow = 20;
    int y = 28;

    if (snapshot.wifiRssi) {
        std::snprintf(text, sizeof(text), "%s %d dBm", snapshot.ssid.data(), static_cast<int>(*snapshot.wifiRssi));
    } else {
        std::snprintf(text, sizeof(text), "%s %s", snapshot.ssid.data(), toString(snapshot.wifi));
    }
    labelValue(canvas, 8, kValue, y, "WIFI", text, snapshot.wifi == WifiStatus::Connected ? kWhite : kRed);
    labelValue(canvas, 8, kValue, y += kRow, "IP", snapshot.ipv4[0] != '\0' ? snapshot.ipv4.data() : "-");

    const bool online = tciOnline(snapshot.tci);
    std::snprintf(text, sizeof(text), "%s  %u client%s", online ? "ONLINE" : "OFFLINE",
                  static_cast<unsigned>(snapshot.tciClients), snapshot.tciClients == 1 ? "" : "s");
    labelValue(canvas, 8, kValue, y += kRow, "TCI", text, online ? kGreen : kRed);

    switch (snapshot.usbMode) {
        case UsbMode::Device: std::snprintf(text, sizeof(text), "PC (console)"); break;
        case UsbMode::Host:
            if (snapshot.usbVid != 0) {
                std::snprintf(text, sizeof(text), "HOST %04X:%04X", snapshot.usbVid, snapshot.usbPid);
            } else {
                std::snprintf(text, sizeof(text), "HOST (no device)");
            }
            break;
        case UsbMode::Unknown: std::snprintf(text, sizeof(text), "-"); break;
    }
    labelValue(canvas, 8, kValue, y += kRow, "USB", text);
    labelValue(canvas, 8, kValue, y += kRow, "STATE", toString(snapshot.appState));

    const PowerStatus& power = snapshot.power;
    int length = 0;
    if (power.batteryVolts) {
        length = std::snprintf(text, sizeof(text), "%.2f V ", static_cast<double>(*power.batteryVolts));
    }
    if (power.batteryPercent) {
        length += std::snprintf(text + length, sizeof(text) - length, "%u%% ",
                                static_cast<unsigned>(*power.batteryPercent));
    }
    std::snprintf(text + length, sizeof(text) - length, "%s", power.externalPower ? "EXT" : length == 0 ? "-" : "");
    labelValue(canvas, 8, kValue, y += kRow, "POWER", text);

    char uptime[16];
    formatUptime(static_cast<uint64_t>(esp_timer_get_time() / 1000), uptime, sizeof(uptime));
    std::snprintf(text, sizeof(text), "v%s  up %s  %uk free", kFirmwareVersion, uptime,
                  static_cast<unsigned>(esp_get_free_heap_size() / 1024));
    labelValue(canvas, 8, kValue, y += kRow, "FW", text, kMuted);
}

}  // namespace ets
