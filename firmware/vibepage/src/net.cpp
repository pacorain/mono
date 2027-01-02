#include "net.h"

#include <ArduinoJson.h>
#include <PubSubClient.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <new>

#include "config.h"
#include "events.h"
#include "secrets.h"
#include "settings.h"

namespace net {

// --- Commands from the UI task ---------------------------------------------

enum CmdType : uint8_t { CMD_ACK, CMD_SHUTDOWN };

struct Cmd {
    CmdType  type;
    uint32_t hash;
    char     subject[PAGE_SUBJECT_MAX];
};

static QueueHandle_t     s_cmds          = nullptr;
static SemaphoreHandle_t s_shutdown_done = nullptr;

// --- State owned by the net task -------------------------------------------

static WiFiClient   s_wifi;
static PubSubClient s_mqtt(s_wifi);
static String       s_client_id;
static uint32_t     s_last_mqtt_try = 0;
static uint32_t     s_retry_delay   = MQTT_RETRY_MS;
static bool         s_stopped       = false;

// Written only by the net task, read from anywhere.
static volatile bool s_wifi_up = false;
static volatile bool s_mqtt_up = false;

// --- Inbound ----------------------------------------------------------------

static void handle_alert(const uint8_t *payload, unsigned int len)
{
    // A zero-length retained message is how a retained topic gets cleared.
    if (len == 0) return;

    // PageItem is ~1.7 KB, too big to copy through the queue; hand the UI
    // task a heap copy and let it free it.
    PageItem *page = new (std::nothrow) PageItem();
    if (!page) {
        Serial.println("[net] out of memory for page");
        return;
    }
    page_parse(*page, page_hash(payload, len), payload, len, millis());

    events::Event ev = {};
    ev.type = events::EV_PAGE;
    ev.page = page;
    // A page is the one event worth waiting for room to deliver.
    if (!events::post(ev, 1000)) {
        Serial.println("[net] event queue full, page dropped");
        delete page;
    }
}

static void handle_config(const uint8_t *payload, unsigned int len)
{
    JsonDocument doc;
    if (deserializeJson(doc, payload, len) != DeserializationError::Ok) {
        Serial.println("[net] bad config payload");
        return;
    }
    events::Event ev = {};
    ev.type = events::EV_CONFIG;
    if (!doc["silent"].isNull()) {
        ev.config.has_silent = true;
        ev.config.silent     = doc["silent"].as<bool>();
    }
    if (!doc["volume"].isNull()) {
        ev.config.has_volume = true;
        ev.config.volume     = doc["volume"].as<uint8_t>();
    }
    if (ev.config.has_silent || ev.config.has_volume) events::post(ev, 100);
}

// Runs from s_mqtt.loop() on the net task.
static void on_message(char *topic, uint8_t *payload, unsigned int len)
{
    Serial.printf("[net] rx %s (%u bytes)\n", topic, len);
    if (strcmp(topic, TOPIC_ALERT) == 0)       handle_alert(payload, len);
    else if (strcmp(topic, TOPIC_CONFIG) == 0) handle_config(payload, len);
}

// --- Outbound ---------------------------------------------------------------

// Returns true only when the broker actually accepted the publish.
static bool send_ack(uint32_t hash, const char *subject, bool deferred)
{
    if (!s_mqtt.connected()) return false;

    char id[9];
    snprintf(id, sizeof(id), "%08lx", (unsigned long)hash);

    JsonDocument doc;
    doc["id"]        = id;          // same hash used for de-duplication
    doc["subject"]   = subject;
    doc["acked_by"]  = s_client_id;
    doc["uptime_ms"] = millis();
    if (deferred) doc["deferred"] = true;

    char buf[512];
    size_t n = serializeJson(doc, buf, sizeof(buf));
    if (!s_mqtt.publish(TOPIC_ACK, (const uint8_t *)buf, n, false)) {
        Serial.println("[net] ack publish failed");
        return false;
    }

    Serial.printf("[net] ack published: %s\n", buf);
    settings::clear_pending_ack_if(hash);
    return true;
}

static void flush_pending_ack()
{
    uint32_t hash;
    char subject[PAGE_SUBJECT_MAX];
    if (!settings::pending_ack(hash, subject, sizeof(subject))) return;
    Serial.println("[net] flushing deferred ack");
    send_ack(hash, subject, true);
}

static void try_connect()
{
    Serial.println("[net] connecting to mqtt");

    const char *user = strlen(MQTT_USER) ? MQTT_USER : nullptr;
    const char *pass = strlen(MQTT_PASSWORD) ? MQTT_PASSWORD : nullptr;

    // Last will, so Home Assistant can see when the pager drops off.
    bool ok = s_mqtt.connect(s_client_id.c_str(), user, pass,
                             TOPIC_STATUS, 1, true, "offline");
    if (!ok) {
        Serial.printf("[net] mqtt connect failed, rc=%d (next try in %lus)\n",
                      s_mqtt.state(), (unsigned long)(s_retry_delay / 1000));
        // Back off so a down broker doesn't keep the radio busy. Each attempt
        // blocks this task (not the screen) for up to MQTT_SOCKET_TIMEOUT_S.
        s_retry_delay = min(s_retry_delay * 2, (uint32_t)MQTT_RETRY_MAX_MS);
        return;
    }
    s_retry_delay = MQTT_RETRY_MS;

    s_mqtt.publish(TOPIC_STATUS, "online", true);
    // QoS 1 so the broker redelivers the retained page reliably on subscribe.
    s_mqtt.subscribe(TOPIC_ALERT, 1);
    s_mqtt.subscribe(TOPIC_CONFIG, 1);
    Serial.println("[net] mqtt connected");

    // An ack made while the broker was down is replayed here, so the user's
    // acknowledgement is never silently lost.
    flush_pending_ack();
}

static void handle_cmd(const Cmd &cmd)
{
    switch (cmd.type) {
    case CMD_ACK:
        if (!send_ack(cmd.hash, cmd.subject, false)) {
            Serial.println("[net] ack deferred until broker returns");
        }
        break;
    case CMD_SHUTDOWN:
        if (s_mqtt.connected()) {
            s_mqtt.publish(TOPIC_STATUS, "offline", true);
            s_mqtt.disconnect();
        }
        WiFi.disconnect(true);
        s_stopped = true;
        xSemaphoreGive(s_shutdown_done);
        break;
    }
}

static void service()
{
    if (s_stopped) return;
    if (WiFi.status() != WL_CONNECTED) return;

    if (!s_mqtt.connected()) {
        uint32_t now = millis();
        if (now - s_last_mqtt_try >= s_retry_delay) {
            s_last_mqtt_try = now;
            try_connect();
        }
        return;
    }
    s_mqtt.loop();
}

static void publish_status()
{
    bool w = !s_stopped && WiFi.status() == WL_CONNECTED;
    bool m = !s_stopped && s_mqtt.connected();
    if (w == s_wifi_up && m == s_mqtt_up) return;
    s_wifi_up = w;
    s_mqtt_up = m;

    events::Event ev = {};
    ev.type     = events::EV_NET_STATUS;
    ev.net.wifi = w;
    ev.net.mqtt = m;
    events::post(ev, 0);
}

static void net_task(void *)
{
    s_client_id = String(MQTT_CLIENT_PREFIX) + WiFi.macAddress();
    s_client_id.replace(":", "");

    WiFi.mode(WIFI_STA);
    // Modem sleep between DTIM beacons. The access point buffers frames for
    // us meanwhile, so a pushed page still arrives within a beacon or so.
    WiFi.setSleep(true);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    s_mqtt.setServer(MQTT_HOST, MQTT_PORT);
    s_mqtt.setCallback(on_message);
    s_mqtt.setKeepAlive(30);
    s_mqtt.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S);

