#include "recorder_ui.h"

#include <stdio.h>
#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;
constexpr lv_coord_t kSpectrumHeight = 200;
constexpr int kSpectrumBarCount = RECORDER_SPECTRUM_BARS;

lv_color_t rainbow_color(int index, int count) {
    if (count <= 1) {
        return lv_color_hex(0xff0000);
    }
    // Red -> orange -> yellow -> green -> blue -> violet across bars (low→high freq).
    const float t = (float)index / (float)(count - 1);
    const float hue = t * 270.0f;
    return lv_color_hsv_to_rgb((uint16_t)(hue + 0.5f), 100, 100);
}

void spectrum_draw_event(lv_event_t *event) {
    lv_draw_task_t *draw_task = lv_event_get_draw_task(event);
    lv_draw_dsc_base_t *base_dsc = (lv_draw_dsc_base_t *)lv_draw_task_get_draw_dsc(draw_task);
    if (!base_dsc || base_dsc->part != LV_PART_ITEMS) {
        return;
    }

    lv_draw_fill_dsc_t *fill_dsc = lv_draw_task_get_fill_dsc(draw_task);
    if (!fill_dsc) {
        return;
    }

    const int index = (int)base_dsc->id2;
    if (index < 0 || index >= kSpectrumBarCount) {
        return;
    }
    fill_dsc->color = rainbow_color(index, kSpectrumBarCount);
}

lv_obj_t *create_recorder_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                                 const char *text, uint32_t color, lv_obj_t **label_out) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(RECORDER_COLOR_BTN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(label);

    if (label_out) {
        *label_out = label;
    }

    return button;
}

} // namespace

