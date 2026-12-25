#pragma once

#include "page.h"

// WiFi + MQTT, run as a background service on its own FreeRTOS task.
//
// The net task owns the WiFi stack and the PubSubClient connection outright:
// nothing else calls into either. Inbound pages and config arrive at the UI
// task as events (see events.h); the UI task sends requests back through the
// small command queue behind publish_ack() and prepare_shutdown(). A broker
// connect that blocks for a few seconds now stalls only this task, never the
// screen.

namespace net {

// Starts the net task. Call after settings::begin() and events::begin().
void begin();

// Connection state as last seen by the net task. Safe from any task.
bool wifi_up();
bool mqtt_up();

// Publishes the ack, carrying the payload hash so Home Assistant can correlate
// it with the page that produced it. The intent is persisted (see
// settings::set_pending_ack) before this returns, so an ack made while the
// broker is down is flushed on the next connect.
void publish_ack(const PageItem &page);

// Tell Home Assistant we're going offline and drop the connection cleanly,
// rather than waiting for it to notice via the last-will timeout. Blocks for
// up to NET_SHUTDOWN_WAIT_MS. Call this right before a true power-off.
void prepare_shutdown();

} // namespace net
