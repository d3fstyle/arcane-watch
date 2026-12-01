#include <Arduino.h>
#include <Wire.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <WiFi.h>
#include <Preferences.h>
#include <esp32-hal-bt.h>
#include <esp_sleep.h>
#include <esp_sntp.h>
#include <lvgl.h>
#include <indev/lv_indev_private.h>
#include <Arduino_GFX_Library.h>
#include <Arduino_DriveBus_Library.h>
#include <esp_heap_caps.h>
#include <SensorLib.h>
#include <ImuDrv.hpp>
#include "pin_config.h"
#include <SensorRtcHelper.hpp>
#include <XPowersLib.h>
#include "ui/ui.h"
#include "ui/screens.h"
#include "ui_bindings.h"
#include "games/src/games_app.h"
#include "marauder/src/marauder_app.h"
#include "apps/src/apps_app.h"
#include "recorder/src/recorder_app.h"
#include "soundmachine/src/soundmachine_app.h"
#include "babymonitor/src/babymonitor_app.h"
#include "i2s_audio_player.h"
#include "step_counter_sw.h"
#include "ble_host.h"
#include "display_access.h"
#include "power_mgmt.h"

static uint32_t screen_width;
static uint32_t screen_height;
static uint32_t draw_buffer_pixels;
static lv_display_t *display = nullptr;
static lv_indev_t *indev = nullptr;
static lv_color_t *draw_buffer = nullptr;
static XPowersPMU power;
static bool power_ready = false;
static SensorRtcHelper rtc;
static bool rtc_ready = false;
static uint32_t last_rtc_sync_ms = 0;
static uint32_t last_user_activity_ms = 0;
static bool light_sleep_pending = false;
static bool display_sleep_active = false;
static bool display_needs_full_resume = false;
static bool touch_state_needs_reset = false;
static esp_sleep_wakeup_cause_t boot_wakeup_cause = ESP_SLEEP_WAKEUP_UNDEFINED;

enum class TimeSyncState {
    idle,
    wifi_connecting,
    ntp_waiting,
};

static TimeSyncState time_sync_state = TimeSyncState::idle;
static uint32_t time_sync_started_at_ms = 0;
static bool time_sync_requested = false;

static char wifi_ssid[64] = "Sectumsempra";
static char wifi_password[64] = "AD02NE06D16EF";
static bool wifi_keep_alive = false;
static const char *ntp_server = "time.cloudflare.com";
static const char *madrid_tz = "CET-1CEST,M3.5.0/2,M10.5.0/3";
static constexpr uint32_t light_sleep_idle_ms = 10000;
static constexpr uint32_t wifi_connect_timeout_ms = 15000;
static constexpr uint32_t ntp_sync_timeout_ms = 15000;
static constexpr uint32_t double_tap_window_ms = 450;
static constexpr uint8_t min_watch_brightness = 32;
static constexpr uint8_t max_watch_brightness = 255;
static constexpr uint8_t default_watch_brightness = 160;
static uint32_t first_idle_tap_ms = 0;

static char battery_level_text[16] = "--";
static char watch_time_text[16] = "--:--";
static char date_value_text[24] = "--- --";
static char steps_label_text[16] = "-----";
static int battery_percent = -1;
static uint8_t watch_brightness = default_watch_brightness;
static SensorQMI8658 imu;
static bool imu_ready = false;
static uint32_t step_count = 0;
static uint32_t step_offset = 0;  // accumulated count from previous re-inits
static uint32_t last_step_read_ms = 0;
static constexpr uint32_t step_count_poll_ms = 100;
static int last_step_reset_year = -1;
static int last_step_reset_month = -1;
static int last_step_reset_day = -1;
static uint32_t last_step_debug_ms = 0;
static constexpr uint32_t step_debug_interval_ms = 10000;

static void reset_touch_controller() {
    pinMode(TP_RESET, OUTPUT);
    digitalWrite(TP_RESET, LOW);
    delay(10);
    digitalWrite(TP_RESET, HIGH);
    delay(120);
}

Arduino_DataBus *bus = new Arduino_ESP32QSPI(
    LCD_CS,
    LCD_SCLK,
    LCD_SDIO0,
    LCD_SDIO1,
    LCD_SDIO2,
    LCD_SDIO3);

Arduino_CO5300 *gfx = new Arduino_CO5300(
    bus,
    LCD_RESET,
    0,
    LCD_WIDTH,
    LCD_HEIGHT,
    22,
    0,
    0,
    0);

std::shared_ptr<Arduino_IIC_DriveBus> i2c_bus =
    std::make_shared<Arduino_HWIIC>(IIC_SDA, IIC_SCL, &Wire);

void touch_interrupt_handler();

