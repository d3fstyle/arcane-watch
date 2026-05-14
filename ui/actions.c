#include "actions.h"
#include "screens.h"

void action_change_screen(lv_event_t* e)
{
    LV_UNUSED(e);

    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());

    if (dir == LV_DIR_LEFT) {
        loadScreen(SCREEN_ID_SETTINGS);
    } else if (dir == LV_DIR_RIGHT) {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}
