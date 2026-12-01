#include "ble_host.h"

#include <NimBLEDevice.h>
#include <Preferences.h>
#include <lvgl.h>
#include <string.h>
#include <SD.h>
#include <SPI.h>

#include "pin_config.h"
#include "ui/screens.h"

char ble_wifi_ssid[64] = {};
char ble_wifi_password[64] = {};
volatile bool ble_wifi_credentials_received = false;

static const char* kDeviceName = "ArcaneWatch";

static const char* kServiceUUID        = "4FAFC001-1DD4-4BB0-8F92-76857221A8C0";
static const char* kTimeSyncUUID       = "4FAFC002-1DD4-4BB0-8F92-76857221A8C0";
static const char* kWatchCommandUUID   = "4FAFC003-1DD4-4BB0-8F92-76857221A8C0";
static const char* kNotificationUUID   = "4FAFC004-1DD4-4BB0-8F92-76857221A8C0";
static const char* kMarauderBridgeUUID = "4FAFC005-1DD4-4BB0-8F92-76857221A8C0";
static const char* kWifiConfigUUID     = WIFI_CONFIG_CHAR_UUID;
static const char* kFileCtrlUUID       = FILE_CTRL_CHAR_UUID;
static const char* kFileDataUUID       = FILE_DATA_CHAR_UUID;

static const char* kPairedFilePath = "/bluetooth/paired_devices.cfg";
static constexpr size_t kMaxPaired = 16;
static constexpr uint32_t kAdvertisingTimeoutMs = 300000; // 5 min
// Connection interval units are 1.25 ms (160 = 200 ms, 320 = 400 ms).
// Higher latency lets the watch sleep through empty connection events.
static constexpr uint16_t kConnIntervalMin = 160;
static constexpr uint16_t kConnIntervalMax = 320;
static constexpr uint16_t kConnLatency = 15;
static constexpr uint16_t kConnTimeout = 700; // 7 s (> (1+latency)*maxInterval)
// Advertising interval units are 0.625 ms (800 = 500 ms, 1600 = 1000 ms).
static constexpr uint16_t kAdvIntervalMin = 800;
static constexpr uint16_t kAdvIntervalMax = 1600;

namespace {

// BLE state
bool s_ble_initialized = false;
bool s_advertising = false;
bool s_connected = false;
uint32_t s_advertising_start_ms = 0;

NimBLEServer*          s_server            = nullptr;
NimBLEService*         s_service           = nullptr;
NimBLECharacteristic*  s_time_sync_char    = nullptr;
NimBLECharacteristic*  s_watch_cmd_char    = nullptr;
NimBLECharacteristic*  s_notification_char = nullptr;
NimBLECharacteristic*  s_marauder_char     = nullptr;
NimBLECharacteristic*  s_wifi_config_char  = nullptr;
NimBLECharacteristic*  s_file_ctrl_char    = nullptr;
NimBLECharacteristic*  s_file_data_char    = nullptr;

// Paired devices list
size_t s_paired_count = 0;
char s_paired_list[kMaxPaired][18];

// Active, accepted connection
uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;

// Pending pairing / device-switch decision (awaiting user on the watch)
bool s_pairing_pending = false;
bool s_pairing_popup_shown = false;
bool s_pending_is_known = false;                          // pending MAC already in list?
char s_pending_pair_mac[18];
uint16_t s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;  // link awaiting decision
bool s_pending_popup_cancel = false;                      // pending link dropped, close popup
lv_obj_t* s_pairing_mbox = nullptr;

// Pending notification from phone
struct PendingNotification {
    char app[32];
    char title[64];
    char text[192];
    bool pending;
};
PendingNotification s_pending_notification = {};
static bool s_notification_ack_pending = false;
static void (*s_ui_wake_callback)(void) = nullptr;

static void request_ui_wake() {
    if (s_ui_wake_callback) {
        s_ui_wake_callback();
    }
}

// Pending marauder response
char s_pending_marauder_response[512];
bool s_marauder_response_pending = false;

// Pending file command (deferred from BLE callback to main loop)
struct PendingFileCmd {
    String action;
    String args;
    bool pending;
    bool cancelled;
};
PendingFileCmd s_pending_file_cmd = {};

// File transfer state
static File s_upload_file;
static bool s_upload_in_progress = false;
static constexpr size_t kFileChunkSize = 480;
static constexpr int kMaxListEntries = 50;
static constexpr size_t kMaxListResponseLen = 4096;

// Time sync result
bool s_time_sync_result_pending = false;
bool s_time_sync_ok = false;

// Saved state for shutdown/restart coordination with Marauder BLE
static bool s_host_was_advertising = false;

extern "C" void ble_set_time_from_epoch(time_t epoch);

static bool mac_normalize(const char* in, char out[18]) {
    if (!in) return false;
    size_t len = strlen(in);
    if (len != 17) return false;

    for (size_t i = 0; i < 17; i++) {
        char c = in[i];
        if (i % 3 == 2) {
            if (c != ':') return false;
            out[i] = ':';
        } else if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F')) {
            out[i] = c;
        } else if (c >= 'a' && c <= 'f') {
            out[i] = static_cast<char>(c - 'a' + 'A');
        } else {
            return false;
        }
    }
    out[17] = '\0';
    return true;
}

