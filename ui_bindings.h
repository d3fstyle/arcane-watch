#pragma once

#include <lvgl.h>

#ifdef __cplusplus
extern "C" {
#endif

const char *get_var__battery_level_();
const char *get_var__watch_time_();
const char *get_var__date_value_();

void action_change_screen(lv_event_t *e);
void bind_manual_ui_events();

#ifdef __cplusplus
}
#endif
