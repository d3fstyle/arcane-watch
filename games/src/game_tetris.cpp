// Tetris logic adapted from zamweis/t-display-s3-tetris (MIT License)

#include "game_tetris.h"

#include <Arduino.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

namespace {

constexpr int kCols = 10;
constexpr int kRows = 19;
constexpr int kVisibleRows = 18;
constexpr int kCellSize = 17;
constexpr int kCellGap = 1;

constexpr int kPointsPerLine[4] = {40, 100, 300, 1200};
constexpr uint32_t kLevelSpeeds[] = {
    500, 450, 400, 350, 300, 250, 200, 190, 180, 170,
    160, 150, 140, 130, 120, 110, 100, 90, 80, 60, 50,
};
constexpr size_t kLevelSpeedCount = sizeof(kLevelSpeeds) / sizeof(kLevelSpeeds[0]);

// Spawn templates (rotation 0 only — active piece uses absolute cell coords).
constexpr int8_t kSpawnShape[7][4][2] = {
    {{0, 1}, {1, 1}, {2, 1}, {3, 1}}, // I
    {{0, 0}, {1, 0}, {0, 1}, {1, 1}}, // O
    {{1, 0}, {0, 1}, {1, 1}, {2, 1}}, // T
    {{1, 0}, {2, 0}, {0, 1}, {1, 1}}, // S
    {{0, 0}, {1, 0}, {1, 1}, {2, 1}}, // Z
    {{0, 0}, {0, 1}, {1, 1}, {2, 1}}, // J
    {{2, 0}, {0, 1}, {1, 1}, {2, 1}}, // L
};

constexpr int kPieceO = 2;
constexpr int kPieceI = 1;
constexpr lv_coord_t kTapMoveThreshold = 12;

constexpr int8_t kSpawnX[7] = {3, 4, 3, 3, 3, 3, 3};
constexpr int8_t kSpawnY = 0;

const lv_color_t kBoardBg = lv_color_hex(0x0f141c);
const lv_color_t kEmptyCell = lv_color_hex(0x1b2430);
const lv_color_t kPieceColors[7] = {
    lv_color_hex(0x00e5ff),
    lv_color_hex(0xffd600),
    lv_color_hex(0xce93d8),
    lv_color_hex(0x66bb6a),
    lv_color_hex(0xef5350),
    lv_color_hex(0x42a5f5),
    lv_color_hex(0xff9800),
};

uint32_t level_speed_ms(uint8_t level) {
    size_t index = level > 0 ? static_cast<size_t>(level - 1) : 0;
    if (index >= kLevelSpeedCount) {
        index = kLevelSpeedCount - 1;
    }
    return kLevelSpeeds[index];
}

void draw_filled_cell(lv_layer_t *layer, lv_coord_t x, lv_coord_t y, lv_color_t color) {
    lv_area_t area;
    area.x1 = x;
    area.y1 = y;
    area.x2 = x + kCellSize - 1;
    area.y2 = y + kCellSize - 1;

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = color;
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = 2;
    lv_draw_rect(layer, &dsc, &area);
}

bool can_place_cells(const GameTetrisRefs *game, const int8_t cells[4][2]) {
    for (int i = 0; i < 4; ++i) {
        const int col = cells[i][0];
        const int row = cells[i][1];
        if (col < 0 || col >= kCols || row >= kRows) {
            return false;
        }
        if (row >= 0 && game->grid[row][col] != 0) {
            return false;
        }
    }
    return true;
}

void set_active_from_spawn(GameTetrisRefs *game, uint8_t type, int8_t origin_x, int8_t origin_y) {
    const int type_index = static_cast<int>(type) - 1;
    for (int i = 0; i < 4; ++i) {
        game->active_cells[i][0] = static_cast<int8_t>(origin_x + kSpawnShape[type_index][i][0]);
        game->active_cells[i][1] = static_cast<int8_t>(origin_y + kSpawnShape[type_index][i][1]);
    }
}

bool active_cells_valid(const GameTetrisRefs *game) {
    return can_place_cells(game, game->active_cells);
}

void update_labels(GameTetrisRefs *game) {
    if (!game || !game->root) {
        return;
    }

    lv_label_set_text_fmt(game->score_label, "Score %lu", static_cast<unsigned long>(game->score));
    lv_label_set_text_fmt(game->level_label, "Lv %u", static_cast<unsigned>(game->level));
    lv_label_set_text_fmt(game->lines_label, "Lines %u", static_cast<unsigned>(game->lines_cleared));

    if (game->game_over) {
        lv_label_set_text_fmt(game->message_label, "Game Over  %lu pts", static_cast<unsigned long>(game->score));
        return;
    }

    lv_label_set_text_static(game->message_label, "Tap=rotate  Swipe=move  Down=drop");
}

void board_draw_event(lv_event_t *event) {
    GameTetrisRefs *game = static_cast<GameTetrisRefs *>(lv_event_get_user_data(event));
    if (!game) {
        return;
    }

    lv_layer_t *layer = lv_event_get_layer(event);
    lv_obj_t *board = lv_event_get_target_obj(event);
    lv_area_t content;
    lv_obj_get_content_coords(board, &content);

    uint8_t display[kVisibleRows][kCols];
    memset(display, 0, sizeof(display));

    for (int row = 1; row < kRows; ++row) {
        const int display_row = row - 1;
        for (int col = 0; col < kCols; ++col) {
            display[display_row][col] = game->grid[row][col];
        }
    }

    if (game->has_active && !game->game_over && game->active_type >= 1 && game->active_type <= 7) {
        for (int i = 0; i < 4; ++i) {
            const int row = game->active_cells[i][1];
            const int col = game->active_cells[i][0];
            const int display_row = row - 1;
            if (display_row >= 0 && display_row < kVisibleRows && col >= 0 && col < kCols) {
                display[display_row][col] = game->active_type;
            }
        }
    }

    for (int row = 0; row < kVisibleRows; ++row) {
        for (int col = 0; col < kCols; ++col) {
            const uint8_t value = display[row][col];
            const lv_color_t color = value == 0 ? kEmptyCell : kPieceColors[value - 1];
            const lv_coord_t x = content.x1 + col * (kCellSize + kCellGap);
            const lv_coord_t y = content.y1 + row * (kCellSize + kCellGap);
            draw_filled_cell(layer, x, y, color);
        }
    }
}

void next_draw_event(lv_event_t *event) {
    GameTetrisRefs *game = static_cast<GameTetrisRefs *>(lv_event_get_user_data(event));
    if (!game || game->next_type < 1 || game->next_type > 7) {
        return;
    }

    lv_layer_t *layer = lv_event_get_layer(event);
    lv_obj_t *board = lv_event_get_target_obj(event);
    lv_area_t content;
    lv_obj_get_content_coords(board, &content);

    constexpr lv_coord_t preview_cell = 14;
    const int type_index = static_cast<int>(game->next_type) - 1;

    int min_x = 4;
    int min_y = 4;
    int max_x = -1;
    int max_y = -1;
    for (int i = 0; i < 4; ++i) {
        const int px = kSpawnShape[type_index][i][0];
        const int py = kSpawnShape[type_index][i][1];
        if (px < min_x) {
            min_x = px;
        }
        if (py < min_y) {
            min_y = py;
        }
        if (px > max_x) {
            max_x = px;
        }
        if (py > max_y) {
            max_y = py;
        }
    }

    const int offset_x = (3 - (max_x - min_x)) / 2 - min_x;
    const int offset_y = (3 - (max_y - min_y)) / 2 - min_y;

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = kPieceColors[type_index];
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = 2;

    for (int i = 0; i < 4; ++i) {
        const int row = kSpawnShape[type_index][i][1] + offset_y;
        const int col = kSpawnShape[type_index][i][0] + offset_x;
        if (row < 0 || row >= 4 || col < 0 || col >= 4) {
            continue;
        }

        lv_area_t area;
        area.x1 = content.x1 + col * (preview_cell + 1);
        area.y1 = content.y1 + row * (preview_cell + 1);
        area.x2 = area.x1 + preview_cell - 1;
        area.y2 = area.y1 + preview_cell - 1;
        lv_draw_rect(layer, &dsc, &area);
    }
}

void update_board(GameTetrisRefs *game) {
    if (!game) {
        return;
    }

    update_labels(game);
    if (game->board) {
        lv_obj_invalidate(game->board);
    }
    if (game->next_board) {
        lv_obj_invalidate(game->next_board);
    }
}

uint8_t random_piece_type() {
    return static_cast<uint8_t>((rand() % 7) + 1);
}

void set_gravity_period(GameTetrisRefs *game) {
    if (!game || !game->gravity_timer) {
        return;
    }
    lv_timer_set_period(game->gravity_timer, level_speed_ms(game->level));
}

void spawn_piece(GameTetrisRefs *game) {
    game->active_type = game->next_type;
    game->next_type = random_piece_type();
    set_active_from_spawn(game, game->active_type, kSpawnX[game->active_type - 1], kSpawnY);
    game->has_active = true;

    if (!active_cells_valid(game)) {
        game->game_over = true;
        game->has_active = false;
        if (game->gravity_timer) {
            lv_timer_pause(game->gravity_timer);
        }
    }
}

int clear_full_lines(GameTetrisRefs *game) {
    int cleared = 0;
    for (int row = kRows - 1; row >= 0; --row) {
        bool full = true;
        for (int col = 0; col < kCols; ++col) {
            if (game->grid[row][col] == 0) {
                full = false;
                break;
            }
        }
        if (!full) {
            continue;
        }

        ++cleared;
        for (int move_row = row; move_row > 0; --move_row) {
            memcpy(game->grid[move_row], game->grid[move_row - 1], sizeof(game->grid[move_row]));
        }
        memset(game->grid[0], 0, sizeof(game->grid[0]));
        ++row;
    }
    return cleared;
}

void lock_active_piece(GameTetrisRefs *game) {
    if (!game->has_active) {
        return;
    }

    for (int i = 0; i < 4; ++i) {
        const int row = game->active_cells[i][1];
        const int col = game->active_cells[i][0];
        if (row >= 0 && row < kRows && col >= 0 && col < kCols) {
            game->grid[row][col] = game->active_type;
        }
    }

    game->has_active = false;

    const int cleared = clear_full_lines(game);
    if (cleared > 0) {
        game->score += static_cast<uint32_t>(kPointsPerLine[cleared - 1]) * (game->level + 1);
        game->lines_cleared = static_cast<uint16_t>(game->lines_cleared + cleared);
        game->level = static_cast<uint8_t>(1 + game->lines_cleared / 10);
        set_gravity_period(game);
    }

    spawn_piece(game);
    update_board(game);
}

bool try_move(GameTetrisRefs *game, int8_t dx, int8_t dy) {
    if (!game->has_active || game->game_over) {
        return false;
    }

    int8_t moved[4][2];
    for (int i = 0; i < 4; ++i) {
        moved[i][0] = static_cast<int8_t>(game->active_cells[i][0] + dx);
        moved[i][1] = static_cast<int8_t>(game->active_cells[i][1] + dy);
    }
    if (!can_place_cells(game, moved)) {
        return false;
    }

    memcpy(game->active_cells, moved, sizeof(moved));
    update_board(game);
    return true;
}

bool try_rotate(GameTetrisRefs *game) {
    if (!game->has_active || game->game_over || game->active_type == kPieceO) {
        return false;
    }

    float center_x = 0.0f;
    float center_y = 0.0f;
    for (int i = 0; i < 4; ++i) {
        center_x += static_cast<float>(game->active_cells[i][0]);
        center_y += static_cast<float>(game->active_cells[i][1]);
    }
    center_x /= 4.0f;
    center_y /= 4.0f;

    static const int8_t kicks_x[] = {0, -1, 1, -2, 2};
    static const int8_t kicks_y[] = {0, -1, 1};

    const bool is_i_piece = game->active_type == kPieceI;
    for (int8_t kick_y : kicks_y) {
        if (!is_i_piece && kick_y != 0) {
            continue;
        }
        for (int8_t kick_x : kicks_x) {
            int8_t rotated[4][2];
            for (int i = 0; i < 4; ++i) {
                const float dx = static_cast<float>(game->active_cells[i][0]) - center_x;
                const float dy = static_cast<float>(game->active_cells[i][1]) - center_y;
                const float new_x = center_x + dy + static_cast<float>(kick_x);
                const float new_y = center_y - dx + static_cast<float>(kick_y);
                rotated[i][0] = static_cast<int8_t>(lroundf(new_x));
                rotated[i][1] = static_cast<int8_t>(lroundf(new_y));
            }
            if (!can_place_cells(game, rotated)) {
                continue;
            }
            memcpy(game->active_cells, rotated, sizeof(rotated));
            update_board(game);
            return true;
        }
    }
    return false;
}

void soft_tick(GameTetrisRefs *game) {
    if (!game || game->game_over || !game->has_active) {
        return;
    }

    if (try_move(game, 0, 1)) {
        return;
    }

    lock_active_piece(game);
}

void hard_drop(GameTetrisRefs *game) {
    if (!game->has_active || game->game_over) {
        return;
    }

    while (try_move(game, 0, 1)) {
    }
    lock_active_piece(game);
}

void gravity_timer_cb(lv_timer_t *timer) {
    GameTetrisRefs *game = static_cast<GameTetrisRefs *>(lv_timer_get_user_data(timer));
    if (!game || !game->root) {
        return;
    }
    soft_tick(game);
}

void board_press_event(lv_event_t *event) {
    GameTetrisRefs *game = static_cast<GameTetrisRefs *>(lv_event_get_user_data(event));
    if (!game) {
        return;
    }

    lv_indev_t *input = lv_indev_get_act();
    if (!input) {
        return;
    }

    lv_indev_get_point(input, &game->press_point);
    game->has_press_point = true;
    game->suppress_tap = false;
}

void board_click_event(lv_event_t *event) {
    GameTetrisRefs *game = static_cast<GameTetrisRefs *>(lv_event_get_user_data(event));
    game_tetris_handle_tap(game);
}

} // namespace

