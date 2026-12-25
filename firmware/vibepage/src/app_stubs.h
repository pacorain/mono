#pragma once

// Placeholders for the apps that arrive in later stages, so the home screen,
// hotkeys and takeover rules can be tried now.
//
//   Mesh   (stage 5) a compose box with nothing behind it yet, to try "a page
//          takes over and your draft comes back".
//   Timer  (stage 3) a Dismiss button, to try the timer-end takeover with the
//          VIBEPAGE_DEMO_NOTICES build flag.
//   Home   (stage 4) a note.

#include "app.h"

class MeshStubApp : public App {
public:
    MeshStubApp() : App(APP_MESH, "Mesh", 'm') {}
    void build(lv_obj_t *screen, lv_group_t *group) override;
    void tile_status(char *buf, size_t n, bool &attention) const override;

private:
    lv_obj_t *_compose = nullptr;
};

class TimerStubApp : public App {
public:
    TimerStubApp() : App(APP_TIMER, "Timer", 't') {}
    void build(lv_obj_t *screen, lv_group_t *group) override;
    void tile_status(char *buf, size_t n, bool &attention) const override;
};

class HomeStubApp : public App {
public:
    HomeStubApp() : App(APP_SMART_HOME, "Home", 'h') {}
    void build(lv_obj_t *screen, lv_group_t *group) override;
    void tile_status(char *buf, size_t n, bool &attention) const override;
};
