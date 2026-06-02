#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void soundmachine_app_init();
void soundmachine_app_tick();
void soundmachine_app_open();
bool soundmachine_app_is_active();

#ifdef __cplusplus
}
#endif
