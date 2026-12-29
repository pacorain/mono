#pragma once

// The one way background services talk to the UI task.
//
// Services (net today; MeshCore, the timer and Home in later stages) post
// small events from their own tasks. The UI task blocks on the queue, so it
// sleeps until something happens or LVGL needs a timer serviced. Nothing but
// the UI task ever touches LVGL or the screen.

#include <stdint.h>

struct PageItem;

namespace events {

enum Type : uint8_t {
    EV_PAGE,        // a page arrived over MQTT (fresh or retained replay)
    EV_CONFIG,      // remote sound settings from the config topic
    EV_NET_STATUS,  // WiFi or broker connection changed
};

struct Event {
    Type type;
    union {
        // EV_PAGE: heap-allocated by the sender; the receiver owns it and
        // must `delete` it once handled.
        PageItem *page;
        // EV_CONFIG: either field may be absent from the payload.
        struct {
            bool    has_silent;
            bool    silent;
            bool    has_volume;
            uint8_t volume;
        } config;
        // EV_NET_STATUS
        struct {
            bool wifi;
            bool mqtt;
        } net;
    };
};

void begin();

// Post from any task. Waits up to `wait_ms` for room; returns false if the
// queue stayed full, in which case the sender still owns anything the event
// points at.
bool post(const Event &ev, uint32_t wait_ms = 0);

// UI task only. Blocks up to `timeout_ms` for the next event.
bool wait(Event &ev, uint32_t timeout_ms);

} // namespace events
