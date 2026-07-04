#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void marauder_app_init();
void marauder_app_tick();
void marauder_app_open();
bool marauder_app_is_active();
bool marauder_app_is_busy();
void marauder_force_stop_all();

#ifdef __cplusplus
}
#endif
