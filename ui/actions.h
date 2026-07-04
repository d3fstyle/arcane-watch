#ifndef EEZ_LVGL_UI_EVENTS_H
#define EEZ_LVGL_UI_EVENTS_H

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

extern void action_change_screen(lv_event_t * e);
extern void action_go_to_deep_sleep(lv_event_t * e);
extern void action_sync_ntp(lv_event_t * e);
extern void action_update_battery_style(lv_event_t * e);
extern void action_load_marauder(lv_event_t * e);
extern void action_load_games(lv_event_t * e);
extern void action_load_apps(lv_event_t * e);
extern void action_set_ble_on(lv_event_t * e);
extern void action_disable_rf(lv_event_t * e);

#ifdef __cplusplus
}
#endif

#endif /*EEZ_LVGL_UI_EVENTS_H*/