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

// ---------------------------------------------------------------------------
// Tasks and event flow
// ---------------------------------------------------------------------------
// Background services (WiFi + MQTT today, more apps later) run on their own
// FreeRTOS tasks and talk to the UI task only through the event queue. The UI
// task (Arduino loop(), core 1) is the only one that touches LVGL.
#define EVENT_QUEUE_LEN          16
// The net task wakes at least this often to service the MQTT socket. It is
// the worst-case added latency for an inbound page.
#define NET_POLL_MS             100UL
#define NET_TASK_STACK          8192
#define NET_TASK_PRIORITY          2
#define NET_TASK_CORE              0
// How long prepare_shutdown() waits for the net task to say goodbye.
#define NET_SHUTDOWN_WAIT_MS   2000UL

// Longest the UI task blocks waiting for an event between LVGL passes. With
// the screen on this keeps input snappy; with it off the device mostly sleeps
// and only checks for a wake press this often.
#define UI_MAX_WAIT_AWAKE_MS      30UL
#define UI_MAX_WAIT_ASLEEP_MS    100UL
// LVGL input polling period while the screen is off (default is ~33 ms).
#define UI_INDEV_PERIOD_ASLEEP_MS 100UL

// ---------------------------------------------------------------------------
// Power
// ---------------------------------------------------------------------------
// CPU clock with the screen on / off. WiFi needs at least 80 MHz.
#define CPU_MHZ_AWAKE            160
#define CPU_MHZ_ASLEEP            80
// Automatic light sleep needs CONFIG_PM_ENABLE and tickless idle, which the
// stock arduino-esp32 libraries are built without. When the build has them
// (see "Power" in the README), DFS ranges between these clocks.
#define PM_MAX_CPU_MHZ           160
#define PM_MIN_CPU_MHZ            40

// ---------------------------------------------------------------------------
// Shell: moving between apps
// ---------------------------------------------------------------------------
// Holding the wheel down this long opens the command layer.
#define CMD_HOLD_MS               600UL
// The command layer closes itself after this long with no input.
#define CMD_IDLE_CLOSE_MS       10000UL
// How long a banner stays on screen before it tucks away (it can still be
// opened or dismissed from the command layer afterwards).
#define BANNER_SHOW_MS           6000UL
// After a press wakes the screen, the click it would also cause is swallowed
// if it lands within this window.
#define SUPPRESS_CLICK_WINDOW_MS  800UL
// How long the pager shows ACKNOWLEDGED before going back to what you were
// doing when the page took over.
#define ACK_RETURN_DELAY_MS      1500UL
