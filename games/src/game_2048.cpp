#include "game_2048.h"

#include <stdlib.h>
#include <string.h>

namespace {

const lv_color_t kBg = lv_color_hex(0xb3a397);
const lv_color_t kTextDark = lv_color_hex(0x6c635b);
const lv_color_t kTextLight = lv_color_hex(0xf8f5f0);

lv_color_t tile_color(uint16_t value) {
    switch (value) {
        case 0: return lv_color_hex(0xc7b9ac);
        case 2: return lv_color_hex(0xeee4da);
        case 4: return lv_color_hex(0xede0c8);
        case 8: return lv_color_hex(0xf2b179);
        case 16: return lv_color_hex(0xf59563);
        case 32: return lv_color_hex(0xf67c5f);
        case 64: return lv_color_hex(0xf75f3b);
        case 128: return lv_color_hex(0xedcf72);
        case 256: return lv_color_hex(0xedcc61);
        case 512: return lv_color_hex(0xedc850);
        case 1024: return lv_color_hex(0xedc53f);
        default: return lv_color_hex(0xedc22e);
    }
}

lv_color_t tile_text_color(uint16_t value) {
    return value >= 8 ? kTextLight : kTextDark;
}

void update_labels(Game2048Refs *game) {
    if (!game || !game->root) {
        return;
    }

    uint16_t best = 0;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            uint16_t value = game->grid[row][col];
            if (value > best) {
                best = value;
            }

            lv_obj_set_style_bg_color(game->tiles[row][col], tile_color(value), LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_text_color(game->tile_labels[row][col], tile_text_color(value), LV_PART_MAIN | LV_STATE_DEFAULT);
            if (value == 0) {
                lv_label_set_text_static(game->tile_labels[row][col], "");
            } else {
                lv_label_set_text_fmt(game->tile_labels[row][col], "%u", static_cast<unsigned>(value));
            }
        }
    }

    lv_label_set_text_fmt(game->score_label, "Score  %lu", static_cast<unsigned long>(game->score));
    lv_label_set_text_fmt(game->best_label, "Best  %u", static_cast<unsigned>(best));

    if (game->won) {
        lv_label_set_text_static(game->message_label, "You reached 2048");
    } else if (game->game_over) {
        lv_label_set_text_static(game->message_label, "No more moves");
    } else {
        lv_label_set_text_static(game->message_label, "Swipe on the board");
    }
}

void add_random_tile(Game2048Refs *game) {
    int empty[16][2];
    int empty_count = 0;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            if (game->grid[row][col] == 0) {
                empty[empty_count][0] = row;
                empty[empty_count][1] = col;
                ++empty_count;
            }
        }
    }

    if (empty_count == 0) {
        return;
    }

    int chosen = rand() % empty_count;
    game->grid[empty[chosen][0]][empty[chosen][1]] = (rand() % 10) == 0 ? 4 : 2;
}

bool compress_line(uint16_t line[4], uint32_t *score, bool *won) {
    uint16_t original[4];
    memcpy(original, line, sizeof(original));

    uint16_t compact[4] = {0, 0, 0, 0};
    int pos = 0;
    for (int i = 0; i < 4; ++i) {
        if (line[i] != 0) {
            compact[pos++] = line[i];
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (compact[i] != 0 && compact[i] == compact[i + 1]) {
            compact[i] *= 2;
            *score += compact[i];
            if (compact[i] == 2048) {
                *won = true;
            }
            compact[i + 1] = 0;
        }
    }

    uint16_t merged[4] = {0, 0, 0, 0};
    pos = 0;
    for (int i = 0; i < 4; ++i) {
        if (compact[i] != 0) {
            merged[pos++] = compact[i];
        }
    }

    memcpy(line, merged, sizeof(merged));
    return memcmp(original, line, sizeof(original)) != 0;
}

bool has_moves_left(const Game2048Refs *game) {
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            uint16_t value = game->grid[row][col];
            if (value == 0) {
                return true;
            }
            if (col < 3 && value == game->grid[row][col + 1]) {
                return true;
            }
            if (row < 3 && value == game->grid[row + 1][col]) {
                return true;
            }
        }
    }
    return false;
}

bool move_left(Game2048Refs *game) {
    bool changed = false;
    for (int row = 0; row < 4; ++row) {
        changed = compress_line(game->grid[row], &game->score, &game->won) || changed;
    }
    return changed;
}

