#pragma once

// The strip across the top of every screen: connection, a page-waiting flag,
// sound and battery. Lives on LVGL's top layer, so apps never redraw it.

namespace statusbar {

void begin();
void set_net(bool wifi_up, bool mqtt_up);
void set_battery(int percent, bool charging);
// Reads volume / silent from settings.
void refresh_sound();
// Red "PAGE" marker, shown when a page waits unacked behind another app.
void set_page_waiting(bool waiting);

} // namespace statusbar
