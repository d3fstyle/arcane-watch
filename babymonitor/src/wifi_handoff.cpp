#include "wifi_handoff.h"

#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>

#include "../../ble_host.h"
#include "../../pin_config.h"

namespace {

constexpr char kSdConfigPath[] = "/babymonitor/config.cfg";

SPIClass sd_spi(HSPI);
bool sd_ready = false;
bool ble_was_active = false;
bool ble_was_shutdown = false;
bool handoff_active = false;
char local_ip[16] = {};

bool init_sd_card() {
    if (sd_ready) {
        return true;
    }
    sd_spi.begin(SDMMC_CLK, SDMMC_DATA, SDMMC_CMD, SDMMC_CS);
    if (!SD.begin(SDMMC_CS, sd_spi, 25000000)) {
        return false;
    }
    sd_ready = true;
    return true;
}

void trim_inplace(char *text) {
    if (!text) {
        return;
    }
    char *start = text;
    while (*start == ' ' || *start == '\t' || *start == '\r' || *start == '\n') {
        ++start;
    }
    size_t len = strlen(start);
    while (len > 0) {
        const char c = start[len - 1];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') {
            break;
        }
        start[len - 1] = '\0';
        --len;
    }
    if (start != text) {
        memmove(text, start, len + 1);
    }
}

bool parse_key_value_line(const char *line, const char *key, char *out, size_t out_len) {
    const size_t key_len = strlen(key);
    if (strncmp(line, key, key_len) != 0) {
        return false;
    }
    if (line[key_len] != '=' && line[key_len] != ':') {
        return false;
    }
    const char *value = line + key_len + 1;
    while (*value == ' ') {
        ++value;
    }
    strncpy(out, value, out_len - 1);
    out[out_len - 1] = '\0';
    trim_inplace(out);
    return out[0] != '\0';
}

bool load_wifi_credentials_from_sd(char *ssid, size_t ssid_len, char *password, size_t pass_len) {
    if (!init_sd_card() || !SD.exists(kSdConfigPath)) {
        return false;
    }

    File file = SD.open(kSdConfigPath, FILE_READ);
    if (!file) {
        return false;
    }

    char line1[128] = {};
    char line2[128] = {};
    bool got_line1 = false;
    bool got_line2 = false;

    while (file.available()) {
        char line[128] = {};
        const int read_len = file.readBytesUntil('\n', line, sizeof(line) - 1);
        if (read_len <= 0) {
            continue;
        }
        line[read_len] = '\0';
        trim_inplace(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }

        if (parse_key_value_line(line, "ssid", ssid, ssid_len)) {
            continue;
        }
        if (parse_key_value_line(line, "password", password, pass_len)) {
            continue;
        }

        if (!got_line1) {
            strncpy(line1, line, sizeof(line1) - 1);
            got_line1 = true;
        } else if (!got_line2) {
            strncpy(line2, line, sizeof(line2) - 1);
            got_line2 = true;
        }
    }
    file.close();

    if (ssid[0] != '\0') {
        return true;
    }
    if (!got_line1) {
        return false;
    }

    strncpy(ssid, line1, ssid_len - 1);
    ssid[ssid_len - 1] = '\0';
    if (got_line2) {
        strncpy(password, line2, pass_len - 1);
        password[pass_len - 1] = '\0';
    } else {
        password[0] = '\0';
    }
    return ssid[0] != '\0';
}

bool load_wifi_credentials_from_nvs(char *ssid, size_t ssid_len, char *password, size_t pass_len) {
    Preferences prefs;
    if (!prefs.begin("wifi", true)) {
        return false;
    }
    String saved_ssid = prefs.getString("ssid", "");
    String saved_pass = prefs.getString("password", "");
    prefs.end();
    if (saved_ssid.length() == 0) {
        return false;
    }
    strncpy(ssid, saved_ssid.c_str(), ssid_len - 1);
    ssid[ssid_len - 1] = '\0';
    strncpy(password, saved_pass.c_str(), pass_len - 1);
    password[pass_len - 1] = '\0';
    return true;
}

bool load_wifi_credentials(char *ssid, size_t ssid_len, char *password, size_t pass_len) {
    ssid[0] = '\0';
    password[0] = '\0';

    if (load_wifi_credentials_from_sd(ssid, ssid_len, password, pass_len)) {
        Serial.printf("[BabyMonitor] WiFi credentials from SD (%s)\n", kSdConfigPath);
        return true;
    }
    if (load_wifi_credentials_from_nvs(ssid, ssid_len, password, pass_len)) {
        Serial.println("[BabyMonitor] WiFi credentials from NVS");
        return true;
    }
    return false;
}

const char *auth_mode_name(wifi_auth_mode_t mode) {
    switch (mode) {
        case WIFI_AUTH_OPEN: return "OPEN";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA_PSK";
        case WIFI_AUTH_WPA2_PSK: return "WPA2_PSK";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA_WPA2_PSK";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2_ENT";
        case WIFI_AUTH_WPA3_PSK: return "WPA3_PSK";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2_WPA3_PSK";
        default: return "?";
    }
}

