#include "ui/ui.h"
#include "ui/screens.h"
#include "ui/styles.h"
#include "ui_bindings.h"
#include "games/src/games_app.h"
#include "marauder/src/marauder_app.h"
#include "apps/src/apps_app.h"

extern "C" void action_change_screen(lv_event_t *e);
extern "C" void enter_deep_sleep();
extern "C" void sync_ntp_now();
extern "C" void adjust_watch_brightness(int delta);
extern "C" bool is_watch_brightness_at_max();
extern "C" bool is_watch_brightness_at_min();

static constexpr int kWatchBrightnessStep = 32;
static constexpr int kWatchBrightnessDragThreshold = 24;

static void bind_watch_brightness_drag(lv_obj_t *obj) {
    if (!obj) {
        return;
    }

    lv_obj_add_event_cb(obj, action_adjust_watch_brightness_drag, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(obj, action_adjust_watch_brightness_drag, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(obj, action_adjust_watch_brightness_drag, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(obj, action_adjust_watch_brightness_drag, LV_EVENT_PRESS_LOST, NULL);
}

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

    if (dir == LV_DIR_LEFT && current_screen == objects.watch) {
        loadScreen(SCREEN_ID_SETTINGS);
    } else if (dir == LV_DIR_RIGHT && current_screen == objects.settings) {
        loadScreen(SCREEN_ID_WATCH);
    }
}

extern "C" void action_adjust_watch_brightness_drag(lv_event_t *e) {
    static bool drag_active = false;
    static int last_y = 0;
    static int accumulated_dy = 0;

    lv_event_code_t code = lv_event_get_code(e);

    // Always cancel drag state when leaving the watch screen
    if (lv_scr_act() != objects.watch) {
        drag_active = false;
        accumulated_dy = 0;
        return;
    }

    lv_indev_t *input = lv_indev_get_act();
    if (!input) {
        drag_active = false;
        accumulated_dy = 0;
        return;
    }

    lv_point_t point = {};
    lv_indev_get_point(input, &point);

    if (code == LV_EVENT_PRESSED) {
        drag_active = true;
        last_y = point.y;
        accumulated_dy = 0;
        return;
    }

    if (code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        drag_active = false;
        accumulated_dy = 0;
        return;
    }

    if (!drag_active || code != LV_EVENT_PRESSING) {
        return;
    }

    int dy = last_y - point.y;
    last_y = point.y;

    // Clamp accumulation at brightness boundaries to avoid over-drag dead-zone
    if ((dy > 0 && is_watch_brightness_at_max()) ||
        (dy < 0 && is_watch_brightness_at_min())) {
        accumulated_dy = 0;
        return;
    }

    accumulated_dy += dy;

    while (accumulated_dy >= kWatchBrightnessDragThreshold) {
        adjust_watch_brightness(kWatchBrightnessStep);
        accumulated_dy -= kWatchBrightnessDragThreshold;
        if (is_watch_brightness_at_max()) {
            accumulated_dy = 0;
            break;
        }
    }

    while (accumulated_dy <= -kWatchBrightnessDragThreshold) {
        adjust_watch_brightness(-kWatchBrightnessStep);
        accumulated_dy += kWatchBrightnessDragThreshold;
        if (is_watch_brightness_at_min()) {
            accumulated_dy = 0;
            break;
        }
    }
}

extern "C" void bind_manual_ui_events() {
    bind_swipe_navigation(objects.watch);
    bind_swipe_navigation(objects.watch_container);
    bind_swipe_navigation(objects.background);
    bind_swipe_navigation(objects.date_value);
    bind_swipe_navigation(objects.battery_level);
    bind_swipe_navigation(objects.watch_time);

    bind_watch_brightness_drag(objects.watch);
    bind_watch_brightness_drag(objects.watch_container);
    bind_watch_brightness_drag(objects.background);
    bind_watch_brightness_drag(objects.date_value);
    bind_watch_brightness_drag(objects.battery_level);
    bind_watch_brightness_drag(objects.watch_time);

    // Settings screen — swipe navigation only, no brightness drag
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

extern "C" void action_load_marauder(lv_event_t *e) {
    LV_UNUSED(e);
    marauder_app_open();
}

extern "C" void action_load_games(lv_event_t *e) {
    LV_UNUSED(e);
    games_app_open();
}

extern "C" void action_load_apps(lv_event_t *e) {
    LV_UNUSED(e);
    apps_app_open();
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
