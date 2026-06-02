#include "soundmachine_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;
constexpr lv_coord_t kMarginX = 24;
constexpr int kRows = 4;
constexpr int kCols = 4;
constexpr int kButtonCount = 16;
constexpr int kSpacing = 8;

// 16 distinct colors for the buttons
static const uint32_t kButtonColors[16] = {
    0xFF0000,  // Red
    0xFF7F00,  // Orange
    0xFFFF00,  // Yellow
    0x7FFF00,  // Chartreuse
    0x00FF00,  // Lime
    0x00FF7F,  // Spring Green
    0x00FFFF,  // Cyan
    0x007FFF,  // Azure
    0x0000FF,  // Blue
    0x7F00FF,  // Violet
    0xFF00FF,  // Magenta
    0xFF007F,  // Rose
    0xFF5733,  // Burnt Orange
    0x33FF57,  // Bright Green
    0x5733FF,  // Bright Blue
    0xFF33A1,  // Hot Pink
};

} // namespace

void soundmachine_ui_create(SoundMachineUiRefs *ui) {
    if (!ui) {
        return;
    }

    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(SOUNDMACHINE_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Sound Machine");
    lv_obj_set_pos(ui->title_label, 24, kTopSafeInset);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(SOUNDMACHINE_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    // Calculate grid layout
    int availableWidth = kScreenWidth - 2 * kMarginX;
    int availableHeight = kScreenHeight - kTopSafeInset - kBottomSafeInset - 50; // space for title and bottom padding
    int cellW = (availableWidth - (kCols - 1) * kSpacing) / kCols;
    int cellH = (availableHeight - (kRows - 1) * kSpacing) / kRows;

    for (int i = 0; i < kButtonCount; ++i) {
        int row = i / kCols;
        int col = i % kCols;
        lv_obj_t *btn = lv_btn_create(screen);
        lv_obj_set_size(btn, cellW, cellH);
        int x = kMarginX + col * (cellW + kSpacing);
        int y = kTopSafeInset + 40 + row * (cellH + kSpacing);
        lv_obj_set_pos(btn, x, y);
        lv_obj_set_style_radius(btn, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_color(btn, lv_color_hex(kButtonColors[i]), LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
        // No label, no text
        ui->buttons[i] = btn;
    }

    // Back button at bottom
    ui->back_button = lv_btn_create(screen);
    lv_obj_set_size(ui->back_button, 120, 48);
    lv_obj_set_pos(ui->back_button, 24, kScreenHeight - kBottomSafeInset - 48);
    lv_obj_set_style_radius(ui->back_button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->back_button, lv_color_hex(0x1b2430), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->back_button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui->back_button, lv_color_hex(SOUNDMACHINE_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->back_button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(ui->back_button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    ui->back_label = lv_label_create(ui->back_button);
    lv_label_set_text_static(ui->back_label, "Back");
    lv_obj_set_style_text_color(ui->back_label, lv_color_hex(SOUNDMACHINE_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(ui->back_label);
}
