#pragma once

// ---------------------------------------------------------------------------
// MQTT topics
//
// alert  : published by the Home Assistant automation in automation.yaml.
//          Payload is plain text: first line = subject, remainder = body.
//          It is published RETAINED, so the broker replays the last page to us
//          on every reconnect -- see settings.h for how that is de-duplicated.
// ack    : we publish here when the page is acknowledged on the device.
// config : optional inbound control (silent mode / volume) from HA.
// status : last-will topic so HA can tell whether the pager is alive.
// ---------------------------------------------------------------------------
#define TOPIC_ALERT   "home/notification/pagerduty/alert"
#define TOPIC_ACK     "home/notification/pagerduty/ack"
#define TOPIC_CONFIG  "home/notification/pagerduty/config"
#define TOPIC_STATUS  "home/notification/pagerduty/status"

// MQTT client id prefix; the device MAC is appended to keep it unique.
#define MQTT_CLIENT_PREFIX "vibepage-"

// PubSubClient's default buffer is 256 bytes, which silently DROPS larger
// inbound messages (no callback at all). PagerDuty bodies blow through that,
// so we raise it well past the largest page we expect to see.
#define MQTT_BUFFER_SIZE 4096

// Bounds on what we retain per page. A fat email body is truncated rather than
// allowed to overrun; the ack still carries the full-payload hash.
#define PAGE_SUBJECT_MAX 128
#define PAGE_BODY_MAX    1536

// ---------------------------------------------------------------------------
// Alerting behaviour
// ---------------------------------------------------------------------------
// Re-alert every this many ms while a page sits unacknowledged.
#define REALERT_INTERVAL_MS 30000UL
// Give up nagging after this long (page stays on screen, just goes quiet).
#define REALERT_TIMEOUT_MS  (30UL * 60UL * 1000UL)

// ---------------------------------------------------------------------------
// Power / screen behaviour
// ---------------------------------------------------------------------------
// Screen (panel + backlight) sleeps after this long with no touch/rotary/
// keyboard input. WiFi/MQTT stay up, so a new page still lights it back up.
#define SCREEN_IDLE_TIMEOUT_MS  60000UL
// Hold time on the footer Sleep button that escalates from "screen off" to a
// true power-off (BQ25896 BATFET disconnect) rather than a screen sleep.
#define POWER_OFF_HOLD_MS        1500UL
// How often to re-read the fuel gauge over I2C for the header battery
// indicator. Charge state does not move fast enough to justify polling it
// every loop() iteration.
#define BATTERY_POLL_MS         15000UL

// ---------------------------------------------------------------------------
// Network timing
// ---------------------------------------------------------------------------
#define WIFI_RETRY_MS      10000UL
// Reconnect attempts back off from MQTT_RETRY_MS up to MQTT_RETRY_MAX_MS.
// PubSubClient's connect() blocks the main (LVGL) task, so a short socket
// timeout plus a growing retry gap is what keeps the UI responsive while the
// broker is unreachable.
#define MQTT_RETRY_MS           5000UL
#define MQTT_RETRY_MAX_MS      30000UL
#define MQTT_SOCKET_TIMEOUT_S        2
