#include "ui.h"

#include <LilyGoLib.h>
#include <LV_Helper.h>

#include "alert.h"
#include "config.h"
#include "settings.h"

namespace ui {

// LVGL here is built with LV_USE_OS == LV_OS_NONE, so every call in this file
// must happen on the main loop task. Nothing below is reached from the alert
// task or an ISR.

static const lv_color_t COL_BG      = LV_COLOR_MAKE(0x10, 0x12, 0x16);
static const lv_color_t COL_PANEL   = LV_COLOR_MAKE(0x1c, 0x1f, 0x26);
static const lv_color_t COL_TEXT    = LV_COLOR_MAKE(0xe6, 0xe8, 0xeb);
static const lv_color_t COL_MUTED   = LV_COLOR_MAKE(0x8b, 0x8d, 0x98);
static const lv_color_t COL_ALERT   = LV_COLOR_MAKE(0xe5, 0x48, 0x4d);
static const lv_color_t COL_OK      = LV_COLOR_MAKE(0x30, 0xa4, 0x6c);

static ack_cb_t      s_on_ack      = nullptr;
static sleep_cb_t    s_on_sleep    = nullptr;
static shutdown_cb_t s_on_shutdown = nullptr;
static lv_obj_t  *s_accent = nullptr;
static lv_obj_t  *s_net_lbl  = nullptr;
static lv_obj_t  *s_batt_lbl = nullptr;
static lv_obj_t  *s_snd_lbl  = nullptr;
static lv_obj_t  *s_subject = nullptr;
static lv_obj_t  *s_body    = nullptr;
static lv_obj_t  *s_state   = nullptr;
static lv_obj_t  *s_ack_btn = nullptr;
static lv_group_t *s_group  = nullptr;

// Set when a press wakes the screen from sleep, so that same press does not
// also activate whatever control it landed on (e.g. the rotary click waking
// the device while the Sleep button happens to be focused, and then its
// release re-sleeping it straight away). Consumed by the next click, on
// whichever control that turns out to be -- but only within a short window,
// so a wake with no click attached (e.g. rotating the dial with no press)
// does not sit armed and swallow some unrelated click minutes later.
static const uint32_t SUPPRESS_CLICK_WINDOW_MS = 800;
static uint32_t s_suppress_click_until = 0;

void suppress_next_click() { s_suppress_click_until = millis() + SUPPRESS_CLICK_WINDOW_MS; }

// Returns true (and clears the flag) if this click should be swallowed.
static bool consume_suppressed_click()
{
    bool suppress = s_suppress_click_until != 0 && millis() < s_suppress_click_until;
    s_suppress_click_until = 0;
    return suppress;
}

static void ack_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    if (s_on_ack) s_on_ack();
}

static void vol_down_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    uint8_t v = settings::volume();
    settings::set_volume(v >= 10 ? v - 10 : 0);
    refresh_sound();
    alert::volume_beep();
}

static void vol_up_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    settings::set_volume(settings::volume() + 10);
    refresh_sound();
    alert::volume_beep();
}

static void mute_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    settings::set_silent(!settings::silent());
    refresh_sound();
}

// Tap = screen sleep. Hold for POWER_OFF_HOLD_MS = true power-off. Timed by
// hand rather than LV_EVENT_LONG_PRESSED, whose threshold is a global indev
// setting shared with everything else on screen -- this button needs its own.
static uint32_t s_sleep_press_start = 0;

static void sleep_pressed_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    s_sleep_press_start = millis();
}

static void sleep_released_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    if (millis() - s_sleep_press_start >= POWER_OFF_HOLD_MS) {
        if (s_on_shutdown) s_on_shutdown();
    } else {
        if (s_on_sleep) s_on_sleep();
    }
}

