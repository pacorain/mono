#pragma once

#include "page.h"

namespace ui {

typedef void (*ack_cb_t)(void);
typedef void (*sleep_cb_t)(void);
typedef void (*shutdown_cb_t)(void);

// Build the screen. `on_ack` fires when the user acknowledges a page.
// `on_sleep` fires on a tap of the footer Sleep button (screen off).
// `on_shutdown` fires when that same button is held -- a true power-off.
void begin(ack_cb_t on_ack, sleep_cb_t on_sleep, shutdown_cb_t on_shutdown);

// Display a page. `acked` controls the red/green accent.
void show_page(const PageItem &page, bool acked);
void set_acked();
void show_idle();

// Header indicators.
void set_net_status(bool wifi_up, bool mqtt_up);
void set_battery_status(int percent, bool charging);
void refresh_sound();

// Show a short message over whatever is on screen for a few seconds.
void flash_message(const char *text);

// Screen off: pause display refresh and poll input slowly, so the UI task can
// stay blocked most of the time. Screen on: restore both.
void set_low_power(bool low);

// Whatever control is focused/touched next ignores its click. Call this when
// waking the screen from an input press, so the same press that woke the
// device doesn't also activate whatever it landed on underneath.
void suppress_next_click();

} // namespace ui
