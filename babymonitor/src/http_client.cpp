#include "http_client.h"

#include <HTTPClient.h>
#include <WiFiClient.h>
#include <cstring>

namespace {

bool extract_json_bool(const char *json, const char *key, bool default_value) {
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "\"%s\":", key);
    const char *pos = strstr(json, pattern);
    if (!pos) {
        return default_value;
    }
    pos += strlen(pattern);
    while (*pos == ' ') {
        ++pos;
    }
    if (strncmp(pos, "true", 4) == 0) {
        return true;
    }
    if (strncmp(pos, "false", 5) == 0) {
        return false;
    }
    return default_value;
}

bool extract_json_string(const char *json, const char *key, char *out, size_t out_len) {
    char pattern[32];
    snprintf(pattern, sizeof(pattern), "\"%s\":\"", key);
    const char *start = strstr(json, pattern);
    if (!start) {
        return false;
    }
    start += strlen(pattern);
    const char *end = strchr(start, '"');
    if (!end) {
        return false;
    }
    size_t len = static_cast<size_t>(end - start);
    if (len >= out_len) {
        len = out_len - 1;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    return true;
}

} // namespace

bool babymonitor_http_fetch_session(const char *host, uint16_t port, babymonitor_session_info_t *out) {
    if (!host || !out) {
        return false;
    }

    char url[96];
    snprintf(url, sizeof(url), "http://%s:%u/api/session", host, port);

    HTTPClient http;
    http.setTimeout(3000);
    if (!http.begin(url)) {
        return false;
    }

    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        return false;
    }

    const String payload = http.getString();
    http.end();

    memset(out, 0, sizeof(*out));
    out->active = extract_json_bool(payload.c_str(), "active", false);
    extract_json_string(payload.c_str(), "mode", out->mode, sizeof(out->mode));
    extract_json_string(payload.c_str(), "video_url", out->video_path, sizeof(out->video_path));
    // Do not trust phone-reported IP: use the host we successfully reached.
    out->port = port;
    if (out->video_path[0] == '\0') {
        strncpy(out->video_path, "/video", sizeof(out->video_path) - 1);
    }
    strncpy(out->phone_ip, host, sizeof(out->phone_ip) - 1);
    return true;
}

bool babymonitor_http_post_stop(const char *host, uint16_t port) {
    if (!host) {
        return false;
    }

    char url[96];
    snprintf(url, sizeof(url), "http://%s:%u/api/session/stop", host, port);

    HTTPClient http;
    http.setTimeout(3000);
    if (!http.begin(url)) {
        return false;
    }
    http.addHeader("Content-Type", "application/json");
    const int code = http.POST("{}");
    http.end();
    return code == HTTP_CODE_OK || code == 200;
}
