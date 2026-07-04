#pragma once

#include <Arduino.h>

#define WIFI_CONFIG_CHAR_UUID "4FAFC006-1DD4-4BB0-8F92-76857221A8C0"
#define FILE_CTRL_CHAR_UUID   "4FAFC007-1DD4-4BB0-8F92-76857221A8C0"
#define FILE_DATA_CHAR_UUID   "4FAFC008-1DD4-4BB0-8F92-76857221A8C0"

extern char ble_wifi_ssid[64];
extern char ble_wifi_password[64];
extern volatile bool ble_wifi_credentials_received;

void ble_host_init();
void ble_host_tick();
bool ble_host_is_connected();
bool ble_host_is_advertising();
bool ble_host_is_pairing_pending();
bool ble_host_needs_bt_wakeup();
void set_ble_on(bool on);
void ble_host_shutdown();
void ble_host_restart();

void ble_host_send_command(const char* cmd);
void ble_host_send_marauder_response(const char* data);
void ble_host_send_file_ctrl(const char* response);
void ble_host_send_file_data(const uint8_t* data, size_t len);
bool ble_host_file_busy();
