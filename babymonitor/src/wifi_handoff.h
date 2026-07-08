#pragma once

#include <Arduino.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BABYMONITOR_WIFI_OK = 0,
    BABYMONITOR_WIFI_NO_CREDENTIALS = 1,
    BABYMONITOR_WIFI_CONNECT_FAILED = 2,
} babymonitor_wifi_result_t;

babymonitor_wifi_result_t babymonitor_wifi_handoff_begin();
void babymonitor_wifi_handoff_end();
bool babymonitor_wifi_is_connected();
bool babymonitor_wifi_has_credentials();
const char *babymonitor_wifi_local_ip();

#ifdef __cplusplus
}
#endif
