#include "display/Canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace ets {

namespace {

constexpr uint16_t swapBytes(uint16_t value) {
    return static_cast<uint16_t>((value >> 8) | (value << 8));
}

}  // namespace

void Canvas::fill(int x, int y, int w, int h, uint32_t rgb) {
    const int x0 = std::max(x, 0);
    const int y0 = std::max(y, 0);
    const int x1 = std::min(x + w, width_);
    const int y1 = std::min(y + h, height_);
    const uint16_t color = swapBytes(rgb565(rgb));
    for (int row = y0; row < y1; ++row) {
        std::fill(pixels_ + row * width_ + x0, pixels_ + row * width_ + x1, color);
    }
}

void Canvas::fillRounded(int x, int y, int w, int h, int radius, uint32_t rgb) {
    radius = std::min({radius, w / 2, h / 2});
    for (int row = 0; row < h; ++row) {
        int inset = 0;
        const int edge = std::min(row, h - 1 - row);
        if (edge < radius) {
            const float dy = static_cast<float>(radius - edge) - 0.5F;
            inset = radius - static_cast<int>(std::lround(std::sqrt(static_cast<float>(radius * radius) - dy * dy)));
        }
        fill(x + inset, y + row, w - 2 * inset, 1, rgb);
    }
}

int Canvas::textWidth(const Font& font, const char* text) {
    return static_cast<int>(std::strlen(text)) * font.advance;
}

int Canvas::text(const Font& font, int x, int y, const char* text, uint32_t rgb) {
    const uint16_t color = rgb565(rgb);
    const size_t cell = static_cast<size_t>(font.width) * font.height;
    for (const char* c = text; *c != '\0'; ++c, x += font.advance) {
        if (*c < font.first || *c > font.last) {
            continue;
        }
        const uint8_t* glyph = font.pixels + static_cast<size_t>(*c - font.first) * cell;
        for (int row = 0; row < font.height; ++row) {
            for (int column = 0; column < font.width; ++column) {
                blend(x + column, y + row, color, glyph[row * font.width + column]);
            }
        }
    }
    return x;
}

int Canvas::textRight(const Font& font, int right, int y, const char* text, uint32_t rgb) {
    const int x = right - textWidth(font, text);
    this->text(font, x, y, text, rgb);
    return x;
}

void Canvas::mask(const IconMask& icon, int x, int y, uint32_t rgb) {
    const uint16_t color = rgb565(rgb);
    for (int row = 0; row < icon.height; ++row) {
        for (int column = 0; column < icon.width; ++column) {
            blend(x + column, y + row, color, icon.alpha[row * icon.width + column]);
        }
    }
}

void Canvas::blend(int x, int y, uint16_t color, uint8_t alpha) {
    if (alpha == 0 || x < 0 || y < 0 || x >= width_ || y >= height_) {
        return;
    }
    uint16_t& pixel = pixels_[y * width_ + x];
    if (alpha == 255) {
        pixel = swapBytes(color);
        return;
    }
    const uint16_t dst = swapBytes(pixel);
    const auto mix = [alpha](unsigned src, unsigned under) { return (src * alpha + under * (255U - alpha)) / 255U; };
    const unsigned r = mix(color >> 11, dst >> 11);
    const unsigned g = mix((color >> 5) & 0x3FU, (dst >> 5) & 0x3FU);
    const unsigned b = mix(color & 0x1FU, dst & 0x1FU);
    pixel = swapBytes(static_cast<uint16_t>((r << 11) | (g << 5) | b));
}

}  // namespace ets
