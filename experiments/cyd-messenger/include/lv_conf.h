// Only what differs from LVGL's defaults.
#ifndef LV_CONF_H
#define LV_CONF_H
#define LV_COLOR_DEPTH 16
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB  // share the heap with Wi-Fi and Bluetooth
#define LV_USE_LOG 0
#ifdef CYD_C5
#define LV_DPI_DEF 105  // smaller boxes and margins, for 240 pixels
#endif
#define LV_FONT_MONTSERRAT_14 0
#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(font_cyd_16) LV_FONT_DECLARE(font_cyd_20)
#define LV_FONT_DEFAULT &font_cyd_16
#define LV_USE_DEMO_WIDGETS 0
#define LV_BUILD_EXAMPLES 0
#endif
