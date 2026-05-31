#include "recorder_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;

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
    lv_obj_set_size(ui->status_label, 362, 30);
    lv_label_set_text_static(ui->status_label, "Ready");
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(RECORDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);

    // Recording time display centered on screen
    ui->time_label = lv_label_create(screen);
    lv_obj_set_pos(ui->time_label, 0, kScreenHeight / 2 - 30);
    lv_obj_set_size(ui->time_label, kScreenWidth, 60);
    lv_obj_set_style_text_align(ui->time_label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->time_label, "00:00");
    lv_obj_set_style_text_color(ui->time_label, lv_color_hex(RECORDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    // Bottom buttons
    lv_coord_t btn_y = kScreenHeight - kBottomSafeInset - 48;
    ui->back_button = create_recorder_button(screen, 24, btn_y, 120, 48, "Back", RECORDER_COLOR_ACCENT, &ui->back_label);
    ui->record_button = create_recorder_button(screen, 260, btn_y, 130, 48, "Record", RECORDER_COLOR_RECORDING, &ui->record_label);
}
