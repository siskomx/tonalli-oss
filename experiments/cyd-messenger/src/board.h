// SPDX-License-Identifier: GPL-3.0-or-later
// What differs between the boards. Pins: E32R40T, https://www.lcdwiki.com/4.0inch_ESP32-32E_Display
// NM-CYD-C5, https://github.com/RockBase-lab/NM-CYD-C5
#pragma once
#include <sdkconfig.h>

namespace board {
#if CONFIG_IDF_TARGET_ESP32C5
constexpr bool kSmall = true;
constexpr int kWide = 240, kHigh = 320, kKeyboard = 165;
constexpr int kClock = 6, kDataOut = 7, kDataIn = 2, kScreenCs = 23, kScreenDc = 24, kLight = 25, kLightChannel = 0, kTouchCs = 1, kTouchInt = -1;
constexpr int kScreenHz = 20000000;  // what the maker uses
constexpr int kBoot = 28, kColorLight = 27;
#else
constexpr bool kSmall = false;
constexpr int kWide = 320, kHigh = 480, kKeyboard = 230;
constexpr int kClock = 14, kDataOut = 13, kDataIn = 12, kScreenCs = 15, kScreenDc = 2, kLight = 27, kLightChannel = 7, kTouchCs = 33, kTouchInt = 36;
constexpr int kScreenHz = 40000000;
constexpr int kBoot = 0;
#endif
}  // namespace board
