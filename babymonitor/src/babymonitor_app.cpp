#include "babymonitor_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include "../../ui/screens.h"
#include "../../ui/ui.h"
#include "../ui/babymonitor_ui.h"
#include "discovery.h"
#include "http_client.h"
#include "jpeg_display.h"
#include "mjpeg_client.h"
#include "wifi_handoff.h"
#include "../../ble_host.h"
#include "../../pin_config.h"

namespace {

enum class BabyState {
    idle,
    waiting_wifi_config,
    discovering,
    polling,
    streaming,
    error,
};

struct BabyApp {
    BabyMonitorUiRefs ui = {};
    BabyState state = BabyState::idle;
    bool initialized = false;
    bool active = false;
    lv_obj_t *prev_screen = nullptr;
    char phone_host[16] = {};
    uint16_t phone_port = 8080;
    uint32_t last_poll_ms = 0;
    uint32_t last_fps_ms = 0;
    int fps_counter = 0;
    int display_w = 0;
    int display_h = 0;
    volatile bool frame_ready = false;
    SemaphoreHandle_t frame_mutex = nullptr;
};

BabyApp app;

constexpr char kHotspotGateway[] = "192.168.43.1";

void on_mjpeg_frame(const uint8_t *jpeg, size_t len, void *user) {
    (void)user;
    if (!app.frame_mutex) {
        return;
    }
    if (xSemaphoreTake(app.frame_mutex, pdMS_TO_TICKS(50)) != pdTRUE) {
        return;
    }

    int w = 0;
    int h = 0;
    if (!babymonitor_jpeg_display_frame(jpeg, len, &w, &h)) {
        xSemaphoreGive(app.frame_mutex);
        return;
    }
    app.display_w = w;
    app.display_h = h;
    app.fps_counter++;
    app.frame_ready = true;
    xSemaphoreGive(app.frame_mutex);
}

void stop_streams() {
    babymonitor_mjpeg_client_stop();
}

void stop_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.phone_host[0] != '\0') {
        babymonitor_http_post_stop(app.phone_host, app.phone_port);
    }
    stop_streams();
    app.state = BabyState::polling;
    babymonitor_ui_set_status(&app.ui, "Stopped — waiting for phone");
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    babymonitor_app_close();
}

void ensure_initialized() {
    if (app.initialized) {
        return;
    }
    babymonitor_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.stop_button, stop_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);
    babymonitor_jpeg_display_init();
    if (!app.frame_mutex) {
        app.frame_mutex = xSemaphoreCreateMutex();
    }
    app.initialized = true;
}

bool resolve_phone_host() {
    if (babymonitor_discovery_poll_phone_ip(app.phone_host, sizeof(app.phone_host), &app.phone_port)) {
        return true;
    }

    babymonitor_session_info_t probe = {};
    if (babymonitor_http_fetch_session(kHotspotGateway, app.phone_port, &probe)) {
        strncpy(app.phone_host, kHotspotGateway, sizeof(app.phone_host) - 1);
        app.phone_host[sizeof(app.phone_host) - 1] = '\0';
        return true;
    }
    return false;
}

void start_streaming(const babymonitor_session_info_t *session) {
    if (!session || !session->active) {
        return;
    }
    strncpy(app.phone_host, session->phone_ip, sizeof(app.phone_host) - 1);
    app.phone_host[sizeof(app.phone_host) - 1] = '\0';
    app.phone_port = session->port;

    stop_streams();
    app.frame_ready = false;
    app.fps_counter = 0;
    babymonitor_mjpeg_client_start(app.phone_host, app.phone_port, session->video_path, on_mjpeg_frame, nullptr);
    app.state = BabyState::streaming;
    app.last_fps_ms = millis();
    babymonitor_ui_set_status(&app.ui, "Streaming...");
}

void tick_waiting_wifi_config() {
    if (!babymonitor_wifi_has_credentials()) {
        set_ble_on(true);
        babymonitor_ui_set_status(&app.ui, "Waiting for WiFi (app or /babymonitor/config.cfg)");
        return;
    }

    babymonitor_ui_set_status(&app.ui, "WiFi received — connecting...");
    const babymonitor_wifi_result_t result = babymonitor_wifi_handoff_begin();
    if (result == BABYMONITOR_WIFI_OK) {
        babymonitor_discovery_start();
        app.state = BabyState::discovering;
        babymonitor_ui_set_status(&app.ui, "Discovering phone...");
        return;
    }
    app.state = BabyState::error;
    babymonitor_ui_set_error(&app.ui, "WiFi failed — check credentials");
}