std::unique_ptr<Arduino_IIC> touch(new Arduino_FT3x68(
    i2c_bus,
    FT3168_DEVICE_ADDRESS,
    DRIVEBUS_DEFAULT_VALUE,
    TP_INT,
    touch_interrupt_handler));

void touch_interrupt_handler() {
    touch->IIC_Interrupt_Flag = true;
}

void imu_interrupt_handler() {
    sw_step_counter_on_interrupt();
}

static void attach_imu_interrupt() {
    pinMode(IMU_INT_GPIO, INPUT);
    detachInterrupt(digitalPinToInterrupt(IMU_INT_GPIO));
    attachInterrupt(digitalPinToInterrupt(IMU_INT_GPIO), imu_interrupt_handler, CHANGE);
}

static void resume_display_after_sleep();

static void configure_touch_active() {
    // Keep gesture-ID mode OFF while the UI is interactive: on FT3168 it
    // steals/breaks normal finger coordinate reporting.
    touch->IIC_Write_Device_State(
        Arduino_IIC_Touch::Device::TOUCH_GESTUREID_MODE,
        Arduino_IIC_Touch::Device_State::TOUCH_DEVICE_OFF);
    touch->IIC_Write_Device_State(
        Arduino_IIC_Touch::Device::TOUCH_POWER_MODE,
        Arduino_IIC_Touch::Device_Mode::TOUCH_POWER_MONITOR);
}

static bool consume_display_wake_touch() {
    if (!touch->IIC_Interrupt_Flag) {
        return false;
    }
    touch->IIC_Interrupt_Flag = false;

    // Software double-tap: two IRQs within the window (safe with monitor mode).
    const uint32_t now = millis();
    if (first_idle_tap_ms != 0 && (now - first_idle_tap_ms) <= double_tap_window_ms) {
        first_idle_tap_ms = 0;
        return true;
    }
    first_idle_tap_ms = now;
    return false;
}

static void mark_user_activity() {
    last_user_activity_ms = millis();
    light_sleep_pending = false;
    first_idle_tap_ms = 0;
    if (!display_sleep_active) {
        power_mgmt_set_display_awake(true);
        return;
    }

    display_sleep_active = false;
    power_mgmt_set_display_awake(true);
    if (display_needs_full_resume) {
        display_needs_full_resume = false;
        resume_display_after_sleep();
        return;
    }

    gfx->displayOn();
    if (display) {
        lv_obj_invalidate(lv_scr_act());
        lv_refr_now(display);
    }
}

static void ble_request_ui_wake() {
    mark_user_activity();
}

static void apply_watch_brightness(uint8_t brightness) {
    watch_brightness = brightness;
    gfx->setBrightness(watch_brightness);
}

extern "C" void adjust_watch_brightness(int delta) {
    mark_user_activity();

    int next_brightness = static_cast<int>(watch_brightness) + delta;
    if (next_brightness < min_watch_brightness) {
        next_brightness = min_watch_brightness;
    } else if (next_brightness > max_watch_brightness) {
        next_brightness = max_watch_brightness;
    }

    apply_watch_brightness(static_cast<uint8_t>(next_brightness));
}

extern "C" bool is_watch_brightness_at_max() {
    return watch_brightness >= max_watch_brightness;
}

extern "C" bool is_watch_brightness_at_min() {
    return watch_brightness <= min_watch_brightness;
}

static bool is_wifi_enabled() {
    return WiFi.getMode() != WIFI_OFF;
}

static bool is_bluetooth_enabled() {
    return btStarted();
}

extern "C" void enter_deep_sleep();
extern "C" void sync_ntp_now();
extern "C" bool marauder_time_sync_busy();
extern "C" bool marauder_app_is_busy();
extern "C" void marauder_force_stop_all();

static bool should_sync_ntp_at_boot() {
    return boot_wakeup_cause == ESP_SLEEP_WAKEUP_UNDEFINED;
}

static uint32_t lv_tick_millis() {
    return millis();
}

static void flush_display(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    uint32_t width = lv_area_get_width(area);
    uint32_t height = lv_area_get_height(area);

    gfx->draw16bitRGBBitmap(area->x1, area->y1, reinterpret_cast<uint16_t *>(px_map), width, height);
    lv_display_flush_ready(disp);
}

