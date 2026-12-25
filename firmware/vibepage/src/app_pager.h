#pragma once

// The Pager app: the page in front, ACK, volume, mute and screen off.

#include "app.h"
#include "page.h"

class PagerApp : public App {
public:
    typedef void (*action_cb_t)(void);

    PagerApp(action_cb_t on_ack, action_cb_t on_sleep)
        : App(APP_PAGER, "Pager", 'p'), _on_ack(on_ack), _on_sleep(on_sleep) {}

    void build(lv_obj_t *screen, lv_group_t *group) override;
    void on_enter() override;
    void tile_status(char *buf, size_t n, bool &attention) const override;

    // Display a page. `acked` controls the red/green accent.
    void show_page(const PageItem &page, bool acked);
    void set_acked();
    void show_idle();

private:
    static void ack_cb(lv_event_t *e);
    static void vol_down_cb(lv_event_t *e);
    static void vol_up_cb(lv_event_t *e);
    static void mute_cb(lv_event_t *e);
    static void sleep_cb(lv_event_t *e);
    lv_obj_t *make_button(lv_obj_t *parent, const char *text, lv_event_cb_t cb, int32_t grow);

    action_cb_t _on_ack;
    action_cb_t _on_sleep;

    lv_obj_t *_accent  = nullptr;
    lv_obj_t *_state   = nullptr;
    lv_obj_t *_subject = nullptr;
    lv_obj_t *_body    = nullptr;
    lv_obj_t *_ack_btn = nullptr;
    lv_group_t *_group = nullptr;

    // For the home screen tile.
    bool _has_page = false;
    bool _acked    = false;
    char _tile_subject[48] = {0};
};
