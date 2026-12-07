#include "display/DisplayController.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include <esp_check.h>
#include <esp_heap_caps.h>
#include <esp_log.h>

#include "display/Font8x8.hpp"

namespace ets {

namespace {

constexpr const char* kTag = "display";
constexpr int kMaxScale = 3;
constexpr int kBandHeight = kFontGlyphSize * kMaxScale;
constexpr TickType_t kRefreshPeriod = pdMS_TO_TICKS(20);

// Panel expects big-endian RGB565 on the 8-bit bus.
constexpr uint16_t panelColor(uint16_t rgb565) {
    return static_cast<uint16_t>((rgb565 >> 8) | (rgb565 << 8));
}

constexpr uint16_t kBackground = panelColor(0x0000);
constexpr uint16_t kTitleColor = panelColor(0x07FF);
constexpr uint16_t kTextColor = panelColor(0xFFFF);
constexpr uint16_t kDimColor = panelColor(0xC618);
constexpr uint16_t kFrequencyColor = panelColor(0xFFE0);
constexpr uint16_t kTxColor = panelColor(0xF800);
constexpr uint16_t kRxColor = panelColor(0x07E0);
constexpr uint16_t kBarEmpty = panelColor(0x2104);
constexpr uint16_t kBarLow = panelColor(0x07E0);
constexpr uint16_t kBarHigh = panelColor(0xF800);
constexpr uint16_t kBarTick = panelColor(0x0000);

constexpr int kTitleY = 0;
constexpr int kInfoY = 18;
constexpr int kUsbY = 28;
constexpr int kWifiY = 38;
constexpr int kTciY = 48;
constexpr int kFrequencyY = 60;
constexpr int kModeY = 88;
constexpr int kSMeterTextY = 108;
constexpr int kBarY = 120;
constexpr int kBarHeight = 18;
constexpr int kScaleY = 142;
constexpr int kBarX = 8;
constexpr int kBarWidth = 304;

int barPixels(float dbm) {
    return static_cast<int>(std::lround(sMeterFraction(dbm) * kBarWidth));
}

struct ScaleMark {
    float dbm;
    const char* label;
};

constexpr ScaleMark kScaleMarks[] = {
    {kS9Dbm - 8 * kDbPerSUnit, "1"}, {kS9Dbm - 6 * kDbPerSUnit, "3"}, {kS9Dbm - 4 * kDbPerSUnit, "5"},
    {kS9Dbm - 2 * kDbPerSUnit, "7"}, {kS9Dbm, "9"},                   {kS9Dbm + 20, "+20"},
    {kS9Dbm + 40, "+40"},            {kS9Dbm + 60, "+60"},
};

}  // namespace

void DisplayController::HeapCapsDeleter::operator()(uint16_t* p) const {
    heap_caps_free(p);
}

esp_err_t DisplayController::start() {
    const int width = panel_.width();
    const size_t bandBytes = static_cast<size_t>(width) * kBandHeight * sizeof(uint16_t);
    band_.reset(static_cast<uint16_t*>(heap_caps_malloc(bandBytes, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)));
    if (!band_) {
        return ESP_ERR_NO_MEM;
    }
    ESP_RETURN_ON_ERROR(panel_.init(bandBytes), kTag, "panel init");
    ESP_RETURN_ON_ERROR(clear(), kTag, "clear");
    ESP_RETURN_ON_ERROR(drawSMeterScale(), kTag, "scale");
    panel_.setBacklight(true);

    render(buildStatusPage(store_.snapshot()), true);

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
    for (;;) {
        const SystemSnapshot snapshot = store_.snapshot();
        if (snapshot.version != lastVersion) {
            lastVersion = snapshot.version;
            render(buildStatusPage(snapshot), false);
        }
        vTaskDelay(kRefreshPeriod);
    }
}

void DisplayController::render(const StatusPage& page, bool force) {
    renderLine(page.title, shown_.title, kTitleY, 2, kTitleColor, force);
    renderLine(page.info, shown_.info, kInfoY, 1, kDimColor, force);
    renderLine(page.usb, shown_.usb, kUsbY, 1, kTextColor, force);
    renderLine(page.wifi, shown_.wifi, kWifiY, 1, kTextColor, force);
    renderLine(page.tci, shown_.tci, kTciY, 1, kTextColor, force);
    renderLine(page.frequency, shown_.frequency, kFrequencyY, 3, kFrequencyColor, force);
    renderLine(page.modeTx, shown_.modeTx, kModeY, 2, page.transmitting ? kTxColor : kRxColor,
               force || page.transmitting != shown_.transmitting);
    shown_.transmitting = page.transmitting;
    renderLine(page.sMeter, shown_.sMeter, kSMeterTextY, 1, kTextColor, force);

    const int barPx = page.signalDbm.has_value() ? barPixels(*page.signalDbm) : 0;
    if ((force || barPx != shownBarPx_) && drawSMeterBar(barPx) == ESP_OK) {
        shownBarPx_ = barPx;
    }
}

void DisplayController::renderLine(const StatusLine& line, StatusLine& shown, int y, int scale, uint16_t color,
                                   bool force) {
    if (!force && std::strcmp(line.data(), shown.data()) == 0) {
        return;
    }
    if (drawLine(y, line.data(), scale, color) != ESP_OK) {
        ESP_LOGW(kTag, "draw line at y=%d failed", y);
        return;
    }
    shown = line;
}

esp_err_t DisplayController::drawLine(int y, const char* text, int scale, uint16_t color) {
    const int width = panel_.width();
    const int height = kFontGlyphSize * scale;
    uint16_t* band = band_.get();
    std::fill(band, band + width * height, kBackground);

    const int cellWidth = kFontGlyphSize * scale;
    for (int column = 0; text[column] != '\0' && (column + 1) * cellWidth <= width; ++column) {
        const uint8_t* glyph = fontGlyph(text[column]);
        for (int row = 0; row < kFontGlyphSize; ++row) {
            for (int bit = 0; bit < kFontGlyphSize; ++bit) {
                if ((glyph[row] >> bit) & 1U) {
                    for (int dy = 0; dy < scale; ++dy) {
                        uint16_t* dst = band + (row * scale + dy) * width + column * cellWidth + bit * scale;
                        std::fill(dst, dst + scale, color);
                    }
                }
            }
        }
    }
    return panel_.drawBitmap(0, y, width, y + height, band);
}

esp_err_t DisplayController::drawSMeterBar(int filledPx) {
    const int width = panel_.width();
    const int s9Px = static_cast<int>(std::lround(kSMeterS9Fraction * kBarWidth));
    uint16_t* band = band_.get();
    std::fill(band, band + width * kBarHeight, kBackground);
    for (int row = 0; row < kBarHeight; ++row) {
        uint16_t* line = band + row * width + kBarX;
        for (int x = 0; x < kBarWidth; ++x) {
            line[x] = x < filledPx ? (x < s9Px ? kBarLow : kBarHigh) : kBarEmpty;
        }
    }
    for (const ScaleMark& mark : kScaleMarks) {
        const int x = kBarX + std::min(barPixels(mark.dbm), kBarWidth - 1);
        for (int row = 0; row < kBarHeight; ++row) {
            band[row * width + x] = kBarTick;
        }
    }
    return panel_.drawBitmap(0, kBarY, width, kBarY + kBarHeight, band);
}

esp_err_t DisplayController::drawSMeterScale() {
    StatusLine line{};
    const int columns = static_cast<int>(line.size()) - 1;
    std::fill(line.begin(), line.end() - 1, ' ');
    for (const ScaleMark& mark : kScaleMarks) {
        const int x = kBarX + barPixels(mark.dbm);
        const int length = static_cast<int>(std::strlen(mark.label));
        const int start = std::clamp(x / kFontGlyphSize - length / 2, 0, columns - length);
        std::memcpy(line.data() + start, mark.label, static_cast<size_t>(length));
    }
    return drawLine(kScaleY, line.data(), 1, kDimColor);
}

esp_err_t DisplayController::clear() {
    const int width = panel_.width();
    std::fill(band_.get(), band_.get() + width * kBandHeight, kBackground);
    for (int y = 0; y < panel_.height(); y += kBandHeight) {
        const int bottom = std::min(y + kBandHeight, panel_.height());
        ESP_RETURN_ON_ERROR(panel_.drawBitmap(0, y, width, bottom, band_.get()), kTag, "clear band");
    }
    return ESP_OK;
}

}  // namespace ets
