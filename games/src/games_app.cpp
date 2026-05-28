#include "games_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/games_ui.h"
#include "game_2048.h"

namespace {

enum class GamesView {
    menu,
    game_2048,
};

struct GamesAppState {
    GamesUiRefs ui = {};
    Game2048Refs game_2048 = {};
    bool initialized = false;
    bool active = false;
    GamesView view = GamesView::menu;
    lv_obj_t *prev_screen = nullptr;
};

GamesAppState app;

void set_status(const char *text) {
    if (app.ui.status_label) {
        lv_label_set_text(app.ui.status_label, text);
    }
}

void show_menu() {
    app.view = GamesView::menu;

    // Hide game container
    lv_obj_add_flag(app.ui.game_container, LV_OBJ_FLAG_HIDDEN);

    // Restore menu elements
    lv_obj_clear_flag(app.ui.content_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(app.ui.title_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(app.ui.status_label, LV_OBJ_FLAG_HIDDEN);

    // Restore button positions to menu layout
    lv_obj_set_pos(app.ui.back_button, 24, 398);
    lv_obj_set_size(app.ui.back_button, 120, 48);
    lv_obj_set_pos(app.ui.new_game_button, 216, 56 + 84);
    lv_obj_set_size(app.ui.new_game_button, 170, 54);

    lv_label_set_text(app.ui.title_label, "Games");
    lv_label_set_text(app.ui.game_2048_label, "2048");
    lv_obj_clear_flag(app.ui.game_2048_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(app.ui.new_game_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(app.ui.menu_hint_label, LV_OBJ_FLAG_HIDDEN);
    if (app.game_2048.root) {
        game_2048_destroy(&app.game_2048);
    }
    set_status("Select a game");
}

void open_2048() {
    app.view = GamesView::game_2048;

    // Hide all menu elements
    lv_obj_add_flag(app.ui.title_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(app.ui.status_label, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(app.ui.content_panel, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(app.ui.game_2048_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(app.ui.menu_hint_label, LV_OBJ_FLAG_HIDDEN);

    // Move Back and New Game into a compact top bar
    lv_obj_set_pos(app.ui.back_button, 24, 56 + 4);
    lv_obj_set_size(app.ui.back_button, 100, 44);
    lv_obj_set_pos(app.ui.new_game_button, 136, 56 + 4);
    lv_obj_set_size(app.ui.new_game_button, 250, 44);
    lv_obj_clear_flag(app.ui.new_game_button, LV_OBJ_FLAG_HIDDEN);

    // Show full-screen game container
    lv_obj_clear_flag(app.ui.game_container, LV_OBJ_FLAG_HIDDEN);

    if (!app.game_2048.root) {
        game_2048_create(&app.game_2048, app.ui.game_container);
    }
    game_2048_reset(&app.game_2048);
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.view == GamesView::game_2048) {
        show_menu();
        return;
    }

    app.active = false;
    if (app.prev_screen) {
        // Reset indev tracked-object state so gestures/taps are not routed to
        // stale widgets on the now-inactive games screen after returning.
        lv_indev_reset(NULL, NULL);
        lv_scr_load_anim(app.prev_screen, LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void game_2048_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    open_2048();
}

void new_game_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.view == GamesView::game_2048) {
        game_2048_reset(&app.game_2048);
        set_status("New game started");
    }
}

void game_gesture_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.view != GamesView::game_2048 || !app.game_2048.root) {
        return;
    }

    lv_indev_t *input = lv_indev_get_act();
    if (!input) {
        return;
    }

    if (game_2048_handle_gesture(&app.game_2048, lv_indev_get_gesture_dir(input))) {
        set_status("Swipe tiles to merge numbers");
    }
}

void ensure_initialized() {
    if (app.initialized) {
        return;
    }

    games_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.game_2048_button, game_2048_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.new_game_button, new_game_button_event, LV_EVENT_CLICKED, nullptr);
    // Register on screen so gesture fires regardless of which child is under the pointer
    lv_obj_add_event_cb(app.ui.screen, game_gesture_event, LV_EVENT_GESTURE, nullptr);
    lv_obj_add_flag(app.ui.new_game_button, LV_OBJ_FLAG_HIDDEN);
    app.initialized = true;
    show_menu();
}

} // namespace

extern "C" void games_app_init() {
    ensure_initialized();
}

extern "C" void games_app_tick() {
}

extern "C" void games_app_open() {
    ensure_initialized();
    app.active = true;
    app.prev_screen = lv_scr_act();
    show_menu();
    lv_indev_reset(NULL, NULL);
    lv_scr_load_anim(app.ui.screen, LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
}

extern "C" bool games_app_is_active() {
    return app.active;
}
