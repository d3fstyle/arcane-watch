#pragma once

#include <Arduino.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool active;
    char mode[8];
    char video_path[32];
    char phone_ip[16];
    uint16_t port;
} babymonitor_session_info_t;

bool babymonitor_http_fetch_session(const char *host, uint16_t port, babymonitor_session_info_t *out);
bool babymonitor_http_post_stop(const char *host, uint16_t port);

#ifdef __cplusplus
}
#endif