    // Default is 256 bytes, and an oversized inbound message is dropped with no
    // callback at all -- a long PagerDuty body would simply never page us.
    if (!s_mqtt.setBufferSize(MQTT_BUFFER_SIZE)) {
        Serial.println("[net] FATAL: could not allocate MQTT buffer");
    }

    for (;;) {
        // Sleep until the UI asks for something, but wake at least every
        // NET_POLL_MS to read the socket: PubSubClient can only poll.
        Cmd cmd;
        if (xQueueReceive(s_cmds, &cmd, pdMS_TO_TICKS(NET_POLL_MS)) == pdTRUE) {
            handle_cmd(cmd);
        }
        service();
        publish_status();
    }
}

// --- Public API -------------------------------------------------------------

void begin()
{
    if (s_cmds) return;
    s_cmds          = xQueueCreate(4, sizeof(Cmd));
    s_shutdown_done = xSemaphoreCreateBinary();
    xTaskCreatePinnedToCore(net_task, "net", NET_TASK_STACK, nullptr,
                            NET_TASK_PRIORITY, nullptr, NET_TASK_CORE);
}

bool wifi_up() { return s_wifi_up; }
bool mqtt_up() { return s_mqtt_up; }

void publish_ack(const PageItem &page)
{
    // Record the intent first. If the publish never happens -- the broker is
    // down, or we reboot first -- this survives and is flushed on the next
    // connect. The UI has already told the user the page is acknowledged, so
    // the ack must not be allowed to evaporate.
    settings::set_pending_ack(page.hash, page.subject);

    Cmd cmd = {};
    cmd.type = CMD_ACK;
    cmd.hash = page.hash;
    strncpy(cmd.subject, page.subject, sizeof(cmd.subject) - 1);
    if (!s_cmds || xQueueSend(s_cmds, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) {
        Serial.println("[net] ack left for the next connect");
    }
}

void prepare_shutdown()
{
    if (!s_cmds) return;
    Cmd cmd = {};
    cmd.type = CMD_SHUTDOWN;
    if (xQueueSend(s_cmds, &cmd, pdMS_TO_TICKS(100)) != pdTRUE) return;
    xSemaphoreTake(s_shutdown_done, pdMS_TO_TICKS(NET_SHUTDOWN_WAIT_MS));
}

} // namespace net