static void request_power_friendly_conn_params(uint16_t connHandle) {
    if (!s_server || connHandle == BLE_HS_CONN_HANDLE_NONE) return;
    s_server->updateConnParams(
        connHandle, kConnIntervalMin, kConnIntervalMax, kConnLatency, kConnTimeout);
}

// Keep the watch connectable while BLE is on so a second device can reach it,
// but suspend advertising while a pairing/switch decision is waiting on the user
// (prevents a third device from slipping in mid-decision).
static void refresh_advertising() {
    if (!s_server) return;
    NimBLEAdvertising* adv = s_server->getAdvertising();
    bool want = s_advertising && !s_pairing_pending;
    if (want && !adv->isAdvertising()) {
        adv->start();
    } else if (!want && adv->isAdvertising()) {
        adv->stop();
    }
}

void notify_marauder(const char* data) {
    if (!s_connected || !s_marauder_char) return;
    s_marauder_char->setValue(data);
    s_marauder_char->notify();
}

// --- Paired devices storage ---

static bool paired_sd_inited = false;
static SPIClass* paired_spi = nullptr;
static bool paired_dirty = false;

static void paired_sd_init() {
    if (paired_sd_inited) return;
    if (paired_spi == nullptr) {
        paired_spi = new SPIClass(HSPI);
        paired_spi->begin(SDMMC_CLK, SDMMC_DATA, SDMMC_CMD, SDMMC_CS);
    }
    if (!SD.begin(SDMMC_CS, *paired_spi, 25000000)) {
        Serial.println("[BLE] SD init failed");
        return;
    }
    paired_sd_inited = true;
}

static bool ensure_sd_for_files() {
    if (!paired_sd_inited) {
        paired_sd_init();
    }
    return paired_sd_inited;
}

static const char* sd_entry_basename(File& entry) {
    const char* name = entry.name();
    if (!name || !name[0]) return "";
    const char* slash = strrchr(name, '/');
    return slash ? slash + 1 : name;
}

static size_t ble_max_payload() {
    uint16_t mtu = NimBLEDevice::getMTU();
    if (mtu < 23) mtu = 23;
    size_t payload = mtu - 3;
    if (payload > kFileChunkSize) payload = kFileChunkSize;
    return payload;
}

void paired_load() {
    paired_sd_init();
    if (!paired_sd_inited) return;

    if (!SD.exists(kPairedFilePath)) {
        return;
    }

    File f = SD.open(kPairedFilePath, FILE_READ);
    if (!f) {
        return;
    }

    s_paired_count = 0;
    while (f.available() && s_paired_count < kMaxPaired) {
        String line = f.readStringUntil('\n');
        line.trim();
        char normalized[18];
        if (mac_normalize(line.c_str(), normalized)) {
            strncpy(s_paired_list[s_paired_count], normalized, 18);
            s_paired_list[s_paired_count][17] = '\0';
            s_paired_count++;
        }
    }
    f.close();
}

void paired_flush() {
    if (!paired_dirty) return;
    paired_dirty = false;

    paired_sd_init();
    if (!paired_sd_inited) return;

    SD.mkdir("/bluetooth");

    File f = SD.open(kPairedFilePath, FILE_WRITE);
    if (!f) {
        return;
    }

    for (size_t i = 0; i < s_paired_count; i++) {
        f.println(s_paired_list[i]);
    }
    f.close();
}

bool paired_is_known(const char* mac) {
    for (size_t i = 0; i < s_paired_count; i++) {
        if (strcmp(s_paired_list[i], mac) == 0) {
            return true;
        }
    }
    return false;
}

void paired_add(const char* mac) {
    char normalized[18];
    if (!mac_normalize(mac, normalized)) return;
    if (paired_is_known(normalized)) return;
    if (s_paired_count >= kMaxPaired) return;
    strncpy(s_paired_list[s_paired_count], normalized, 18);
    s_paired_list[s_paired_count][17] = '\0';
    s_paired_count++;
    paired_dirty = true;
}

