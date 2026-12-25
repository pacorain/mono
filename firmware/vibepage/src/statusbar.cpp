#include "statusbar.h"

#include <LilyGoLib.h>
#include <LV_Helper.h>

#include "settings.h"
#include "theme.h"

namespace statusbar {

static lv_obj_t *s_bar      = nullptr;
static lv_obj_t *s_net_lbl  = nullptr;
static lv_obj_t *s_page_lbl = nullptr;
static lv_obj_t *s_snd_lbl  = nullptr;
static lv_obj_t *s_batt_lbl = nullptr;

static lv_obj_t *small_label(lv_obj_t *parent)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(l, COL_MUTED, 0);
    return l;
}

void begin()
{
    s_bar = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_bar, LV_PCT(100), STATUS_BAR_H);
    lv_obj_align(s_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(s_bar, COL_PANEL, 0);
    lv_obj_set_style_bg_opa(s_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_bar, 0, 0);
    lv_obj_set_style_radius(s_bar, 0, 0);
    lv_obj_set_style_pad_hor(s_bar, 6, 0);
    lv_obj_set_style_pad_ver(s_bar, 0, 0);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(s_bar, LV_OBJ_FLAG_CLICKABLE);

    s_net_lbl = small_label(s_bar);
    lv_obj_align(s_net_lbl, LV_ALIGN_LEFT_MID, 0, 0);
    lv_label_set_text(s_net_lbl, "wifi ... mqtt ...");

    s_page_lbl = small_label(s_bar);
    lv_obj_set_style_text_color(s_page_lbl, COL_ALERT, 0);
    lv_obj_align(s_page_lbl, LV_ALIGN_CENTER, 0, 0);
    lv_label_set_text(s_page_lbl, LV_SYMBOL_BELL " PAGE");
    lv_obj_add_flag(s_page_lbl, LV_OBJ_FLAG_HIDDEN);

    s_batt_lbl = small_label(s_bar);
    lv_obj_align(s_batt_lbl, LV_ALIGN_RIGHT_MID, 0, 0);
    // Widest string this label will ever show, so the sound label (aligned
    // relative to it just below, a one-time snapshot rather than a live
    // constraint) gets a gap sized for the worst case up front.
    lv_label_set_text(s_batt_lbl, LV_SYMBOL_BATTERY_FULL " 100%");

    s_snd_lbl = small_label(s_bar);
    lv_obj_align_to(s_snd_lbl, s_batt_lbl, LV_ALIGN_OUT_LEFT_MID, -8, 0);

    refresh_sound();
}

void set_net(bool wifi_up, bool mqtt_up)
{
    lv_label_set_text_fmt(s_net_lbl, "wifi %s   mqtt %s",
                          wifi_up ? "up" : "--", mqtt_up ? "up" : "--");
}

void set_battery(int percent, bool charging)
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

void refresh_sound()
{
    if (settings::silent()) {
        lv_label_set_text(s_snd_lbl, LV_SYMBOL_MUTE " silent");
    } else {
        lv_label_set_text_fmt(s_snd_lbl, LV_SYMBOL_VOLUME_MAX " %u", settings::volume());
    }
}

void set_page_waiting(bool waiting)
{
    if (waiting) lv_obj_remove_flag(s_page_lbl, LV_OBJ_FLAG_HIDDEN);
    else         lv_obj_add_flag(s_page_lbl, LV_OBJ_FLAG_HIDDEN);
}

} // namespace statusbar
