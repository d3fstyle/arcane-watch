#include "marauder_ui.h"

#include <string.h>

namespace {

constexpr lv_coord_t kScreenWidth = 410;
constexpr lv_coord_t kScreenHeight = 502;
// The display has a ~60px corner radius; keep content within these insets.
constexpr lv_coord_t kTopSafeInset = 56;
constexpr lv_coord_t kBottomSafeInset = 56;

lv_obj_t *create_action_button(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, const char *text, lv_obj_t **label_out) {
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, 150, 54);
    lv_obj_set_style_radius(button, 14, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(button, lv_color_hex(MARAUDER_COLOR_BTN), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(button, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(button, 2, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_shadow_width(button, 0, LV_PART_MAIN | LV_STATE_DEFAULT);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text_static(label, text);
    lv_obj_set_style_text_color(label, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_center(label);

    if (label_out) {
        *label_out = label;
    }

    return button;
}

} // namespace

void marauder_ui_create(MarauderUiRefs *ui) {
    if (!ui) {
        return;
    }

    memset(ui, 0, sizeof(*ui));

    lv_obj_t *screen = lv_obj_create(nullptr);
    ui->screen = screen;
    lv_obj_set_size(screen, kScreenWidth, kScreenHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(MARAUDER_COLOR_BG), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(screen, 0, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);

    ui->title_label = lv_label_create(screen);
    lv_label_set_text_static(ui->title_label, "Marauder");
    lv_obj_set_pos(ui->title_label, 24, kTopSafeInset);
    lv_obj_set_style_text_color(ui->title_label, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_font(ui->title_label, LV_FONT_DEFAULT, LV_PART_MAIN | LV_STATE_DEFAULT);

    ui->status_label = lv_label_create(screen);
    lv_obj_set_pos(ui->status_label, 24, kTopSafeInset + 38);
    lv_obj_set_size(ui->status_label, 362, 44);
    lv_label_set_long_mode(ui->status_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_color(ui->status_label, lv_color_hex(MARAUDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text_static(ui->status_label, "Ready");

    // kTopSafeInset(56) + title(28) + status(44) + gap(8) = 136 for first action row
    constexpr lv_coord_t kActionRow1 = kTopSafeInset + 80;
    constexpr lv_coord_t kActionRow2 = kActionRow1 + 62;
    constexpr lv_coord_t kBackButtonY = kScreenHeight - kBottomSafeInset - 48;
    constexpr lv_coord_t kResultsListY = kActionRow1 + 62;
    constexpr lv_coord_t kResultsListH = kBackButtonY - kResultsListY - 10;

    ui->wifi_scan_button = create_action_button(screen, 24, kActionRow1, "WiFi Scan", &ui->wifi_scan_label);
    ui->bluetooth_button = create_action_button(screen, 186, kActionRow1, "Bluetooth", &ui->bluetooth_label);
    ui->back_button = create_action_button(screen, 24, kBackButtonY, "Back", &ui->back_label);
    lv_obj_set_size(ui->back_button, 120, 48);

    constexpr lv_coord_t kActionRow3 = kActionRow2 + 62;
    constexpr lv_coord_t kActionRow4 = kActionRow3 + 62;

    ui->bt_all_button = create_action_button(screen, 24, kActionRow1, "BT All", &ui->bt_all_label);
    ui->bt_airtag_button = create_action_button(screen, 186, kActionRow1, "AirTag", &ui->bt_airtag_label);
    ui->bt_flipper_button = create_action_button(screen, 24, kActionRow2, "Flipper", &ui->bt_flipper_label);
    ui->bt_meta_button = create_action_button(screen, 186, kActionRow2, "Meta", &ui->bt_meta_label);
    ui->bt_skimmer_button = create_action_button(screen, 24, kActionRow3, "Skimmer", &ui->bt_skimmer_label);
    ui->bt_attacks_button = create_action_button(screen, 186, kActionRow3, "Attacks >", &ui->bt_attacks_label);

    // Attack submenu buttons (shown instead of scan buttons)
    ui->bt_sour_apple_button = create_action_button(screen, 24, kActionRow1, "Sour Apple", &ui->bt_sour_apple_label);
    ui->bt_apple_juice_button = create_action_button(screen, 186, kActionRow1, "Apple Juice", &ui->bt_apple_juice_label);
    ui->bt_swiftpair_button = create_action_button(screen, 24, kActionRow2, "SwiftPair", &ui->bt_swiftpair_label);
    ui->bt_samsung_button = create_action_button(screen, 186, kActionRow2, "Samsung", &ui->bt_samsung_label);
    ui->bt_google_button = create_action_button(screen, 24, kActionRow3, "Google", &ui->bt_google_label);
    ui->bt_flipper_spam_button = create_action_button(screen, 186, kActionRow3, "Flipper Spam", &ui->bt_flipper_spam_label);
    ui->bt_spam_all_button = create_action_button(screen, 24, kActionRow4, "Spam All", &ui->bt_spam_all_label);
    ui->bt_airtag_spoof_button = create_action_button(screen, 186, kActionRow4, "AirTag Spoof", &ui->bt_airtag_spoof_label);

    // Color attack buttons with a red tint to visually distinguish from scan tools
    const lv_color_t kAttackColor = lv_color_hex(0xe05050);
    lv_obj_t *attack_buttons[] = {
        ui->bt_sour_apple_button, ui->bt_apple_juice_button,
        ui->bt_swiftpair_button,  ui->bt_samsung_button,
        ui->bt_google_button,     ui->bt_flipper_spam_button,
        ui->bt_spam_all_button,   ui->bt_airtag_spoof_button,
    };
    lv_obj_t *attack_labels[] = {
        ui->bt_sour_apple_label, ui->bt_apple_juice_label,
        ui->bt_swiftpair_label,  ui->bt_samsung_label,
        ui->bt_google_label,     ui->bt_flipper_spam_label,
        ui->bt_spam_all_label,   ui->bt_airtag_spoof_label,
    };
    for (size_t i = 0; i < 8; ++i) {
        lv_obj_set_style_border_color(attack_buttons[i], kAttackColor, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(attack_labels[i], kAttackColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    lv_obj_add_flag(ui->bt_all_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_airtag_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_flipper_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_meta_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_skimmer_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_attacks_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_sour_apple_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_apple_juice_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_swiftpair_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_samsung_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_google_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_flipper_spam_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_spam_all_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->bt_airtag_spoof_button, LV_OBJ_FLAG_HIDDEN);

    // -----------------------------------------------------------------------
    // WiFi scan submenu buttons
    // -----------------------------------------------------------------------
    ui->wifi_ap_scan_button       = create_action_button(screen, 24,  kActionRow1, "AP Scan",     &ui->wifi_ap_scan_label);
    ui->wifi_station_button       = create_action_button(screen, 186, kActionRow1, "Station",     &ui->wifi_station_label);
    ui->wifi_probe_button         = create_action_button(screen, 24,  kActionRow2, "Probe Sniff", &ui->wifi_probe_label);
    ui->wifi_deauth_sniff_button  = create_action_button(screen, 186, kActionRow2, "Deauth Sniff",&ui->wifi_deauth_sniff_label);
    ui->wifi_chan_analyzer_button  = create_action_button(screen, 24,  kActionRow3, "Chan Scan",   &ui->wifi_chan_analyzer_label);
    ui->wifi_scans_attacks_button = create_action_button(screen, 186, kActionRow3, "Attacks >",   &ui->wifi_scans_attacks_label);

    // WiFi attack submenu buttons (red tint)
    const lv_color_t kWifiAttackColor = lv_color_hex(0xe05050);
    ui->wifi_beacon_spam_button   = create_action_button(screen, 24,  kActionRow1, "Beacon Spam", &ui->wifi_beacon_spam_label);
    ui->wifi_deauth_attack_button = create_action_button(screen, 186, kActionRow1, "Deauth",      &ui->wifi_deauth_attack_label);
    ui->wifi_auth_flood_button    = create_action_button(screen, 24,  kActionRow2, "Auth Flood",  &ui->wifi_auth_flood_label);
    ui->wifi_csa_button           = create_action_button(screen, 186, kActionRow2, "CSA",         &ui->wifi_csa_label);

    lv_obj_t *wifi_atk_buttons[] = {
        ui->wifi_beacon_spam_button, ui->wifi_deauth_attack_button,
        ui->wifi_auth_flood_button,  ui->wifi_csa_button,
    };
    lv_obj_t *wifi_atk_labels[] = {
        ui->wifi_beacon_spam_label, ui->wifi_deauth_attack_label,
        ui->wifi_auth_flood_label,  ui->wifi_csa_label,
    };
    for (size_t i = 0; i < 4; ++i) {
        lv_obj_set_style_border_color(wifi_atk_buttons[i], kWifiAttackColor, LV_PART_MAIN | LV_STATE_DEFAULT);
        lv_obj_set_style_text_color(wifi_atk_labels[i],   kWifiAttackColor, LV_PART_MAIN | LV_STATE_DEFAULT);
    }

    // Hide all WiFi buttons initially
    lv_obj_add_flag(ui->wifi_ap_scan_button,       LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_station_button,       LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_probe_button,         LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_deauth_sniff_button,  LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_chan_analyzer_button,  LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_scans_attacks_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_beacon_spam_button,   LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_deauth_attack_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_auth_flood_button,    LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(ui->wifi_csa_button,           LV_OBJ_FLAG_HIDDEN);

    // Stop button: shown during wifi results to pause live updates so the user
    // can scroll without the list being rebuilt underneath them.
    ui->wifi_stop_button = create_action_button(screen, 160, kBackButtonY, "Stop Scan", &ui->wifi_stop_label);
    lv_obj_set_size(ui->wifi_stop_button, 226, 48);
    lv_obj_set_style_border_color(ui->wifi_stop_button, lv_color_hex(0xe05050), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(ui->wifi_stop_label, lv_color_hex(0xe05050), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui->wifi_stop_button, LV_OBJ_FLAG_HIDDEN);

    // BLE stop button — same style, hidden initially
    ui->ble_stop_button = create_action_button(screen, 160, kBackButtonY, "Stop", &ui->ble_stop_label);
    lv_obj_set_size(ui->ble_stop_button, 226, 48);
    lv_obj_set_style_border_color(ui->ble_stop_button, lv_color_hex(0xe05050), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_text_color(ui->ble_stop_label, lv_color_hex(0xe05050), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_add_flag(ui->ble_stop_button, LV_OBJ_FLAG_HIDDEN);

    ui->results_list = lv_list_create(screen);
    lv_obj_set_pos(ui->results_list, 24, kResultsListY);
    lv_obj_set_size(ui->results_list, 362, kResultsListH);
    lv_obj_set_style_radius(ui->results_list, 16, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_color(ui->results_list, lv_color_hex(MARAUDER_COLOR_SURFACE), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_bg_opa(ui->results_list, LV_OPA_COVER, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_color(ui->results_list, lv_color_hex(MARAUDER_COLOR_BORDER), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_border_width(ui->results_list, 1, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_row(ui->results_list, 8, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_style_pad_all(ui->results_list, 10, LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_set_scrollbar_mode(ui->results_list, LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_scroll_dir(ui->results_list, LV_DIR_VER);
    // Prevent the list from stealing input focus — keeps the Back button always
    // responsive even after the user scrolls or taps inside the results list.
    lv_obj_clear_flag(ui->results_list, LV_OBJ_FLAG_CLICK_FOCUSABLE);

    lv_obj_t *placeholder = lv_list_add_text(ui->results_list, "Tools");
    lv_obj_set_style_text_color(placeholder, lv_color_hex(MARAUDER_COLOR_ACCENT), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_obj_t *hint = lv_list_add_text(ui->results_list, "Press Bluetooth to run Marauder BT_SCAN_ALL");
    lv_obj_set_style_text_color(hint, lv_color_hex(MARAUDER_COLOR_TEXT_SECONDARY), LV_PART_MAIN | LV_STATE_DEFAULT);
}
