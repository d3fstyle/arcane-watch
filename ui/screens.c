#include <string.h>

#include "screens.h"
#include "images.h"
#include "fonts.h"
#include "actions.h"
#include "vars.h"
#include "styles.h"
#include "ui.h"

#include <string.h>

objects_t objects;

//
// Event handlers
//

lv_obj_t *tick_value_change_obj;

//
// Screens
//

void create_screen_watch() {
    lv_obj_t *obj = lv_obj_create(0);
    objects.watch = obj;
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_size(obj, 410, 502);
    {
        lv_obj_t *parent_obj = obj;
        {
            // watch_container
            lv_obj_t *obj = lv_obj_create(parent_obj);
            objects.watch_container = obj;
            lv_obj_set_pos(obj, 0, 0);
            lv_obj_set_size(obj, 410, 502);
            lv_obj_set_style_pad_left(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_top(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_right(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_bottom(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_radius(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_add_event_cb(obj, action_change_screen, LV_EVENT_GESTURE, (void *)0);
            lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
            lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICK_FOCUSABLE|LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_SCROLL_CHAIN_HOR|LV_OBJ_FLAG_SCROLL_CHAIN_VER|LV_OBJ_FLAG_SCROLL_ELASTIC|LV_OBJ_FLAG_SCROLL_MOMENTUM|LV_OBJ_FLAG_SCROLL_WITH_ARROW|LV_OBJ_FLAG_SNAPPABLE);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // background
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.background = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_bg);
                }
                {
                    // activate_ble
                    lv_obj_t *obj = lv_button_create(parent_obj);
                    objects.activate_ble = obj;
                    lv_obj_set_pos(obj, 56, 66);
                    lv_obj_set_size(obj, 96, 98);
                    lv_obj_add_event_cb(obj, action_set_ble_on, LV_EVENT_PRESSED, (void *)0);
                    lv_obj_set_style_shadow_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    {
                        lv_obj_t *parent_obj = obj;
                        {
                            lv_obj_t *obj = lv_label_create(parent_obj);
                            lv_obj_set_pos(obj, 0, 0);
                            lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
                            lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                            lv_label_set_text_static(obj, "Button");
                        }
                    }
                }
                {
                    // linked
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.linked = obj;
                    lv_obj_set_pos(obj, 66, 78);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_linked);
                }
                {
                    // date_value
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.date_value = obj;
                    lv_obj_set_pos(obj, 185, 130);
                    lv_obj_set_size(obj, 180, 45);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xffb433), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_font(obj, &ui_font_optimus_40, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text(obj, "");
                }
                {
                    // battery_level
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.battery_level = obj;
                    lv_obj_set_pos(obj, 311, 404);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    add_style_style_battery_normal(obj);
                    lv_label_set_text(obj, "");
                }
                {
                    // watch_time
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.watch_time = obj;
                    lv_obj_set_pos(obj, 70, 217);
                    lv_obj_set_size(obj, 270, 100);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_text_font(obj, &ui_font_optimus_90, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xffb433), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_letter_space(obj, 20, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text(obj, "");
                }
                {
                    // battery_30
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.battery_30 = obj;
                    lv_obj_set_pos(obj, 315, 373);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_battery_slice);
                }
                {
                    // battery_66
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.battery_66 = obj;
                    lv_obj_set_pos(obj, 326, 373);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_battery_slice);
                }
                {
                    // battery_100
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.battery_100 = obj;
                    lv_obj_set_pos(obj, 337, 373);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_battery_slice);
                }
                {
                    // connected
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.connected = obj;
                    lv_obj_set_pos(obj, 174, 419);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_connected);
                }
                {
                    // steps_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.steps_label = obj;
                    lv_obj_set_pos(obj, 115, 373);
                    lv_obj_set_size(obj, 140, 40);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_text_font(obj, &ui_font_optimus_40, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xffb433), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_align(obj, LV_TEXT_ALIGN_LEFT, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "00000\n");
                }
                {
                    // steps_icon
                    lv_obj_t *obj = lv_image_create(parent_obj);
                    objects.steps_icon = obj;
                    lv_obj_set_pos(obj, 77, 373);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_image_set_src(obj, &img_steps_icon);
                }
            }
        }
    }
    
    tick_screen_watch();
}

