#pragma once

#include <cstdint>

// LILYGO T-Display-S3 values, copied from the official LILYGO repository
// (examples/factory/pin_config.h). See THIRD_PARTY_NOTICES.
namespace ets::tdisplays3 {

inline constexpr int kPinPowerOn = 15;
inline constexpr int kPinLcdBacklight = 38;
inline constexpr int kPinLcdD0 = 39;
inline constexpr int kPinLcdD1 = 40;
inline constexpr int kPinLcdD2 = 41;
inline constexpr int kPinLcdD3 = 42;
inline constexpr int kPinLcdD4 = 45;
inline constexpr int kPinLcdD5 = 46;
inline constexpr int kPinLcdD6 = 47;
inline constexpr int kPinLcdD7 = 48;
inline constexpr int kPinLcdReset = 5;
inline constexpr int kPinLcdCs = 6;
inline constexpr int kPinLcdDc = 7;
inline constexpr int kPinLcdWr = 8;
inline constexpr int kPinLcdRd = 9;
inline constexpr int kPinButtonBoot = 0;  // BUTTON_1, also the BOOT strapping pin
inline constexpr int kPinButtonKey = 14;  // BUTTON_2
inline constexpr int kPinBatteryVolt = 4;  // BAT_VOLT, behind a 1:2 divider (factory example)

inline constexpr int kLcdHorizontalRes = 320;
inline constexpr int kLcdVerticalRes = 170;
inline constexpr uint32_t kLcdPixelClockHz = 16 * 1000 * 1000;
inline constexpr int kLcdGapX = 0;
inline constexpr int kLcdGapY = 35;

}  // namespace ets::tdisplays3
