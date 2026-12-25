#pragma once

// Shared colours and sizes for every screen.

#include <lvgl.h>

#define COL_BG     lv_color_hex(0x101216)
#define COL_PANEL  lv_color_hex(0x1c1f26)
#define COL_TEXT   lv_color_hex(0xe6e8eb)
#define COL_MUTED  lv_color_hex(0x8b8d98)
#define COL_ALERT  lv_color_hex(0xe5484d)
#define COL_OK     lv_color_hex(0x30a46c)
#define COL_ACCENT lv_color_hex(0x4c8bf5)

// The status bar sits on LVGL's top layer, above every app screen.
#define STATUS_BAR_H 26
// Banners slide in just under it.
#define BANNER_H     30
