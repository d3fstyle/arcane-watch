#include "actions.h"
#include "screens.h"

void action_change_screen(lv_event_t* e)
{
    lv_obj_t* target = lv_event_get_target(e);

    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());

    if (dir == LV_DIR_LEFT) {
        loadScreen(SCREEN_ID_PANTALLA2, LV_SCR_LOAD_ANIM_MOVE_LEFT);
    } else if (dir == LV_DIR_RIGHT) {
        // Gestos de derecha: Carga la pantalla anterior o la Pantalla1
        // loadScreen(SCREEN_ID_PANTALLA1, LV_SCR_LOAD_ANIM_MOVE_RIGHT);
    }
    // También puedes añadir LV_DIR_TOP y LV_DIR_BOTTOM si los necesitas
}