void tick_screen_watch() {
    {
        bool new_val = get_var__no_host_connected_();
        bool cur_val = lv_obj_has_flag(objects.linked, LV_OBJ_FLAG_HIDDEN);
        if (new_val != cur_val) {
            tick_value_change_obj = objects.linked;
            if (new_val) {
                lv_obj_add_flag(objects.linked, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_remove_flag(objects.linked, LV_OBJ_FLAG_HIDDEN);
            }
            tick_value_change_obj = NULL;
        }
    }
    {
        const char *new_val = get_var__date_value_();
        const char *cur_val = lv_label_get_text(objects.date_value);
        if (strcmp(new_val, cur_val) != 0) {
            tick_value_change_obj = objects.date_value;
            lv_label_set_text(objects.date_value, new_val);
            tick_value_change_obj = NULL;
        }
    }
    {
        const char *new_val = get_var__battery_level_();
        const char *cur_val = lv_label_get_text(objects.battery_level);
        if (strcmp(new_val, cur_val) != 0) {
            tick_value_change_obj = objects.battery_level;
            lv_label_set_text(objects.battery_level, new_val);
            tick_value_change_obj = NULL;
        }
    }
    {
        const char *new_val = get_var__watch_time_();
        const char *cur_val = lv_label_get_text(objects.watch_time);
        if (strcmp(new_val, cur_val) != 0) {
            tick_value_change_obj = objects.watch_time;
            lv_label_set_text(objects.watch_time, new_val);
            tick_value_change_obj = NULL;
        }
    }
    {
        bool new_val = get_var__battery_percent____20();
        bool cur_val = lv_obj_has_flag(objects.battery_30, LV_OBJ_FLAG_HIDDEN);
        if (new_val != cur_val) {
            tick_value_change_obj = objects.battery_30;
            if (new_val) {
                lv_obj_add_flag(objects.battery_30, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_remove_flag(objects.battery_30, LV_OBJ_FLAG_HIDDEN);
            }
            tick_value_change_obj = NULL;
        }
    }
    {
        bool new_val = get_var__battery_percent____60();
        bool cur_val = lv_obj_has_flag(objects.battery_66, LV_OBJ_FLAG_HIDDEN);
        if (new_val != cur_val) {
            tick_value_change_obj = objects.battery_66;
            if (new_val) {
                lv_obj_add_flag(objects.battery_66, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_remove_flag(objects.battery_66, LV_OBJ_FLAG_HIDDEN);
            }
            tick_value_change_obj = NULL;
        }
    }
    {
        bool new_val = get_var__battery_percent____90();
        bool cur_val = lv_obj_has_flag(objects.battery_100, LV_OBJ_FLAG_HIDDEN);
        if (new_val != cur_val) {
            tick_value_change_obj = objects.battery_100;
            if (new_val) {
                lv_obj_add_flag(objects.battery_100, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_remove_flag(objects.battery_100, LV_OBJ_FLAG_HIDDEN);
            }
            tick_value_change_obj = NULL;
        }
    }
    {
        bool new_val = get_var__no_connection_();
        bool cur_val = lv_obj_has_flag(objects.connected, LV_OBJ_FLAG_HIDDEN);
        if (new_val != cur_val) {
            tick_value_change_obj = objects.connected;
            if (new_val) {
                lv_obj_add_flag(objects.connected, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_remove_flag(objects.connected, LV_OBJ_FLAG_HIDDEN);
            }
            tick_value_change_obj = NULL;
        }
    }
}

void create_screen_settings() {
    lv_obj_t *obj = lv_obj_create(0);
    objects.settings = obj;
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_size(obj, 410, 502);
    lv_obj_set_style_text_color(obj, lv_color_hex(0xffb433), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(obj, &ui_font_optimus_40, LV_PART_MAIN | LV_STATE_DEFAULT);
    {
        lv_obj_t *parent_obj = obj;
        {
            // bg_settings
            lv_obj_t *obj = lv_image_create(parent_obj);
            objects.bg_settings = obj;
            lv_obj_set_pos(obj, 0, 0);
            lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_image_set_src(obj, &img_bg_settings);
        }
        {
            // settings_ntp_button
            lv_obj_t *obj = lv_button_create(parent_obj);
            objects.settings_ntp_button = obj;
            lv_obj_set_pos(obj, 47, 294);
            lv_obj_set_size(obj, 316, 88);
            lv_obj_add_event_cb(obj, action_sync_ntp, LV_EVENT_CLICKED, (void *)0);
            lv_obj_set_style_bg_image_src(obj, &img_button, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_image_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // ntp_button_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.ntp_button_label = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "NTP update");
                }
            }
        }
        {
            // find_phone_button
            lv_obj_t *obj = lv_button_create(parent_obj);
            objects.find_phone_button = obj;
            lv_obj_set_pos(obj, 46, 381);
            lv_obj_set_size(obj, 316, 88);
            lv_obj_add_event_cb(obj, action_find_phone, LV_EVENT_CLICKED, (void *)0);
            lv_obj_set_style_bg_image_src(obj, &img_button, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_image_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // find_phone_button_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.find_phone_button_label = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "Find Phone");
                }
            }
        }
        {
            // marauder_button
            lv_obj_t *obj = lv_button_create(parent_obj);
            objects.marauder_button = obj;
            lv_obj_set_pos(obj, 47, 35);
            lv_obj_set_size(obj, 316, 88);
            lv_obj_add_event_cb(obj, action_load_marauder, LV_EVENT_CLICKED, (void *)0);
            lv_obj_set_style_bg_image_src(obj, &img_button, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_image_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // marauder_button_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.marauder_button_label = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "Marauder");
                }
            }
        }
        {
            // games_button
            lv_obj_t *obj = lv_button_create(parent_obj);
            objects.games_button = obj;
            lv_obj_set_pos(obj, 47, 121);
            lv_obj_set_size(obj, 316, 88);
            lv_obj_add_event_cb(obj, action_load_games, LV_EVENT_CLICKED, (void *)0);
            lv_obj_set_style_bg_image_src(obj, &img_button, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_image_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // games_button_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.games_button_label = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "Games");
                }
            }
        }
        {
            // apps_button
            lv_obj_t *obj = lv_button_create(parent_obj);
            objects.apps_button = obj;
            lv_obj_set_pos(obj, 46, 207);
            lv_obj_set_size(obj, 316, 88);
            lv_obj_add_event_cb(obj, action_sync_ntp, LV_EVENT_CLICKED, (void *)0);
            lv_obj_set_style_bg_image_src(obj, &img_button, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_image_opa(obj, 255, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_border_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            {
                lv_obj_t *parent_obj = obj;
                {
                    // apps_button_label
                    lv_obj_t *obj = lv_label_create(parent_obj);
                    objects.apps_button_label = obj;
                    lv_obj_set_pos(obj, 0, 0);
                    lv_obj_set_size(obj, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                    lv_label_set_long_mode(obj, LV_LABEL_LONG_CLIP);
                    lv_obj_set_style_align(obj, LV_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_text_color(obj, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_obj_set_style_bg_opa(obj, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
                    lv_label_set_text_static(obj, "Apps");
                }
            }
        }
    }
    
    tick_screen_settings();
}

void tick_screen_settings() {
}

typedef void (*tick_screen_func_t)();
tick_screen_func_t tick_screen_funcs[] = {
    tick_screen_watch,
    tick_screen_settings,
};
void tick_screen(int screen_index) {
    if (screen_index >= 0 && screen_index < 2) {
        tick_screen_funcs[screen_index]();
    }
}
void tick_screen_by_id(enum ScreensEnum screenId) {
    tick_screen(screenId - 1);
}

//
// Fonts
//

ext_font_desc_t fonts[] = {
    { "optimus_90", &ui_font_optimus_90 },
    { "optimus_40", &ui_font_optimus_40 },
    { "optimus_20", &ui_font_optimus_20 },
#if LV_FONT_MONTSERRAT_8
    { "MONTSERRAT_8", &lv_font_montserrat_8 },
#endif
#if LV_FONT_MONTSERRAT_10
    { "MONTSERRAT_10", &lv_font_montserrat_10 },
#endif
#if LV_FONT_MONTSERRAT_12
    { "MONTSERRAT_12", &lv_font_montserrat_12 },
#endif
#if LV_FONT_MONTSERRAT_14
    { "MONTSERRAT_14", &lv_font_montserrat_14 },
#endif
#if LV_FONT_MONTSERRAT_16
    { "MONTSERRAT_16", &lv_font_montserrat_16 },
#endif
#if LV_FONT_MONTSERRAT_18
    { "MONTSERRAT_18", &lv_font_montserrat_18 },
#endif
#if LV_FONT_MONTSERRAT_20
    { "MONTSERRAT_20", &lv_font_montserrat_20 },
#endif
#if LV_FONT_MONTSERRAT_22
    { "MONTSERRAT_22", &lv_font_montserrat_22 },
#endif
#if LV_FONT_MONTSERRAT_24
    { "MONTSERRAT_24", &lv_font_montserrat_24 },
#endif
#if LV_FONT_MONTSERRAT_26
    { "MONTSERRAT_26", &lv_font_montserrat_26 },
#endif
#if LV_FONT_MONTSERRAT_28
    { "MONTSERRAT_28", &lv_font_montserrat_28 },
#endif
#if LV_FONT_MONTSERRAT_30
    { "MONTSERRAT_30", &lv_font_montserrat_30 },
#endif
#if LV_FONT_MONTSERRAT_32
    { "MONTSERRAT_32", &lv_font_montserrat_32 },
#endif
#if LV_FONT_MONTSERRAT_34
    { "MONTSERRAT_34", &lv_font_montserrat_34 },
#endif
#if LV_FONT_MONTSERRAT_36
    { "MONTSERRAT_36", &lv_font_montserrat_36 },
#endif
#if LV_FONT_MONTSERRAT_38
    { "MONTSERRAT_38", &lv_font_montserrat_38 },
#endif
#if LV_FONT_MONTSERRAT_40
    { "MONTSERRAT_40", &lv_font_montserrat_40 },
#endif
#if LV_FONT_MONTSERRAT_42
    { "MONTSERRAT_42", &lv_font_montserrat_42 },
#endif
#if LV_FONT_MONTSERRAT_44
    { "MONTSERRAT_44", &lv_font_montserrat_44 },
#endif
#if LV_FONT_MONTSERRAT_46
    { "MONTSERRAT_46", &lv_font_montserrat_46 },
#endif
#if LV_FONT_MONTSERRAT_48
    { "MONTSERRAT_48", &lv_font_montserrat_48 },
#endif
};

//
// Color themes
//

uint32_t active_theme_index = 0;

//
//
//

void create_screens() {

// Set default LVGL theme
    lv_display_t *dispp = lv_display_get_default();
    lv_theme_t *theme = lv_theme_default_init(dispp, lv_palette_main(LV_PALETTE_BLUE), lv_palette_main(LV_PALETTE_RED), false, LV_FONT_DEFAULT);
    lv_display_set_theme(dispp, theme);
    
    // Initialize screens
    // Create screens
    create_screen_watch();
    create_screen_settings();
}