static void read_touch(lv_indev_t *indev, lv_indev_data_t *data) {
    LV_UNUSED(indev);

    static lv_point_t last_point = {0, 0};
    static bool touching = false;
    static uint8_t release_count = 0;

    if (touch_state_needs_reset) {
        last_point.x = 0;
        last_point.y = 0;
        touching = false;
        release_count = 0;
        touch_state_needs_reset = false;
    }

    if (touch->IIC_Interrupt_Flag) {
        if (display_sleep_active) {
            if (consume_display_wake_touch()) {
                mark_user_activity();
            }
        } else {
            touch->IIC_Interrupt_Flag = false;
        }
    }

    int fingers = static_cast<int>(touch->IIC_Read_Device_Value(
        Arduino_IIC_Touch::Value_Information::TOUCH_FINGER_NUMBER));

    if (fingers > 0) {
        last_point.x = touch->IIC_Read_Device_Value(Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_X);
        last_point.y = touch->IIC_Read_Device_Value(Arduino_IIC_Touch::Value_Information::TOUCH_COORDINATE_Y);
        release_count = 0;
        if (!touching) {
            mark_user_activity();
        }
        touching = true;
    } else if (touching) {
        if (release_count >= 1) {
            touching = false;
            release_count = 0;
        } else {
            release_count++;
        }
    } else {
        release_count = 0;
        touching = false;
    }

    data->point = last_point;
    data->state = touching ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void rounder_event_cb(lv_event_t *e) {
    lv_area_t *area = static_cast<lv_area_t *>(lv_event_get_param(e));

    area->x1 = (area->x1 >> 1) << 1;
    area->y1 = (area->y1 >> 1) << 1;
    area->x2 = ((area->x2 >> 1) << 1) + 1;
    area->y2 = ((area->y2 >> 1) << 1) + 1;
}

static void init_fallback_time() {
    tm build_time = {};
    const char *parsed = strptime(__DATE__ " " __TIME__, "%b %d %Y %H:%M:%S", &build_time);
    if (!parsed) {
        return;
    }

    time_t now = time(nullptr);
    if (now > 946684800) {
        return;
    }

    time_t compiled_at = mktime(&build_time);
    if (compiled_at <= 0) {
        return;
    }

    timeval tv = {
        .tv_sec = compiled_at,
        .tv_usec = 0,
    };
    settimeofday(&tv, nullptr);
}

static bool has_valid_system_time() {
    return time(nullptr) > 946684800;
}

static void format_time_value(time_t value, char *buffer, size_t buffer_size) {
    tm local_time = {};
    if (value > 0 && localtime_r(&value, &local_time)) {
        strftime(buffer, buffer_size, "%Y-%m-%d %H:%M:%S", &local_time);
        return;
    }

    strncpy(buffer, "invalid", buffer_size);
    buffer[buffer_size - 1] = '\0';
}

static const char *wifi_status_to_string(wl_status_t status) {
    switch (status) {
        case WL_IDLE_STATUS:
            return "idle";
        case WL_NO_SSID_AVAIL:
            return "ssid not available";
        case WL_SCAN_COMPLETED:
            return "scan completed";
        case WL_CONNECTED:
            return "connected";
        case WL_CONNECT_FAILED:
            return "connect failed";
        case WL_CONNECTION_LOST:
            return "connection lost";
        case WL_DISCONNECTED:
            return "disconnected";
        default:
            return "unknown";
    }
}

static bool is_reasonable_rtc_time(const RTC_DateTime &date_time) {
    return date_time.getYear() >= 2024 &&
           date_time.getYear() < 2100 &&
           date_time.getMonth() >= 1 && date_time.getMonth() <= 12 &&
           date_time.getDay() >= 1 && date_time.getDay() <= 31 &&
           date_time.getHour() <= 23 &&
           date_time.getMinute() <= 59 &&
           date_time.getSecond() <= 59;
}

static time_t rtc_tm_to_utc_epoch(tm value) {
    value.tm_isdst = 0;
    char *previous_tz = getenv("TZ");
    char previous_tz_buffer[64] = {};
    bool had_previous_tz = previous_tz != nullptr;

    if (had_previous_tz) {
        strncpy(previous_tz_buffer, previous_tz, sizeof(previous_tz_buffer) - 1);
    }

    setenv("TZ", "UTC0", 1);
    tzset();
    time_t unix_time = mktime(&value);

    if (had_previous_tz) {
        setenv("TZ", previous_tz_buffer, 1);
    } else {
        unsetenv("TZ");
    }
    tzset();

    return unix_time;
}

static void sync_system_time_from_rtc() {
    if (!rtc_ready) {
        return;
    }

    RTC_DateTime rtc_time = rtc.getDateTime();
    if (!is_reasonable_rtc_time(rtc_time)) {
        return;
    }

    tm tm_value = rtc_time.toUnixTime();
    time_t unix_time = rtc_tm_to_utc_epoch(tm_value);
    if (unix_time <= 0) {
        return;
    }

    timeval tv = {
        .tv_sec = unix_time,
        .tv_usec = 0,
    };
    settimeofday(&tv, nullptr);
}

static void sync_rtc_from_system_time(bool force) {
    if (!rtc_ready || !has_valid_system_time()) {
        return;
    }

    time_t now = time(nullptr);
    tm utc_time = {};
    if (!gmtime_r(&now, &utc_time)) {
        return;
    }

    rtc.setDateTime(RTC_DateTime(utc_time));
}

extern "C" void ble_set_time_from_epoch(time_t epoch) {
    if (epoch > 946684800) {
        timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
        settimeofday(&tv, nullptr);
        if (rtc_ready) {
            time_t now = time(nullptr);
            tm utc_time = {};
            gmtime_r(&now, &utc_time);
            rtc.setDateTime(RTC_DateTime(utc_time));
        }
    }
}

static void finish_time_sync() {
    if (wifi_keep_alive) {
        time_sync_state = TimeSyncState::idle;
        Serial.println("WiFi keep-alive: staying connected");
        return;
    }
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    Wire.begin(IIC_SDA, IIC_SCL);
    time_sync_state = TimeSyncState::idle;
    Serial.println("WiFi powered off");
}

static void request_time_sync_from_wifi() {
    time_sync_requested = true;
}

static void process_time_sync_from_wifi() {
    if (marauder_app_is_busy()) {
        return;
    }

    if (babymonitor_app_is_active()) {
        return;
    }

    setenv("TZ", madrid_tz, 1);
    tzset();

    if (time_sync_state == TimeSyncState::idle) {
        if (!time_sync_requested) {
            return;
        }

        time_sync_requested = false;
        WiFi.mode(WIFI_STA);
        WiFi.begin(wifi_ssid, wifi_password);
        time_sync_started_at_ms = millis();
        time_sync_state = TimeSyncState::wifi_connecting;
        Serial.printf("Connecting to WiFi SSID: %s\n", wifi_ssid);
        return;
    }

    if (time_sync_state == TimeSyncState::wifi_connecting) {
        if (WiFi.status() == WL_CONNECTED) {
            time_t initial_time = time(nullptr);
            char initial_time_text[24] = {};
            format_time_value(initial_time, initial_time_text, sizeof(initial_time_text));

            Serial.printf("WiFi connected, syncing time with NTP via %s\n", ntp_server);
            Serial.printf("Time before NTP: %s (%lld)\n", initial_time_text, static_cast<long long>(initial_time));

            esp_sntp_stop();
            configTzTime(madrid_tz, ntp_server);
            time_sync_started_at_ms = millis();
            time_sync_state = TimeSyncState::ntp_waiting;
            return;
        }

        if (millis() - time_sync_started_at_ms >= wifi_connect_timeout_ms) {
            wl_status_t status = WiFi.status();
            Serial.printf(
                "WiFi connection failed, status=%d (%s)\n",
                static_cast<int>(status),
                wifi_status_to_string(status));
            finish_time_sync();
        }

        return;
    }

    if (time_sync_state == TimeSyncState::ntp_waiting) {
        if (sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED && has_valid_system_time()) {
            time_t synced_time = time(nullptr);
            char synced_time_text[24] = {};
            format_time_value(synced_time, synced_time_text, sizeof(synced_time_text));
            Serial.printf("NTP time sync complete: %s (%lld)\n", synced_time_text, static_cast<long long>(synced_time));
            sync_rtc_from_system_time(true);
            finish_time_sync();
            return;
        }

        if (millis() - time_sync_started_at_ms >= ntp_sync_timeout_ms) {
            time_t synced_time = time(nullptr);
            char synced_time_text[24] = {};
            format_time_value(synced_time, synced_time_text, sizeof(synced_time_text));
            Serial.printf(
                "NTP time sync timed out using %s, current time: %s (%lld)\n",
                ntp_server,
                synced_time_text,
                static_cast<long long>(synced_time));
            finish_time_sync();
        }
    }
}

static void init_rtc_time() {
    rtc_ready = rtc.begin(Wire, IIC_SDA, IIC_SCL);
    if (!rtc_ready) {
        Serial.println("RTC init failed");
        init_fallback_time();
        return;
    }

    Serial.printf("RTC detected: %s\n", rtc.getChipName());

    sync_system_time_from_rtc();

    if (!has_valid_system_time()) {
        init_fallback_time();
    }

    sync_rtc_from_system_time(true);
}

static void init_step_counter() {
    imu_ready = imu.begin(Wire, QMI8658_H_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
    if (!imu_ready) {
        imu_ready = imu.begin(Wire, QMI8658_L_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
    }

    if (!imu_ready) {
        Serial.println("QMI8658 init failed");
        strncpy(steps_label_text, "-----", sizeof(steps_label_text));
        return;
    }

    Serial.printf("QMI8658 init OK (chip ID=0x%02X)\n", imu.getChipID());

    // Vendor pedometer path: ACC+GYRO @ 112 Hz (SensorLib qmi8658_pedometer example).
    imu.setPins(IMU_INT_GPIO);
    imu.configAccel(AccelFullScaleRange::FS_4G, 112.0f);
    imu.configGyro(GyroFullScaleRange::FS_1000_DPS, 112.0f);
    imu.enableAccel();
    imu.enableGyro();
    delay(50);

    sw_step_counter_bind(&imu);
    step_offset = step_count;
    if (!sw_step_counter_init()) {
        Serial.println("QMI8658 pedometer enable FAILED");
        snprintf(steps_label_text, sizeof(steps_label_text), "%lu", static_cast<unsigned long>(step_count));
        return;
    }

    attach_imu_interrupt();

    snprintf(steps_label_text, sizeof(steps_label_text), "%lu", static_cast<unsigned long>(step_offset));
    delay(100);
    Serial.printf("HW pedometer ready (offset=%lu, hw=%lu)\n",
                  static_cast<unsigned long>(step_offset),
                  static_cast<unsigned long>(sw_step_counter_get()));
}

static void reset_step_counter_if_new_day() {
    if (!imu_ready || !rtc_ready) {
        return;
    }

    RTC_DateTime rtc_time = rtc.getDateTime();
    if (!is_reasonable_rtc_time(rtc_time)) {
        return;
    }

    const int year = rtc_time.getYear();
    const int month = rtc_time.getMonth();
    const int day = rtc_time.getDay();

    if (last_step_reset_year < 0 || last_step_reset_month < 0 || last_step_reset_day < 0) {
        last_step_reset_year = year;
        last_step_reset_month = month;
        last_step_reset_day = day;
        return;
    }

    if (year == last_step_reset_year && month == last_step_reset_month && day == last_step_reset_day) {
        return;
    }

    sw_step_counter_reset();

    last_step_reset_year = year;
    last_step_reset_month = month;
    last_step_reset_day = day;
    step_count = 0;
    step_offset = 0;
    snprintf(steps_label_text, sizeof(steps_label_text), "%lu", static_cast<unsigned long>(step_count));
    Serial.printf("Step counter reset for %04d-%02d-%02d\n", year, month, day);
}

static void update_step_count() {
  if (!imu_ready || !sw_step_counter_is_ready()) {
    return;
  }

  uint32_t now_ms = millis();
  if (now_ms - last_step_read_ms < step_count_poll_ms) {
    return;
  }

  last_step_read_ms = now_ms;

  uint32_t hw_count = sw_step_counter_get();
  uint32_t new_step_count = step_offset + hw_count;

  if (new_step_count != step_count) {
    step_count = new_step_count;
    snprintf(steps_label_text, sizeof(steps_label_text), "%lu", static_cast<unsigned long>(step_count));
  }

  if (now_ms - last_step_debug_ms >= step_debug_interval_ms) {
    last_step_debug_ms = now_ms;
    Serial.printf("[steps] total=%lu offset=%lu hw=%lu\n",
                  static_cast<unsigned long>(step_count),
                  static_cast<unsigned long>(step_offset),
                  static_cast<unsigned long>(hw_count));
  }
}

static void update_step_label_in_ui() {
  if (!objects.steps_label) {
    return;
  }

  const char *current_text = lv_label_get_text(objects.steps_label);
  if (strcmp(current_text, steps_label_text) == 0) {
    return;
  }

  lv_label_set_text(objects.steps_label, steps_label_text);
}

static void periodic_rtc_sync() {
    if (!rtc_ready) {
        return;
    }

    uint32_t now_ms = millis();
    if (now_ms - last_rtc_sync_ms < 1000) {
        return;
    }

    last_rtc_sync_ms = now_ms;
    reset_step_counter_if_new_day();

    // Use the hardware RTC as the source of truth while WiFi is off.
    // The ESP32 system clock drifts more than the external RTC and should
    // only be pushed into the RTC right after a trusted NTP sync.
    if (time_sync_state == TimeSyncState::idle) {
        sync_system_time_from_rtc();
    }
}

static void update_watch_strings() {
    time_t now = time(nullptr);
    tm local_time = {};

    if (now > 946684800 && localtime_r(&now, &local_time)) {
        strftime(watch_time_text, sizeof(watch_time_text), "%H:%M", &local_time);
        strftime(date_value_text, sizeof(date_value_text), "%d %b", &local_time);
    } else {
        strncpy(watch_time_text, "--:--", sizeof(watch_time_text));
        strncpy(date_value_text, "--- --", sizeof(date_value_text));
    }

    if (power_ready && power.isBatteryConnect()) {
        battery_percent = power.getBatteryPercent();
        snprintf(battery_level_text, sizeof(battery_level_text), "%d%%", battery_percent);
    } else {
        battery_percent = -1;
        strncpy(battery_level_text, "--", sizeof(battery_level_text));
    }
}

static void suspend_display_for_sleep() {
    gfx->fillScreen(RGB565_BLACK);
    gfx->displayOff();
}

static void reset_touch_state() {
    touch_state_needs_reset = true;
}

static void resume_display_after_sleep() {
    gfx->displayOn();
    gfx->fillScreen(RGB565_BLACK);

    if (display) {
        lv_obj_invalidate(lv_scr_act());
        lv_refr_now(display);
    }

    // Re-initialise the touch controller: light sleep can reset the I2C
    // peripheral and leave the FT3168 in an unknown state.
    reset_touch_controller();
    touch->begin();
    configure_touch_active();
    touch->IIC_Interrupt_Flag = false;
    reset_touch_state();

    Wire.begin(IIC_SDA, IIC_SCL);

    // If a new day started while asleep, reset the counter to zero.
    reset_step_counter_if_new_day();

    // Soft-resume: if the IMU still responds, keep HW pedometer state
    // (full begin()/reconfig would reset the counter to 0).
    if (imu_ready && sw_step_counter_is_ready() && imu.isPresent()) {
        const uint32_t hw_count = sw_step_counter_get();
        step_count = step_offset + hw_count;
        snprintf(steps_label_text, sizeof(steps_label_text), "%lu",
                 static_cast<unsigned long>(step_count));
        attach_imu_interrupt();
        Serial.printf("IMU soft-resume OK (offset=%lu, hw=%lu)\n",
                      static_cast<unsigned long>(step_offset),
                      static_cast<unsigned long>(hw_count));
    } else {
        // I2C/IMU lost during light sleep: salvage count then full re-init.
        uint32_t pre_reset_hw = 0;
        if (imu_ready && sw_step_counter_is_ready()) {
            pre_reset_hw = sw_step_counter_get();
        }
        step_count = step_offset + pre_reset_hw;
        init_step_counter();
    }

    // Reset LVGL indev internal state so stale gesture/press flags
    // don't block new interactions after wake.
    if (indev) {
        indev->pointer.pressed = 0;
        indev->pointer.gesture_sent = 0;
        indev->pointer.gesture_sum.x = 0;
        indev->pointer.gesture_sum.y = 0;
        indev->pointer.act_obj = nullptr;
        indev->pointer.last_obj = nullptr;
        indev->pointer.scroll_obj = nullptr;
        indev->pointer.gesture_dir = LV_DIR_NONE;
    }
}

static bool sleep_blocked_by_active_work() {
    if (audio_player_is_playing()) {
        return true;
    }
    if (recorder_app_is_active()) {
        return true;
    }
    if (ble_host_is_pairing_pending() || ble_host_file_busy()) {
        return true;
    }
    if (marauder_app_is_busy()) {
        return true;
    }
    if (babymonitor_app_is_active()) {
        return true;
    }
    if (ble_host_has_pending_ui()) {
        return true;
    }
    return false;
}

static bool should_wake_display_after_sleep() {
    if (ble_host_has_pending_ui()) {
        return true;
    }
    if (consume_display_wake_touch()) {
        return true;
    }
    return false;
}

static void enter_light_sleep_if_idle() {
    const bool busy = sleep_blocked_by_active_work();
    power_mgmt_set_work_busy(busy);
    if (busy) {
        return;
    }

    if (millis() - last_user_activity_ms < light_sleep_idle_ms) {
        return;
    }

    if (!display_sleep_active) {
        display_sleep_active = true;
        Serial.printf(
            "Entering idle display-off (auto_pm=%d ble=%d)\n",
            power_mgmt_auto_light_sleep_ready() ? 1 : 0,
            ble_host_needs_bt_wakeup() ? 1 : 0);
        suspend_display_for_sleep();
        power_mgmt_set_display_awake(false);
        power_mgmt_enable_touch_wakeup(TP_INT);
        delay(20);
    }

    // Preferred path: FreeRTOS tickless + BLE modem sleep keep the link alive.
    if (power_mgmt_auto_light_sleep_ready()) {
        return;
    }

    // Without PM/modem-sleep, never call esp_light_sleep_start() while BLE needs
    // the radio — that drops/misses notifications. Keep panel off, CPU awake.
    if (ble_host_needs_bt_wakeup()) {
        return;
    }

    // BLE inactive: manual light sleep is safe.
    if (light_sleep_pending) {
        return;
    }
    light_sleep_pending = true;

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    gpio_wakeup_enable(static_cast<gpio_num_t>(TP_INT), GPIO_INTR_LOW_LEVEL);
    esp_sleep_enable_gpio_wakeup();

    esp_light_sleep_start();

    const esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
    Serial.printf("Woke from light sleep, cause=%d\n", cause);

    if (should_wake_display_after_sleep()) {
        display_needs_full_resume = false;
        display_sleep_active = false;
        power_mgmt_set_display_awake(true);
        resume_display_after_sleep();
        last_user_activity_ms = millis();
        light_sleep_pending = false;
        return;
    }

    // Radio-only / single-tap wake: keep the panel off and allow another cycle.
    light_sleep_pending = false;
    display_sleep_active = true;
    display_needs_full_resume = true;
}

extern "C" void enter_deep_sleep() {
    Serial.println("Entering deep sleep");

    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    pinMode(WAKE_BUTTON_GPIO, INPUT_PULLUP);
    esp_sleep_enable_ext0_wakeup(static_cast<gpio_num_t>(WAKE_BUTTON_GPIO), 0);

    delay(50);
    esp_deep_sleep_start();
}

extern "C" void disable_all_rf() {
    marauder_force_stop_all();
    wifi_keep_alive = false;
    time_sync_state = TimeSyncState::idle;
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    Wire.begin(IIC_SDA, IIC_SCL);
    set_ble_on(false);
    Serial.println("RF disabled: WiFi and BT off");
}

extern "C" void sync_ntp_now() {
    mark_user_activity();
    request_time_sync_from_wifi();
}

extern "C" bool marauder_time_sync_busy() {
    return time_sync_state != TimeSyncState::idle;
}

extern "C" const char *get_var__battery_level_() {
    update_watch_strings();
    return battery_level_text;
}

extern "C" bool get_var__battery_cable_connected_() {
    return power_ready && power.isVbusIn();
}

extern "C" const char *get_var__watch_time_() {
    update_watch_strings();
    return watch_time_text;
}

extern "C" const char *get_var__date_value_() {
    update_watch_strings();
    return date_value_text;
}

extern "C" const char *get_var__wifi_ssid_() {
    return wifi_ssid;
}

extern "C" bool get_var__is_connected_() {
    return !(is_wifi_enabled() || is_bluetooth_enabled());
}

extern "C" bool get_var__no_connection_() {
    return get_var__is_connected_();
}

extern "C" bool get_var__no_host_connected_() {
    return !ble_host_is_connected();
}

extern "C" bool get_var__battery_percent____20() {
    update_watch_strings();
    return battery_percent < 20;
}

extern "C" bool get_var__battery_percent____60() {
    update_watch_strings();
    return battery_percent < 60;
}

extern "C" bool get_var__battery_percent____90() {
    update_watch_strings();
    return battery_percent < 90;
}

// ---------------------------------------------------------------------------
// GPIO 10 physical button — single click restarts the device.
// ---------------------------------------------------------------------------
static volatile bool reset_button_pressed = false;

static void IRAM_ATTR reset_button_isr() {
    reset_button_pressed = true;
}

static void init_reset_button() {
    pinMode(RESET_BUTTON_GPIO, INPUT_PULLUP);
    attachInterrupt(
        digitalPinToInterrupt(RESET_BUTTON_GPIO),
        reset_button_isr,
        FALLING);  // button pulls line low on press
}

// Call from loop(). Debounces the press: waits for the line to go high again
// (finger lift) before restarting so a held button doesn't loop-restart.
static void check_reset_button() {
    if (!reset_button_pressed) {
        return;
    }
    reset_button_pressed = false;

    // Debounce: confirm the pin is actually low.
    if (digitalRead(RESET_BUTTON_GPIO) != LOW) {
        return;
    }

    // Wait for release (up to 2 s) before restarting so the boot sequence
    // does not see the button still held.
    uint32_t deadline = millis() + 2000;
    while (digitalRead(RESET_BUTTON_GPIO) == LOW && millis() < deadline) {
        delay(10);
    }

    Serial.println("Reset button pressed — restarting.");
    esp_restart();
}

void setup() {
    Serial.begin(115200);
    delay(200);
    boot_wakeup_cause = esp_sleep_get_wakeup_cause();
    setenv("TZ", madrid_tz, 1);
    tzset();
    mark_user_activity();

    pinMode(TP_INT, INPUT_PULLUP);
    pinMode(WAKE_BUTTON_GPIO, INPUT_PULLUP);
    init_reset_button();
    reset_touch_controller();

    if (!gfx->begin()) {
        Serial.println("gfx->begin() failed");
        while (true) {
            delay(1000);
        }
    }

    apply_watch_brightness(watch_brightness);

    gfx->fillScreen(RGB565_BLACK);

    Wire.begin(IIC_SDA, IIC_SCL);

    power_ready = power.begin(Wire, AXP2101_SLAVE_ADDRESS, IIC_SDA, IIC_SCL);
    if (!power_ready) {
        Serial.println("PMU init failed");
    } else {
        // Waveshare routes the audio codec rail through AXP2101 ALDO2.
        power.setALDO2Voltage(3300);
        power.enableALDO2();
        Serial.printf("Audio rail ALDO2: %s, %umV\n",
                      power.isEnableALDO2() ? "on" : "off",
                      power.getALDO2Voltage());
    }

    init_step_counter();
    init_rtc_time();
    if (!should_sync_ntp_at_boot()) {
        Serial.printf("Skipping NTP sync after wakeup cause=%d\n", boot_wakeup_cause);
    }

    while (!touch->begin()) {
        Serial.println("FT3168 init failed, retrying...");
        reset_touch_controller();
        delay(1000);
    }

    configure_touch_active();
    power_mgmt_init();
    power_mgmt_enable_touch_wakeup(TP_INT);

    lv_init();
    lv_tick_set_cb(lv_tick_millis);

    screen_width = gfx->width();
    screen_height = gfx->height();
    draw_buffer_pixels = screen_width * 40;

    draw_buffer = static_cast<lv_color_t *>(
        heap_caps_malloc(draw_buffer_pixels * sizeof(lv_color_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!draw_buffer) {
        draw_buffer = static_cast<lv_color_t *>(
            heap_caps_malloc(draw_buffer_pixels * sizeof(lv_color_t), MALLOC_CAP_8BIT));
    }

    if (!draw_buffer) {
        Serial.println("LVGL draw buffer allocation failed");
        while (true) {
            delay(1000);
        }
    }

    display = lv_display_create(screen_width, screen_height);
    lv_display_set_flush_cb(display, flush_display);
    lv_display_set_buffers(
        display,
        draw_buffer,
        nullptr,
        draw_buffer_pixels * sizeof(lv_color_t),
        LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_add_event_cb(display, rounder_event_cb, LV_EVENT_INVALIDATE_AREA, nullptr);

    indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read_touch);
    indev->gesture_limit = 8;
    indev->gesture_min_velocity = 1;

    ui_init();
    bind_manual_ui_events();
    games_app_init();
    marauder_app_init();
    apps_app_init();
    recorder_app_init();
    soundmachine_app_init();
    babymonitor_app_init();
    audio_player_init();
    ble_host_init();
    ble_host_set_ui_wake_callback(ble_request_ui_wake);

    {
        Preferences prefs;
        prefs.begin("wifi", true);
        String saved = prefs.getString("ssid", "");
        if (saved.length() > 0) {
            strncpy(wifi_ssid, saved.c_str(), sizeof(wifi_ssid) - 1);
            wifi_ssid[sizeof(wifi_ssid) - 1] = '\0';
            saved = prefs.getString("password", "");
            strncpy(wifi_password, saved.c_str(), sizeof(wifi_password) - 1);
            wifi_password[sizeof(wifi_password) - 1] = '\0';
            wifi_keep_alive = true;
            Serial.printf("Loaded WiFi credentials from NVS: %s\n", wifi_ssid);
        }
        prefs.end();
    }

    Serial.println("UI ready");

    if (should_sync_ntp_at_boot()) {
        request_time_sync_from_wifi();
    }
}



void loop() {
  check_reset_button();

  if (ble_wifi_credentials_received) {
      ble_wifi_credentials_received = false;
      strncpy(wifi_ssid, ble_wifi_ssid, sizeof(wifi_ssid) - 1);
      wifi_ssid[sizeof(wifi_ssid) - 1] = '\0';
      strncpy(wifi_password, ble_wifi_password, sizeof(wifi_password) - 1);
      wifi_password[sizeof(wifi_password) - 1] = '\0';
      {
          Preferences prefs;
          prefs.begin("wifi", false);
          prefs.putString("ssid", wifi_ssid);
          prefs.putString("password", wifi_password);
          prefs.end();
      }
      wifi_keep_alive = true;
      WiFi.disconnect(true, true);
      WiFi.mode(WIFI_OFF);
      time_sync_state = TimeSyncState::idle;
      if (!babymonitor_app_is_active()) {
          request_time_sync_from_wifi();
      }
  }

  periodic_rtc_sync();
  process_time_sync_from_wifi();
  ble_host_tick();

  if (display_sleep_active) {
      // Panel off: keep BLE/time alive, skip LVGL and app UI work.
      // Wake display only on double-tap or pending BLE UI (handled via callback).
      if (consume_display_wake_touch()) {
          mark_user_activity();
      } else if (ble_host_has_pending_ui()) {
          mark_user_activity();
      }
      enter_light_sleep_if_idle();
      // Longer delay lets tickless idle / modem sleep actually enter.
      delay(power_mgmt_auto_light_sleep_ready() ? 50 : 20);
      return;
  }

  update_step_count();
  ui_tick();
  games_app_tick();
  marauder_app_tick();
  apps_app_tick();
  recorder_app_tick();
  soundmachine_app_tick();
  babymonitor_app_tick();
  audio_player_task();
  update_step_label_in_ui();
  action_update_battery_style(nullptr);
  lv_timer_handler();
  enter_light_sleep_if_idle();
  delay(5);
}
