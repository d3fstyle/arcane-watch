#pragma once

#include <lvgl.h>

// ---------------------------------------------------------------------------
// Marauder UI color palette
// ---------------------------------------------------------------------------
#define MARAUDER_COLOR_BG             0x06080d  // Screen background (deep near-black)
#define MARAUDER_COLOR_SURFACE        0x0f141c  // List / panel background
#define MARAUDER_COLOR_BTN            0x1b2430  // Button background
#define MARAUDER_COLOR_BORDER         0x27303d  // List border
#define MARAUDER_COLOR_TEXT_SECONDARY 0xc7d1db  // Hint / body text
#define MARAUDER_COLOR_ACCENT         0xf6a210  // Primary accent (amber)

struct MarauderUiRefs {
    lv_obj_t *screen;
    lv_obj_t *title_label;
    lv_obj_t *status_label;
    lv_obj_t *results_list;
    lv_obj_t *wifi_scan_button;
    lv_obj_t *wifi_scan_label;
    lv_obj_t *bluetooth_button;
    lv_obj_t *bluetooth_label;
    lv_obj_t *back_button;
    lv_obj_t *back_label;
    lv_obj_t *bt_all_button;
    lv_obj_t *bt_all_label;
    lv_obj_t *bt_airtag_button;
    lv_obj_t *bt_airtag_label;
    lv_obj_t *bt_flipper_button;
    lv_obj_t *bt_flipper_label;
    lv_obj_t *bt_meta_button;
    lv_obj_t *bt_meta_label;
    lv_obj_t *bt_skimmer_button;
    lv_obj_t *bt_skimmer_label;
    lv_obj_t *bt_attacks_button;
    lv_obj_t *bt_attacks_label;
    // Attack submenu
    lv_obj_t *bt_sour_apple_button;
    lv_obj_t *bt_sour_apple_label;
    lv_obj_t *bt_apple_juice_button;
    lv_obj_t *bt_apple_juice_label;
    lv_obj_t *bt_swiftpair_button;
    lv_obj_t *bt_swiftpair_label;
    lv_obj_t *bt_samsung_button;
    lv_obj_t *bt_samsung_label;
    lv_obj_t *bt_google_button;
    lv_obj_t *bt_google_label;
    lv_obj_t *bt_flipper_spam_button;
    lv_obj_t *bt_flipper_spam_label;
    lv_obj_t *bt_spam_all_button;
    lv_obj_t *bt_spam_all_label;
    lv_obj_t *bt_airtag_spoof_button;
    lv_obj_t *bt_airtag_spoof_label;
    // WiFi scan submenu
    lv_obj_t *wifi_ap_scan_button;
    lv_obj_t *wifi_ap_scan_label;
    lv_obj_t *wifi_station_button;
    lv_obj_t *wifi_station_label;
    lv_obj_t *wifi_probe_button;
    lv_obj_t *wifi_probe_label;
    lv_obj_t *wifi_deauth_sniff_button;
    lv_obj_t *wifi_deauth_sniff_label;
    lv_obj_t *wifi_chan_analyzer_button;
    lv_obj_t *wifi_chan_analyzer_label;
    lv_obj_t *wifi_scans_attacks_button;
    lv_obj_t *wifi_scans_attacks_label;
    // WiFi attack submenu
    lv_obj_t *wifi_beacon_spam_button;
    lv_obj_t *wifi_beacon_spam_label;
    lv_obj_t *wifi_deauth_attack_button;
    lv_obj_t *wifi_deauth_attack_label;
    lv_obj_t *wifi_auth_flood_button;
    lv_obj_t *wifi_auth_flood_label;
    lv_obj_t *wifi_csa_button;
    lv_obj_t *wifi_csa_label;
    // Stop button shown during wifi_results to freeze live updates for scrolling
    lv_obj_t *wifi_stop_button;
    lv_obj_t *wifi_stop_label;
    // Stop button shown during bluetooth_results to freeze BLE scan/attack
    lv_obj_t *ble_stop_button;
    lv_obj_t *ble_stop_label;
};

void marauder_ui_create(MarauderUiRefs *ui);