// --- BLE callbacks ---

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
        std::string macStr = connInfo.getAddress().toString();
        char mac[18];
        if (!mac_normalize(macStr.c_str(), mac)) {
            Serial.printf("[BLE] Invalid central address: %s\n", macStr.c_str());
            pServer->disconnect(connInfo.getConnHandle());
            return;
        }

        uint16_t handle = connInfo.getConnHandle();
        request_power_friendly_conn_params(handle);

        Serial.printf("[BLE] Central connected: %s\n", mac);

        // A decision popup is already up for another device: refuse extras.
        if (s_pairing_pending) {
            Serial.println("[BLE] Decision already pending, rejecting extra device");
            pServer->disconnect(handle);
            return;
        }

        if (!s_connected) {
            if (paired_is_known(mac)) {
                // Known device and nothing else connected -> connect directly.
                s_conn_handle = handle;
                s_connected = true;
                Serial.println("[BLE] Device is paired, accepting connection");
            } else {
                // Brand-new device -> ask to pair.
                s_pending_conn_handle = handle;
                strncpy(s_pending_pair_mac, mac, 18);
                s_pending_pair_mac[17] = '\0';
                s_pending_is_known = false;
                s_pairing_pending = true;
                s_pairing_popup_shown = false;
                Serial.println("[BLE] Unknown device, showing pairing prompt");
            }
        } else {
            // Already connected to a device: a second one wants in -> ask.
            s_pending_conn_handle = handle;
            strncpy(s_pending_pair_mac, mac, 18);
            s_pending_pair_mac[17] = '\0';
            s_pending_is_known = paired_is_known(mac);
            s_pairing_pending = true;
            s_pairing_popup_shown = false;
            Serial.printf("[BLE] Busy with another device, prompting to %s\n",
                          s_pending_is_known ? "switch" : "connect+pair");
        }

        refresh_advertising();
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
        (void)pServer;
        uint16_t handle = connInfo.getConnHandle();
        Serial.printf("[BLE] Central disconnected (handle=%u), reason=%d\n", handle, reason);

        // The device awaiting a decision dropped before the user chose.
        if (s_pairing_pending && handle == s_pending_conn_handle) {
            s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_pairing_pending = false;
            s_pairing_popup_shown = false;
            s_pending_popup_cancel = true;  // let the main loop close the msgbox
            refresh_advertising();
            return;
        }

        // The active connection dropped.
        if (handle == s_conn_handle) {
            s_connected = false;
            s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            if (s_advertising && !s_pairing_pending) {
                s_advertising_start_ms = millis();
            }
            refresh_advertising();
        }
    }
};

class TimeSyncCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        NimBLEAttValue val = pChar->getValue();
        size_t len = val.length();
        if (len < 7) {
            s_time_sync_ok = false;
            s_time_sync_result_pending = true;
            return;
        }

        const uint8_t* data = val.data();
        uint16_t year   = ((uint16_t)data[0] << 8) | data[1];
        uint8_t  month  = data[2];
        uint8_t  day    = data[3];
        uint8_t  hour   = data[4];
        uint8_t  minute = data[5];
        uint8_t  second = data[6];

        if (year < 2024 || year >= 2100 || month < 1 || month > 12 ||
            day < 1 || day > 31 || hour > 23 || minute > 59 || second > 59) {
            s_time_sync_ok = false;
            s_time_sync_result_pending = true;
            return;
        }

        tm tm_val = {};
        tm_val.tm_year = year - 1900;
        tm_val.tm_mon  = month - 1;
        tm_val.tm_mday = day;
        tm_val.tm_hour = hour;
        tm_val.tm_min  = minute;
        tm_val.tm_sec  = second;
        tm_val.tm_isdst = 0;

        char tz_buf[64] = {};
        char* tz_prev = getenv("TZ");
        bool had_tz = (tz_prev != nullptr);
        if (had_tz) strncpy(tz_buf, tz_prev, sizeof(tz_buf) - 1);
        setenv("TZ", "UTC0", 1);
        tzset();
        time_t epoch = mktime(&tm_val);
        if (had_tz) setenv("TZ", tz_buf, 1);
        else unsetenv("TZ");
        tzset();

        if (epoch > 946684800) {
            ble_set_time_from_epoch(epoch);
            s_time_sync_ok = true;
        } else {
            s_time_sync_ok = false;
        }
        s_time_sync_result_pending = true;

        Serial.printf("[BLE] Time sync: %04d-%02u-%02u %02u:%02u:%02u (%s)\n",
                      year, month, day, hour, minute, second,
                      s_time_sync_ok ? "OK" : "FAIL");
    }
};

class NotificationCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        NimBLEAttValue val = pChar->getValue();
        if (val.length() == 0) return;

        Serial.printf("[BLE] Notification raw: %s\n", val.c_str());

        memset(&s_pending_notification, 0, sizeof(s_pending_notification));

        const char* s = val.c_str();
        const char* key;

        key = strstr(s, "\"app\":\"");
        if (key) {
            key += 7;
            const char* end = strchr(key, '"');
            if (end) {
                size_t len = end - key;
                if (len >= sizeof(s_pending_notification.app)) len = sizeof(s_pending_notification.app) - 1;
                memcpy(s_pending_notification.app, key, len);
                s_pending_notification.app[len] = '\0';
            }
        }

        key = strstr(s, "\"title\":\"");
        if (key) {
            key += 9;
            const char* end = strchr(key, '"');
            if (end) {
                size_t len = end - key;
                if (len >= sizeof(s_pending_notification.title)) len = sizeof(s_pending_notification.title) - 1;
                memcpy(s_pending_notification.title, key, len);
                s_pending_notification.title[len] = '\0';
            }
        }

        key = strstr(s, "\"text\":\"");
        if (key) {
            key += 8;
            const char* end = strchr(key, '"');
            if (end) {
                size_t len = end - key;
                if (len >= sizeof(s_pending_notification.text)) len = sizeof(s_pending_notification.text) - 1;
                memcpy(s_pending_notification.text, key, len);
                s_pending_notification.text[len] = '\0';
            }
        }

        s_pending_notification.pending = true;
        s_notification_ack_pending = true;
        Serial.printf("[BLE] Notification parsed — app='%s' title='%s' text='%s'\n",
                      s_pending_notification.app,
                      s_pending_notification.title,
                      s_pending_notification.text);
    }
};

class MarauderCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        NimBLEAttValue val = pChar->getValue();
        if (val.length() == 0) return;

        Serial.printf("[BLE] Marauder cmd: %s\n", val.c_str());

        char response[256];
        snprintf(response, sizeof(response), "MAR:RESULT:Received: %s", val.c_str());
        notify_marauder(response);
    }
};

class WiFiConfigCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        NimBLEAttValue val = pChar->getValue();
        if (val.length() == 0) return;

        Serial.printf("[BLE] WiFi config received: %s\n", val.c_str());

        const char* data = val.c_str();
        size_t len = val.length();

        // Find newline separating SSID and password
        const char* nl = (const char*)memchr(data, '\n', len);
        size_t ssid_len = nl ? (nl - data) : len;
        size_t pass_len = nl ? (len - (nl - data) - 1) : 0;

        if (ssid_len == 0 || ssid_len >= sizeof(ble_wifi_ssid)) {
            Serial.println("[BLE] WiFi config: invalid SSID");
            return;
        }

        memcpy(ble_wifi_ssid, data, ssid_len);
        ble_wifi_ssid[ssid_len] = '\0';

        if (pass_len >= sizeof(ble_wifi_password)) {
            pass_len = sizeof(ble_wifi_password) - 1;
        }
        if (nl && pass_len > 0) {
            memcpy(ble_wifi_password, nl + 1, pass_len);
        }
        ble_wifi_password[pass_len] = '\0';

        // Persist to NVS
        {
            Preferences prefs;
            prefs.begin("wifi", false);
            prefs.putString("ssid", ble_wifi_ssid);
            prefs.putString("password", ble_wifi_password);
            prefs.end();
        }

        ble_wifi_credentials_received = true;
        Serial.printf("[BLE] WiFi saved — SSID: '%s'  Password: '%s'\n",
                      ble_wifi_ssid, ble_wifi_password);
    }
};

// --- File transfer helpers ---

static void send_file_ctrl(const char* msg) {
    if (!s_file_ctrl_char || !s_server || s_server->getConnectedCount() == 0) return;
    s_file_ctrl_char->setValue(msg);
    s_file_ctrl_char->notify();
}

static void handle_file_list(const char* path) {
    if (!ensure_sd_for_files()) {
        send_file_ctrl("LIST:ERR:SD card not available");
        return;
    }

    File dir = SD.open(path);
    if (!dir || !dir.isDirectory()) {
        String err = "LIST:ERR:Cannot open ";
        err += path;
        send_file_ctrl(err.c_str());
        return;
    }

    const size_t maxPayload = ble_max_payload();
    String response = "LIST:OK:";
    int count = 0;
    bool first = true;

    File entry = dir.openNextFile();
    while (entry && count < kMaxListEntries) {
        String item = String(sd_entry_basename(entry)) + ":";
        item += String(entry.size()) + ":";
        item += entry.isDirectory() ? "D" : "F";
        size_t extra = first ? item.length() : item.length() + 1;
        if (response.length() + extra > maxPayload) {
            entry.close();
            break;
        }
        if (!first) response += "|";
        first = false;
        response += item;
        entry.close();
        entry = dir.openNextFile();
        count++;
    }
    dir.close();

    send_file_ctrl(response.c_str());
}

