/**
 * vibepage -- a PagerDuty pager for the LilyGO T-LoRa-Pager.
 *
 * Home Assistant watches the PagerDuty notification mailbox and publishes the
 * alert to MQTT (see automation.yaml). This firmware subscribes, wakes you up
 * with sound and haptics, and publishes an ack back when you acknowledge it.
 */

#include <LilyGoLib.h>
#include <LV_Helper.h>

#include "config.h"
#include "pager_state.h"
#include "alert.h"
#include "net.h"
#include "ui.h"

static PageItem s_current;
static bool     s_screen_asleep    = false;
// millis() of the last thing that should keep the screen awake (real input,
// or a new page arriving). Deliberately not the same thing as LVGL's own
// lv_display_get_inactive_time(): that counter only tracks touch/rotary/
// keyboard indevs, so a page arriving over MQTT never resets it, and it can't
// by itself distinguish "the tap that just triggered sleep" from "new input
// that should wake us back up" -- see sleep_screen()/wake_screen() below.
static uint32_t s_last_activity_ms = 0;
// Previous loop()'s lv_display_get_inactive_time() reading, used only to spot
// when it drops -- i.e. genuinely new touch/rotary/keyboard input arrived.
static uint32_t s_last_indev_idle  = 0;
// Keyboard backlight level from before we forced it off, so a custom level
// set via the keyboard's own side-button + B combo survives a sleep cycle.
static uint8_t  s_kb_backlight_saved = 0;

// Panel + backlight off. WiFi/MQTT are left running -- a page must still be
// able to reach us and light the screen back up.
static void sleep_screen()
{
    if (s_screen_asleep) return;
    s_screen_asleep = true;
    // Whatever triggered this call -- the idle timeout, or a tap on the Sleep
    // button -- may itself have just reset LVGL's inactivity clock. Resync our
    // own tracking to that now, so loop() doesn't read the *same* tap as fresh
    // input and immediately wake back up again.
    s_last_indev_idle = lv_display_get_inactive_time(nullptr);
    instance.setBrightness(0);
    instance.sleepDisplay();
    s_kb_backlight_saved = instance.kb.getBrightness();
    instance.kb.setBrightness(0);
}

static void wake_screen()
{
    if (!s_screen_asleep) return;
    s_screen_asleep = false;
    s_last_activity_ms = millis();
    instance.wakeupDisplay();
    instance.setBrightness(DEVICE_MAX_BRIGHTNESS_LEVEL);
    instance.kb.setBrightness(s_kb_backlight_saved);
}

// True power-off: disconnects the battery from the system (BQ25896 BATFET).
// Only the physical POWER button (or plugging in USB) brings it back, via a
// full cold boot -- firmware cannot observe that button while running, so
// there is no wake-side code needed here.
static void on_shutdown()
{
    Serial.println("[app] shutting down");
    net::prepare_shutdown();
    instance.ppm.shutdown();
    // Falls through only if USB power kept the system alive (shutdown() is a
    // no-op on battery-only disconnect while VBUS is present).
    Serial.println("[app] shutdown had no effect -- USB power is connected");
}

static void on_ack()
{
    if (!s_current.valid || s_current.acked) return;

    s_current.acked = true;
    settings::mark_acked(s_current.hash);
    alert::stop_nagging();
    ui::set_acked();
    alert::ack_blip();
    net::publish_ack(s_current);
}

static void on_page(const PageItem &page, bool is_new, bool already_acked)
{
    s_current = page;
    s_current.acked = already_acked;

    ui::show_page(s_current, already_acked);

    if (!is_new) {
        // Retained replay of something we have already handled. Show it, but
        // do not make noise -- otherwise every reconnect and reboot re-alerts.
        Serial.printf("[app] page #%s replayed (quiet)\n", page.id);
        return;
    }

    Serial.printf("[app] NEW page #%s: %s\n", page.id, page.subject);
    settings::mark_alerted(page.hash);
    wake_screen();
    alert::page_alert();
    alert::start_nagging();
}

static void on_config_changed()
{
    ui::refresh_sound();
}

void setup()
{
    Serial.begin(115200);

    instance.begin();
    beginLvglHelper(instance);
    instance.setBrightness(DEVICE_MAX_BRIGHTNESS_LEVEL);

    settings::begin();
    alert::begin();
    ui::begin(on_ack, sleep_screen, on_shutdown);
    net::begin(on_page, on_config_changed);

    if (instance.gauge.refresh()) {
        ui::set_battery_status(instance.gauge.getStateOfCharge(), instance.ppm.isCharging());
    }

    s_last_activity_ms = millis();

    Serial.println("[app] vibepage ready");
}

void loop()
{
    static bool last_wifi = false, last_mqtt = false;
    static uint32_t last_batt_poll_ms = 0;

    instance.loop();   // services RTC / sensor IRQ events
    net::loop();
    alert::tick();

    bool w = net::wifi_up(), m = net::mqtt_up();
    if (w != last_wifi || m != last_mqtt) {
        last_wifi = w;
        last_mqtt = m;
        ui::set_net_status(w, m);
    }

    // Fuel gauge reads are an I2C round trip -- too slow to do every
    // iteration of this loop, and charge level does not move fast enough to
    // need it anyway.
    if (millis() - last_batt_poll_ms >= BATTERY_POLL_MS) {
        last_batt_poll_ms = millis();
        if (instance.gauge.refresh()) {
            ui::set_battery_status(instance.gauge.getStateOfCharge(), instance.ppm.isCharging());
        }
    }

    // A drop in lv_display_get_inactive_time() means genuinely new touch,
    // rotary or keyboard input arrived since the last iteration.
    uint32_t indev_idle = lv_display_get_inactive_time(nullptr);
    bool     fresh_input = indev_idle < s_last_indev_idle;
    s_last_indev_idle = indev_idle;
    if (fresh_input) s_last_activity_ms = millis();

    if (!s_screen_asleep && millis() - s_last_activity_ms >= SCREEN_IDLE_TIMEOUT_MS) {
        sleep_screen();
    } else if (s_screen_asleep && fresh_input) {
        wake_screen();
        // This same press woke us -- don't also let its eventual release
        // click through to whatever control it lands on.
        ui::suppress_next_click();
    }

    lv_timer_handler();
    delay(2);
}