void game_tetris_create(GameTetrisRefs *game, lv_obj_t *parent) {
    if (!game || !parent) {
        return;
    }

    if (game->gravity_timer) {
        lv_timer_del(game->gravity_timer);
        game->gravity_timer = nullptr;
    }
    if (game->root) {
        lv_obj_del(game->root);
    }

    memset(game, 0, sizeof(*game));

    game->root = lv_obj_create(parent);
    lv_obj_set_size(game->root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(game->root, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(game->root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(game->root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(game->root, LV_OBJ_FLAG_SCROLLABLE);

    game->score_label = lv_label_create(game->root);
    lv_obj_set_pos(game->score_label, 0, 0);
    game->level_label = lv_label_create(game->root);
    lv_obj_set_pos(game->level_label, 130, 0);
    game->lines_label = lv_label_create(game->root);
    lv_obj_set_pos(game->lines_label, 220, 0);
    game->message_label = lv_label_create(game->root);
    lv_obj_set_pos(game->message_label, 0, 18);
    lv_obj_set_width(game->message_label, 362);
    lv_label_set_long_mode(game->message_label, LV_LABEL_LONG_DOT);

    game->next_board = lv_obj_create(game->root);
    lv_obj_set_size(game->next_board, 72, 72);
    lv_obj_set_pos(game->next_board, 0, 44);
    lv_obj_set_style_bg_color(game->next_board, kBoardBg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(game->next_board, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(game->next_board, lv_color_hex(0x27303d), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(game->next_board, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(game->next_board, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(game->next_board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(game->next_board, next_draw_event, LV_EVENT_DRAW_MAIN_END, game);

    lv_obj_t *next_title = lv_label_create(game->root);
    lv_label_set_text_static(next_title, "Next");
    lv_obj_set_style_text_color(next_title, lv_color_hex(0xc7d1db), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_align_to(next_title, game->next_board, LV_ALIGN_OUT_TOP_LEFT, 0, -2);

    game->board = lv_obj_create(game->root);
    const lv_coord_t board_w = static_cast<lv_coord_t>(kCols * kCellSize + (kCols - 1) * kCellGap + 8);
    const lv_coord_t board_h = static_cast<lv_coord_t>(kVisibleRows * kCellSize + (kVisibleRows - 1) * kCellGap + 8);
    lv_obj_set_size(game->board, board_w, board_h);
    lv_obj_align(game->board, LV_ALIGN_TOP_MID, 20, 44);
    lv_obj_set_style_bg_color(game->board, kBoardBg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(game->board, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(game->board, lv_color_hex(0x27303d), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(game->board, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(game->board, 4, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(game->board, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(game->board, board_draw_event, LV_EVENT_DRAW_MAIN_END, game);
    lv_obj_add_event_cb(game->board, board_press_event, LV_EVENT_PRESSED, game);
    lv_obj_add_event_cb(game->board, board_click_event, LV_EVENT_CLICKED, game);

    game->gravity_timer = lv_timer_create(gravity_timer_cb, level_speed_ms(1), game);
    lv_timer_pause(game->gravity_timer);
}

void game_tetris_destroy(GameTetrisRefs *game) {
    if (!game) {
        return;
    }

    if (game->gravity_timer) {
        lv_timer_del(game->gravity_timer);
        game->gravity_timer = nullptr;
    }

    if (game->root) {
        lv_obj_del(game->root);
    }

    memset(game, 0, sizeof(*game));
}

void game_tetris_reset(GameTetrisRefs *game) {
    if (!game || !game->root) {
        return;
    }

    if (game->gravity_timer) {
        lv_timer_pause(game->gravity_timer);
    }

    memset(game->grid, 0, sizeof(game->grid));
    game->score = 0;
    game->level = 1;
    game->lines_cleared = 0;
    game->game_over = false;
    game->has_active = false;
    game->suppress_tap = false;
    game->has_press_point = false;
    game->next_type = random_piece_type();

    spawn_piece(game);
    update_board(game);

    if (game->gravity_timer && !game->game_over) {
        lv_timer_set_period(game->gravity_timer, level_speed_ms(1));
        lv_timer_resume(game->gravity_timer);
    }
}

bool game_tetris_handle_gesture(GameTetrisRefs *game, lv_dir_t dir) {
    if (!game || game->game_over || !game->has_active) {
        return false;
    }

    switch (dir) {
        case LV_DIR_LEFT:
            game->suppress_tap = true;
            return try_move(game, -1, 0);
        case LV_DIR_RIGHT:
            game->suppress_tap = true;
            return try_move(game, 1, 0);
        case LV_DIR_BOTTOM:
            game->suppress_tap = true;
            hard_drop(game);
            return true;
        default:
            return false;
    }
}

void game_tetris_handle_tap(GameTetrisRefs *game) {
    if (!game || game->game_over) {
        return;
    }

    if (game->suppress_tap) {
        game->suppress_tap = false;
        game->has_press_point = false;
        return;
    }

    if (game->has_press_point) {
        lv_indev_t *input = lv_indev_get_act();
        if (input) {
            lv_point_t release_point;
            lv_indev_get_point(input, &release_point);
            const lv_coord_t dx = release_point.x - game->press_point.x;
            const lv_coord_t dy = release_point.y - game->press_point.y;
            if (LV_ABS(dx) >= kTapMoveThreshold || LV_ABS(dy) >= kTapMoveThreshold) {
                game->has_press_point = false;
                return;
            }
        }
    }

    game->has_press_point = false;
    try_rotate(game);
}
