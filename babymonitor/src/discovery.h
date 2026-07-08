#pragma once

#include <Arduino.h>

#ifdef __cplusplus
extern "C" {
#endif

void babymonitor_discovery_start();
void babymonitor_discovery_stop();
bool babymonitor_discovery_poll_phone_ip(char *out_ip, size_t out_len, uint16_t *out_port);

#ifdef __cplusplus
}
#endif
