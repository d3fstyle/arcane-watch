#pragma once

#include <lvgl.h>

// ---------------------------------------------------------------------------
// Marauder UI color palette
// ---------------------------------------------------------------------------
#define MARAUDER_COLOR_BG             0x06080d  // Screen background (deep near-black)
#define MARAUDER_COLOR_SURFACE        0x0f141c  // List / panel background
#define MARAUDER_COLOR_BTN            0x1b2430  // Button background
#define MARAUDER_COLOR_BORDER         0x27303d  // List border
#define MARAUDER_COLOR_TEXT_SECONDARY 0xc7d1db  // Hint / body text
#define MARAUDER_COLOR_ACCENT         0xf6a210  // Primary accent (amber)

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