bool move_right(Game2048Refs *game) {
    bool changed = false;
    for (int row = 0; row < 4; ++row) {
        uint16_t line[4] = {
            game->grid[row][3], game->grid[row][2], game->grid[row][1], game->grid[row][0]
        };
        if (compress_line(line, &game->score, &game->won)) {
            changed = true;
        }
        game->grid[row][0] = line[3];
        game->grid[row][1] = line[2];
        game->grid[row][2] = line[1];
        game->grid[row][3] = line[0];
    }
    return changed;
}

bool move_up(Game2048Refs *game) {
    bool changed = false;
    for (int col = 0; col < 4; ++col) {
        uint16_t line[4] = {
            game->grid[0][col], game->grid[1][col], game->grid[2][col], game->grid[3][col]
        };
        if (compress_line(line, &game->score, &game->won)) {
            changed = true;
        }
        game->grid[0][col] = line[0];
        game->grid[1][col] = line[1];
        game->grid[2][col] = line[2];
        game->grid[3][col] = line[3];
    }
    return changed;
}

bool move_down(Game2048Refs *game) {
    bool changed = false;
    for (int col = 0; col < 4; ++col) {
        uint16_t line[4] = {
            game->grid[3][col], game->grid[2][col], game->grid[1][col], game->grid[0][col]
        };
        if (compress_line(line, &game->score, &game->won)) {
            changed = true;
        }
        game->grid[0][col] = line[3];
        game->grid[1][col] = line[2];
        game->grid[2][col] = line[1];
        game->grid[3][col] = line[0];
    }
    return changed;
}

} // namespace

void game_2048_create(Game2048Refs *game, lv_obj_t *parent) {
    if (!game || !parent) {
        return;
    }

    memset(game, 0, sizeof(*game));

    game->root = lv_obj_create(parent);
    lv_obj_set_size(game->root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_opa(game->root, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(game->root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(game->root, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(game->root, LV_OBJ_FLAG_SCROLLABLE);

    game->score_label = lv_label_create(game->root);
    lv_obj_set_pos(game->score_label, 8, 4);
    game->best_label = lv_label_create(game->root);
    lv_obj_align(game->best_label, LV_ALIGN_TOP_RIGHT, -8, 4);
    game->message_label = lv_label_create(game->root);
    lv_obj_set_pos(game->message_label, 8, 26);

    game->board = lv_obj_create(game->root);
    lv_obj_set_size(game->board, 320, 320);
    lv_obj_align(game->board, LV_ALIGN_TOP_MID, 0, 30);
    lv_obj_set_style_bg_color(game->board, kBg, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(game->board, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_radius(game->board, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(game->board, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(game->board, LV_OBJ_FLAG_SCROLLABLE);

    constexpr lv_coord_t cell = 68;
    constexpr lv_coord_t gap = 8;
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            lv_obj_t *tile = lv_obj_create(game->board);
            game->tiles[row][col] = tile;
            lv_obj_set_size(tile, cell, cell);
            lv_obj_set_pos(tile, col * (cell + gap), row * (cell + gap));
            lv_obj_set_style_border_width(tile, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_radius(tile, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_set_style_pad_all(tile, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_clear_flag(tile, LV_OBJ_FLAG_SCROLLABLE);

            lv_obj_t *label = lv_label_create(tile);
            game->tile_labels[row][col] = label;
            lv_obj_set_style_text_font(label, &lv_font_montserrat_14, LV_PART_MAIN | LV_STATE_DEFAULT);
            lv_obj_center(label);
        }
    }

    game_2048_reset(game);
}

void game_2048_destroy(Game2048Refs *game) {
    if (!game || !game->root) {
        return;
    }
    lv_obj_del(game->root);
    memset(game, 0, sizeof(*game));
}

void game_2048_reset(Game2048Refs *game) {
    if (!game) {
        return;
    }

    memset(game->grid, 0, sizeof(game->grid));
    game->score = 0;
    game->game_over = false;
    game->won = false;
    add_random_tile(game);
    add_random_tile(game);
    update_labels(game);
}

bool game_2048_handle_gesture(Game2048Refs *game, lv_dir_t dir) {
    if (!game || game->game_over) {
        return false;
    }

    bool changed = false;
    switch (dir) {
        case LV_DIR_LEFT:
            changed = move_left(game);
            break;
        case LV_DIR_RIGHT:
            changed = move_right(game);
            break;
        case LV_DIR_TOP:
            changed = move_up(game);
            break;
        case LV_DIR_BOTTOM:
            changed = move_down(game);
            break;
        default:
            return false;
    }

    if (!changed) {
        return false;
    }

    add_random_tile(game);
    game->game_over = !has_moves_left(game);
    update_labels(game);
    return true;
}
