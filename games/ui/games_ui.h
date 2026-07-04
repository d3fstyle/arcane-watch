#pragma once

#include <lvgl.h>

#define GAMES_COLOR_BG 0x06080d
#define GAMES_COLOR_SURFACE 0x0f141c
#define GAMES_COLOR_BTN 0x1b2430
#define GAMES_COLOR_BORDER 0x27303d
#define GAMES_COLOR_TEXT_SECONDARY 0xc7d1db
#define GAMES_COLOR_ACCENT 0x5fd7ff

struct GamesUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *status_label;
    lv_obj_t *game_2048_button;
    lv_obj_t *game_2048_label;
    lv_obj_t *game_tetris_button;
    lv_obj_t *game_tetris_label;
    lv_obj_t *new_game_button;
    lv_obj_t *new_game_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
    lv_obj_t *game_container;
};

void games_ui_create(GamesUiRefs *ui);
