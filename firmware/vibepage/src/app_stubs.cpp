#include "app_stubs.h"

#include <LilyGoLib.h>
#include <LV_Helper.h>
#include <stdio.h>

#include "shell.h"
#include "theme.h"

static void column(lv_obj_t *scr)
{
    lv_obj_set_flex_flow(scr, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_hor(scr, 10, 0);
    lv_obj_set_style_pad_bottom(scr, 8, 0);
    lv_obj_set_style_pad_top(scr, STATUS_BAR_H + 8, 0);
    lv_obj_set_style_pad_row(scr, 8, 0);
}

static lv_obj_t *title(lv_obj_t *scr, const char *text)
{
    lv_obj_t *l = lv_label_create(scr);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(l, COL_TEXT, 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *note(lv_obj_t *scr, const char *text)
{
    lv_obj_t *l = lv_label_create(scr);
    lv_obj_set_width(l, LV_PCT(100));
    lv_label_set_long_mode(l, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(l, COL_MUTED, 0);
    lv_label_set_text(l, text);
    return l;
}

// --- Mesh ------------------------------------------------------------------

void MeshStubApp::build(lv_obj_t *scr, lv_group_t *group)
{
    LV_UNUSED(group);
    column(scr);
    title(scr, "Mesh");
    note(scr, "MeshCore messaging arrives in stage 5. Type here, then let a page "
              "come in: your text should be waiting when you ack.");

    _compose = lv_textarea_create(scr);   // joins this app's group
    lv_obj_set_width(_compose, LV_PCT(100));
    lv_obj_set_flex_grow(_compose, 1);
    lv_textarea_set_placeholder_text(_compose, "Draft message");
    lv_obj_set_style_bg_color(_compose, COL_PANEL, 0);
    lv_obj_set_style_text_color(_compose, COL_TEXT, 0);
    lv_obj_set_style_border_color(_compose, COL_MUTED, 0);
    lv_obj_set_style_border_color(_compose, COL_ACCENT, LV_STATE_FOCUSED);
}

void MeshStubApp::tile_status(char *buf, size_t n, bool &attention) const
{
    LV_UNUSED(attention);
    const char *t = _compose ? lv_textarea_get_text(_compose) : "";
    snprintf(buf, n, (t && t[0]) ? "Draft saved" : "Coming in stage 5");
}

// --- Timer -----------------------------------------------------------------

static void timer_dismiss(lv_event_t *e)
{
    LV_UNUSED(e);
    if (shell::consume_suppressed_click()) return;
    shell::finish_takeover(APP_TIMER);
}

void TimerStubApp::build(lv_obj_t *scr, lv_group_t *group)
{
    LV_UNUSED(group);
    column(scr);
    title(scr, "Timer");
    note(scr, "The pomodoro timer arrives in stage 3.");

    lv_obj_t *btn = lv_button_create(scr);
    lv_obj_set_style_bg_color(btn, COL_PANEL, 0);
    lv_obj_set_style_border_width(btn, 2, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(btn, COL_TEXT, LV_STATE_FOCUSED);
    lv_obj_add_event_cb(btn, timer_dismiss, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, "Dismiss");
    lv_obj_set_style_text_color(lbl, COL_TEXT, 0);
}

void TimerStubApp::tile_status(char *buf, size_t n, bool &attention) const
{
    LV_UNUSED(attention);
    snprintf(buf, n, "Coming in stage 3");
}

// --- Home ------------------------------------------------------------------

void HomeStubApp::build(lv_obj_t *scr, lv_group_t *group)
{
    LV_UNUSED(group);
    column(scr);
    title(scr, "Home");
    note(scr, "Your Home Assistant favorites arrive in stage 4.");
}

void HomeStubApp::tile_status(char *buf, size_t n, bool &attention) const
{
    LV_UNUSED(attention);
    snprintf(buf, n, "Coming in stage 4");
}
