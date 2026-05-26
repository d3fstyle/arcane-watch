#include "marauder_app.h"

#include <Arduino.h>
#include <BLEDevice.h>
#include <WiFi.h>
#include <lvgl.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/marauder_ui.h"

extern "C" bool marauder_time_sync_busy();

namespace {

constexpr size_t kMaxVisibleNetworks = 16;
constexpr size_t kMaxVisibleBleDevices = 20;

enum class BleScanState {
    idle,
    running,
};

struct BleScanEntry {
    String mac;
    String name;
    String tag;
    int rssi = 0;
};

enum class WiFiScanState {
    idle,
    running,
};

struct MarauderAppState {
    MarauderUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    WiFiScanState wifi_scan_state = WiFiScanState::idle;
    BleScanState ble_scan_state = BleScanState::idle;
    bool ble_initialized = false;
    bool ble_results_ready = false;
    BleScanEntry ble_entries[kMaxVisibleBleDevices];
    size_t ble_entry_count = 0;
};

MarauderAppState app;

class MarauderBleCallbacks : public BLEAdvertisedDeviceCallbacks {
public:
    void onResult(BLEAdvertisedDevice advertised_device) override;
};

MarauderBleCallbacks ble_callbacks;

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

String classify_ble_device(BLEAdvertisedDevice &advertised_device) {
    if (advertised_device.haveManufacturerData()) {
        String manufacturer_data = advertised_device.getManufacturerData();
        if (manufacturer_data.length() >= 2) {
            const uint8_t first = static_cast<uint8_t>(manufacturer_data[0]);
            const uint8_t second = static_cast<uint8_t>(manufacturer_data[1]);
            if (first == 0x4c && second == 0x00) {
                if (manufacturer_data.length() >= 4) {
                    const uint8_t third = static_cast<uint8_t>(manufacturer_data[2]);
                    const uint8_t fourth = static_cast<uint8_t>(manufacturer_data[3]);
                    if ((third == 0x12 && fourth == 0x19) || (third == 0x02 && fourth == 0x15)) {
                        return "Apple/AirTag";
                    }
                }
                return "Apple";
            }
            if (first == 0x75 && second == 0x00) {
                return "Samsung";
            }
            if (first == 0x06 && second == 0x00) {
                return "Microsoft";
            }
            if (first == 0xe0 && second == 0x00) {
                return "Google";
            }
        }
    }

    String name = advertised_device.haveName() ? advertised_device.getName() : String();
    name.toLowerCase();
    if (name.indexOf("airtag") >= 0) {
        return "AirTag";
    }
    if (name.indexOf("flipper") >= 0) {
        return "Flipper";
    }
    if (name.indexOf("meta") >= 0 || name.indexOf("ray-ban") >= 0 || name.indexOf("rayban") >= 0) {
        return "Meta";
    }

    return "BLE";
}

bool ble_entry_matches(const BleScanEntry &entry, const String &mac) {
    return entry.mac == mac;
}

void upsert_ble_entry(BLEAdvertisedDevice &advertised_device) {
    String mac = advertised_device.getAddress().toString().c_str();
    String name = advertised_device.haveName() ? advertised_device.getName() : String("<unnamed>");
    String tag = classify_ble_device(advertised_device);
    int rssi = advertised_device.getRSSI();

    for (size_t i = 0; i < app.ble_entry_count; ++i) {
        if (!ble_entry_matches(app.ble_entries[i], mac)) {
            continue;
        }

        app.ble_entries[i].name = name;
        app.ble_entries[i].tag = tag;
        app.ble_entries[i].rssi = rssi;
        return;
    }

    if (app.ble_entry_count >= kMaxVisibleBleDevices) {
        return;
    }

    BleScanEntry &entry = app.ble_entries[app.ble_entry_count++];
    entry.mac = mac;
    entry.name = name;
    entry.tag = tag;
    entry.rssi = rssi;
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

void reset_ble_state() {
    app.ble_scan_state = BleScanState::idle;
    app.ble_results_ready = false;
}

void reset_wifi_after_scan() {
    WiFi.scanDelete();
    WiFi.disconnect(true, true);
    WiFi.mode(WIFI_OFF);
    app.wifi_scan_state = WiFiScanState::idle;
}

void stop_ble_scan() {
    if (!app.ble_initialized) {
        reset_ble_state();
        return;
    }

    BLEScan *scan = BLEDevice::getScan();
    if (scan && scan->isScanning()) {
        scan->stop();
    }
    if (scan) {
        scan->clearResults();
    }
    BLEDevice::deinit(false);
    app.ble_initialized = false;
    reset_ble_state();
}

void start_wifi_scan() {
    if (app.ble_scan_state == BleScanState::running) {
        set_status("Bluetooth scan already running");
        return;
    }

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

void ble_scan_complete(BLEScanResults scan_results) {
    LV_UNUSED(scan_results);
    app.ble_results_ready = true;
}

void start_ble_scan() {
    if (app.wifi_scan_state == WiFiScanState::running) {
        set_status("WiFi scan already running");
        return;
    }

    if (app.ble_scan_state == BleScanState::running) {
        set_status("Bluetooth scan already running");
        return;
    }

    clear_results();
    add_result_header("Bluetooth");
    add_result_row("Scanning...");

    app.ble_entry_count = 0;
    app.ble_results_ready = false;

    if (!app.ble_initialized) {
        BLEDevice::init("");
        app.ble_initialized = true;
    }

    BLEScan *scan = BLEDevice::getScan();
    scan->clearResults();
    scan->setAdvertisedDeviceCallbacks(&ble_callbacks, true, true);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);

    if (!scan->start(4, ble_scan_complete, false)) {
        set_status("Failed to start Bluetooth scan");
        stop_ble_scan();
        return;
    }

    app.ble_scan_state = BleScanState::running;
    set_status("Scanning nearby BLE devices");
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

void finish_ble_scan() {
    if (!app.ble_results_ready) {
        return;
    }

    clear_results();
    add_result_header("Bluetooth");

    if (app.ble_entry_count == 0) {
        add_result_row("No BLE devices found");
        set_status("Bluetooth scan complete: 0 devices");
        stop_ble_scan();
        return;
    }

    char line[160] = {};
    for (size_t i = 0; i < app.ble_entry_count; ++i) {
        const BleScanEntry &entry = app.ble_entries[i];
        snprintf(
            line,
            sizeof(line),
            "%02u  %4d dBm  %-12s  %s",
            static_cast<unsigned>(i + 1),
            entry.rssi,
            entry.tag.c_str(),
            entry.name.c_str());
        add_result_row(line);
        snprintf(line, sizeof(line), "    %s", entry.mac.c_str());
        add_result_row(line);
    }

    snprintf(line, sizeof(line), "Bluetooth scan complete: %u devices", static_cast<unsigned>(app.ble_entry_count));
    set_status(line);
    stop_ble_scan();
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    stop_ble_scan();
    app.active = false;
    loadScreen(SCREEN_ID_SETTINGS);
}

void wifi_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_scan();
}

void bluetooth_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan();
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

void MarauderBleCallbacks::onResult(BLEAdvertisedDevice advertised_device) {
    upsert_ble_entry(advertised_device);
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

    if (app.ble_scan_state == BleScanState::running) {
        finish_ble_scan();
    }
}

extern "C" void marauder_app_open() {
    ensure_initialized();
    app.active = true;
    set_status("Ready");
    clear_results();
    add_result_header("Tools");
    add_result_row("Press WiFi Scan to discover nearby APs");
    add_result_row("Press Bluetooth to discover nearby BLE devices");
    lv_scr_load(app.ui.screen);
}

extern "C" bool marauder_app_is_active() {
    return app.active;
}
