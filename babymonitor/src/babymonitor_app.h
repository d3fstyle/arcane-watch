#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void babymonitor_app_init();
void babymonitor_app_tick();
void babymonitor_app_open();
void babymonitor_app_close();
bool babymonitor_app_is_active();

#ifdef __cplusplus
}
#endif