static void handle_file_read(const char* path) {
    if (!ensure_sd_for_files()) {
        send_file_ctrl("READ:ERR:SD card not available");
        return;
    }

    File f = SD.open(path, FILE_READ);
    if (!f) {
        String err = "READ:ERR:Cannot open ";
        err += path;
        send_file_ctrl(err.c_str());
        return;
    }

    size_t fileSize = f.size();
    char header[32];
    snprintf(header, sizeof(header), "READ:OK:%u", (unsigned)fileSize);
    send_file_ctrl(header);

    const size_t chunkSize = ble_max_payload();
    uint8_t* buf = (uint8_t*)malloc(chunkSize);
    if (!buf) {
        f.close();
        send_file_ctrl("READ:ERR:Out of memory");
        return;
    }

    size_t remaining = fileSize;
    while (remaining > 0) {
        size_t toRead = (remaining > chunkSize) ? chunkSize : remaining;
        size_t bytesRead = f.read(buf, toRead);
        if (bytesRead == 0) break;
        if (s_file_data_char && s_server && s_server->getConnectedCount() > 0) {
            s_file_data_char->setValue(buf, bytesRead);
            s_file_data_char->notify();
        }
        remaining -= bytesRead;
        delay(2);
    }
    f.close();
    free(buf);

    send_file_ctrl("READ:DONE");
}

static void handle_file_write(const char* path, size_t totalSize) {
    (void)totalSize;
    if (!ensure_sd_for_files()) {
        send_file_ctrl("WRITE:ERR:SD card not available");
        return;
    }

    if (s_upload_in_progress) {
        s_upload_file.close();
        s_upload_in_progress = false;
    }

    s_upload_file = SD.open(path, FILE_WRITE);
    if (!s_upload_file) {
        String err = "WRITE:ERR:Cannot create ";
        err += path;
        send_file_ctrl(err.c_str());
        return;
    }

    s_upload_in_progress = true;
    send_file_ctrl("WRITE:READY");
}

static void handle_file_done(const char* path) {
    (void)path;
    if (s_upload_in_progress) {
        s_upload_file.close();
        s_upload_in_progress = false;
    }
    send_file_ctrl("WRITE:DONE");
}

static void handle_file_delete(const char* path) {
    if (!ensure_sd_for_files()) {
        send_file_ctrl("DELETE:ERR:SD card not available");
        return;
    }

    bool ok = false;
    File f = SD.open(path);
    if (f) {
        ok = f.isDirectory() ? SD.rmdir(path) : SD.remove(path);
        f.close();
    }
    send_file_ctrl(ok ? "DELETE:OK" : "DELETE:ERR:Cannot delete");
}

static void handle_file_mkdir(const char* path) {
    if (!ensure_sd_for_files()) {
        send_file_ctrl("MKDIR:ERR:SD card not available");
        return;
    }

    bool ok = SD.mkdir(path);
    send_file_ctrl(ok ? "MKDIR:OK" : "MKDIR:ERR:Cannot create");
}

static void handle_file_exists(const char* path) {
    if (!ensure_sd_for_files()) {
        send_file_ctrl("EXISTS:ERR:SD card not available");
        return;
    }

    bool exists = SD.exists(path);
    send_file_ctrl(exists ? "EXISTS:OK:true" : "EXISTS:OK:false");
}

// --- File control callbacks ---

class FileControlCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        NimBLEAttValue val = pChar->getValue();
        if (val.length() == 0) return;

        String cmd = val.c_str();
        Serial.printf("[BLE] File cmd: %s\n", cmd.c_str());

        int colon = cmd.indexOf(':');
        if (colon < 0) return;

        String action = cmd.substring(0, colon);
        String args = cmd.substring(colon + 1);

        if (s_pending_file_cmd.pending && !s_pending_file_cmd.cancelled) {
            Serial.println("[BLE] File cmd dropped — previous still pending");
            return;
        }

        // DONE is fast and must execute inline (closes upload file handle)
        if (action == "DONE") {
            if (s_pairing_pending) {
                send_file_ctrl("ERR:Pairing required on watch");
                return;
            }
            handle_file_done(args.c_str());
            return;
        }

        s_pending_file_cmd.action = action;
        s_pending_file_cmd.args = args;
        s_pending_file_cmd.pending = true;
        s_pending_file_cmd.cancelled = false;
    }
};

class FileDataCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* pChar, NimBLEConnInfo& connInfo) override {
        if (!s_upload_in_progress || !s_upload_file) return;

