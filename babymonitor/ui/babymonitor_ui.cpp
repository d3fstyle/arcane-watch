#include "babymonitor_ui.h"

#include <string.h>

#include "../../pin_config.h"

namespace {

constexpr lv_coord_t kScreenWidth = LCD_WIDTH;
constexpr lv_coord_t kScreenHeight = LCD_HEIGHT;
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;

lv_obj_t *create_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, const char *text) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1b2430), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(BABY_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(BABY_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(label);
    return button;
}

} // namespace

void babymonitor_ui_create(BabyMonitorUiRefs *ui) {
    if (!ui) {
        return;
    }
    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(BABY_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->status_label = lv_label_create(screen);
    lv_label_set_text_static(ui->status_label, "Connecting WiFi...");
    lv_obj_set_pos(ui->status_label, 20, kTopSafeInset);
    lv_obj_set_width(ui->status_label, kScreenWidth - 40);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(BABY_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->video_canvas = lv_obj_create(screen);
    lv_obj_set_pos(ui->video_canvas, 0, kTopSafeInset + 36);
    lv_obj_set_size(ui->video_canvas, kScreenWidth, kScreenHeight - kTopSafeInset - kBottomSafeInset - 48);
    lv_obj_set_style_bg_color(ui->video_canvas, lv_color_hex(0x0f141c), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->video_canvas, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(ui->video_canvas, LV_OBJ_FLAG_SCROLLABLE);

    ui->stop_button = create_button(screen, 24, kScreenHeight - kBottomSafeInset - 48, 160, 48, "Stop");
    ui->back_button = create_button(screen, kScreenWidth - 24 - 120, kScreenHeight - kBottomSafeInset - 48, 120, 48, "Back");
}

void babymonitor_ui_set_status(BabyMonitorUiRefs *ui, const char *text) {
    if (!ui || !ui->status_label || !text) {
        return;
    }
    lv_label_set_text(ui->status_label, text);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(BABY_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
}

void babymonitor_ui_set_error(BabyMonitorUiRefs *ui, const char *text) {
    if (!ui || !ui->status_label || !text) {
        return;
    }
    lv_label_set_text(ui->status_label, text);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(BABY_COLOR_ERROR), LV_PART_MAIN | LV_STATE_DEFAULT);
}
