// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <LovyanGFX.hpp>
#include "board.h"

class Display : public lgfx::LGFX_Device {
#if CONFIG_IDF_TARGET_ESP32C5
    lgfx::Panel_ST7789 panel_;
#else
    lgfx::Panel_ST7796 panel_;
#endif
    lgfx::Bus_SPI bus_;
    lgfx::Light_PWM light_;
    lgfx::Touch_XPT2046 touch_;
public:
    Display() {
        using namespace board;
        { auto c = bus_.config(); c.spi_host = SPI2_HOST; c.freq_write = kScreenHz; c.freq_read = 16000000;
          c.pin_sclk = kClock; c.pin_mosi = kDataOut; c.pin_miso = kDataIn; c.pin_dc = kScreenDc; bus_.config(c); panel_.setBus(&bus_); }
        { auto c = panel_.config(); c.pin_cs = kScreenCs; c.pin_rst = -1; c.pin_busy = -1; c.panel_width = kWide; c.panel_height = kHigh;
          c.memory_width = kWide; c.memory_height = kHigh; c.bus_shared = true; panel_.config(c); }
        { auto c = light_.config(); c.pin_bl = kLight; c.pwm_channel = kLightChannel; light_.config(c); panel_.setLight(&light_); }
        { auto c = touch_.config(); c.spi_host = SPI2_HOST; c.pin_sclk = kClock; c.pin_mosi = kDataOut; c.pin_miso = kDataIn; c.pin_cs = kTouchCs; c.pin_int = kTouchInt;
          c.x_min = 300; c.x_max = 3900; c.y_min = 300; c.y_max = 3900; c.bus_shared = true; touch_.config(c); panel_.setTouch(&touch_); }
        setPanel(&panel_);
    }
};