static lv_obj_t *make_button(lv_obj_t *parent, const char *text,
                             lv_event_cb_t cb, lv_coord_t grow)
{
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_height(btn, 34);
    lv_obj_set_flex_grow(btn, grow);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_color(btn, COL_PANEL, 0);
    lv_obj_set_style_bg_color(btn, COL_MUTED, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(btn, COL_TEXT, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, nullptr);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
    lv_obj_center(lbl);

    if (s_group) lv_group_add_obj(s_group, btn);
    return btn;
}

void begin(ack_cb_t on_ack, sleep_cb_t on_sleep, shutdown_cb_t on_shutdown)
{
    s_on_ack      = on_ack;
    s_on_sleep    = on_sleep;
    s_on_shutdown = on_shutdown;

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);

    // Focus group: the keyboard/encoder indevs registered by beginLvglHelper()
    // drive this. Encoder rotation and arrow keys move focus, encoder press or
    // ENTER activates the focused button.
    s_group = lv_group_create();
    lv_set_default_group(s_group);

    // ---- header ----------------------------------------------------------
    lv_obj_t *header = lv_obj_create(scr);
    lv_obj_set_size(header, LV_PCT(100), 26);
    lv_obj_set_style_bg_color(header, COL_PANEL, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_pad_hor(header, 6, 0);
    lv_obj_set_style_pad_ver(header, 0, 0);
    lv_obj_remove_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    s_net_lbl = lv_label_create(header);
    lv_obj_set_style_text_font(s_net_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_net_lbl, COL_MUTED, 0);
    lv_obj_align(s_net_lbl, LV_ALIGN_LEFT_MID, 0, 0);
    lv_label_set_text(s_net_lbl, "wifi ... mqtt ...");

    s_batt_lbl = lv_label_create(header);
    lv_obj_set_style_text_font(s_batt_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_batt_lbl, COL_MUTED, 0);
    lv_obj_align(s_batt_lbl, LV_ALIGN_RIGHT_MID, 0, 0);
    // Widest string this label will ever show, so the sound label (aligned
    // relative to it just below, a one-time snapshot rather than a live
    // constraint) gets a gap sized for the worst case up front.
    lv_label_set_text(s_batt_lbl, LV_SYMBOL_BATTERY_FULL " 100%");

    s_snd_lbl = lv_label_create(header);
    lv_obj_set_style_text_font(s_snd_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_snd_lbl, COL_MUTED, 0);
    lv_obj_align_to(s_snd_lbl, s_batt_lbl, LV_ALIGN_OUT_LEFT_MID, -8, 0);

    // ---- accent strip ----------------------------------------------------
    s_accent = lv_obj_create(scr);
    lv_obj_set_size(s_accent, LV_PCT(100), 4);
    lv_obj_set_style_bg_color(s_accent, COL_OK, 0);
    lv_obj_set_style_border_width(s_accent, 0, 0);
    lv_obj_set_style_radius(s_accent, 0, 0);

    // ---- content ---------------------------------------------------------
    lv_obj_t *content = lv_obj_create(scr);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_bg_color(content, COL_BG, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 8, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);

    s_state = lv_label_create(content);
    lv_obj_set_style_text_font(s_state, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_state, COL_MUTED, 0);
    lv_label_set_text(s_state, "");

    s_subject = lv_label_create(content);
    lv_obj_set_width(s_subject, LV_PCT(100));
    lv_label_set_long_mode(s_subject, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_subject, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_subject, COL_TEXT, 0);
    lv_obj_set_style_pad_bottom(s_subject, 4, 0);

    s_body = lv_label_create(content);
    lv_obj_set_width(s_body, LV_PCT(100));
    lv_obj_set_flex_grow(s_body, 1);
    lv_label_set_long_mode(s_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(s_body, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_body, COL_MUTED, 0);

    // ---- footer ----------------------------------------------------------
    lv_obj_t *footer = lv_obj_create(scr);
    lv_obj_set_size(footer, LV_PCT(100), 46);
    lv_obj_set_style_bg_color(footer, COL_BG, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 6, 0);
    lv_obj_set_style_pad_column(footer, 6, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    s_ack_btn = make_button(footer, "ACK", ack_cb, 3);
    make_button(footer, LV_SYMBOL_VOLUME_MID, vol_down_cb, 1);
    make_button(footer, LV_SYMBOL_VOLUME_MAX, vol_up_cb, 1);
    make_button(footer, LV_SYMBOL_MUTE, mute_cb, 1);

    lv_obj_t *sleep_btn = make_button(footer, LV_SYMBOL_POWER, sleep_released_cb, 1);
    lv_obj_add_event_cb(sleep_btn, sleep_pressed_cb, LV_EVENT_PRESSED, nullptr);

    lv_group_focus_obj(s_ack_btn);
    show_idle();
    refresh_sound();
}

void show_idle()
{
    lv_label_set_text(s_state, "WAITING");
    lv_label_set_text(s_subject, "No active pages");
    lv_label_set_text(s_body, "");
    lv_obj_set_style_bg_color(s_accent, COL_OK, 0);
    lv_obj_add_state(s_ack_btn, LV_STATE_DISABLED);
}

void show_page(const PageItem &page, bool acked)
{
    lv_label_set_text(s_subject, page.subject);
    lv_label_set_text(s_body, page.body);
    if (acked) {
        set_acked();
    } else {
        lv_label_set_text_fmt(s_state, "PAGE  #%s", page.id);
        lv_obj_set_style_bg_color(s_accent, COL_ALERT, 0);
        lv_obj_remove_state(s_ack_btn, LV_STATE_DISABLED);
        lv_group_focus_obj(s_ack_btn);
    }
}

void set_acked()
{
    lv_label_set_text(s_state, "ACKNOWLEDGED");
    lv_obj_set_style_bg_color(s_accent, COL_OK, 0);
    lv_obj_add_state(s_ack_btn, LV_STATE_DISABLED);
}

void set_net_status(bool wifi_up, bool mqtt_up)
{
    lv_label_set_text_fmt(s_net_lbl, "wifi %s   mqtt %s",
                          wifi_up ? "up" : "--", mqtt_up ? "up" : "--");
}

void set_battery_status(int percent, bool charging)
{
    const char *icon;
    if (charging) {
        icon = LV_SYMBOL_CHARGE;
    } else if (percent > 80) {
        icon = LV_SYMBOL_BATTERY_FULL;
    } else if (percent > 55) {
        icon = LV_SYMBOL_BATTERY_3;
    } else if (percent > 30) {
        icon = LV_SYMBOL_BATTERY_2;
    } else if (percent > 10) {
        icon = LV_SYMBOL_BATTERY_1;
    } else {
        icon = LV_SYMBOL_BATTERY_EMPTY;
    }
    lv_label_set_text_fmt(s_batt_lbl, "%s %d%%", icon, percent);
    lv_obj_set_style_text_color(s_batt_lbl, (!charging && percent <= 10) ? COL_ALERT : COL_MUTED, 0);
}

void flash_message(const char *text)
{
    static lv_obj_t   *s_msg       = nullptr;
    static lv_timer_t *s_msg_timer = nullptr;

    if (!s_msg) {
        s_msg = lv_label_create(lv_layer_top());
        lv_obj_set_style_bg_color(s_msg, COL_PANEL, 0);
        lv_obj_set_style_bg_opa(s_msg, LV_OPA_COVER, 0);
        lv_obj_set_style_text_color(s_msg, COL_TEXT, 0);
        lv_obj_set_style_text_font(s_msg, &lv_font_montserrat_16, 0);
        lv_obj_set_style_pad_all(s_msg, 10, 0);
        lv_obj_set_style_radius(s_msg, 6, 0);
        lv_obj_set_style_border_width(s_msg, 2, 0);
        lv_obj_set_style_border_color(s_msg, COL_MUTED, 0);
        lv_obj_align(s_msg, LV_ALIGN_CENTER, 0, 0);
    }
    lv_label_set_text(s_msg, text);
    lv_obj_remove_flag(s_msg, LV_OBJ_FLAG_HIDDEN);

    if (s_msg_timer) lv_timer_delete(s_msg_timer);
    s_msg_timer = lv_timer_create([](lv_timer_t *) {
        lv_obj_add_flag(s_msg, LV_OBJ_FLAG_HIDDEN);
        s_msg_timer = nullptr;
    }, 3000, nullptr);
    lv_timer_set_repeat_count(s_msg_timer, 1);
}

void set_low_power(bool low)
{
    lv_display_t *disp = lv_display_get_default();
    lv_timer_t *refr = disp ? lv_display_get_refr_timer(disp) : nullptr;
    if (refr) {
        if (low) lv_timer_pause(refr);
        else     lv_timer_resume(refr);
    }

    // Input devices (encoder, keyboard): LVGL creates their read timers at
    // LV_DEF_REFR_PERIOD, which is what they go back to.
    for (lv_indev_t *in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in)) {
        lv_timer_t *t = lv_indev_get_read_timer(in);
        if (t) lv_timer_set_period(t, low ? UI_INDEV_PERIOD_ASLEEP_MS : LV_DEF_REFR_PERIOD);
    }
}

void refresh_sound()
{
    if (settings::silent()) {
        lv_label_set_text(s_snd_lbl, LV_SYMBOL_MUTE " silent");
    } else {
        lv_label_set_text_fmt(s_snd_lbl, LV_SYMBOL_VOLUME_MAX " %u", settings::volume());
    }
}

} // namespace ui
