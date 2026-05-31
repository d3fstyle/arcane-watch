#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void apps_app_init();
void apps_app_tick();
void apps_app_open();
bool apps_app_is_active();

#ifdef __cplusplus
}
#endif
