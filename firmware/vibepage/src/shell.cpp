#include "shell.h"

#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <ctype.h>

#include "config.h"
#include "statusbar.h"
#include "theme.h"

namespace shell {

// LVGL here is built with LV_USE_OS == LV_OS_NONE, so everything in this file
// runs on the UI task only.

struct Slot {
    App        *app    = nullptr;   // nullptr for the home screen
    lv_obj_t   *screen = nullptr;
    lv_group_t *group  = nullptr;
};

static Slot           s_slots[APP_COUNT];
static AppId          s_shown = APP_HOME_SCREEN;
static Navigator      s_nav;
static BannerQueue    s_banners;
static bool           s_page_unacked = false;
static power_off_cb_t s_power_off    = nullptr;
static lv_indev_t    *s_enc = nullptr;
static lv_indev_t    *s_kbd = nullptr;
static bool           s_low_power = false;

// Home screen tiles, indexed by AppId.
static lv_obj_t *s_tile[APP_COUNT]        = {};
static lv_obj_t *s_tile_status[APP_COUNT] = {};

// Command layer.
static lv_obj_t   *s_cmd_panel   = nullptr;
static lv_obj_t   *s_cmd_hint    = nullptr;
static lv_group_t *s_cmd_group   = nullptr;
static bool        s_cmd_open    = false;
static bool        s_cmd_ignore_click = false;
static bool        s_cmd_confirm_off  = false;
static uint32_t    s_cmd_last_input_ms = 0;

// Banner.
static lv_obj_t   *s_banner       = nullptr;
static lv_obj_t   *s_banner_lbl   = nullptr;
static lv_group_t *s_banner_group = nullptr;
static bool        s_banner_visible = false;
static uint32_t    s_banner_until   = 0;

// Wheel-hold detection.
static bool     s_wheel_down    = false;
static uint32_t s_wheel_down_ms = 0;
static uint32_t s_wheel_up_ms   = 0;
static bool     s_hold_fired    = false;

static uint32_t s_suppress_until = 0;

// --- Click suppression ------------------------------------------------------

void suppress_next_click() { s_suppress_until = millis() + SUPPRESS_CLICK_WINDOW_MS; }

bool consume_suppressed_click()
{
    bool suppress = s_suppress_until != 0 && millis() < s_suppress_until;
    s_suppress_until = 0;
    return suppress;
}

// --- Input routing ----------------------------------------------------------

// Point the keyboard and the wheel at the right focus group: the command
// layer when it's open, otherwise the app in front -- except that while a
// banner shows, the wheel belongs to the banner (a press opens it).
static void route_inputs()
{
    lv_group_t *app_group = s_slots[s_shown].group;
    lv_group_t *kbd = s_cmd_open ? s_cmd_group : app_group;
    lv_group_t *enc = s_cmd_open ? s_cmd_group
                    : s_banner_visible ? s_banner_group
                    : app_group;
    if (s_kbd) lv_indev_set_group(s_kbd, kbd);
    if (s_enc) lv_indev_set_group(s_enc, enc);
}

// --- Screens ----------------------------------------------------------------

static void show(AppId app)
{
    if (app == s_shown && lv_screen_active() == s_slots[app].screen) return;

    if (s_slots[s_shown].app) s_slots[s_shown].app->on_leave();
    s_shown = app;
    lv_screen_load(s_slots[app].screen);
    if (s_slots[app].app) s_slots[app].app->on_enter();

    // Opening an app answers its banners.
    s_banners.clear_app(app);

    if (app == APP_HOME_SCREEN) refresh_tiles();
    statusbar::set_page_waiting(s_page_unacked && app != APP_PAGER);
    route_inputs();
}

void go(AppId app)
{
    s_nav.go(app);
    show(app);
}

AppId foreground() { return s_nav.foreground(); }

static void do_finish(AppId app)
{
    show(s_nav.finish(app));
}

void finish_takeover(AppId app, uint32_t delay_ms)
{
    if (delay_ms == 0) {
        do_finish(app);
        return;
    }
    lv_timer_t *t = lv_timer_create([](lv_timer_t *timer) {
        AppId a = (AppId)(uintptr_t)lv_timer_get_user_data(timer);
        do_finish(a);
    }, delay_ms, (void *)(uintptr_t)app);
    lv_timer_set_repeat_count(t, 1);
}

void set_page_unacked(bool unacked)
{
    s_page_unacked = unacked;
    statusbar::set_page_waiting(unacked && s_shown != APP_PAGER);
}

// --- Home screen ------------------------------------------------------------

static void tile_clicked(lv_event_t *e)
{
    if (consume_suppressed_click()) return;
    go((AppId)(uintptr_t)lv_event_get_user_data(e));
}

static void build_home(lv_obj_t *scr)
{
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_all(scr, 6, 0);
    lv_obj_set_style_pad_top(scr, STATUS_BAR_H + 6, 0);
    lv_obj_set_style_pad_gap(scr, 6, 0);

    for (int i = APP_PAGER; i < APP_COUNT; i++) {
        App *app = s_slots[i].app;
        if (!app) continue;

        lv_obj_t *btn = lv_button_create(scr);   // joins the default group
        lv_obj_set_size(btn, LV_PCT(49), LV_PCT(48));
        lv_obj_set_style_radius(btn, 8, 0);
        lv_obj_set_style_bg_color(btn, COL_PANEL, 0);
        lv_obj_set_style_border_width(btn, 2, 0);
        lv_obj_set_style_border_color(btn, COL_PANEL, 0);
        lv_obj_set_style_border_color(btn, COL_TEXT, LV_STATE_FOCUSED);
        lv_obj_set_style_shadow_width(btn, 0, 0);
        lv_obj_add_event_cb(btn, tile_clicked, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        lv_obj_t *name = lv_label_create(btn);
        lv_obj_set_style_text_font(name, &lv_font_montserrat_20, 0);
        lv_obj_set_style_text_color(name, COL_TEXT, 0);
        lv_label_set_text(name, app->name());
        lv_obj_align(name, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *key = lv_label_create(btn);
        lv_obj_set_style_text_font(key, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(key, COL_MUTED, 0);
        lv_label_set_text_fmt(key, "hold wheel + %c", toupper(app->hotkey()));
        lv_obj_align(key, LV_ALIGN_TOP_RIGHT, 0, 4);

        lv_obj_t *status = lv_label_create(btn);
        lv_obj_set_width(status, LV_PCT(100));
        lv_label_set_long_mode(status, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(status, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(status, COL_MUTED, 0);
        lv_obj_align(status, LV_ALIGN_BOTTOM_LEFT, 0, 0);

        s_tile[i] = btn;
        s_tile_status[i] = status;
    }
}

void refresh_tiles()
{
    for (int i = APP_PAGER; i < APP_COUNT; i++) {
        if (!s_slots[i].app || !s_tile_status[i]) continue;
        char buf[64];
        bool attention = false;
        s_slots[i].app->tile_status(buf, sizeof(buf), attention);
        lv_label_set_text(s_tile_status[i], buf);
        lv_obj_set_style_text_color(s_tile_status[i], attention ? COL_ALERT : COL_MUTED, 0);
        lv_obj_set_style_border_color(s_tile[i], attention ? COL_ALERT : COL_PANEL, 0);
    }
}

// --- Banners ----------------------------------------------------------------

static void hide_banner()
{
    if (!s_banner_visible) return;
    s_banner_visible = false;
    lv_obj_add_flag(s_banner, LV_OBJ_FLAG_HIDDEN);
    route_inputs();
}

static void show_banner(const char *text)
{
    lv_label_set_text(s_banner_lbl, text);
    lv_obj_remove_flag(s_banner, LV_OBJ_FLAG_HIDDEN);
    // LVGL never gives focus to a hidden object, and the banner was hidden
    // when it joined its group, so focus it now or the wheel goes nowhere.
    lv_group_focus_obj(s_banner);
    s_banner_visible = true;
    s_banner_until = millis() + BANNER_SHOW_MS;
    route_inputs();
}

static void open_newest_banner()
{
    Banner b;
    if (!s_banners.pop(b)) return;
    hide_banner();
    go(b.app);
}

static void banner_clicked(lv_event_t *e)
{
    LV_UNUSED(e);
    if (consume_suppressed_click()) return;
    open_newest_banner();
}

static void build_banner()
{
    s_banner = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_banner, LV_PCT(100), BANNER_H);
    lv_obj_align(s_banner, LV_ALIGN_TOP_MID, 0, STATUS_BAR_H);
    lv_obj_set_style_bg_color(s_banner, COL_ACCENT, 0);
    lv_obj_set_style_bg_opa(s_banner, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_banner, 0, 0);
    lv_obj_set_style_radius(s_banner, 0, 0);
    lv_obj_set_style_pad_hor(s_banner, 8, 0);
    lv_obj_set_style_pad_ver(s_banner, 0, 0);
    lv_obj_remove_flag(s_banner, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_banner, LV_OBJ_FLAG_HIDDEN);

    s_banner_lbl = lv_label_create(s_banner);
    lv_obj_set_width(s_banner_lbl, LV_PCT(100));
    lv_label_set_long_mode(s_banner_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(s_banner_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_banner_lbl, COL_TEXT, 0);
    lv_obj_align(s_banner_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    // The wheel's target while a banner shows.
    s_banner_group = lv_group_create();
    lv_group_add_obj(s_banner_group, s_banner);
    lv_obj_add_event_cb(s_banner, banner_clicked, LV_EVENT_CLICKED, nullptr);
}

void notify(NoticeKind kind, uint32_t id, const char *text)
{
    AppId app = notice_app(kind);
    if (route_notice(kind, s_page_unacked) == ROUTE_TAKEOVER) {
        s_nav.takeover(app);
        show(s_nav.foreground());
        return;
    }
    // No banner for the app you're already looking at.
    if (app == s_shown) return;
    s_banners.push(app, id, text);
    show_banner(text);
}

// --- Command layer ----------------------------------------------------------

static void update_cmd_hint()
{
    if (s_cmd_confirm_off) {
        lv_label_set_text(s_cmd_hint,
                          "Power off?\n\nEnter  power off\nanything else  cancel");
        return;
    }
    const Banner *b = s_banners.newest();
    char newest[96];
    if (b) snprintf(newest, sizeof(newest), "Enter  open: %s\nBksp   dismiss it\n", b->text);
    else   newest[0] = '\0';
    lv_label_set_text_fmt(s_cmd_hint,
                          "P  Pager      M  Mesh\n"
                          "T  Timer      H  Home\n"
                          "Space  home screen\n"
                          "%s"
                          "O  power off      wheel  close",
                          newest);
}

static void open_cmd()
{
    if (s_cmd_open) return;
    s_cmd_open = true;
    s_cmd_ignore_click = true;   // the release of the hold that opened us
    s_cmd_confirm_off = false;
    hide_banner();
    update_cmd_hint();
    lv_obj_remove_flag(s_cmd_panel, LV_OBJ_FLAG_HIDDEN);
    // LVGL never gives focus to a hidden object, and the panel was hidden when
    // it joined its group. Without this every key and wheel press went to a
    // group with nothing focused, and the pager looked frozen.
    lv_group_focus_obj(s_cmd_panel);
    s_cmd_last_input_ms = millis();
    // Drop whatever the wheel was pressing in the app underneath.
    if (s_enc) lv_indev_reset(s_enc, nullptr);
    route_inputs();
}

static void close_cmd()
{
    if (!s_cmd_open) return;
    s_cmd_open = false;
    s_cmd_confirm_off = false;
    lv_obj_add_flag(s_cmd_panel, LV_OBJ_FLAG_HIDDEN);
    route_inputs();
}

static App *app_for_hotkey(char c)
{
    for (int i = APP_PAGER; i < APP_COUNT; i++) {
        if (s_slots[i].app && s_slots[i].app->hotkey() == c) return s_slots[i].app;
    }
    return nullptr;
}

static void cmd_key(uint32_t key)
{
    if (s_cmd_confirm_off) {
        bool yes = (key == LV_KEY_ENTER || key == '\r');
        close_cmd();
        if (yes && s_power_off) s_power_off();
        return;
    }

    char c = (char)tolower((int)key);
    if (App *app = app_for_hotkey(c)) {
        close_cmd();
        go(app->id());
        return;
    }
    switch (key) {
    case ' ':
        close_cmd();
        go(APP_HOME_SCREEN);
        return;
    case LV_KEY_ENTER:
    case '\r':
        close_cmd();
        open_newest_banner();
        return;
    case LV_KEY_BACKSPACE: {
        Banner b;
        s_banners.pop(b);
        update_cmd_hint();
        return;
    }
    default:
        break;
    }
    if (c == 'o') {
        s_cmd_confirm_off = true;
        update_cmd_hint();
        return;
    }
#ifdef VIBEPAGE_DEMO_NOTICES
    // Test hooks until the real apps exist: fake a mesh DM / a timer end.
    if (c == 'd') { close_cmd(); notify(NOTICE_MESH_MESSAGE, 0, "DM from N0CALL: lunch?"); return; }
    if (c == 'e') { close_cmd(); notify(NOTICE_TIMER_END, 0, "Focus block done");     return; }
#endif
    close_cmd();
}

static void cmd_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    s_cmd_last_input_ms = millis();
    if (code == LV_EVENT_KEY) {
        cmd_key(lv_event_get_key(e));
        return;
    }
    if (code == LV_EVENT_CLICKED) {
        // Enter on the keyboard arrives as LV_EVENT_KEY above; a CLICKED from
        // the keyboard is the same press again, so only the wheel counts here.
        lv_indev_t *in = lv_indev_active();
        if (!in || lv_indev_get_type(in) != LV_INDEV_TYPE_ENCODER) return;
        if (s_cmd_ignore_click) {
            s_cmd_ignore_click = false;
            return;
        }
        close_cmd();
    }
}

static void build_cmd()
{
    s_cmd_panel = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_cmd_panel, LV_PCT(80), LV_SIZE_CONTENT);
    lv_obj_align(s_cmd_panel, LV_ALIGN_CENTER, 0, STATUS_BAR_H / 2);
    lv_obj_set_style_bg_color(s_cmd_panel, COL_PANEL, 0);
    lv_obj_set_style_bg_opa(s_cmd_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_cmd_panel, 2, 0);
    lv_obj_set_style_border_color(s_cmd_panel, COL_ACCENT, 0);
    lv_obj_set_style_radius(s_cmd_panel, 8, 0);
    lv_obj_set_style_pad_all(s_cmd_panel, 10, 0);
    lv_obj_remove_flag(s_cmd_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(s_cmd_panel, LV_OBJ_FLAG_HIDDEN);

    s_cmd_hint = lv_label_create(s_cmd_panel);
    lv_obj_set_style_text_font(s_cmd_hint, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_cmd_hint, COL_TEXT, 0);

    // The panel itself is the one focusable object in its group, so every key
    // and wheel press lands in cmd_event while it's open.
    s_cmd_group = lv_group_create();
    lv_group_add_obj(s_cmd_group, s_cmd_panel);
    lv_obj_add_event_cb(s_cmd_panel, cmd_event, LV_EVENT_KEY, nullptr);
    lv_obj_add_event_cb(s_cmd_panel, cmd_event, LV_EVENT_CLICKED, nullptr);
}

// --- Per-pass housekeeping --------------------------------------------------

void tick()
{
    uint32_t now = millis();

    // Watch the wheel button directly: LVGL's own long-press is pushed out of
    // the way (see begin()), so the hold is ours.
    bool down = digitalRead(ROTARY_C) == LOW;
    if (down && !s_wheel_down) {
        s_wheel_down_ms = now;
        s_hold_fired = false;
    }
    if (!down && s_wheel_down) s_wheel_up_ms = now;
    s_wheel_down = down;

    if (down && !s_hold_fired && !s_cmd_open && now - s_wheel_down_ms >= CMD_HOLD_MS) {
        s_hold_fired = true;
        open_cmd();
    }
    // If the reset in open_cmd() swallowed the release, stop waiting for it.
    if (s_cmd_ignore_click && !down && now - s_wheel_up_ms > 300) s_cmd_ignore_click = false;

    if (s_banner_visible && (int32_t)(now - s_banner_until) >= 0) hide_banner();

    // Never leave the command layer holding the keyboard and wheel: if
    // nothing happens for a while, close it.
    if (s_cmd_open && !down && now - s_cmd_last_input_ms >= CMD_IDLE_CLOSE_MS) close_cmd();
}

// --- Misc -------------------------------------------------------------------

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
    lv_obj_move_foreground(s_msg);

    if (s_msg_timer) lv_timer_delete(s_msg_timer);
    s_msg_timer = lv_timer_create([](lv_timer_t *) {
        lv_obj_add_flag(s_msg, LV_OBJ_FLAG_HIDDEN);
        s_msg_timer = nullptr;
    }, 3000, nullptr);
    lv_timer_set_repeat_count(s_msg_timer, 1);
}

void set_low_power(bool low)
{
    if (low == s_low_power) return;
    s_low_power = low;
    if (low) {
        close_cmd();
        hide_banner();
    }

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

// --- Setup ------------------------------------------------------------------

static lv_obj_t *new_screen()
{
    lv_obj_t *scr = lv_obj_create(nullptr);
    lv_obj_set_style_bg_color(scr, COL_BG, 0);
    lv_obj_set_style_pad_all(scr, 0, 0);
    lv_obj_set_style_pad_top(scr, STATUS_BAR_H, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
    return scr;
}

void begin(App *const *apps, size_t count, power_off_cb_t on_power_off)
{
    s_power_off = on_power_off;

    for (lv_indev_t *in = lv_indev_get_next(nullptr); in; in = lv_indev_get_next(in)) {
        if (lv_indev_get_type(in) == LV_INDEV_TYPE_ENCODER) s_enc = in;
        if (lv_indev_get_type(in) == LV_INDEV_TYPE_KEYPAD)  s_kbd = in;
    }
    // Keep LVGL's own long-press (and its edit-mode toggle on text areas)
    // well clear of the wheel hold that opens the command layer.
    if (s_enc) lv_indev_set_long_press_time(s_enc, 5000);

    for (size_t i = 0; i < count; i++) {
        if (apps[i]) s_slots[apps[i]->id()].app = apps[i];
    }

    // Build every screen with its own group as LVGL's default, so focusable
    // widgets join the right group as they're created.
    for (int i = 0; i < APP_COUNT; i++) {
        Slot &s = s_slots[i];
        if (i != APP_HOME_SCREEN && !s.app) continue;
        s.screen = new_screen();
        s.group  = lv_group_create();
        lv_group_set_default(s.group);
        if (i == APP_HOME_SCREEN) build_home(s.screen);
        else                      s.app->build(s.screen, s.group);
    }
    lv_group_set_default(nullptr);

    // Top layer, bottom to top: status bar, banner, command layer.
    statusbar::begin();
    build_banner();
    build_cmd();

    s_shown = APP_PAGER;   // so show() below runs the full switch
    go(APP_HOME_SCREEN);
}

} // namespace shell
