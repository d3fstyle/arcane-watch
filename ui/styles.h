#ifndef EEZ_LVGL_UI_STYLES_H
#define EEZ_LVGL_UI_STYLES_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

// Style: styleBatteryNormal
lv_style_t *get_style_style_battery_normal_MAIN_DEFAULT();
void add_style_style_battery_normal(lv_obj_t *obj);
void remove_style_style_battery_normal(lv_obj_t *obj);

// Style: styleBatteryCharging
lv_style_t *get_style_style_battery_charging_MAIN_DEFAULT();
void add_style_style_battery_charging(lv_obj_t *obj);
void remove_style_style_battery_charging(lv_obj_t *obj);

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_STYLES_H*/