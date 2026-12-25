#pragma once

// Who gets the screen. Pure logic, no LVGL, so the interruption rules are
// unit-tested on the host (`pio test -e native`).
//
// Rules (from the plan):
//   - A page always takes over the screen. Whatever was in front, a half-typed
//     MeshCore draft included, is kept and comes back after the ack.
//   - The end of a pomodoro takes over too, unless an unacked page is up; then
//     it waits as a banner.
//   - Everything else (mesh DMs, smart home notices) is a banner.
//   - Moving between apps yourself (hotkey, home screen) forgets where a
//     takeover would have returned to.

#include <stddef.h>
#include <stdint.h>

enum AppId : uint8_t {
    APP_HOME_SCREEN = 0,   // the launcher with the four tiles
    APP_PAGER,
    APP_MESH,
    APP_TIMER,
    APP_SMART_HOME,
    APP_COUNT,
};

enum NoticeKind : uint8_t {
    NOTICE_PAGE,
    NOTICE_TIMER_END,
    NOTICE_MESH_MESSAGE,
    NOTICE_SMART_HOME,
};

enum RouteAction : uint8_t {
    ROUTE_TAKEOVER,   // the notice's app comes to the front now
    ROUTE_BANNER,     // a banner over whatever is in front
};

// The app a notice belongs to.
AppId notice_app(NoticeKind kind);

// The routing decision for one incoming notice.
RouteAction route_notice(NoticeKind kind, bool page_unacked);

// Tracks the app in front and where each takeover should return to. A small
// stack, because takeovers can nest: a timer end while you type, then a page
// on top of that, unwinds page -> timer -> your draft.
class Navigator {
public:
    static const size_t DEPTH = 4;

    AppId foreground() const { return _fg; }

    // You chose an app. Clears any pending return.
    void go(AppId app);

    // A notice took the screen. No-op if `app` is already in front.
    void takeover(AppId app);

    // The takeover in front is done (page acked, timer dismissed). Returns the
    // app now in front. If nothing was taken over, stays put.
    AppId finish(AppId app);

    size_t pending_returns() const { return _depth; }

private:
    AppId  _fg = APP_HOME_SCREEN;
    AppId  _stack[DEPTH];
    AppId  _owner[DEPTH];   // which takeover each saved entry belongs to
    size_t _depth = 0;
};

// Recent banners, newest first, so "open" and "dismiss" act on the newest.
struct Banner {
    AppId    app;
    uint32_t id;           // caller's handle, e.g. a message index
    char     text[64];
};

class BannerQueue {
public:
    static const size_t CAPACITY = 4;

    // Adds a banner; the oldest falls off when full.
    void push(AppId app, uint32_t id, const char *text);
    // Newest banner, or nullptr.
    const Banner *newest() const;
    // Removes and returns the newest banner. Returns false when empty.
    bool pop(Banner &out);
    // Removes every banner for `app` (you opened it some other way).
    void clear_app(AppId app);
    size_t size() const { return _count; }

private:
    Banner _items[CAPACITY];   // _items[0] is newest
    size_t _count = 0;
};
