#include "marauder_app.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <lvgl.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/marauder_ui.h"

extern "C" bool marauder_time_sync_busy();

namespace {

constexpr size_t kMaxVisibleBleDevices = 20;

enum class AppView {
    main_menu,
    bluetooth_menu,
    bluetooth_results,
};

enum class BleScanState {
    idle,
    running,
};

enum class BleScanMode {
    all,
    airtag,
    flipper,
    meta,
};

enum class WiFiScanState {
    idle,
    running,
};

struct BleScanEntry {
    String mac;
    String name;
    int rssi = 0;
};

struct MarauderAppState {
    MarauderUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    bool ble_initialized = false;
    AppView view = AppView::main_menu;
    BleScanMode ble_mode = BleScanMode::all;
    WiFiScanState wifi_scan_state = WiFiScanState::idle;
    BleScanState ble_scan_state = BleScanState::idle;
    BleScanEntry ble_entries[kMaxVisibleBleDevices];
    size_t ble_entry_count = 0;
    lv_obj_t *prev_screen = nullptr;
};

MarauderAppState app;

class MarauderBtScanAllCallbacks : public NimBLEScanCallbacks {
public:
    void onResult(const NimBLEAdvertisedDevice *advertised_device) override;
};

MarauderBtScanAllCallbacks bt_callbacks;

const char *ble_mode_title(BleScanMode mode) {
    switch (mode) {
        case BleScanMode::all:
            return "BT All";
        case BleScanMode::airtag:
            return "AirTag";
        case BleScanMode::flipper:
            return "Flipper";
        case BleScanMode::meta:
            return "Meta";
    }

    return "Bluetooth";
}

const char *ble_mode_hint(BleScanMode mode) {
    switch (mode) {
        case BleScanMode::all:
            return "Nearby BLE advertisements";
        case BleScanMode::airtag:
            return "Apple Find My style beacons";
        case BleScanMode::flipper:
            return "Flipper advertising pattern";
        case BleScanMode::meta:
            return "Meta and Ray-Ban devices";
    }

    return "Bluetooth scan";
}

void set_hidden(lv_obj_t *obj, bool hidden) {
    if (!obj) {
        return;
    }

    if (hidden) {
        lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
    } else {
        lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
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

void style_list_item(lv_obj_t *item, lv_color_t color) {
    lv_obj_set_style_text_color(item, color, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(item, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
}

void add_result_header(const char *text) {
    lv_obj_t *header = lv_list_add_text(app.ui.results_list, text);
    style_list_item(header, lv_color_hex(0xf6a210));
    lv_obj_add_flag(header, LV_OBJ_FLAG_EVENT_BUBBLE);
}

void add_result_row(const char *text) {
    lv_obj_t *label = lv_list_add_text(app.ui.results_list, text);
    style_list_item(label, lv_color_hex(0xc7d1db));
    lv_obj_add_flag(label, LV_OBJ_FLAG_EVENT_BUBBLE);
}

bool payload_has_airtag_signature(const std::vector<uint8_t> &payload) {
    if (payload.size() < 4) {
        return false;
    }

    for (size_t i = 0; i + 3 < payload.size(); ++i) {
        const uint8_t a = static_cast<uint8_t>(payload[i]);
        const uint8_t b = static_cast<uint8_t>(payload[i + 1]);
        const uint8_t c = static_cast<uint8_t>(payload[i + 2]);
        const uint8_t d = static_cast<uint8_t>(payload[i + 3]);
        if ((a == 0x1E && b == 0xFF && c == 0x4C && d == 0x00) ||
            (a == 0x4C && b == 0x00 && c == 0x12 && d == 0x19)) {
            return true;
        }
    }

    return false;
}

bool payload_has_flipper_signature(const std::vector<uint8_t> &payload) {
    if (payload.size() < 2) {
        return false;
    }

    for (size_t i = 0; i + 1 < payload.size(); ++i) {
        const uint8_t a = static_cast<uint8_t>(payload[i]);
        const uint8_t b = static_cast<uint8_t>(payload[i + 1]);
        if ((a == 0x81 || a == 0x82 || a == 0x83) && b == 0x30) {
            return true;
        }
    }

    return false;
}

bool looks_like_meta(const NimBLEAdvertisedDevice &advertised_device) {
    const std::string name = advertised_device.getName();
    if (name.find("Meta") != std::string::npos ||
        name.find("Ray-Ban") != std::string::npos ||
        name.find("RayBan") != std::string::npos ||
        name.find("ray-ban") != std::string::npos ||
        name.find("rayban") != std::string::npos) {
        return true;
    }

    if (!advertised_device.haveManufacturerData()) {
        return false;
    }

    const std::string manufacturer = advertised_device.getManufacturerData();
    if (manufacturer.size() < 2) {
        return false;
    }

    const uint16_t company_id =
        static_cast<uint8_t>(manufacturer[0]) | (static_cast<uint16_t>(static_cast<uint8_t>(manufacturer[1])) << 8);
    return company_id == 0xFD5F || company_id == 0xFEB7 || company_id == 0xFEB8 || company_id == 0x0D53;
}

bool ble_device_matches_mode(const NimBLEAdvertisedDevice &advertised_device) {
    if (app.ble_mode == BleScanMode::all) {
        return true;
    }

    const std::vector<uint8_t> payload = advertised_device.getPayload();

    if (app.ble_mode == BleScanMode::airtag) {
        return payload_has_airtag_signature(payload);
    }

    if (app.ble_mode == BleScanMode::flipper) {
        return payload_has_flipper_signature(payload);
    }

    return looks_like_meta(advertised_device);
}

void show_main_menu() {
    app.view = AppView::main_menu;
    lv_label_set_text(app.ui.title_label, "Marauder");
    set_hidden(app.ui.wifi_scan_button, false);
    set_hidden(app.ui.bluetooth_button, false);
    set_hidden(app.ui.bt_all_button, true);
    set_hidden(app.ui.bt_airtag_button, true);
    set_hidden(app.ui.bt_flipper_button, true);
    set_hidden(app.ui.bt_meta_button, true);
    set_hidden(app.ui.results_list, false);
    lv_obj_set_pos(app.ui.results_list, 24, 198);
    lv_obj_set_size(app.ui.results_list, 362, 190);
    lv_label_set_text(app.ui.back_label, "Back");
    clear_results();
    add_result_header("Tools");
    add_result_row("Press WiFi Scan for next migration step");
    add_result_row("Press Bluetooth to open BLE tools");
    set_status("Ready");
}

void show_bluetooth_menu() {
    app.view = AppView::bluetooth_menu;
    lv_label_set_text(app.ui.title_label, "Bluetooth");
    set_hidden(app.ui.wifi_scan_button, true);
    set_hidden(app.ui.bluetooth_button, true);
    set_hidden(app.ui.bt_all_button, false);
    set_hidden(app.ui.bt_airtag_button, false);
    set_hidden(app.ui.bt_flipper_button, false);
    set_hidden(app.ui.bt_meta_button, false);
    set_hidden(app.ui.results_list, false);
    lv_obj_set_pos(app.ui.results_list, 24, 198);
    lv_obj_set_size(app.ui.results_list, 362, 190);
    lv_label_set_text(app.ui.back_label, "Close");
    clear_results();
    add_result_header("Bluetooth Tools");
    add_result_row("Choose a BLE scan mode");
    set_status("Select a Bluetooth tool");
}

void show_bluetooth_results() {
    app.view = AppView::bluetooth_results;
    lv_label_set_text(app.ui.title_label, ble_mode_title(app.ble_mode));
    set_hidden(app.ui.wifi_scan_button, true);
    set_hidden(app.ui.bluetooth_button, true);
    set_hidden(app.ui.bt_all_button, true);
    set_hidden(app.ui.bt_airtag_button, true);
    set_hidden(app.ui.bt_flipper_button, true);
    set_hidden(app.ui.bt_meta_button, true);
    set_hidden(app.ui.results_list, false);
    // No action buttons visible — expand list to use the freed space.
    // Starts just below the status label (y≈145) and reaches near the Stop button (y≈390).
    lv_obj_set_pos(app.ui.results_list, 24, 145);
    lv_obj_set_size(app.ui.results_list, 362, 245);
    lv_label_set_text(app.ui.back_label, "Stop");
}

void reset_ble_entries() {
    app.ble_entry_count = 0;
}

void upsert_ble_entry(const NimBLEAdvertisedDevice &advertised_device) {
    if (!ble_device_matches_mode(advertised_device)) {
        return;
    }

    String mac = advertised_device.getAddress().toString().c_str();
    String name = advertised_device.getName().length() ? advertised_device.getName().c_str() : String("<unnamed>");
    int rssi = advertised_device.getRSSI();

    for (size_t i = 0; i < app.ble_entry_count; ++i) {
        if (app.ble_entries[i].mac != mac) {
            continue;
        }

        app.ble_entries[i].name = name;
        app.ble_entries[i].rssi = rssi;
        return;
    }

    if (app.ble_entry_count >= kMaxVisibleBleDevices) {
        return;
    }

    BleScanEntry &entry = app.ble_entries[app.ble_entry_count++];
    entry.mac = mac;
    entry.name = name;
    entry.rssi = rssi;
}

void stop_ble_scan() {
    if (!app.ble_initialized) {
        app.ble_scan_state = BleScanState::idle;
        return;
    }

    NimBLEScan *scan = NimBLEDevice::getScan();
    if (scan && scan->isScanning()) {
        scan->stop();
    }
    if (scan) {
        scan->clearResults();
    }
    NimBLEDevice::deinit();
    app.ble_initialized = false;
    app.ble_scan_state = BleScanState::idle;
    if (app.active) {
        show_bluetooth_menu();
    }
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

    clear_results();
    add_result_header("WiFi");
    add_result_row("Pending migration to Marauder core");
    set_status("WiFi tools still use placeholder UI");
    app.wifi_scan_state = WiFiScanState::running;
}

void start_ble_scan(BleScanMode mode) {
    if (app.wifi_scan_state == WiFiScanState::running) {
        set_status("WiFi scan already running");
        return;
    }

    if (app.ble_scan_state == BleScanState::running) {
        set_status("Bluetooth scan already running");
        return;
    }

    clear_results();
    add_result_header(ble_mode_title(mode));
    app.ble_mode = mode;
    show_bluetooth_results();
    clear_results();
    add_result_header(ble_mode_title(mode));
    add_result_row(ble_mode_hint(mode));
    add_result_row("Scanning...");
    reset_ble_entries();

    NimBLEDevice::setScanFilterMode(CONFIG_BTDM_SCAN_DUPL_TYPE_DEVICE);
    NimBLEDevice::setScanDuplicateCacheSize(200);
    NimBLEDevice::init("");

    NimBLEScan *scan = NimBLEDevice::getScan();
    scan->setScanCallbacks(&bt_callbacks, false);
    scan->setActiveScan(true);
    scan->setInterval(100);
    scan->setWindow(99);
    scan->setMaxResults(0);

    if (!scan->start(0, false, false)) {
        set_status("Failed to start Bluetooth scan");
        stop_ble_scan();
        return;
    }

    app.ble_initialized = true;
    app.ble_scan_state = BleScanState::running;
    set_status(ble_mode_title(mode));
}

void finish_wifi_scan() {
    app.wifi_scan_state = WiFiScanState::idle;
}

void finish_ble_scan() {
    if (app.ble_scan_state != BleScanState::running) {
        return;
    }

    clear_results();
    add_result_header(ble_mode_title(app.ble_mode));
    add_result_row(ble_mode_hint(app.ble_mode));

    if (app.ble_entry_count == 0) {
        add_result_row("No BLE devices found yet");
        char line[96] = {};
        snprintf(line, sizeof(line), "%s active: 0 devices", ble_mode_title(app.ble_mode));
        set_status(line);
        return;
    }

    char line[160] = {};
    for (size_t i = 0; i < app.ble_entry_count; ++i) {
        const BleScanEntry &entry = app.ble_entries[i];
        snprintf(line, sizeof(line), "%02u  %4d dBm  %s", static_cast<unsigned>(i + 1), entry.rssi, entry.name.c_str());
        add_result_row(line);
        snprintf(line, sizeof(line), "    %s", entry.mac.c_str());
        add_result_row(line);
    }

    snprintf(line, sizeof(line), "%s active: %u devices", ble_mode_title(app.ble_mode), static_cast<unsigned>(app.ble_entry_count));
    set_status(line);
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.ble_scan_state == BleScanState::running) {
        stop_ble_scan();
        return;
    }

    if (app.view == AppView::bluetooth_menu || app.view == AppView::bluetooth_results) {
        show_main_menu();
        return;
    }

    app.active = false;
    if (app.prev_screen) {
        lv_scr_load(app.prev_screen);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void wifi_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_scan();
}

void bluetooth_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    show_bluetooth_menu();
}

void bt_all_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan(BleScanMode::all);
}

void bt_airtag_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan(BleScanMode::airtag);
}

void bt_flipper_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan(BleScanMode::flipper);
}

void bt_meta_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan(BleScanMode::meta);
}

void ensure_initialized() {
    if (app.initialized) {
        return;
    }

    marauder_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_scan_button, wifi_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bluetooth_button, bluetooth_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_all_button, bt_all_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_airtag_button, bt_airtag_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_flipper_button, bt_flipper_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_meta_button, bt_meta_button_event, LV_EVENT_CLICKED, nullptr);
    app.initialized = true;
    show_main_menu();
}

void MarauderBtScanAllCallbacks::onResult(const NimBLEAdvertisedDevice *advertised_device) {
    if (!advertised_device) {
        return;
    }

    upsert_ble_entry(*advertised_device);

    Serial.print(advertised_device->getRSSI());
    Serial.print(' ');
    Serial.print("Device: ");
    if (advertised_device->getName().length()) {
        Serial.println(advertised_device->getName().c_str());
        return;
    }

    Serial.println(advertised_device->getAddress().toString().c_str());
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
    app.prev_screen = lv_scr_act();
    show_main_menu();
    lv_scr_load(app.ui.screen);
}

extern "C" bool marauder_app_is_active() {
    return app.active;
}
