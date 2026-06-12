#pragma once

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *get_var__battery_level_();
bool get_var__battery_cable_connected_();
const char *get_var__watch_time_();
const char *get_var__date_value_();
const char *get_var__wifi_ssid_();
bool get_var__is_connected_();
bool get_var__no_connection_();
bool get_var__no_host_connected_();
bool get_var__battery_percent____20();
bool get_var__battery_percent____60();
bool get_var__battery_percent____90();

void action_change_screen(lv_event_t *e);
void action_go_to_deep_sleep(lv_event_t *e);
void action_sync_ntp(lv_event_t *e);
void action_update_battery_style(lv_event_t *e);
void action_load_marauder(lv_event_t *e);
void action_load_games(lv_event_t *e);
void action_load_apps(lv_event_t *e);
void action_set_ble_on(lv_event_t *e);
void adjust_watch_brightness(int delta);
void bind_manual_ui_events();

#ifdef __cplusplus
}
#endif
