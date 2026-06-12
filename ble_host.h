#pragma once

#include <Arduino.h>

void ble_host_init();
void ble_host_tick();
bool ble_host_is_connected();
bool ble_host_is_advertising();
void set_ble_on(bool on);

void ble_host_send_command(const char* cmd);
void ble_host_send_marauder_response(const char* data);
