#pragma once

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Configure esp_pm (DFS + automatic light sleep) when the core was built with PM. */
void power_mgmt_init(void);

/** True when automatic light sleep is available and configured. */
bool power_mgmt_auto_light_sleep_ready(void);

/** Hold/release ESP_PM_NO_LIGHT_SLEEP based on display + busy work. */
void power_mgmt_set_display_awake(bool awake);
void power_mgmt_set_work_busy(bool busy);

/** Arm GPIO wake on the touch INT line for automatic light sleep. */
void power_mgmt_enable_touch_wakeup(int touch_int_gpio);

#ifdef __cplusplus
}
#endif
