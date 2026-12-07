#pragma once

#include <cstdint>

namespace ets {

// 8x8 glyphs for U+0020..U+007E. Row-wise, LSB = leftmost pixel.
inline constexpr char kFontFirstChar = 0x20;
inline constexpr char kFontLastChar = 0x7E;
inline constexpr int kFontGlyphSize = 8;

const uint8_t* fontGlyph(char c);

}  // namespace ets
