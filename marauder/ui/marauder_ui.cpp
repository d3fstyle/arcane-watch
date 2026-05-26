#include "marauder_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;

lv_obj_t *create_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *text, lv_obj_t **label_out) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, 150, 54);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(0x1b2430), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(label);

    if (label_out) {
        *label_out = label;
    }

    return button;
}

} // namespace

void marauder_ui_create(MarauderUiRefs *ui) {
    if (!ui) {
        return;
    }

    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x06080d), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Marauder");
    lv_obj_set_pos(ui->title_label, 24, 18);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui->title_label, LV_FONT_DEFAULT, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->status_label = lv_label_create(screen);
    lv_obj_set_pos(ui->status_label, 24, 56);
    lv_obj_set_size(ui->status_label, 362, 44);
    lv_label_set_long_mode(ui->status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(0xc7d1db), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->status_label, "Ready");

    ui->wifi_scan_button = create_action_button(screen, 24, 116, "WiFi Scan", &ui->wifi_scan_label);
    ui->bluetooth_button = create_action_button(screen, 186, 116, "Bluetooth", &ui->bluetooth_label);
    ui->back_button = create_action_button(screen, 24, 426, "Back", &ui->back_label);
    lv_obj_set_size(ui->back_button, 120, 48);

    ui->results_list = lv_list_create(screen);
    lv_obj_set_pos(ui->results_list, 24, 184);
    lv_obj_set_size(ui->results_list, 362, 226);
    lv_obj_set_style_radius(ui->results_list, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->results_list, lv_color_hex(0x0f141c), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->results_list, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui->results_list, lv_color_hex(0x27303d), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->results_list, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui->results_list, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->results_list, 10, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *placeholder = lv_list_add_text(ui->results_list, "Tools");
    lv_obj_set_style_text_color(placeholder, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *hint = lv_list_add_button(ui->results_list, nullptr, "Press WiFi Scan to discover nearby APs");
    lv_obj_set_style_bg_opa(hint, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(hint, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(hint, lv_color_hex(0xc7d1db), LV_PART_MAIN | LV_STATE_DEFAULT);
}
