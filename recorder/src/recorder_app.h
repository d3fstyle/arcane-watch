#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void recorder_app_init();
void recorder_app_tick();
void recorder_app_open();
bool recorder_app_is_active();

#ifdef __cplusplus
}
#endif
