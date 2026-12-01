#include "power_mgmt.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_err.h>
#include <esp_pm.h>
#include <esp_sleep.h>

#if defined(CONFIG_BT_ENABLED)
#include <esp_bt.h>
#endif

static esp_pm_lock_handle_t s_no_light_sleep_lock = nullptr;
static bool s_pm_ready = false;
static bool s_display_awake = true;
static bool s_work_busy = false;
static bool s_lock_held = false;
static bool s_touch_wakeup_armed = false;

static void refresh_no_light_sleep_lock() {
    if (!s_pm_ready || s_no_light_sleep_lock == nullptr) {
        return;
    }

    const bool need_lock = s_display_awake || s_work_busy;
    if (need_lock && !s_lock_held) {
        esp_pm_lock_acquire(s_no_light_sleep_lock);
        s_lock_held = true;
        return;
    }

    if (!need_lock && s_lock_held) {
        esp_pm_lock_release(s_no_light_sleep_lock);
        s_lock_held = false;
    }
}

void power_mgmt_init(void) {
#if defined(CONFIG_PM_ENABLE) && CONFIG_PM_ENABLE
    esp_pm_config_t cfg = {
        .max_freq_mhz = 240,
        .min_freq_mhz = 80,
#if defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE) && CONFIG_FREERTOS_USE_TICKLESS_IDLE
        .light_sleep_enable = true,
#else
        .light_sleep_enable = false,
#endif
    };

    const esp_err_t err = esp_pm_configure(&cfg);
    Serial.printf("[PM] esp_pm_configure -> %s (%d)\n", esp_err_to_name(err), static_cast<int>(err));

    if (err != ESP_OK) {
        s_pm_ready = false;
        return;
    }

    if (esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "ui_awake", &s_no_light_sleep_lock) != ESP_OK) {
        Serial.println("[PM] failed to create NO_LIGHT_SLEEP lock");
        s_pm_ready = false;
        return;
    }

    s_pm_ready = true;
    s_display_awake = true;
    s_work_busy = false;
    esp_pm_lock_acquire(s_no_light_sleep_lock);
    s_lock_held = true;

#if defined(CONFIG_BT_ENABLED)
    // Allow the BT controller to enter modem sleep between connection events.
    const esp_err_t bt_err = esp_bt_sleep_enable();
    Serial.printf("[PM] esp_bt_sleep_enable -> %s (%d)\n", esp_err_to_name(bt_err), static_cast<int>(bt_err));
#endif

#if defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE) && CONFIG_FREERTOS_USE_TICKLESS_IDLE
    Serial.println("[PM] automatic light sleep enabled (tickless idle)");
#else
    Serial.println("[PM] DFS configured but tickless idle missing — no auto light sleep");
#endif
#else
    Serial.println("[PM] CONFIG_PM_ENABLE not set — using manual light-sleep fallback");
    s_pm_ready = false;
#endif
}

bool power_mgmt_auto_light_sleep_ready(void) {
#if defined(CONFIG_PM_ENABLE) && CONFIG_PM_ENABLE \
    && defined(CONFIG_FREERTOS_USE_TICKLESS_IDLE) && CONFIG_FREERTOS_USE_TICKLESS_IDLE
    return s_pm_ready;
#else
    return false;
#endif
}

void power_mgmt_set_display_awake(bool awake) {
    s_display_awake = awake;
    refresh_no_light_sleep_lock();
}

void power_mgmt_set_work_busy(bool busy) {
    s_work_busy = busy;
    refresh_no_light_sleep_lock();
}

void power_mgmt_enable_touch_wakeup(int touch_int_gpio) {
    if (s_touch_wakeup_armed) {
        return;
    }

    gpio_wakeup_enable(static_cast<gpio_num_t>(touch_int_gpio), GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();
    s_touch_wakeup_armed = true;
    Serial.printf("[PM] GPIO wakeup armed on pin %d\n", touch_int_gpio);
}