void begin_wifi_or_wait() {
    const babymonitor_wifi_result_t result = babymonitor_wifi_handoff_begin();
    if (result == BABYMONITOR_WIFI_OK) {
        babymonitor_discovery_start();
        app.state = BabyState::discovering;
        babymonitor_ui_set_status(&app.ui, "Discovering phone...");
        return;
    }
    if (result == BABYMONITOR_WIFI_NO_CREDENTIALS) {
        app.state = BabyState::waiting_wifi_config;
        tick_waiting_wifi_config();
        return;
    }
    app.state = BabyState::error;
    babymonitor_ui_set_error(&app.ui, "WiFi failed — check credentials");
}

void tick_discovering() {
    if (resolve_phone_host()) {
        app.state = BabyState::polling;
        char status[48];
        snprintf(status, sizeof(status), "Phone at %s:%u", app.phone_host, app.phone_port);
        babymonitor_ui_set_status(&app.ui, status);
        return;
    }
    babymonitor_session_info_t session = {};
    if (babymonitor_http_fetch_session(kHotspotGateway, app.phone_port, &session) && session.active) {
        start_streaming(&session);
    }
}

void tick_polling() {
    const uint32_t now = millis();
    if (now - app.last_poll_ms < 1500) {
        return;
    }
    app.last_poll_ms = now;

    if (app.phone_host[0] == '\0' && !resolve_phone_host()) {
        babymonitor_ui_set_status(&app.ui, "Waiting for phone...");
        return;
    }

    babymonitor_session_info_t session = {};
    if (!babymonitor_http_fetch_session(app.phone_host, app.phone_port, &session)) {
        babymonitor_ui_set_status(&app.ui, "Waiting for phone session...");
        return;
    }
    if (session.active) {
        start_streaming(&session);
    }
}

} // namespace

extern "C" void babymonitor_app_init() {
    ensure_initialized();
}

extern "C" void babymonitor_app_tick() {
    if (!app.active) {
        return;
    }

    switch (app.state) {
        case BabyState::waiting_wifi_config:
            tick_waiting_wifi_config();
            break;
        case BabyState::discovering:
            tick_discovering();
            break;
        case BabyState::polling:
            tick_polling();
            break;
        case BabyState::streaming:
            if (app.frame_ready && app.frame_mutex &&
                xSemaphoreTake(app.frame_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                const int w = app.display_w;
                const int h = app.display_h;
                app.frame_ready = false;
                xSemaphoreGive(app.frame_mutex);

                if (w > 0 && h > 0) {
                    const int x = (LCD_WIDTH - w) / 2;
                    const int y = 56 + 36 + ((LCD_HEIGHT - 56 - 56 - 48 - 36 - h) / 2);
                    babymonitor_jpeg_display_to_screen(x, y, w, h);
                }
            }

            {
                const uint32_t now = millis();
                if (now - app.last_fps_ms >= 1000) {
                    int w = 0;
                    int h = 0;
                    int fps = 0;
                    if (app.frame_mutex && xSemaphoreTake(app.frame_mutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                        w = app.display_w;
                        h = app.display_h;
                        fps = app.fps_counter;
                        app.fps_counter = 0;
                        xSemaphoreGive(app.frame_mutex);
                    }

                    if (w > 0 && h > 0) {
                        char status[64];
                        snprintf(status, sizeof(status), "Streaming %dx%d @ %d fps", w, h, fps);
                        babymonitor_ui_set_status(&app.ui, status);
                    } else {
                        babymonitor_ui_set_status(&app.ui, "Streaming...");
                    }
                    app.last_fps_ms = now;
                }
            }
            break;
        case BabyState::error:
        case BabyState::idle:
        default:
            break;
    }
}

extern "C" void babymonitor_app_open() {
    ensure_initialized();
    babymonitor_jpeg_display_init();
    if (app.active) {
        return;
    }

    app.active = true;
    app.prev_screen = lv_scr_act();
    app.phone_host[0] = '\0';
    app.phone_port = 8080;
    app.last_poll_ms = 0;
    app.last_fps_ms = 0;
    app.fps_counter = 0;
    app.frame_ready = false;
    app.state = BabyState::idle;

    lv_scr_load(app.ui.screen);
    babymonitor_ui_set_status(&app.ui, "Connecting WiFi...");
    begin_wifi_or_wait();
}

extern "C" void babymonitor_app_close() {
    if (!app.active) {
        return;
    }

    stop_streams();
    babymonitor_discovery_stop();
    babymonitor_wifi_handoff_end();
    babymonitor_jpeg_display_deinit();

    app.active = false;
    app.state = BabyState::idle;
    app.phone_host[0] = '\0';

    if (app.prev_screen) {
        lv_scr_load(app.prev_screen);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

extern "C" bool babymonitor_app_is_active() {
    return app.active;
}
