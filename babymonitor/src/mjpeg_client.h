#pragma once

#include <Arduino.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*babymonitor_frame_cb_t)(const uint8_t *jpeg, size_t len, void *user);

bool babymonitor_mjpeg_client_start(const char *host, uint16_t port, const char *path, babymonitor_frame_cb_t cb, void *user);
void babymonitor_mjpeg_client_stop();
bool babymonitor_mjpeg_client_running();

#ifdef __cplusplus
}
#endif
