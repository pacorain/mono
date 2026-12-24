#include "net.h"

#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

#include "config.h"
#include "secrets.h"

namespace net {

static WiFiClient   s_wifi;
static PubSubClient s_mqtt(s_wifi);
static page_cb_t    s_on_page = nullptr;
static config_cb_t  s_on_config = nullptr;
static uint32_t     s_last_mqtt_try = 0;
static uint32_t     s_retry_delay = MQTT_RETRY_MS;

static bool send_ack(const char *id, const char *subject, bool deferred);
static String       s_client_id;

static void handle_alert(const uint8_t *payload, unsigned int len)
{
    // A zero-length retained message is how a retained topic gets cleared.
    if (len == 0) return;

    uint32_t hash = page_hash(payload, len);

    PageItem page;
    page_parse(page, hash, payload, len);

    bool is_new  = settings::is_new_page(hash);
    bool was_ack = (hash == settings::acked_hash());

    if (s_on_page) s_on_page(page, is_new && !was_ack, was_ack);
}

static void handle_config(const uint8_t *payload, unsigned int len)
{
    JsonDocument doc;
    if (deserializeJson(doc, payload, len) != DeserializationError::Ok) {
        Serial.println("[net] bad config payload");
        return;
    }
    if (!doc["silent"].isNull()) settings::set_silent(doc["silent"].as<bool>());
    if (!doc["volume"].isNull()) settings::set_volume(doc["volume"].as<uint8_t>());
    if (s_on_config) s_on_config();
}

// Runs from s_mqtt.loop() on the main task, so touching LVGL downstream of
// this is safe.
static void on_message(char *topic, uint8_t *payload, unsigned int len)
{
    Serial.printf("[net] rx %s (%u bytes)\n", topic, len);
    if (strcmp(topic, TOPIC_ALERT) == 0)       handle_alert(payload, len);
    else if (strcmp(topic, TOPIC_CONFIG) == 0) handle_config(payload, len);
}

void begin(page_cb_t on_page, config_cb_t on_config)
{
    s_on_page = on_page;
    s_on_config = on_config;

    s_client_id = String(MQTT_CLIENT_PREFIX) + WiFi.macAddress();
    s_client_id.replace(":", "");

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

    s_mqtt.setServer(MQTT_HOST, MQTT_PORT);
    s_mqtt.setCallback(on_message);
    s_mqtt.setKeepAlive(30);
    // s_mqtt.connect() blocks the main task, which is also the LVGL task, so
    // this timeout is the worst-case UI stall per attempt. Keep it short and
    // let the backoff below keep the duty cycle low.
    s_mqtt.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S);

    // Default is 256 bytes, and an oversized inbound message is dropped with no
    // callback at all -- a long PagerDuty body would simply never page us.
    if (!s_mqtt.setBufferSize(MQTT_BUFFER_SIZE)) {
        Serial.println("[net] FATAL: could not allocate MQTT buffer");
    }
}

static void try_connect()
{
    Serial.printf("[net] connecting to mqtt %s:%d\n", MQTT_HOST, MQTT_PORT);

    const char *user = strlen(MQTT_USER) ? MQTT_USER : nullptr;
    const char *pass = strlen(MQTT_PASSWORD) ? MQTT_PASSWORD : nullptr;

    // Last will, so Home Assistant can see when the pager drops off.
    bool ok = s_mqtt.connect(s_client_id.c_str(), user, pass,
                             TOPIC_STATUS, 1, true, "offline");
    if (!ok) {
        Serial.printf("[net] mqtt connect failed, rc=%d (next try in %lus)\n",
                      s_mqtt.state(), (unsigned long)(s_retry_delay / 1000));
        // Back off so a down broker doesn't stall the LVGL loop every few
        // seconds -- each attempt blocks for up to MQTT_SOCKET_TIMEOUT_S.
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
    if (settings::has_pending_ack()) {
        Serial.println("[net] flushing deferred ack");
        char id[9];
        snprintf(id, sizeof(id), "%08x", settings::pending_ack_hash());
        send_ack(id, settings::pending_ack_subject(), true);
    }
}

void loop()
{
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

bool wifi_up() { return WiFi.status() == WL_CONNECTED; }
bool mqtt_up() { return s_mqtt.connected(); }

void prepare_shutdown()
{
    if (s_mqtt.connected()) {
        s_mqtt.publish(TOPIC_STATUS, "offline", true);
        s_mqtt.disconnect();
    }
    WiFi.disconnect(true);
}

// Returns true only when the broker actually accepted the publish.
static bool send_ack(const char *id, const char *subject, bool deferred)
{
    if (!s_mqtt.connected()) return false;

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
    settings::clear_pending_ack();
    return true;
}

void publish_ack(const PageItem &page)
{
    // Record the intent first. If the publish below fails -- or never even
    // gets attempted because the broker is down -- this survives a reboot and
    // is flushed by try_connect(). The UI has already told the user the page
    // is acknowledged, so the ack must not be allowed to evaporate.
    settings::set_pending_ack(page.hash, page.subject);

    if (!send_ack(page.id, page.subject, false)) {
        Serial.println("[net] ack deferred until broker returns");
    }
}

} // namespace net
