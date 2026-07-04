#pragma once

#include <lvgl.h>
#include <stdint.h>

struct GameTetrisRefs {
    lv_obj_t *root;
    lv_obj_t *score_label;
    lv_obj_t *level_label;
    lv_obj_t *lines_label;
    lv_obj_t *message_label;
    lv_obj_t *board;
    lv_obj_t *next_board;
    uint8_t grid[19][10];
    uint8_t active_type;
    int8_t active_cells[4][2];
    uint8_t next_type;
    uint32_t score;
    uint8_t level;
    uint16_t lines_cleared;
    bool game_over;
    bool has_active;
    bool suppress_tap;
    lv_point_t press_point;
    bool has_press_point;
    lv_timer_t *gravity_timer;
};

void game_tetris_create(GameTetrisRefs *game, lv_obj_t *parent);
void game_tetris_destroy(GameTetrisRefs *game);
void game_tetris_reset(GameTetrisRefs *game);
bool game_tetris_handle_gesture(GameTetrisRefs *game, lv_dir_t dir);
void game_tetris_handle_tap(GameTetrisRefs *game);
