#include "router.h"

#include <string.h>

AppId notice_app(NoticeKind kind)
{
    switch (kind) {
    case NOTICE_PAGE:         return APP_PAGER;
    case NOTICE_TIMER_END:    return APP_TIMER;
    case NOTICE_MESH_MESSAGE: return APP_MESH;
    case NOTICE_SMART_HOME:   return APP_SMART_HOME;
    }
    return APP_HOME_SCREEN;
}

RouteAction route_notice(NoticeKind kind, bool page_unacked)
{
    switch (kind) {
    case NOTICE_PAGE:
        return ROUTE_TAKEOVER;
    case NOTICE_TIMER_END:
        return page_unacked ? ROUTE_BANNER : ROUTE_TAKEOVER;
    default:
        return ROUTE_BANNER;
    }
}

// --- Navigator -----------------------------------------------------------

void Navigator::go(AppId app)
{
    _fg = app;
    _depth = 0;
}

void Navigator::takeover(AppId app)
{
    if (app == _fg) return;
    if (_depth == DEPTH) {
        // Drop the oldest return point rather than refuse the takeover.
        memmove(&_stack[0], &_stack[1], (DEPTH - 1) * sizeof(AppId));
        memmove(&_owner[0], &_owner[1], (DEPTH - 1) * sizeof(AppId));
        _depth--;
    }
    _stack[_depth] = _fg;
    _owner[_depth] = app;
    _depth++;
    _fg = app;
}

AppId Navigator::finish(AppId app)
{
    // Only unwind if `app` is the takeover currently in front.
    if (_depth == 0 || _owner[_depth - 1] != app || _fg != app) return _fg;
    _depth--;
    _fg = _stack[_depth];
    return _fg;
}

// --- BannerQueue -----------------------------------------------------------

void BannerQueue::push(AppId app, uint32_t id, const char *text)
{
    size_t keep = _count < CAPACITY ? _count : CAPACITY - 1;
    memmove(&_items[1], &_items[0], keep * sizeof(Banner));
    Banner &b = _items[0];
    b.app = app;
    b.id  = id;
    strncpy(b.text, text ? text : "", sizeof(b.text) - 1);
    b.text[sizeof(b.text) - 1] = '\0';
    _count = keep + 1;
}

const Banner *BannerQueue::newest() const
{
    return _count ? &_items[0] : nullptr;
}

bool BannerQueue::pop(Banner &out)
{
    if (!_count) return false;
    out = _items[0];
    _count--;
    memmove(&_items[0], &_items[1], _count * sizeof(Banner));
    return true;
}

void BannerQueue::clear_app(AppId app)
{
    size_t w = 0;
    for (size_t r = 0; r < _count; r++) {
        if (_items[r].app != app) _items[w++] = _items[r];
    }
    _count = w;
}
