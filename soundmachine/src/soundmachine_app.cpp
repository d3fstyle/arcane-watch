#include "soundmachine_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <Wire.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/soundmachine_ui.h"
#include "../../pin_config.h"
#include "../../i2s_audio_player.h"

// SD card via SPI
static SPIClass sd_spi(HSPI);
static bool sd_ready = false;
static bool sd_initialized_once = false;

static bool init_sd_card() {
    if (sd_ready) return true;
    // pin_config.h: SDMMC_CLK=2(SCK), SDMMC_DATA=3(MISO), SDMMC_CMD=1(MOSI), SDMMC_CS=17
    sd_spi.begin(SDMMC_CLK, SDMMC_DATA, SDMMC_CMD, SDMMC_CS);
    if (!SD.begin(SDMMC_CS, sd_spi, 25000000)) {
        Serial.println("[SoundMachine] SD card mount failed");
        return false;
    }
    Serial.printf("[SoundMachine] SD card mounted OK, size: %lluMB\n", SD.cardSize() / (1024 * 1024));
    sd_ready = true;
    return true;
}

namespace {

struct SoundMachineAppState {
    SoundMachineUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    lv_obj_t *prev_screen = nullptr;
    char sound_files[16][64];  // maps button index to sound file name
    uint32_t last_play_time = 0;
    static constexpr uint32_t DEBOUNCE_MS = 150;
};

SoundMachineAppState app;

constexpr int kTestButtonStart = 8;
constexpr int kTestButtonEnd = 15;

void play_audio_test_for_button(int button_idx) {
    static constexpr const char *kTestMp3Path = "/soundmachine/sounds/whistle.mp3";

    switch (button_idx) {
        case 8:
            Serial.println("[AudioTest] Tone 1s slot=BOTH");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_BOTH);
            audio_player_play_test_tone_ms(1000);
            break;
        case 9:
            Serial.println("[AudioTest] Tone 1s slot=LEFT");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_LEFT);
            audio_player_play_test_tone_ms(1000);
            break;
        case 10:
            Serial.println("[AudioTest] Tone 1s slot=RIGHT");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_RIGHT);
            audio_player_play_test_tone_ms(1000);
            break;
        case 11:
            Serial.println("[AudioTest] MP3 whistle slot=BOTH");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_BOTH);
            audio_player_play_file(kTestMp3Path);
            break;
        case 12:
            Serial.println("[AudioTest] MP3 whistle slot=LEFT");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_LEFT);
            audio_player_play_file(kTestMp3Path);
            break;
        case 13:
            Serial.println("[AudioTest] MP3 whistle slot=RIGHT");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_RIGHT);
            audio_player_play_file(kTestMp3Path);
            break;
        case 14:
            Serial.println("[AudioTest] Tone 2s slot=BOTH");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_BOTH);
            audio_player_play_test_tone_ms(2000);
            break;
        case 15:
            Serial.println("[AudioTest] Tone 2s slot=LEFT");
            audio_player_set_output(AUDIO_PLAYER_OUTPUT_LEFT);
            audio_player_play_test_tone_ms(2000);
            break;
        default:
            break;
    }
}

void trim(char *str) {
    // Trim leading whitespace
    while (*str == ' ' || *str == '\t' || *str == '\r' || *str == '\n')
        str++;
    // Trim trailing whitespace
    char *end = str + strlen(str);
    while (end > str && (*(end - 1) == ' ' || *(end - 1) == '\t' || *(end - 1) == '\r' || *(end - 1) == '\n'))
        --end;
    *end = '\0';
}

// Parses config file and fills app.sound_files
void load_sound_config() {
    // Clear all paths first
    for (int i = 0; i < 16; ++i) {
        app.sound_files[i][0] = '\0';
    }

    File cfg = SD.open("/soundmachine/sounds.config");
    if (!cfg) {
        Serial.println("[SoundMachine] sounds.config not found");
        return;
    }

    while (cfg.available()) {
        String line = cfg.readStringUntil('\n');
        if (line.length() == 0) continue;
        char buf[128];
        line.toCharArray(buf, sizeof(buf));
        trim(buf);
        if (buf[0] == '#' || buf[0] == '\0') continue;

        // Expect format: button_N='filename.mp3'
        int button_idx = -1;
        char filename[64] = {};
        if (sscanf(buf, "button_%d='%63[^']'", &button_idx, filename) == 2 ||
            sscanf(buf, "button_%d=\"%63[^\"]\"", &button_idx, filename) == 2 ||
            sscanf(buf, "button_%d=%63s", &button_idx, filename) == 2) {
            if (button_idx >= 0 && button_idx < 16) {
                strncpy(app.sound_files[button_idx], filename, sizeof(app.sound_files[button_idx]) - 1);
                Serial.printf("[SoundMachine] Mapped button %d -> %s\n", button_idx, app.sound_files[button_idx]);
            }
        }
    }
    cfg.close();
}

void play_sound_for_button(int button_idx) {
    if (button_idx < 0 || button_idx >= 16) return;

    uint32_t now = millis();
    if (now - app.last_play_time < app.DEBOUNCE_MS) {
        Serial.printf("[SoundMachine] Debounce: ignoring button %d (too soon)\n", button_idx);
        return;
    }
    app.last_play_time = now;

    if (button_idx >= kTestButtonStart && button_idx <= kTestButtonEnd) {
        play_audio_test_for_button(button_idx);
        return;
    }

    if (app.sound_files[button_idx][0] == '\0') return;

    char path[128];
    snprintf(path, sizeof(path), "/soundmachine/sounds/%s", app.sound_files[button_idx]);

    Serial.printf("[SoundMachine] Playing: %s\n", path);
    audio_player_play_file(path);
}

void button_event(lv_event_t *event) {
    lv_obj_t *btn = (lv_obj_t *)lv_event_get_target(event);
    for (int i = 0; i < 16; ++i) {
        if (app.ui.buttons[i] == btn) {
            play_sound_for_button(i);
            break;
        }
    }
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    app.active = false;
    if (app.prev_screen) {
        lv_indev_reset(NULL, NULL);
        lv_scr_load_anim(app.prev_screen, LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void ensure_initialized() {
    if (app.initialized) return;

    soundmachine_ui_create(&app.ui);

    for (int i = 0; i < 16; ++i) {
        lv_obj_add_event_cb(app.ui.buttons[i], button_event, LV_EVENT_CLICKED, nullptr);
    }

    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);

    app.initialized = true;
}

} // namespace

extern "C" void soundmachine_app_init() {
    ensure_initialized();
}

extern "C" void soundmachine_app_tick() {
    // Nothing periodic needed for now
}

extern "C" void soundmachine_app_open() {
    ensure_initialized();
    app.active = true;

    if (!sd_initialized_once) {
        if (!init_sd_card()) {
            Serial.println("[SoundMachine] Failed to mount SD card");
        }
        sd_initialized_once = true;
    } else if (!sd_ready) {
        init_sd_card();
    }

    // Always reload config in case it changed
    if (sd_ready) {
        load_sound_config();
    }

    app.prev_screen = lv_scr_act();
    lv_indev_reset(NULL, NULL);
    lv_scr_load_anim(app.ui.screen, LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
}

extern "C" bool soundmachine_app_is_active() {
    return app.active;
}
