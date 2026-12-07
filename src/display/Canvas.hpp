#pragma once

#include <cstdint>

#include "display/Assets.hpp"

namespace ets {

// 0xRRGGBB -> RGB565.
constexpr uint16_t rgb565(uint32_t rgb) {
    return static_cast<uint16_t>(((rgb >> 8) & 0xF800U) | ((rgb >> 5) & 0x07E0U) | ((rgb >> 3) & 0x001FU));
}

// Software renderer on a full RGB565 frame stored byte-swapped, as the ST7789 8-bit bus expects.
class Canvas {
public:
    Canvas(uint16_t* pixels, int width, int height) : pixels_(pixels), width_(width), height_(height) {}

    void fill(int x, int y, int w, int h, uint32_t rgb);
    void fillRounded(int x, int y, int w, int h, int radius, uint32_t rgb);
    // Draws text with a transparent background and returns the x after the last glyph.
    int text(const Font& font, int x, int y, const char* text, uint32_t rgb);
    int textRight(const Font& font, int right, int y, const char* text, uint32_t rgb);
    void mask(const IconMask& icon, int x, int y, uint32_t rgb);

    static int textWidth(const Font& font, const char* text);

private:
    void blend(int x, int y, uint16_t color, uint8_t alpha);

    uint16_t* pixels_;
    int width_;
    int height_;
};

}  // namespace ets
