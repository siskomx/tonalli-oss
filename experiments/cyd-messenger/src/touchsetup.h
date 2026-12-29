// SPDX-License-Identifier: GPL-3.0-or-later
// First-run touch setup: four numbered targets one at a time, then a test that shows each point's
// coordinates, where the touch landed and how far off it was. In both languages, because none is chosen yet
// (and without accents, which this built-in font lacks).
#pragma once
#include <Arduino.h>
#include "display.h"

namespace touchsetup {
using namespace board;
constexpr int kInset = 45, kGood = 12;  // pixels

inline void line(Display& d, const char* text, int y, uint32_t color = TFT_BLACK, bool big = false) {
    if (kSmall && !big) d.setFont(&fonts::Font2); else d.setFont(!big ? &fonts::FreeSans9pt7b : kSmall ? &fonts::FreeSansBold9pt7b : &fonts::FreeSansBold12pt7b);
    d.setTextDatum(textdatum_t::middle_center); d.setTextColor(color, TFT_WHITE); d.drawString(text, kWide / 2, y);
}
inline void target(Display& d, int x, int y, uint32_t color) {
    d.drawCircle(x, y, 22, color); d.drawCircle(x, y, 21, color); d.fillCircle(x, y, 5, color);
    d.drawFastHLine(x - 32, y, 65, color); d.drawFastVLine(x, y - 32, 65, color);
}
inline void waitRelease(Display& d) { uint16_t x, y; for (int clear = 0; clear < 8; delay(10)) clear = d.getTouchRaw(&x, &y) ? 0 : clear + 1; }

// A steady press of about half a second; the ring fills while it is read. A sliding finger starts over.
inline void readPoint(Display& d, int px, int py, int32_t& rawX, int32_t& rawY) {
    constexpr int kSamples = 24, kDrift = 120;
    int n = 0; int32_t sx = 0, sy = 0;
    while (n < kSamples) {
        uint16_t x, y; delay(18);
        if (!d.getTouchRaw(&x, &y) || (n && (abs(x - sx / n) > kDrift || abs(y - sy / n) > kDrift))) {
            if (n) d.fillArc(px, py, 27, 31, 0, 360, TFT_WHITE), target(d, px, py, TFT_RED);
            n = 0; sx = sy = 0; continue;
        }
        sx += x; sy += y; n++;
        d.fillArc(px, py, 27, 31, 270, 270 + 360 * n / kSamples, TFT_DARKGREEN);
    }
    rawX = sx / n; rawY = sy / n;
}

// Returns true when accepted, false to start again.
inline bool test(Display& d) {
    constexpr int top = kSmall ? 82 : 130, bottom = kSmall ? 200 : 330, note = kSmall ? 258 : 400, buttons = kSmall ? 278 : 420, tall = kSmall ? 36 : 50, half = kWide / 2;
    const int points[5][2] = {{45, top}, {kWide - 45, top}, {half, (top + bottom) / 2}, {45, bottom}, {kWide - 45, bottom}};
    d.fillScreen(TFT_WHITE);
    line(d, "Test: touch each point", kSmall ? 14 : 22, TFT_BLACK, true);
    line(d, "Prueba: toca cada punto", kSmall ? 34 : 48, TFT_BLACK, true);
    char s[48]; bool good[5] = {};
    auto draw = [&](int i) {
        target(d, points[i][0], points[i][1], good[i] ? TFT_DARKGREEN : TFT_BLUE);
        snprintf(s, sizeof s, "x %d  y %d", points[i][0], points[i][1]);
        d.setFont(&fonts::Font2); d.setTextDatum(textdatum_t::middle_center); d.setTextColor(TFT_BLACK, TFT_WHITE); d.drawString(s, points[i][0], points[i][1] + (kSmall ? 40 : 42));
    };
    for (int i = 0; i < 5; i++) draw(i);
    d.fillRoundRect(10, buttons, half - 15, tall, 8, TFT_LIGHTGREY); d.fillRoundRect(half + 5, buttons, half - 15, tall, 8, TFT_DARKGREEN);
    if (kSmall) d.setFont(&fonts::Font2); else d.setFont(&fonts::FreeSans9pt7b); d.setTextDatum(textdatum_t::middle_center);
    d.setTextColor(TFT_BLACK); d.drawString("Again / Repetir", half / 2 + 2, buttons + tall / 2);
    d.setTextColor(TFT_WHITE); d.drawString("OK / Listo", half + half / 2 - 3, buttons + tall / 2);
    waitRelease(d);
    for (;; delay(15)) {
        if (!digitalRead(kBoot)) { while (!digitalRead(kBoot)) delay(10); return false; }  // BOOT button, if touch is unusable
        uint16_t x, y; if (!d.getTouch(&x, &y)) continue;
        delay(40); if (!d.getTouch(&x, &y)) continue;  // the first contact is noisy
        if (y >= buttons - 5) { waitRelease(d); return x >= half; }
        int best = 0; float off = 1e9f;
        for (int i = 0; i < 5; i++) { float e = hypotf(float(x) - points[i][0], float(y) - points[i][1]); if (e < off) { off = e; best = i; } }
        d.fillCircle(x, y, 3, TFT_RED);
        snprintf(s, sizeof s, "Touched x %d  y %d", int(x), int(y));
        d.fillRect(0, note - 8, kWide, 24, TFT_WHITE); d.setFont(&fonts::Font2); d.setTextDatum(textdatum_t::middle_center);
        if (off < 45) {
            good[best] = off <= kGood; draw(best); d.fillCircle(x, y, 3, TFT_RED);
            d.setTextColor(good[best] ? TFT_DARKGREEN : TFT_RED, TFT_WHITE); d.setFont(&fonts::Font2);
            snprintf(s, sizeof s, kSmall ? "x %d y %d, %d px: %s" : "Touched x %d y %d - %d px off: %s", int(x), int(y), int(off + 0.5f), good[best] ? "GOOD / BIEN" : "FAR / LEJOS");
        } else d.setTextColor(TFT_BLACK, TFT_WHITE);
        d.drawString(s, half, note);
        waitRelease(d);
    }
}

// Fills `out` in the library's order: raw touch at top-left, bottom-left, top-right, bottom-right.
inline void run(Display& d, uint16_t out[8]) {
    const int spots[4][2] = {{kInset, kInset}, {kInset, kHigh - 1 - kInset}, {kWide - 1 - kInset, kInset}, {kWide - 1 - kInset, kHigh - 1 - kInset}};
    pinMode(kBoot, INPUT_PULLUP); d.setRotation(0);
    auto row = [](int big, int small) { return kSmall ? small : big; };
    do {
        int32_t raw[4][2];
        for (int i = 0; i < 4; i++) {
            d.fillScreen(TFT_WHITE);
            char s[24]; snprintf(s, sizeof s, "%d / 4", i + 1);
            line(d, s, row(160, 94), TFT_RED, true);
            line(d, "Press and hold the red dot", row(200, 116), TFT_BLACK, true); line(d, "until the ring turns green", row(226, 134));
            line(d, "Manten presionado el", row(272, 158), TFT_BLACK, true); line(d, "punto rojo", row(298, 176), TFT_BLACK, true); line(d, "hasta que el aro sea verde", row(324, 194));
            target(d, spots[i][0], spots[i][1], TFT_RED);
            waitRelease(d); readPoint(d, spots[i][0], spots[i][1], raw[i][0], raw[i][1]);
            target(d, spots[i][0], spots[i][1], TFT_DARKGREEN); line(d, "OK! Lift / Suelta", row(370, 224), TFT_DARKGREEN, true);
            waitRelease(d);
        }
        // The targets are inside the edges, where fingers reach; extend the readings to the true corners.
        const float u = float(kInset) / (kWide - 1 - 2 * kInset), v = float(kInset) / (kHigh - 1 - 2 * kInset);
        for (int corner = 0; corner < 4; corner++) for (int axis = 0; axis < 2; axis++) {
            float a = corner >> 1 ? 1 + u : -u, b = corner & 1 ? 1 + v : -v;
            float r = raw[0][axis] * (1 - a) * (1 - b) + raw[1][axis] * (1 - a) * b + raw[2][axis] * a * (1 - b) + raw[3][axis] * a * b;
            out[corner * 2 + axis] = uint16_t(constrain(r, 0.0f, 4095.0f));
        }
        d.setTouchCalibrate(out);
    } while (!test(d));
}
}  // namespace touchsetup
