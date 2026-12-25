/**
 * vibepage -- a PagerDuty pager for the LilyGO T-LoRa-Pager.
 *
 * Home Assistant watches the PagerDuty notification mailbox and publishes the
 * alert to MQTT (see automation.yaml). This firmware subscribes, wakes you up
 * with sound and haptics, and publishes an ack back when you acknowledge it.
 *
 * The screen belongs to the shell (shell.h): a home screen with a tile per
 * app, a wheel-hold command layer for jumping between them, banners, and
 * takeovers -- a page takes the screen from whatever you were doing and hands
 * it back after the ack.
 *
 * Task layout
 *   loop()  (core 1)  UI task. The only code that touches LVGL. Blocks on the
 *                     event queue between LVGL passes, so it sleeps when idle.
 *   net     (core 0)  WiFi + MQTT service. See net.h.
 *   alert   (core 1)  Sound and haptics, which block. See alert.h.
 * Services talk to the UI task only through events (events.h).
 */

#include <LilyGoLib.h>
#include <LV_Helper.h>

#include "alert.h"
#include "app_pager.h"
#include "app_stubs.h"
#include "config.h"
#include "events.h"
#include "net.h"
#include "page.h"
#include "power.h"
#include "settings.h"
#include "shell.h"
#include "statusbar.h"

static void sleep_screen();
static void on_ack();
static void on_shutdown();

static PagerApp     s_pager(on_ack, sleep_screen);
static MeshStubApp  s_mesh;
static TimerStubApp s_timer;
static HomeStubApp  s_home;

static PageItem s_current;
static bool     s_screen_asleep    = false;
// millis() of the last thing that should keep the screen awake (real input,
// or a new page arriving). Deliberately not the same thing as LVGL's own
// lv_display_get_inactive_time(): that counter only tracks touch/rotary/
// keyboard indevs, so a page arriving over MQTT never resets it, and it can't
// by itself distinguish "the tap that just triggered sleep" from "new input
// that should wake us back up" -- see sleep_screen()/wake_screen() below.
static uint32_t s_last_activity_ms = 0;
// Previous pass's lv_display_get_inactive_time() reading, used only to spot
// when it drops -- i.e. genuinely new touch/rotary/keyboard input arrived.
static uint32_t s_last_indev_idle  = 0;
// Keyboard backlight level from before we forced it off, so a custom level
// set via the keyboard's own side-button + B combo survives a sleep cycle.
static uint8_t  s_kb_backlight_saved = 0;
// What LVGL last said about its next timer, so the UI task knows how long it
// may block on the event queue.
static uint32_t s_lv_next_ms = 0;

// Panel + backlight off. WiFi/MQTT keep running on the net task -- a page
// must still be able to reach us and light the screen back up.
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
    // LilyGoLib polls the encoder every 2 ms on its own task, which would keep
    // the CPU busy all night. Park it; a wheel press is spotted directly below.
    instance.disableRotary();
    shell::set_low_power(true);
    power::set_screen_on(false);
}

static void wake_screen()
{
    if (!s_screen_asleep) return;
    s_screen_asleep = false;
    s_last_activity_ms = millis();
    power::set_screen_on(true);
    shell::set_low_power(false);
    instance.enableRotary();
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
    // Ship mode can't cut a USB-powered system, so check before saying
    // goodbye to the broker -- otherwise we'd drop off WiFi and stay on.
    if (instance.pmic.charger().getStatus().vbusPresent) {
        Serial.println("[app] power-off refused: USB power is connected");
        shell::flash_message("Unplug USB to power off");
        return;
    }
    Serial.println("[app] shutting down");
    net::prepare_shutdown();
    instance.shutdown();
}

static void on_ack()
{
    if (!s_current.valid || s_current.acked) return;

    s_current.acked = true;
    settings::mark_acked(s_current.hash);
    alert::stop_nagging();
    s_pager.set_acked();
    shell::set_page_unacked(false);
    alert::ack_blip();
    net::publish_ack(s_current);
    // Show ACKNOWLEDGED for a moment, then hand the screen back to whatever
    // the page interrupted (your draft, the timer...).
    shell::finish_takeover(APP_PAGER, ACK_RETURN_DELAY_MS);
}

static void on_page(const PageItem &page)
{
    PageClass c = page_classify(page.hash, settings::last_alerted_hash(),
                                settings::acked_hash());
    s_current = page;
    s_current.acked = c.already_acked;

    s_pager.show_page(s_current, c.already_acked);
    shell::set_page_unacked(!c.already_acked);

    if (!c.is_new) {
        // Retained replay of something we have already handled. Show it, but
        // do not make noise -- otherwise every reconnect and reboot re-alerts.
        Serial.printf("[app] page #%s replayed (quiet)\n", page.id);
        return;
    }

    Serial.printf("[app] NEW page #%s: %s\n", page.id, page.subject);
    settings::mark_alerted(page.hash);
    wake_screen();
    shell::notify(NOTICE_PAGE, page.hash, page.subject);
    alert::page_alert();
    alert::start_nagging();
}

