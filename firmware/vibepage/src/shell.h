#pragma once

// The shell: the home screen, moving between apps, banners, takeovers and the
// wheel-hold command layer. UI task only.
//
// Controls
//   Home screen      four tiles; wheel or arrows to pick, press or Enter to open.
//   Hold the wheel   opens the command layer (a hint panel appears):
//                      P / M / T / H   jump to Pager / Mesh / Timer / Home
//                      Space           back to the home screen
//                      Enter           open the newest banner's app
//                      Backspace       dismiss the newest banner
//                      O, then Enter   power off
//                      wheel press     close the panel
//   Banner showing   a short wheel press opens its app.
//
// The keyboard has no Alt key and orange+letter types digits and symbols, so
// the command layer hangs off the wheel, which never types anything.

#include <stddef.h>
#include <stdint.h>

#include "app.h"
#include "router.h"

namespace shell {

typedef void (*power_off_cb_t)(void);

// `apps` holds the four apps, any order. Builds every screen and shows the
// home screen.
void begin(App *const *apps, size_t count, power_off_cb_t on_power_off);

// Call once per UI pass while the screen is on: watches for a wheel hold and
// expires banners.
void tick();

// You chose an app (or the home screen).
void go(AppId app);
AppId foreground();

// Route a notice: a takeover brings its app to the front, otherwise it shows
// as a banner. `id` is the app's own handle for it.
void notify(NoticeKind kind, uint32_t id, const char *text);

// The takeover by `app` is over (page acked, timer dismissed): go back to
// whatever was in front before it, after `delay_ms`.
void finish_takeover(AppId app, uint32_t delay_ms = 0);

// Tell the shell whether a page waits unacked. It decides whether the timer
// end may take over, and flags the status bar when the pager isn't in front.
void set_page_unacked(bool unacked);

// Redraw the home screen tiles (call after an app's state changes).
void refresh_tiles();

// A short message over whatever is on screen for a few seconds.
void flash_message(const char *text);

// Screen off: close the command layer and banner, pause display refresh and
// poll input slowly. Screen on: restore.
void set_low_power(bool low);

// Whatever control is activated next ignores its click. Call when waking the
// screen from a press, so the press that woke the device doesn't also act.
void suppress_next_click();
// For click handlers: true (and clears the flag) if this click is swallowed.
bool consume_suppressed_click();

} // namespace shell
