#pragma once

#include <lvgl.h>

#define BABY_COLOR_BG 0x06080d
#define BABY_COLOR_ACCENT 0x5fd7ff
#define BABY_COLOR_ERROR 0xff6b6b

struct BabyMonitorUiRefs {
    lv_obj_t *screen;
    lv_obj_t *status_label;
    lv_obj_t *video_canvas;
    lv_obj_t *stop_button;
    lv_obj_t *back_button;
};

void babymonitor_ui_create(BabyMonitorUiRefs *ui);
void babymonitor_ui_set_status(BabyMonitorUiRefs *ui, const char *text);
void babymonitor_ui_set_error(BabyMonitorUiRefs *ui, const char *text);
