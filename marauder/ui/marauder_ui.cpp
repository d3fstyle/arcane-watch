#include "marauder_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
// The display has a ~60px corner radius; keep content within these insets.
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;

lv_obj_t *create_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *text, lv_obj_t **label_out) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, 150, 54);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(MARAUDER_COLOR_BTN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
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
    lv_obj_set_style_bg_color(screen, lv_color_hex(MARAUDER_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Marauder");
    lv_obj_set_pos(ui->title_label, 24, kTopSafeInset);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui->title_label, LV_FONT_DEFAULT, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->status_label = lv_label_create(screen);
    lv_obj_set_pos(ui->status_label, 24, kTopSafeInset + 38);
    lv_obj_set_size(ui->status_label, 362, 44);
    lv_label_set_long_mode(ui->status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(MARAUDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->status_label, "Ready");

    // kTopSafeInset(56) + title(28) + status(44) + gap(8) = 136 for first action row
    constexpr lv_coord_t kActionRow1 = kTopSafeInset + 80;
    constexpr lv_coord_t kActionRow2 = kActionRow1 + 62;
    constexpr lv_coord_t kBackButtonY = kScreenHeight - kBottomSafeInset - 48;
    constexpr lv_coord_t kResultsListY = kActionRow1 + 62;
    constexpr lv_coord_t kResultsListH = kBackButtonY - kResultsListY - 10;

    ui->wifi_scan_button = create_action_button(screen, 24, kActionRow1, "WiFi Scan", &ui->wifi_scan_label);
    ui->bluetooth_button = create_action_button(screen, 186, kActionRow1, "Bluetooth", &ui->bluetooth_label);
    ui->back_button = create_action_button(screen, 24, kBackButtonY, "Back", &ui->back_label);
    lv_obj_set_size(ui->back_button, 120, 48);

    ui->bt_all_button = create_action_button(screen, 24, kActionRow1, "BT All", &ui->bt_all_label);
    ui->bt_airtag_button = create_action_button(screen, 186, kActionRow1, "AirTag", &ui->bt_airtag_label);
    ui->bt_flipper_button = create_action_button(screen, 24, kActionRow2, "Flipper", &ui->bt_flipper_label);
    ui->bt_meta_button = create_action_button(screen, 186, kActionRow2, "Meta", &ui->bt_meta_label);

    lv_obj_add_flag(ui->bt_all_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_airtag_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_flipper_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_meta_button, LV_OBJ_FLAG_HIDDEN);

    ui->results_list = lv_list_create(screen);
    lv_obj_set_pos(ui->results_list, 24, kResultsListY);
    lv_obj_set_size(ui->results_list, 362, kResultsListH);
    lv_obj_set_style_radius(ui->results_list, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->results_list, lv_color_hex(MARAUDER_COLOR_SURFACE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->results_list, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui->results_list, lv_color_hex(MARAUDER_COLOR_BORDER), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->results_list, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui->results_list, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->results_list, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(ui->results_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(ui->results_list, LV_DIR_VER);

    lv_obj_t *placeholder = lv_list_add_text(ui->results_list, "Tools");
    lv_obj_set_style_text_color(placeholder, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *hint = lv_list_add_text(ui->results_list, "Press Bluetooth to run Marauder BT_SCAN_ALL");
    lv_obj_set_style_text_color(hint, lv_color_hex(MARAUDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);
}
