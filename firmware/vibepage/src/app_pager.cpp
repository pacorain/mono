#include "app_pager.h"

#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <string.h>

#include "alert.h"
#include "settings.h"
#include "shell.h"
#include "statusbar.h"
#include "theme.h"

// One instance; LVGL callbacks reach it through the event's user data.
static PagerApp *self(lv_event_t *e) { return (PagerApp *)lv_event_get_user_data(e); }

void PagerApp::ack_cb(lv_event_t *e)
{
    if (shell::consume_suppressed_click()) return;
    PagerApp *p = self(e);
    if (p->_on_ack) p->_on_ack();
}

void PagerApp::vol_down_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (shell::consume_suppressed_click()) return;
    uint8_t v = settings::volume();
    settings::set_volume(v >= 10 ? v - 10 : 0);
    statusbar::refresh_sound();
    alert::volume_beep();
}

void PagerApp::vol_up_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (shell::consume_suppressed_click()) return;
    settings::set_volume(settings::volume() + 10);
    statusbar::refresh_sound();
    alert::volume_beep();
}

void PagerApp::mute_cb(lv_event_t *e)
{
    LV_UNUSED(e);
    if (shell::consume_suppressed_click()) return;
    settings::set_silent(!settings::silent());
    statusbar::refresh_sound();
}

// Screen off. (Power off moved to the command layer: hold the wheel, then O.)
void PagerApp::sleep_cb(lv_event_t *e)
{
    if (shell::consume_suppressed_click()) return;
    PagerApp *p = self(e);
    if (p->_on_sleep) p->_on_sleep();
}

lv_obj_t *PagerApp::make_button(lv_obj_t *parent, const char *text,
                                lv_event_cb_t cb, int32_t grow)
{
    lv_obj_t *btn = lv_button_create(parent);   // joins this app's group
    lv_obj_set_height(btn, 34);
    lv_obj_set_flex_grow(btn, grow);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_bg_color(btn, COL_PANEL, 0);
    lv_obj_set_style_bg_color(btn, COL_MUTED, LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(btn, COL_TEXT, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, this);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
    lv_obj_center(lbl);
    return btn;
}

void PagerApp::build(lv_obj_t *scr, lv_group_t *group)
{
    _group = group;
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);

    // ---- accent strip ----------------------------------------------------
    _accent = lv_obj_create(scr);
    lv_obj_set_size(_accent, LV_PCT(100), 4);
    lv_obj_set_style_bg_color(_accent, COL_OK, 0);
    lv_obj_set_style_border_width(_accent, 0, 0);
    lv_obj_set_style_radius(_accent, 0, 0);

    // ---- content ---------------------------------------------------------
    lv_obj_t *content = lv_obj_create(scr);
    lv_obj_set_width(content, LV_PCT(100));
    lv_obj_set_flex_grow(content, 1);
    lv_obj_set_style_bg_color(content, COL_BG, 0);
    lv_obj_set_style_border_width(content, 0, 0);
    lv_obj_set_style_pad_all(content, 8, 0);
    lv_obj_set_flex_flow(content, LV_FLEX_FLOW_COLUMN);

    _state = lv_label_create(content);
    lv_obj_set_style_text_font(_state, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_state, COL_MUTED, 0);
    lv_label_set_text(_state, "");

    _subject = lv_label_create(content);
    lv_obj_set_width(_subject, LV_PCT(100));
    lv_label_set_long_mode(_subject, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(_subject, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(_subject, COL_TEXT, 0);
    lv_obj_set_style_pad_bottom(_subject, 4, 0);

    _body = lv_label_create(content);
    lv_obj_set_width(_body, LV_PCT(100));
    lv_obj_set_flex_grow(_body, 1);
    lv_label_set_long_mode(_body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(_body, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(_body, COL_MUTED, 0);

    // ---- footer ----------------------------------------------------------
    lv_obj_t *footer = lv_obj_create(scr);
    lv_obj_set_size(footer, LV_PCT(100), 46);
    lv_obj_set_style_bg_color(footer, COL_BG, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 6, 0);
    lv_obj_set_style_pad_column(footer, 6, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_remove_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    _ack_btn = make_button(footer, "ACK", ack_cb, 3);
    make_button(footer, LV_SYMBOL_VOLUME_MID, vol_down_cb, 1);
    make_button(footer, LV_SYMBOL_VOLUME_MAX, vol_up_cb, 1);
    make_button(footer, LV_SYMBOL_MUTE, mute_cb, 1);
    make_button(footer, LV_SYMBOL_POWER, sleep_cb, 1);

    lv_group_focus_obj(_ack_btn);
    show_idle();
}

void PagerApp::on_enter()
{
    // Land on ACK when there's something to ack.
    if (_has_page && !_acked) lv_group_focus_obj(_ack_btn);
}

void PagerApp::show_idle()
{
    lv_label_set_text(_state, "WAITING");
    lv_label_set_text(_subject, "No active pages");
    lv_label_set_text(_body, "");
    lv_obj_set_style_bg_color(_accent, COL_OK, 0);
    lv_obj_add_state(_ack_btn, LV_STATE_DISABLED);
}

void PagerApp::show_page(const PageItem &page, bool acked)
{
    _has_page = true;
    strncpy(_tile_subject, page.subject, sizeof(_tile_subject) - 1);
    lv_label_set_text(_subject, page.subject);
    lv_label_set_text(_body, page.body);
    if (acked) {
        set_acked();
    } else {
        _acked = false;
        lv_label_set_text_fmt(_state, "PAGE  #%s", page.id);
        lv_obj_set_style_bg_color(_accent, COL_ALERT, 0);
        lv_obj_remove_state(_ack_btn, LV_STATE_DISABLED);
        lv_group_focus_obj(_ack_btn);
    }
    shell::refresh_tiles();
}

void PagerApp::set_acked()
{
    _acked = true;
    lv_label_set_text(_state, "ACKNOWLEDGED");
    lv_obj_set_style_bg_color(_accent, COL_OK, 0);
    lv_obj_add_state(_ack_btn, LV_STATE_DISABLED);
    shell::refresh_tiles();
}

void PagerApp::tile_status(char *buf, size_t n, bool &attention) const
{
    if (!_has_page) {
        snprintf(buf, n, "No pages");
    } else if (!_acked) {
        snprintf(buf, n, "PAGE: %s", _tile_subject);
        attention = true;
    } else {
        snprintf(buf, n, "Acked: %s", _tile_subject);
    }
}
