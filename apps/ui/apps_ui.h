#pragma once

#include <lvgl.h>

#define APPS_COLOR_BG 0x06080d
#define APPS_COLOR_SURFACE 0x0f141c
#define APPS_COLOR_BTN 0x1b2430
#define APPS_COLOR_BORDER 0x27303d
#define APPS_COLOR_TEXT_SECONDARY 0xc7d1db
#define APPS_COLOR_ACCENT 0x5fd7ff

struct AppsUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *recorder_button;
    lv_obj_t *recorder_label;
    lv_obj_t *soundmachine_button;
    lv_obj_t *soundmachine_label;
    lv_obj_t *babymonitor_button;
    lv_obj_t *babymonitor_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
};

void apps_ui_create(AppsUiRefs *ui);
