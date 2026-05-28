#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void games_app_init();
void games_app_tick();
void games_app_open();
bool games_app_is_active();

#ifdef __cplusplus
}
#endif
