#include "marauder_app.h"

#include <Arduino.h>
#include <WiFi.h>
#include <lvgl.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/marauder_ui.h"

extern "C" bool marauder_time_sync_busy();

namespace {

constexpr size_t kMaxVisibleNetworks = 16;

enum class WiFiScanState {
    idle,
    running,
};

struct MarauderAppState {
    MarauderUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    WiFiScanState wifi_scan_state = WiFiScanState::idle;
};

MarauderAppState app;

const char *auth_mode_to_string(wifi_auth_mode_t auth_mode) {
    switch (auth_mode) {
        case WIFI_AUTH_OPEN:
            return "OPEN";
        case WIFI_AUTH_WEP:
            return "WEP";
        case WIFI_AUTH_WPA_PSK:
            return "WPA";
        case WIFI_AUTH_WPA2_PSK:
            return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK:
            return "WPA/WPA2";
        case WIFI_AUTH_WPA2_ENTERPRISE:
            return "WPA2-ENT";
        case WIFI_AUTH_WPA3_PSK:
            return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK:
            return "WPA2/WPA3";
        default:
            return "?";
    }
}

void set_status(const char *text) {
    if (app.ui.status_label) {
        lv_label_set_text(app.ui.status_label, text);
    }
}

void clear_results() {
    if (!app.ui.results_list) {
        return;
    }

    lv_obj_clean(app.ui.results_list);
}

void add_result_header(const char *text) {
    lv_obj_t *header = lv_list_add_text(app.ui.results_list, text);
    lv_obj_set_style_text_color(header, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
}

void add_result_row(const char *text) {
    lv_obj_t *button = lv_list_add_button(app.ui.results_list, nullptr, text);
    lv_obj_set_style_bg_opa(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(button, lv_color_hex(0xc7d1db), LV_PART_MAIN | LV_STATE_DEFAULT);
}

void reset_wifi_after_scan() {
    WiFi.scanDelete();
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    app.wifi_scan_state = WiFiScanState::idle;
}

void start_wifi_scan() {
    if (marauder_time_sync_busy()) {
        set_status("WiFi busy: NTP sync in progress");
        return;
    }

    if (app.wifi_scan_state == WiFiScanState::running) {
        set_status("WiFi scan already running");
        return;
    }

    clear_results();
    add_result_header("WiFi");
    add_result_row("Scanning...");

    WiFi.scanDelete();
    WiFi.mode(WIFI_STA);
    WiFi.disconnect(false, true);

    int scan_start_result = WiFi.scanNetworks(true, true);
    if (scan_start_result == WIFI_SCAN_FAILED) {
        set_status("Failed to start WiFi scan");
        reset_wifi_after_scan();
        return;
    }

    app.wifi_scan_state = WiFiScanState::running;
    set_status("Scanning nearby WiFi networks");
}

void finish_wifi_scan() {
    int network_count = WiFi.scanComplete();
    if (network_count == WIFI_SCAN_RUNNING || network_count == WIFI_SCAN_FAILED) {
        if (network_count == WIFI_SCAN_FAILED) {
            clear_results();
            add_result_header("WiFi");
            add_result_row("Scan failed");
            set_status("WiFi scan failed");
            reset_wifi_after_scan();
        }
        return;
    }

    clear_results();
    add_result_header("WiFi");

    if (network_count <= 0) {
        add_result_row("No networks found");
        set_status("WiFi scan complete: 0 networks");
        reset_wifi_after_scan();
        return;
    }

    char line[128] = {};
    int visible_count = network_count;
    if (visible_count > static_cast<int>(kMaxVisibleNetworks)) {
        visible_count = static_cast<int>(kMaxVisibleNetworks);
    }

    for (int i = 0; i < visible_count; ++i) {
        String ssid = WiFi.SSID(i);
        if (!ssid.length()) {
            ssid = "<hidden>";
        }

        snprintf(
            line,
            sizeof(line),
            "%02d  CH%-2d  %4d dBm  %-9s  %s",
            i + 1,
            WiFi.channel(i),
            WiFi.RSSI(i),
            auth_mode_to_string(WiFi.encryptionType(i)),
            ssid.c_str());
        add_result_row(line);
    }

    if (network_count > visible_count) {
        snprintf(line, sizeof(line), "+ %d more networks", network_count - visible_count);
        add_result_row(line);
    }

    snprintf(line, sizeof(line), "WiFi scan complete: %d networks", network_count);
    set_status(line);
    reset_wifi_after_scan();
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    loadScreen(SCREEN_ID_SETTINGS);
}

void wifi_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_scan();
}

void bluetooth_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    clear_results();
    add_result_header("Bluetooth");
    add_result_row("UI scaffold ready");
    add_result_row("Marauder BLE adapter pending port");
    set_status("Bluetooth screen scaffold ready");
}

void ensure_initialized() {
    if (app.initialized) {
        return;
    }

    marauder_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_scan_button, wifi_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bluetooth_button, bluetooth_button_event, LV_EVENT_CLICKED, nullptr);
    app.initialized = true;
}

} // namespace

extern "C" void marauder_app_init() {
    ensure_initialized();
}

extern "C" void marauder_app_tick() {
    if (!app.active) {
        return;
    }

    if (app.wifi_scan_state == WiFiScanState::running) {
        finish_wifi_scan();
    }
}

extern "C" void marauder_app_open() {
    ensure_initialized();
    app.active = true;
    set_status("Ready");
    lv_scr_load(app.ui.screen);
}

extern "C" bool marauder_app_is_active() {
    return app.active;
}