static void on_config(const events::Event &ev)
{
    if (ev.config.has_silent) settings::set_silent(ev.config.silent);
    if (ev.config.has_volume) settings::set_volume(ev.config.volume);
    statusbar::refresh_sound();
}

static void dispatch(const events::Event &ev)
{
    switch (ev.type) {
    case events::EV_PAGE:
        if (ev.page) {
            on_page(*ev.page);
            delete ev.page;
        }
        break;
    case events::EV_CONFIG:
        on_config(ev);
        break;
    case events::EV_NET_STATUS:
        statusbar::set_net(ev.net.wifi, ev.net.mqtt);
        break;
    }
}

static void poll_battery()
{
    if (!instance.gauge.refresh()) return;
    bool usb = instance.pmic.charger().getStatus().vbusPresent;
    statusbar::set_battery(instance.gauge.getStateOfCharge(),
                           instance.pmic.charger().isCharging());
    power::set_usb_power(usb);
}

static LilyGoDeviceInitOptions init_options()
{
    LilyGoDeviceInitOptions opts = instance.getDefaultInitOptions();
    // Hardware vibepage doesn't use. Skipping the drivers also skips their
    // background work (the GPS probe task, the BHI260 firmware upload, USB
    // mass storage); power::begin() then cuts their rails.
    opts.initGps    = false;
    opts.initNfc    = false;
    opts.initSensor = false;
    opts.initSd     = false;
    opts.initFatfs  = false;
    opts.initRadio  = false;   // MeshCore brings this back in a later stage
    return opts;
}

void setup()
{
    Serial.begin(115200);

    instance.begin(init_options());
    power::begin();
    beginLvglHelper(instance);
    instance.setBrightness(DEVICE_MAX_BRIGHTNESS_LEVEL);

    settings::begin();
    events::begin();
    alert::begin();
    App *const apps[] = {&s_pager, &s_mesh, &s_timer, &s_home};
    shell::begin(apps, sizeof(apps) / sizeof(apps[0]), on_shutdown);
    net::begin();

    poll_battery();
    s_last_activity_ms = millis();

    Serial.println("[app] vibepage ready");
}

// Runs as the UI task. Each pass: block until an event arrives or LVGL needs
// servicing, handle what came in, then let LVGL draw and read input.
void loop()
{
    static uint32_t last_batt_poll_ms = 0;

    uint32_t cap  = s_screen_asleep ? UI_MAX_WAIT_ASLEEP_MS : UI_MAX_WAIT_AWAKE_MS;
    uint32_t wait = s_lv_next_ms < cap ? s_lv_next_ms : cap;

    events::Event ev;
    if (events::wait(ev, wait)) {
        do { dispatch(ev); } while (events::wait(ev, 0));
    }

    instance.loop();   // services RTC / sensor IRQ events and the fuel gauge
    alert::tick();

    // Fuel gauge reads are an I2C round trip -- too slow to do every pass,
    // and charge level does not move fast enough to need it anyway.
    if (millis() - last_batt_poll_ms >= BATTERY_POLL_MS) {
        last_batt_poll_ms = millis();
        poll_battery();
    }

    // A drop in lv_display_get_inactive_time() means genuinely new touch,
    // rotary or keyboard input arrived since the last pass.
    uint32_t indev_idle = lv_display_get_inactive_time(nullptr);
    bool     fresh_input = indev_idle < s_last_indev_idle;
    s_last_indev_idle = indev_idle;
    if (fresh_input) s_last_activity_ms = millis();

    // With the screen off the encoder task is parked, so look at the wheel
    // button directly. Rotation alone doesn't wake the screen; a press or any
    // key does.
    bool wheel_pressed = s_screen_asleep && digitalRead(ROTARY_C) == LOW;

    if (!s_screen_asleep && millis() - s_last_activity_ms >= SCREEN_IDLE_TIMEOUT_MS) {
        sleep_screen();
    } else if (s_screen_asleep && (fresh_input || wheel_pressed)) {
        wake_screen();
        // This same press woke us -- don't also let its eventual release
        // click through to whatever control it lands on.
        shell::suppress_next_click();
    }

    if (!s_screen_asleep) shell::tick();

    s_lv_next_ms = lv_timer_handler();
}
