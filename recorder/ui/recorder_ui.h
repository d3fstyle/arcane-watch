#pragma once

#include <lvgl.h>

#include "../src/recorder_audio_analysis.h"

#define RECORDER_COLOR_BG 0x06080d
#define RECORDER_COLOR_SURFACE 0x0f141c
#define RECORDER_COLOR_BTN 0x1b2430
#define RECORDER_COLOR_BORDER 0x27303d
#define RECORDER_COLOR_TEXT_SECONDARY 0xc7d1db
#define RECORDER_COLOR_ACCENT 0x5fd7ff
#define RECORDER_COLOR_RECORDING 0xff4444

struct RecorderUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *status_label;
    lv_obj_t *level_title_label;
    lv_obj_t *level_label;
    lv_obj_t *level_bar;
    lv_obj_t *spectrum_chart;
    lv_chart_series_t *spectrum_series;
    lv_obj_t *time_label;
    lv_obj_t *record_button;
    lv_obj_t *record_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
};

void recorder_ui_create(RecorderUiRefs *ui);
void recorder_ui_update_meter(RecorderUiRefs *ui, float db, uint8_t bar_pct);
void recorder_ui_update_spectrum(RecorderUiRefs *ui, const uint8_t *bars, size_t count);
void recorder_ui_set_recording_visible(RecorderUiRefs *ui, bool recording);