void recorder_ui_create(RecorderUiRefs *ui) {
    if (!ui) {
        return;
    }

    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(RECORDER_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Recorder");
    lv_obj_set_pos(ui->title_label, 24, kTopSafeInset);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(RECORDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->status_label = lv_label_create(screen);
    lv_obj_set_pos(ui->status_label, 24, kTopSafeInset + 40);
    lv_obj_set_size(ui->status_label, 362, 24);
    lv_label_set_text_static(ui->status_label, "Ready");
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(RECORDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->level_title_label = lv_label_create(screen);
    lv_obj_set_pos(ui->level_title_label, 24, 130);
    lv_label_set_text_static(ui->level_title_label, "Level");
    lv_obj_set_style_text_color(ui->level_title_label, lv_color_hex(RECORDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->level_label = lv_label_create(screen);
    lv_obj_set_pos(ui->level_label, 300, 130);
    lv_obj_set_size(ui->level_label, 86, 24);
    lv_obj_set_style_text_align(ui->level_label, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->level_label, "30 dB");
    lv_obj_set_style_text_color(ui->level_label, lv_color_hex(RECORDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->level_bar = lv_bar_create(screen);
    lv_obj_set_pos(ui->level_bar, 24, 158);
    lv_obj_set_size(ui->level_bar, 362, 16);
    lv_bar_set_range(ui->level_bar, 0, 100);
    lv_bar_set_value(ui->level_bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_radius(ui->level_bar, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(ui->level_bar, 8, LV_PART_INDICATOR | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->level_bar, lv_color_hex(RECORDER_COLOR_SURFACE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->level_bar, lv_color_hex(RECORDER_COLOR_ACCENT), LV_PART_INDICATOR | LV_STATE_DEFAULT);

    ui->spectrum_chart = lv_chart_create(screen);
    lv_obj_set_pos(ui->spectrum_chart, 24, 185);
    lv_obj_set_size(ui->spectrum_chart, 362, kSpectrumHeight);
    lv_chart_set_type(ui->spectrum_chart, LV_CHART_TYPE_BAR);
    lv_chart_set_point_count(ui->spectrum_chart, kSpectrumBarCount);
    lv_chart_set_range(ui->spectrum_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_chart_set_div_line_count(ui->spectrum_chart, 3, 0);
    lv_obj_set_style_bg_color(ui->spectrum_chart, lv_color_hex(RECORDER_COLOR_SURFACE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->spectrum_chart, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui->spectrum_chart, lv_color_hex(RECORDER_COLOR_BORDER), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->spectrum_chart, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(ui->spectrum_chart, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_line_width(ui->spectrum_chart, 0, LV_PART_ITEMS | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_column(ui->spectrum_chart, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(ui->spectrum_chart, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui->spectrum_chart, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    lv_obj_add_event_cb(ui->spectrum_chart, spectrum_draw_event, LV_EVENT_DRAW_TASK_ADDED, nullptr);

    ui->spectrum_series = lv_chart_add_series(
        ui->spectrum_chart,
        lv_color_hex(0xff0000),
        LV_CHART_AXIS_PRIMARY_Y);
    if (ui->spectrum_series) {
        int32_t zero_values[kSpectrumBarCount] = {};
        lv_chart_set_series_values(ui->spectrum_chart, ui->spectrum_series, zero_values, kSpectrumBarCount);
    }
    lv_chart_refresh(ui->spectrum_chart);

    ui->time_label = lv_label_create(screen);
    lv_obj_set_pos(ui->time_label, 0, 395);
    lv_obj_set_size(ui->time_label, kScreenWidth, 28);
    lv_obj_set_style_text_align(ui->time_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->time_label, "00:00");
    lv_obj_set_style_text_color(ui->time_label, lv_color_hex(RECORDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui->time_label, LV_OBJ_FLAG_HIDDEN);

    lv_coord_t btn_y = kScreenHeight - kBottomSafeInset - 48;
    ui->back_button = create_recorder_button(screen, 24, btn_y, 120, 48, "Back", RECORDER_COLOR_ACCENT, &ui->back_label);
    ui->record_button = create_recorder_button(screen, 260, btn_y, 130, 48, "Record", RECORDER_COLOR_RECORDING, &ui->record_label);
}

void recorder_ui_update_meter(RecorderUiRefs *ui, float db, uint8_t bar_pct) {
    if (!ui || !ui->level_label || !ui->level_bar) {
        return;
    }

    char buf[16];
    snprintf(buf, sizeof(buf), "%.0f dB", db);
    if (strcmp(lv_label_get_text(ui->level_label), buf) != 0) {
        lv_label_set_text(ui->level_label, buf);
    }
    if (lv_bar_get_value(ui->level_bar) != bar_pct) {
        lv_bar_set_value(ui->level_bar, bar_pct, LV_ANIM_OFF);
    }

    const uint32_t color = bar_pct >= 85 ? RECORDER_COLOR_RECORDING : RECORDER_COLOR_ACCENT;
    lv_obj_set_style_bg_color(ui->level_bar, lv_color_hex(color), LV_PART_INDICATOR | LV_STATE_DEFAULT);
}

void recorder_ui_update_spectrum(RecorderUiRefs *ui, const uint8_t *bars, size_t count) {
    if (!ui || !bars || !ui->spectrum_chart || !ui->spectrum_series) {
        return;
    }

    const size_t n = count < RECORDER_SPECTRUM_BARS ? count : RECORDER_SPECTRUM_BARS;
    int32_t values[RECORDER_SPECTRUM_BARS];
    for (size_t i = 0; i < n; ++i) {
        values[i] = bars[i];
    }
    for (size_t i = n; i < RECORDER_SPECTRUM_BARS; ++i) {
        values[i] = 0;
    }

    lv_chart_set_series_values(ui->spectrum_chart, ui->spectrum_series, values, RECORDER_SPECTRUM_BARS);
    lv_chart_refresh(ui->spectrum_chart);
    lv_obj_invalidate(ui->spectrum_chart);
}

void recorder_ui_set_recording_visible(RecorderUiRefs *ui, bool recording) {
    if (!ui || !ui->time_label) {
        return;
    }

    if (recording) {
        lv_obj_remove_flag(ui->time_label, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_add_flag(ui->time_label, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text_static(ui->time_label, "00:00");
    }
}
