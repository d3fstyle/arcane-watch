#pragma once

#include <lvgl.h>

struct MarauderUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *status_label;
    lv_obj_t *results_list;
    lv_obj_t *wifi_scan_button;
    lv_obj_t *wifi_scan_label;
    lv_obj_t *bluetooth_button;
    lv_obj_t *bluetooth_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
    lv_obj_t *bt_all_button;
    lv_obj_t *bt_all_label;
    lv_obj_t *bt_airtag_button;
    lv_obj_t *bt_airtag_label;
    lv_obj_t *bt_flipper_button;
    lv_obj_t *bt_flipper_label;
    lv_obj_t *bt_meta_button;
    lv_obj_t *bt_meta_label;
};

void marauder_ui_create(MarauderUiRefs *ui);
