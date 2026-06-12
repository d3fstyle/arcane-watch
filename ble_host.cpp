#include "ble_host.h"

#include <NimBLEDevice.h>
#include <lvgl.h>
#include <string.h>
#include <SD.h>
#include <SPI.h>

#include "pin_config.h"
#include "ui/screens.h"

static const char* kDeviceName = "ArcaneWatch";

static const char* kServiceUUID        = "4FAFC001-1DD4-4BB0-8F92-76857221A8C0";
static const char* kTimeSyncUUID       = "4FAFC002-1DD4-4BB0-8F92-76857221A8C0";
static const char* kWatchCommandUUID   = "4FAFC003-1DD4-4BB0-8F92-76857221A8C0";
static const char* kNotificationUUID   = "4FAFC004-1DD4-4BB0-8F92-76857221A8C0";
static const char* kMarauderBridgeUUID = "4FAFC005-1DD4-4BB0-8F92-76857221A8C0";

static const char* kPairedFilePath = "/bluetooth/paired_devices.cfg";
static constexpr size_t kMaxPaired = 16;
static constexpr uint32_t kAdvertisingTimeoutMs = 300000; // 5 min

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

// Paired devices list
size_t s_paired_count = 0;
char s_paired_list[kMaxPaired][18];

// Pending pairing
bool s_pairing_pending = false;
char s_pending_pair_mac[18];
uint16_t s_pending_conn_handle = 0;
bool s_pairing_popup_shown = false;

// Pending notification from phone
struct PendingNotification {
    char app[32];
    char title[64];
    char text[192];
    bool pending;
};
PendingNotification s_pending_notification = {};

// Pending marauder response
char s_pending_marauder_response[512];
bool s_marauder_response_pending = false;

// Time sync result
bool s_time_sync_result_pending = false;
bool s_time_sync_ok = false;

extern "C" void ble_set_time_from_epoch(time_t epoch);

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
    paired_spi = new SPIClass(HSPI);
    paired_spi->begin(SDMMC_CLK, SDMMC_DATA, SDMMC_CMD, SDMMC_CS);
    if (!SD.begin(SDMMC_CS, *paired_spi, 25000000)) {
        Serial.println("[BLE] SD init failed for paired devices");
        return;
    }
    paired_sd_inited = true;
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
        size_t len = line.length();
        if (len == 17) {
            bool valid = true;
            for (size_t i = 0; i < 17; i++) {
                char c = line[i];
                if (i % 3 == 2) {
                    if (c != ':') { valid = false; break; }
                } else {
                    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) {
                        valid = false; break;
                    }
                }
            }
            if (valid) {
                strncpy(s_paired_list[s_paired_count], line.c_str(), 18);
                s_paired_list[s_paired_count][17] = '\0';
                s_paired_count++;
            }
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
    if (s_paired_count >= kMaxPaired) return;
    strncpy(s_paired_list[s_paired_count], mac, 18);
    s_paired_list[s_paired_count][17] = '\0';
    s_paired_count++;
    paired_dirty = true;
}

// --- BLE callbacks ---

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo) override {
        std::string macStr = connInfo.getAddress().toString();
        const char* mac = macStr.c_str();

        Serial.printf("[BLE] Central connected: %s\n", mac);

        if (paired_is_known(mac)) {
            s_connected = true;
            Serial.println("[BLE] Device is paired, accepting connection");
        } else {
            strncpy(s_pending_pair_mac, mac, 18);
            s_pending_pair_mac[17] = '\0';
            s_pending_conn_handle = connInfo.getConnHandle();
            s_pairing_pending = true;
            s_pairing_popup_shown = false;
            s_connected = false;
            Serial.println("[BLE] Unknown device, showing pairing prompt");
        }
    }

    void onDisconnect(NimBLEServer* pServer, NimBLEConnInfo& connInfo, int reason) override {
        s_connected = false;
        s_pairing_pending = false;
        s_pairing_popup_shown = false;
        Serial.println("[BLE] Central disconnected");

        if (s_advertising && s_server) {
            s_advertising_start_ms = millis();
            pServer->getAdvertising()->start();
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

} // namespace

void ble_host_init() {
    Serial.println("[BLE] Module ready (inactive until set_ble_on(true))");
}

void ensure_ble_initialized() {
    if (s_ble_initialized) return;

    NimBLEDevice::init(kDeviceName);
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
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::INDICATE
    );
    s_notification_char->setCallbacks(new NotificationCallbacks());

    s_marauder_char = s_service->createCharacteristic(
        NimBLEUUID(kMarauderBridgeUUID),
        NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::NOTIFY
    );
    s_marauder_char->setCallbacks(new MarauderCallbacks());
    s_marauder_char->setValue("");

    s_service->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(s_service->getUUID());
    adv->enableScanResponse(true);
    adv->setMinInterval(80);   // 50ms  (unit: 0.625ms)
    adv->setMaxInterval(160);  // 100ms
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

        if (s_connected && s_server) {
            s_server->disconnect(s_pending_conn_handle);
        }
        s_connected = false;
        s_pairing_pending = false;
        s_pairing_popup_shown = false;
        Serial.println("[BLE] Advertising stopped");
    }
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

    // Process pending pairing popup
    if (s_pairing_pending && !s_pairing_popup_shown) {
        s_pairing_popup_shown = true;

        lv_obj_t* mbox = lv_msgbox_create(NULL);
        char title[32];
        snprintf(title, sizeof(title), "Pairing request");
        lv_msgbox_add_title(mbox, title);

        char message[64];
        snprintf(message, sizeof(message), "Pair with %s?", s_pending_pair_mac);
        lv_msgbox_add_text(mbox, message);

        lv_obj_t* accept_btn = lv_msgbox_add_footer_button(mbox, "Accept");
        lv_obj_add_event_cb(accept_btn, [](lv_event_t* e) {
            lv_obj_t* mbox = (lv_obj_t*)lv_event_get_user_data(e);
            paired_add(s_pending_pair_mac);
            s_connected = true;
            s_pairing_pending = false;
            lv_msgbox_close(mbox);
        }, LV_EVENT_CLICKED, mbox);

        lv_obj_t* reject_btn = lv_msgbox_add_footer_button(mbox, "Reject");
        lv_obj_add_event_cb(reject_btn, [](lv_event_t* e) {
            lv_obj_t* mbox = (lv_obj_t*)lv_event_get_user_data(e);
            if (s_server) {
                s_server->disconnect(s_pending_conn_handle);
            }
            s_pairing_pending = false;
            s_pairing_popup_shown = false;
            if (s_advertising) {
                s_advertising_start_ms = millis();
            }
            lv_msgbox_close(mbox);
        }, LV_EVENT_CLICKED, mbox);
    }

    // Process pending notification popup (snap data to locals to avoid race with onWrite)
    if (s_pending_notification.pending) {
        char title[64];
        char text[192];
        memcpy(title, s_pending_notification.title, sizeof(title));
        memcpy(text, s_pending_notification.text, sizeof(text));
        s_pending_notification.pending = false;

        Serial.printf("[BLE] Showing notification — title='%s' text='%s'\n", title, text);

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
