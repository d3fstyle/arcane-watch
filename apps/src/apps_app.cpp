#include "apps_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/apps_ui.h"
#include "../../recorder/src/recorder_app.h"
#include "../../soundmachine/src/soundmachine_app.h"
#include "../../babymonitor/src/babymonitor_app.h"

namespace {

struct AppsAppState {
    AppsUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    lv_obj_t *prev_screen = nullptr;
};

AppsAppState app;

void soundmachine_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    soundmachine_app_open();
}

void babymonitor_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    babymonitor_app_open();
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    if (app.prev_screen) {
        lv_scr_load(app.prev_screen);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void recorder_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    recorder_app_open();
}

void ensure_initialized() {
    if (app.initialized) {
        return;
    }

    apps_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.recorder_button, recorder_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.soundmachine_button, soundmachine_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.babymonitor_button, babymonitor_button_event, LV_EVENT_CLICKED, nullptr);
    app.initialized = true;
}

} // namespace

extern "C" void apps_app_init() {
    ensure_initialized();
}

extern "C" void apps_app_tick() {
}

extern "C" void apps_app_open() {
    ensure_initialized();
    app.active = true;
    app.prev_screen = lv_scr_act();
    lv_scr_load(app.ui.screen);
}

extern "C" bool apps_app_is_active() {
    return app.active;
}
