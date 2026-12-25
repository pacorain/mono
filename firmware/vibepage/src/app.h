#pragma once

// One app on the pager: Pager, Mesh, Timer or Home.
//
// Each app owns an LVGL screen and a focus group, built once at boot and kept
// for the life of the device. Switching apps loads the screen and points the
// keyboard and wheel at its group; nothing is torn down, so whatever you left
// there (a half-typed message, the cursor in it, the focused button) is still
// there when you come back.

#include <lvgl.h>
#include <stddef.h>

#include "router.h"

class App {
public:
    App(AppId id, const char *name, char hotkey) : _id(id), _name(name), _hotkey(hotkey) {}
    virtual ~App() = default;

    AppId       id() const { return _id; }
    const char *name() const { return _name; }
    char        hotkey() const { return _hotkey; }

    // Build widgets into `screen` (already padded clear of the status bar).
    // Add anything focusable to `group`.
    virtual void build(lv_obj_t *screen, lv_group_t *group) = 0;

    // Called when the app comes to the front / leaves it.
    virtual void on_enter() {}
    virtual void on_leave() {}

    // One short line for this app's home screen tile. Set `attention` when
    // the tile should be drawn red (an unacked page, say).
    virtual void tile_status(char *buf, size_t n, bool &attention) const = 0;

private:
    AppId       _id;
    const char *_name;
    char        _hotkey;
};
