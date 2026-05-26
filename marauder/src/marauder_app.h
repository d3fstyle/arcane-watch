#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void marauder_app_init();
void marauder_app_tick();
void marauder_app_open();
bool marauder_app_is_active();

#ifdef __cplusplus
}
#endif
