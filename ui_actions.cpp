#include "ui/ui.h"
#include "ui/screens.h"
#include "ui/styles.h"
#include "ui_bindings.h"

extern "C" void action_change_screen(lv_event_t *e);
extern "C" void enter_deep_sleep();
extern "C" void sync_ntp_now();
extern "C" void adjust_watch_brightness(int delta);

static constexpr int kWatchBrightnessStep = 32;

static void bind_swipe_navigation(lv_obj_t *obj) {
    if (!obj) {
        return;
    }

    lv_obj_add_event_cb(obj, action_change_screen, LV_EVENT_GESTURE, NULL);
}

extern "C" void action_change_screen(lv_event_t *e) {
    LV_UNUSED(e);

    lv_indev_t *input = lv_indev_get_act();
    if (!input) {
        return;
    }

    lv_dir_t dir = lv_indev_get_gesture_dir(input);
    lv_obj_t *current_screen = lv_scr_act();

    if (current_screen == objects.watch && dir == LV_DIR_TOP) {
        adjust_watch_brightness(kWatchBrightnessStep);
    } else if (current_screen == objects.watch && dir == LV_DIR_BOTTOM) {
        adjust_watch_brightness(-kWatchBrightnessStep);
    } else if (dir == LV_DIR_LEFT && current_screen == objects.watch) {
        loadScreen(SCREEN_ID_SETTINGS);
    } else if (dir == LV_DIR_RIGHT && current_screen == objects.settings) {
        loadScreen(SCREEN_ID_WATCH);
    }
}

extern "C" void bind_manual_ui_events() {
    bind_swipe_navigation(objects.watch);
    bind_swipe_navigation(objects.watch_container);
    bind_swipe_navigation(objects.background);
    bind_swipe_navigation(objects.date_value);
    bind_swipe_navigation(objects.battery_level);
    bind_swipe_navigation(objects.watch_time);

    bind_swipe_navigation(objects.settings);
    bind_swipe_navigation(objects.bg_settings);
    bind_swipe_navigation(objects.settings_ntp_button);
    bind_swipe_navigation(objects.settings_sleep_button);
}

extern "C" void action_go_to_deep_sleep(lv_event_t *e) {
    LV_UNUSED(e);
    enter_deep_sleep();
}

extern "C" void action_sync_ntp(lv_event_t *e) {
    LV_UNUSED(e);
    sync_ntp_now();
}

extern "C" void action_update_battery_style(lv_event_t *e) {
    LV_UNUSED(e);

    if (!objects.battery_level) {
        return;
    }

    remove_style_style_battery_normal(objects.battery_level);
    remove_style_style_battery_charging(objects.battery_level);

    if (get_var__battery_cable_connected_()) {
        add_style_style_battery_charging(objects.battery_level);
    } else {
        add_style_style_battery_normal(objects.battery_level);
    }
}
