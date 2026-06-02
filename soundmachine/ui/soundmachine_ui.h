#pragma once

#include <lvgl.h>

#define SOUNDMACHINE_COLOR_BG 0x06080d
#define SOUNDMACHINE_COLOR_ACCENT 0x5fd7ff

struct SoundMachineUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
    lv_obj_t *buttons[16];
};

void soundmachine_ui_create(SoundMachineUiRefs *ui);
