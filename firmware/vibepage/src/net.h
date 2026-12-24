#pragma once

#include "pager_state.h"

namespace net {

// `is_new` is false when the broker is merely replaying its retained copy of a
// page we have already alerted on -- render it, but stay quiet.
typedef void (*page_cb_t)(const PageItem &page, bool is_new, bool already_acked);
typedef void (*config_cb_t)(void);

void begin(page_cb_t on_page, config_cb_t on_config);
void loop();

bool wifi_up();
bool mqtt_up();

// Tell Home Assistant we're going offline and drop the connection cleanly,
// rather than waiting for it to notice via the last-will timeout. Call this
// right before a true power-off.
void prepare_shutdown();

// Publishes the ack, carrying the payload hash so Home Assistant can correlate
// it with the page that produced it.
void publish_ack(const PageItem &page);

} // namespace net
