#pragma once

#include <lvgl.h>

struct Game2048Refs {
    lv_obj_t *root;
    lv_obj_t *score_label;
    lv_obj_t *best_label;
    lv_obj_t *message_label;
    lv_obj_t *board;
    lv_obj_t *tiles[4][4];
    lv_obj_t *tile_labels[4][4];
    uint16_t grid[4][4];
    uint32_t score;
    bool game_over;
    bool won;
};

void game_2048_create(Game2048Refs *game, lv_obj_t *parent);
void game_2048_destroy(Game2048Refs *game);
void game_2048_reset(Game2048Refs *game);
bool game_2048_handle_gesture(Game2048Refs *game, lv_dir_t dir);
