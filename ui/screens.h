#ifndef EEZ_LVGL_UI_SCREENS_H
#define EEZ_LVGL_UI_SCREENS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Screens

enum ScreensEnum {
    _SCREEN_ID_FIRST = 1,
    SCREEN_ID_WATCH = 1,
    SCREEN_ID_SETTINGS = 2,
    _SCREEN_ID_LAST = 2
};

typedef struct _objects_t {
    lv_obj_t *watch;
    lv_obj_t *settings;
    lv_obj_t *watch_container;
    lv_obj_t *background;
    lv_obj_t *activate_ble;
    lv_obj_t *linked;
    lv_obj_t *date_value;
    lv_obj_t *battery_level;
    lv_obj_t *watch_time;
    lv_obj_t *battery_30;
    lv_obj_t *battery_66;
    lv_obj_t *battery_100;
    lv_obj_t *connected;
    lv_obj_t *steps_label;
    lv_obj_t *steps_icon;
    lv_obj_t *bg_settings;
    lv_obj_t *settings_ntp_button;
    lv_obj_t *ntp_button_label;
    lv_obj_t *find_phone_button;
    lv_obj_t *find_phone_button_label;
    lv_obj_t *marauder_button;
    lv_obj_t *marauder_button_label;
    lv_obj_t *games_button;
    lv_obj_t *games_button_label;
    lv_obj_t *apps_button;
    lv_obj_t *apps_button_label;
} objects_t;

extern objects_t objects;

void create_screen_watch();
void tick_screen_watch();

void create_screen_settings();
void tick_screen_settings();

void tick_screen_by_id(enum ScreensEnum screenId);
void tick_screen(int screen_index);

void create_screens();

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_SCREENS_H*/