        NimBLEAttValue val = pChar->getValue();
        size_t len = val.length();
        if (len == 0) return;

        s_upload_file.write(val.data(), len);
    }
};

} // namespace

// --- File transfer public helpers ---

void ble_host_send_file_ctrl(const char* response) {
    send_file_ctrl(response);
}

void ble_host_send_file_data(const uint8_t* data, size_t len) {
    if (!s_file_data_char || !s_server || s_server->getConnectedCount() == 0) return;
    s_file_data_char->setValue((uint8_t*)data, len);
    s_file_data_char->notify();
}

bool ble_host_file_busy() {
    return s_upload_in_progress;
}

void ble_host_init() {
    Serial.println("[BLE] Module ready (inactive until set_ble_on(true))");
}

void ensure_ble_initialized() {
    if (s_ble_initialized) return;

    paired_sd_init();

    NimBLEDevice::init(kDeviceName);
    NimBLEDevice::setMTU(517);
    NimBLEDevice::setPower(0, NimBLETxPowerType::All);
    if (!NimBLEDevice::setOwnAddrType(0)) {
        Serial.println("[BLE] WARNING: public address not available, using random");
    }

    s_server = NimBLEDevice::createServer();
    s_server->setCallbacks(new ServerCallbacks());

    s_service = s_server->createService(NimBLEUUID(kServiceUUID));

    s_time_sync_char = s_service->createCharacteristic(
        NimBLEUUID(kTimeSyncUUID),
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_time_sync_char->setCallbacks(new TimeSyncCallbacks());

    s_watch_cmd_char = s_service->createCharacteristic(
        NimBLEUUID(kWatchCommandUUID),
        NIMBLE_PROPERTY::NOTIFY
    );

    s_notification_char = s_service->createCharacteristic(
        NimBLEUUID(kNotificationUUID),
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_notification_char->setCallbacks(new NotificationCallbacks());

    s_marauder_char = s_service->createCharacteristic(
        NimBLEUUID(kMarauderBridgeUUID),
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_marauder_char->setCallbacks(new MarauderCallbacks());
    s_marauder_char->setValue("");

    s_wifi_config_char = s_service->createCharacteristic(
        NimBLEUUID(kWifiConfigUUID),
        NIMBLE_PROPERTY::WRITE
    );
    s_wifi_config_char->setCallbacks(new WiFiConfigCallbacks());

    s_file_ctrl_char = s_service->createCharacteristic(
        NimBLEUUID(kFileCtrlUUID),
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_file_ctrl_char->setCallbacks(new FileControlCallbacks());
    s_file_ctrl_char->setValue("");

    s_file_data_char = s_service->createCharacteristic(
        NimBLEUUID(kFileDataUUID),
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_file_data_char->setCallbacks(new FileDataCallbacks());
    s_file_data_char->setValue("");

    s_service->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(s_service->getUUID());
    adv->enableScanResponse(true);
    adv->setMinInterval(kAdvIntervalMin);
    adv->setMaxInterval(kAdvIntervalMax);
    adv->setName(kDeviceName);
    adv->setAppearance(64);  // Generic Watch

    s_ble_initialized = true;
    Serial.println("[BLE] Initialized");
}

void set_ble_on(bool on) {
    if (on) {
        if (s_advertising) {
            return;
        }

        if (!s_ble_initialized) {
            paired_load();
            ensure_ble_initialized();
        }

        NimBLEAddress addr = NimBLEDevice::getAddress();
        Serial.printf("[BLE] Our MAC: %s\n", addr.toString().c_str());

        if (!NimBLEDevice::startAdvertising()) {
            Serial.println("[BLE] ERROR: startAdvertising() failed!");
            s_advertising = false;
            return;
        }
        s_advertising = true;
        s_advertising_start_ms = millis();
        Serial.printf("[BLE] Advertising started — MAC: %s\n", addr.toString().c_str());
    } else {
        if (!s_advertising) {
            return;
        }

        if (s_server) {
            s_server->getAdvertising()->stop();
        }
        s_advertising = false;

        if (s_connected && s_server && s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            s_server->disconnect(s_conn_handle);
        }
        if (s_server && s_pending_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
            s_server->disconnect(s_pending_conn_handle);
        }
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        s_connected = false;
        s_pairing_pending = false;
        s_pairing_popup_shown = false;
        if (s_pairing_mbox) s_pending_popup_cancel = true;
        Serial.println("[BLE] Advertising stopped");
    }
}

void ble_host_shutdown() {
    s_host_was_advertising = s_advertising;

    if (!s_ble_initialized) {
        return;
    }

    if (s_server) {
        s_server->getAdvertising()->stop();
    }

    if (s_connected && s_server && s_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        s_server->disconnect(s_conn_handle);
    }
    if (s_server && s_pending_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
        s_server->disconnect(s_pending_conn_handle);
    }
    s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
    s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;

    s_advertising = false;
    s_connected = false;
    s_pairing_pending = false;
    s_pairing_popup_shown = false;
    if (s_pairing_mbox) s_pending_popup_cancel = true;
    s_time_sync_result_pending = false;
    s_marauder_response_pending = false;
    s_pending_notification.pending = false;
    s_notification_ack_pending = false;
    if (s_upload_in_progress) {
        s_upload_file.close();
        s_upload_in_progress = false;
    }

    s_server = nullptr;
    s_service = nullptr;
    s_time_sync_char = nullptr;
    s_watch_cmd_char = nullptr;
    s_notification_char = nullptr;
    s_marauder_char = nullptr;
    s_wifi_config_char = nullptr;
    s_file_ctrl_char = nullptr;
    s_file_data_char = nullptr;

    s_ble_initialized = false;

    NimBLEDevice::deinit();
    Serial.println("[BLE] Full shutdown — NimBLE deinitialized");
}

void ble_host_restart() {
    if (!s_host_was_advertising) {
        return;
    }
    s_host_was_advertising = false;
    set_ble_on(true);
    Serial.println("[BLE] Host restarted after Marauder BLE release");
}

void ble_host_tick() {
    // Flush paired devices list to SD (deferred from LVGL callbacks)
    paired_flush();

    // Auto-off: stop advertising after timeout if no connection
    if (s_advertising && !s_connected && !s_pairing_pending) {
        if (millis() - s_advertising_start_ms >= kAdvertisingTimeoutMs) {
            Serial.println("[BLE] Auto-off: no connection within 5 min");
            set_ble_on(false);
        }
    }

    // Process pending time sync notification
    if (s_time_sync_result_pending && s_connected && s_time_sync_char) {
        s_time_sync_result_pending = false;
        uint8_t result = s_time_sync_ok ? 0x01 : 0x00;
        s_time_sync_char->setValue(&result, 1);
        s_time_sync_char->notify();
    }

    // The pending device disconnected before the user chose: drop the popup.
    if (s_pending_popup_cancel) {
        s_pending_popup_cancel = false;
        if (s_pairing_mbox) {
            lv_msgbox_close(s_pairing_mbox);
            s_pairing_mbox = nullptr;
        }
    }

    // Process pending pairing / device-switch popup
    if (s_pairing_pending && !s_pairing_popup_shown) {
        s_pairing_popup_shown = true;
        request_ui_wake();

        lv_obj_t* mbox = lv_msgbox_create(NULL);
        s_pairing_mbox = mbox;

        const char* title;
        char message[96];
        if (!s_connected) {
            // Not connected to anything: pairing a new device.
            title = "Pairing request";
            snprintf(message, sizeof(message), "Pair with %s?", s_pending_pair_mac);
        } else if (s_pending_is_known) {
            // Already connected; the new device is known -> offer to switch.
            title = "Switch device?";
            snprintf(message, sizeof(message),
                     "%s is paired but the watch is connected to another device. Switch?",
                     s_pending_pair_mac);
        } else {
            // Already connected; the new device is unknown -> connect + pair.
            title = "New device";
            snprintf(message, sizeof(message),
                     "%s wants to connect while another device is active. Connect to it?",
                     s_pending_pair_mac);
        }
        lv_msgbox_add_title(mbox, title);
        lv_msgbox_add_text(mbox, message);

        lv_obj_t* accept_btn = lv_msgbox_add_footer_button(mbox, "Accept");
        lv_obj_add_event_cb(accept_btn, [](lv_event_t* e) {
            lv_obj_t* mbox = (lv_obj_t*)lv_event_get_user_data(e);
            // Only save it when it's not already stored.
            if (!s_pending_is_known) {
                paired_add(s_pending_pair_mac);
                paired_flush();
            }
            // Switching: drop the previously active link before promoting the new one.
            if (s_connected && s_conn_handle != BLE_HS_CONN_HANDLE_NONE &&
                s_conn_handle != s_pending_conn_handle && s_server) {
                s_server->disconnect(s_conn_handle);
            }
            s_conn_handle = s_pending_conn_handle;
            s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_connected = true;
            s_pairing_pending = false;
            s_pairing_popup_shown = false;
            s_pairing_mbox = nullptr;
            refresh_advertising();
            lv_msgbox_close(mbox);
        }, LV_EVENT_CLICKED, mbox);

        lv_obj_t* reject_btn = lv_msgbox_add_footer_button(mbox, "Reject");
        lv_obj_add_event_cb(reject_btn, [](lv_event_t* e) {
            lv_obj_t* mbox = (lv_obj_t*)lv_event_get_user_data(e);
            // Drop only the pending device; keep the current connection intact.
            if (s_server && s_pending_conn_handle != BLE_HS_CONN_HANDLE_NONE) {
                s_server->disconnect(s_pending_conn_handle);
            }
            s_pending_conn_handle = BLE_HS_CONN_HANDLE_NONE;
            s_pairing_pending = false;
            s_pairing_popup_shown = false;
            s_pairing_mbox = nullptr;
            if (s_advertising && !s_connected) {
                s_advertising_start_ms = millis();
            }
            refresh_advertising();
            lv_msgbox_close(mbox);
        }, LV_EVENT_CLICKED, mbox);
    }

    // ACK notification writes so the phone can confirm delivery.
    if (s_notification_ack_pending && s_connected && s_notification_char) {
        s_notification_ack_pending = false;
        uint8_t ack = 0x01;
        s_notification_char->setValue(&ack, 1);
        s_notification_char->notify();
    }

    // Process pending notification popup (snap data to locals to avoid race with onWrite)
    if (s_pending_notification.pending) {
        char title[64];
        char text[192];
        memcpy(title, s_pending_notification.title, sizeof(title));
        memcpy(text, s_pending_notification.text, sizeof(text));
        s_pending_notification.pending = false;

        Serial.printf("[BLE] Showing notification — title='%s' text='%s'\n", title, text);
        request_ui_wake();

        lv_obj_t* mbox = lv_msgbox_create(NULL);
        if (strlen(title) > 0) {
            lv_msgbox_add_title(mbox, title);
        }
        if (strlen(text) > 0) {
            lv_msgbox_add_text(mbox, text);
        }
        lv_obj_t* btn = lv_msgbox_add_footer_button(mbox, "Dismiss");
        lv_obj_add_event_cb(btn, [](lv_event_t* e) {
            lv_obj_t* mbox = (lv_obj_t*)lv_event_get_user_data(e);
            lv_msgbox_close(mbox);
        }, LV_EVENT_CLICKED, mbox);
    }

    // Process pending file command (deferred from BLE callback to avoid blocking)
    if (s_pending_file_cmd.pending && !s_pending_file_cmd.cancelled) {
        s_pending_file_cmd.pending = false;
        const String& action = s_pending_file_cmd.action;
        const String& args = s_pending_file_cmd.args;

        if (s_pairing_pending) {
            send_file_ctrl("ERR:Pairing required on watch");
            return;
        }

        if (action == "LIST") {
            handle_file_list(args.c_str());
        } else if (action == "READ") {
            handle_file_read(args.c_str());
        } else if (action == "WRITE") {
            int sizeSep = args.lastIndexOf(':');
            if (sizeSep > 0) {
                String path = args.substring(0, sizeSep);
                String sizeStr = args.substring(sizeSep + 1);
                size_t totalSize = (size_t)sizeStr.toInt();
                handle_file_write(path.c_str(), totalSize);
            }
        } else if (action == "DELETE") {
            handle_file_delete(args.c_str());
        } else if (action == "MKDIR") {
            handle_file_mkdir(args.c_str());
        } else if (action == "EXISTS") {
            handle_file_exists(args.c_str());
        }
    }

    // Process pending marauder response
    if (s_marauder_response_pending && s_connected && s_marauder_char) {
        s_marauder_response_pending = false;
        s_marauder_char->setValue(s_pending_marauder_response);
        s_marauder_char->notify();
    }
}

bool ble_host_is_connected() {
    return s_connected;
}

bool ble_host_is_advertising() {
    return s_advertising;
}

bool ble_host_is_pairing_pending() {
    return s_pairing_pending;
}

bool ble_host_needs_bt_wakeup() {
    return s_advertising || s_connected;
}

bool ble_host_has_pending_ui() {
    return s_pending_notification.pending ||
           s_pairing_pending ||
           s_notification_ack_pending;
}

void ble_host_set_ui_wake_callback(void (*callback)(void)) {
    s_ui_wake_callback = callback;
}

void ble_host_send_command(const char* cmd) {
    if (!s_connected || !s_watch_cmd_char) return;
    s_watch_cmd_char->setValue(cmd);
    s_watch_cmd_char->notify();
}

void ble_host_send_marauder_response(const char* data) {
    size_t len = strlen(data);
    if (len >= sizeof(s_pending_marauder_response)) {
        len = sizeof(s_pending_marauder_response) - 1;
    }
    memcpy(s_pending_marauder_response, data, len);
    s_pending_marauder_response[len] = '\0';
    s_marauder_response_pending = true;
}
