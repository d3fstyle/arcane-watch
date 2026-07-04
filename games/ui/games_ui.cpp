#include "games_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;

lv_obj_t *create_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                               const char *text, lv_obj_t **label_out) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(GAMES_COLOR_BTN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(GAMES_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(GAMES_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(label);

    if (label_out) {
        *label_out = label;
    }

    return button;
}

} // namespace

void games_ui_create(GamesUiRefs *ui) {
    if (!ui) {
        return;
    }

    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(GAMES_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Games");
    lv_obj_set_pos(ui->title_label, 24, kTopSafeInset);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(GAMES_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->status_label = lv_label_create(screen);
    lv_obj_set_pos(ui->status_label, 24, kTopSafeInset + 34);
    lv_obj_set_size(ui->status_label, 362, 42);
    lv_label_set_long_mode(ui->status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(GAMES_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->status_label, "Select a game");

    ui->game_2048_button = create_action_button(screen, 24, kTopSafeInset + 84, 170, 54, "2048", &ui->game_2048_label);
    ui->game_tetris_button = create_action_button(screen, 216, kTopSafeInset + 84, 170, 54, "Tetris", &ui->game_tetris_label);
    ui->new_game_button = create_action_button(screen, 216, kTopSafeInset + 84, 170, 54, "New Game", &ui->new_game_label);

    ui->back_button = create_action_button(screen, 24, kScreenHeight - kBottomSafeInset - 48, 120, 48, "Back", &ui->back_label);

    ui->game_container = lv_obj_create(screen);
    lv_obj_set_pos(ui->game_container, 0, kTopSafeInset + 52);
    lv_obj_set_size(ui->game_container, kScreenWidth, kScreenHeight - kTopSafeInset - 52);
    lv_obj_set_style_bg_color(ui->game_container, lv_color_hex(GAMES_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->game_container, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->game_container, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->game_container, 12, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(ui->game_container, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(ui->game_container, LV_OBJ_FLAG_HIDDEN);
}