void scan_for_ssid(const char *ssid) {
    Serial.printf("[BabyMonitor] Scanning for '%s'...\n", ssid);
    const int found = WiFi.scanNetworks(false, true);
    if (found <= 0) {
        Serial.println("[BabyMonitor] Scan found no networks");
        WiFi.scanDelete();
        return;
    }
    bool matched = false;
    for (int i = 0; i < found; ++i) {
        if (WiFi.SSID(i) == ssid) {
            Serial.printf("[BabyMonitor] Target visible: RSSI=%d, ch=%d, auth=%s\n",
                          WiFi.RSSI(i), WiFi.channel(i), auth_mode_name(WiFi.encryptionType(i)));
            matched = true;
        }
    }
    if (!matched) {
        Serial.printf("[BabyMonitor] Target '%s' NOT in scan (%d nets). Check band/SSID.\n", ssid, found);
    }
    WiFi.scanDelete();
}

bool wait_for_connection(uint32_t timeout_ms) {
    const uint32_t start = millis();
    uint32_t last_log = 0;
    wl_status_t status = WiFi.status();
    while (status != WL_CONNECTED && millis() - start < timeout_ms) {
        delay(100);
        status = WiFi.status();
        if (millis() - last_log >= 1000) {
            last_log = millis();
            Serial.printf("[BabyMonitor] ...status=%d\n", static_cast<int>(status));
        }
        if (status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) {
            break;
        }
    }
    return status == WL_CONNECTED;
}

bool connect_wifi(const char *ssid, const char *password) {
    // Reuse an existing link if the main firmware already connected us to the
    // target network (NTP keep-alive).
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == ssid) {
        strncpy(local_ip, WiFi.localIP().toString().c_str(), sizeof(local_ip) - 1);
        local_ip[sizeof(local_ip) - 1] = '\0';
        handoff_active = true;
        Serial.printf("[BabyMonitor] Reusing existing WiFi (%s), IP=%s\n", ssid, local_ip);
        return true;
    }

    // The main firmware may hold a connection to a different SSID alive, or be
    // mid-connect ("sta is connecting, cannot set config"). Clear that state
    // WITHOUT toggling the radio off — the proven NTP path uses a plain
    // WIFI_STA + begin(), and a full WIFI_OFF right after NimBLE deinit can
    // leave the modem wedged on the ESP32-S3.
    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    if (WiFi.status() != WL_IDLE_STATUS && WiFi.status() != WL_DISCONNECTED) {
        WiFi.disconnect(false, true);  // keep radio on, erase old AP config
        delay(300);
    }
    delay(100);

    Serial.printf("[BabyMonitor] SSID='%s' (len=%u), password len=%u\n",
                  ssid, static_cast<unsigned>(strlen(ssid)), static_cast<unsigned>(strlen(password)));
    scan_for_ssid(ssid);

    for (int attempt = 1; attempt <= 3; ++attempt) {
        Serial.printf("[BabyMonitor] Connect attempt %d to SSID: %s\n", attempt, ssid);
        WiFi.begin(ssid, password);
        if (wait_for_connection(12000)) {
            strncpy(local_ip, WiFi.localIP().toString().c_str(), sizeof(local_ip) - 1);
            local_ip[sizeof(local_ip) - 1] = '\0';
            handoff_active = true;
            Serial.printf("[BabyMonitor] WiFi connected, IP=%s, RSSI=%d\n", local_ip, WiFi.RSSI());
            return true;
        }
        Serial.printf("[BabyMonitor] Attempt %d failed, status=%d\n", attempt, static_cast<int>(WiFi.status()));
        WiFi.disconnect(true, false);
        delay(500);
    }

    Serial.printf("[BabyMonitor] WiFi connect failed after retries, status=%d\n", static_cast<int>(WiFi.status()));
    return false;
}

void shutdown_ble_for_wifi() {
    if (ble_was_shutdown) {
        return;
    }
    ble_was_active = ble_host_is_advertising() || ble_host_is_connected();
    if (ble_was_active) {
        Serial.println("[BabyMonitor] Shutting down BLE before WiFi");
        ble_host_shutdown();
        set_ble_on(false);
    }
    ble_was_shutdown = true;
}

} // namespace

bool babymonitor_wifi_has_credentials() {
    char ssid[64] = {};
    char password[64] = {};
    return load_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password));
}

babymonitor_wifi_result_t babymonitor_wifi_handoff_begin() {
    if (handoff_active) {
        return babymonitor_wifi_is_connected() ? BABYMONITOR_WIFI_OK : BABYMONITOR_WIFI_CONNECT_FAILED;
    }

    char ssid[64] = {};
    char password[64] = {};
    if (!load_wifi_credentials(ssid, sizeof(ssid), password, sizeof(password))) {
        Serial.println("[BabyMonitor] No WiFi credentials (SD or NVS)");
        return BABYMONITOR_WIFI_NO_CREDENTIALS;
    }

    shutdown_ble_for_wifi();

    if (!connect_wifi(ssid, password)) {
        return BABYMONITOR_WIFI_CONNECT_FAILED;
    }

    return BABYMONITOR_WIFI_OK;
}

void babymonitor_wifi_handoff_end() {
    if (handoff_active) {
        WiFi.disconnect(true, true);
        WiFi.mode(WIFI_OFF);
        handoff_active = false;
        local_ip[0] = '\0';
        Serial.println("[BabyMonitor] WiFi disconnected");
    }

    if (ble_was_shutdown && ble_was_active) {
        Serial.println("[BabyMonitor] Restoring BLE");
        ble_host_restart();
    }

    ble_was_active = false;
    ble_was_shutdown = false;
}

bool babymonitor_wifi_is_connected() {
    return handoff_active && WiFi.status() == WL_CONNECTED;
}

const char *babymonitor_wifi_local_ip() {
    return local_ip;
}
