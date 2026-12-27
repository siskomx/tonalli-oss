// SPDX-License-Identifier: GPL-3.0-or-later
// E32R40T pins, from https://www.lcdwiki.com/4.0inch_ESP32-32E_Display
#pragma once
#include <LovyanGFX.hpp>

class Display : public lgfx::LGFX_Device {
    lgfx::Panel_ST7796 panel_;
    lgfx::Bus_SPI bus_;
    lgfx::Light_PWM light_;
    lgfx::Touch_XPT2046 touch_;
public:
    Display() {
        { auto c = bus_.config(); c.spi_host = SPI2_HOST; c.freq_write = 40000000; c.freq_read = 16000000;
          c.pin_sclk = 14; c.pin_mosi = 13; c.pin_miso = 12; c.pin_dc = 2; bus_.config(c); panel_.setBus(&bus_); }
        { auto c = panel_.config(); c.pin_cs = 15; c.pin_rst = -1; c.pin_busy = -1; c.panel_width = 320; c.panel_height = 480;
          c.memory_width = 320; c.memory_height = 480; c.bus_shared = true; panel_.config(c); }
        { auto c = light_.config(); c.pin_bl = 27; c.pwm_channel = 7; light_.config(c); panel_.setLight(&light_); }
        { auto c = touch_.config(); c.spi_host = SPI2_HOST; c.pin_sclk = 14; c.pin_mosi = 13; c.pin_miso = 12; c.pin_cs = 33; c.pin_int = 36;
          c.x_min = 300; c.x_max = 3900; c.y_min = 300; c.y_max = 3900; c.bus_shared = true; touch_.config(c); panel_.setTouch(&touch_); }
        setPanel(&panel_);
    }
};
