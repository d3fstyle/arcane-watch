#include "ui/ui.h"
#include "ui/screens.h"
#include "ui/styles.h"
#include "ui_bindings.h"
#include <Arduino.h>
#include "games/src/games_app.h"
#include "marauder/src/marauder_app.h"
#include "apps/src/apps_app.h"
#include "ble_host.h"

extern "C" void enter_deep_sleep();
extern "C" void sync_ntp_now();
extern "C" void adjust_watch_brightness(int delta);
extern "C" bool is_watch_brightness_at_max();
extern "C" bool is_watch_brightness_at_min();

static constexpr int kWatchBrightnessStep = 32;

static void load_screen_settings_async(void *) {
    loadScreen(SCREEN_ID_SETTINGS);
}
static void load_screen_watch_async(void *) {
    loadScreen(SCREEN_ID_WATCH);
}

// No-op stub required by EEZ-generated screens.c which registers
// action_change_screen on watch_container. Our gesture handler is
// registered on objects.watch via bind_manual_ui_events().
extern "C" void action_change_screen(lv_event_t *e) {
    LV_UNUSED(e);
}

static void action_handle_watch_gesture(lv_event_t *e) {
    lv_indev_t *input = lv_indev_get_act();
    if (!input) return;

    lv_dir_t dir = lv_indev_get_gesture_dir(input);

    if (dir == LV_DIR_LEFT) {
        lv_async_call(load_screen_settings_async, NULL);
    } else if (dir == LV_DIR_TOP) {
        if (!is_watch_brightness_at_max()) {
            adjust_watch_brightness(kWatchBrightnessStep);
        }
    } else if (dir == LV_DIR_BOTTOM) {
        if (!is_watch_brightness_at_min()) {
            adjust_watch_brightness(-kWatchBrightnessStep);
        }
    }
}

static void action_handle_settings_gesture(lv_event_t *e) {
    lv_indev_t *input = lv_indev_get_act();
    if (!input) return;

    lv_dir_t dir = lv_indev_get_gesture_dir(input);
    if (dir == LV_DIR_RIGHT) {
        lv_async_call(load_screen_watch_async, NULL);
    }
}

extern "C" void bind_manual_ui_events() {
    lv_obj_add_event_cb(objects.watch, action_handle_watch_gesture, LV_EVENT_GESTURE, NULL);
    lv_obj_add_event_cb(objects.settings, action_handle_settings_gesture, LV_EVENT_GESTURE, NULL);

    // Event bubble flags so gestures on children reach the screen-level handler
    lv_obj_add_flag(objects.watch_container, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.watch_container, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.background, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.background, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.date_value, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.date_value, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.battery_level, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.battery_level, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.watch_time, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.watch_time, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.steps_label, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.steps_label, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.steps_icon, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.steps_icon, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.connected, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.connected, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.battery_30, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.battery_30, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.battery_66, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.battery_66, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.battery_100, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.battery_100, LV_OBJ_FLAG_GESTURE_BUBBLE);

    lv_obj_add_flag(objects.bg_settings, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.bg_settings, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.settings_ntp_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.settings_ntp_button, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.find_phone_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.find_phone_button, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.marauder_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.marauder_button, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.games_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.games_button, LV_OBJ_FLAG_GESTURE_BUBBLE);
    lv_obj_add_flag(objects.apps_button, LV_OBJ_FLAG_EVENT_BUBBLE);
    lv_obj_add_flag(objects.apps_button, LV_OBJ_FLAG_GESTURE_BUBBLE);

    // Override EEZ-generated handler: apps_button opens app launcher, not NTP sync
    lv_obj_remove_event_cb(objects.apps_button, action_sync_ntp);
    lv_obj_add_event_cb(objects.apps_button, action_load_apps, LV_EVENT_CLICKED, NULL);
}

extern "C" void action_go_to_deep_sleep(lv_event_t *e) {
    LV_UNUSED(e);
    enter_deep_sleep();
}

extern "C" void action_find_phone(lv_event_t *e) {
    LV_UNUSED(e);
    if (!ble_host_is_connected()) {
        lv_obj_t *mbox = lv_msgbox_create(NULL);
        lv_msgbox_add_title(mbox, "Find Phone");
        lv_msgbox_add_text(mbox, "Phone not connected");

        lv_obj_t *btn = lv_msgbox_add_footer_button(mbox, "OK");
        lv_obj_add_event_cb(btn, [](lv_event_t *ev) {
            lv_msgbox_close((lv_obj_t *)lv_event_get_user_data(ev));
        }, LV_EVENT_CLICKED, mbox);
        return;
    }

    ble_host_send_command("FIND_PHONE");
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

extern "C" void action_set_ble_on(lv_event_t *e) {
    LV_UNUSED(e);
    set_ble_on(true);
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
