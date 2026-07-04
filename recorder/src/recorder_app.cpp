#include "recorder_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>
#include <SPI.h>
#include <SD.h>
#include <ESP_I2S.h>
#include <Wire.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/recorder_ui.h"
#include "../../pin_config.h"
#include "../../i2s_audio_player.h"
#include "es8311.h"
#include "es7210.h"
#include "recorder_audio_analysis.h"

#define ES8311_I2C_NUM 0

#define REC_SAMPLE_RATE 16000
#define REC_BITS_PER_SAMPLE 16
#define REC_CHANNELS 2

// SD card via SPI
static SPIClass sd_spi(HSPI);
static bool sd_ready = false;
static I2SClass recorder_i2s;
static es8311_handle_t recorder_codec = nullptr;
static bool recorder_audio_ready = false;

static bool init_sd_card() {
    if (sd_ready) return true;
    // pin_config.h: SDMMC_CLK=2(SCK), SDMMC_DATA=3(MISO), SDMMC_CMD=1(MOSI), SDMMC_CS=17
    sd_spi.begin(SDMMC_CLK, SDMMC_DATA, SDMMC_CMD, SDMMC_CS);
    if (!SD.begin(SDMMC_CS, sd_spi, 25000000)) {
        Serial.println("[Recorder] SD card mount failed");
        return false;
    }
    Serial.printf("[Recorder] SD card mounted OK, size: %lluMB\n", SD.cardSize() / (1024 * 1024));
    sd_ready = true;
    return true;
}

namespace {

struct RecorderAppState {
    RecorderUiRefs ui = {};
    bool initialized = false;
    bool active = false;
    bool recording = false;
    lv_obj_t *prev_screen = nullptr;
    File wav_file;
    uint32_t recorded_bytes = 0;
    uint32_t record_start_ms = 0;
    int file_counter = 0;
    char time_buf[16] = {};
    uint32_t last_ui_update_ms = 0;
};

RecorderAppState app;

bool recorder_audio_init() {
    if (recorder_audio_ready) return true;

    audio_player_suspend_i2s();

    recorder_i2s.setPins(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_DSDIN_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    if (!recorder_i2s.begin(I2S_MODE_STD, REC_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        Serial.printf("[Recorder] I2S begin failed, err=%d\n", recorder_i2s.lastError());
        audio_player_resume_i2s();
        return false;
    }
    delay(50);

    if (!es7210_init()) {
        recorder_i2s.end();
        audio_player_resume_i2s();
        return false;
    }
    delay(50);

    if (!recorder_codec) {
        recorder_codec = es8311_create(ES8311_I2C_NUM, ES8311_ADDRRES_0);
        if (!recorder_codec) {
            Serial.println("[Recorder] ES8311 create failed");
            recorder_i2s.end();
            audio_player_resume_i2s();
            return false;
        }
    }

    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = REC_SAMPLE_RATE * 256,
        .sample_frequency = REC_SAMPLE_RATE,
    };

    esp_err_t err = es8311_init(recorder_codec, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16);
    if (err != ESP_OK) {
        Serial.printf("[Recorder] ES8311 init failed: %d\n", (int)err);
        recorder_i2s.end();
        audio_player_resume_i2s();
        return false;
    }
    err = es8311_sample_frequency_config(recorder_codec, clk.mclk_frequency, clk.sample_frequency);
    if (err != ESP_OK) {
        Serial.printf("[Recorder] ES8311 sample rate failed: %d\n", (int)err);
        recorder_i2s.end();
        audio_player_resume_i2s();
        return false;
    }
    err = es8311_microphone_config(recorder_codec, false);
    if (err != ESP_OK) {
        Serial.printf("[Recorder] ES8311 mic config failed: %d\n", (int)err);
        recorder_i2s.end();
        audio_player_resume_i2s();
        return false;
    }
    err = es8311_microphone_gain_set(recorder_codec, ES8311_MIC_GAIN_24DB);
    if (err != ESP_OK) {
        Serial.printf("[Recorder] ES8311 mic gain failed: %d\n", (int)err);
        recorder_i2s.end();
        audio_player_resume_i2s();
        return false;
    }
    recorder_audio_ready = true;
    Serial.println("[Recorder] Audio init OK (ES7210 + I2S RX)");
    return true;
}

void recorder_audio_deinit() {
    if (!recorder_audio_ready) return;

    recorder_i2s.end();
    recorder_audio_ready = false;
    audio_player_resume_i2s();
}

void write_wav_header(File &file, uint32_t sample_rate, uint16_t bits, uint16_t channels, uint32_t data_size) {
    uint32_t byte_rate = sample_rate * channels * (bits / 8);
    uint16_t block_align = channels * (bits / 8);
    uint32_t chunk_size = 36 + data_size;

    file.write((const uint8_t *)"RIFF", 4);
    file.write((const uint8_t *)&chunk_size, 4);
    file.write((const uint8_t *)"WAVE", 4);
    file.write((const uint8_t *)"fmt ", 4);
    uint32_t sub_chunk1_size = 16;
    file.write((const uint8_t *)&sub_chunk1_size, 4);
    uint16_t audio_format = 1; // PCM
    file.write((const uint8_t *)&audio_format, 2);
    file.write((const uint8_t *)&channels, 2);
    file.write((const uint8_t *)&sample_rate, 4);
    file.write((const uint8_t *)&byte_rate, 4);
    file.write((const uint8_t *)&block_align, 2);
    file.write((const uint8_t *)&bits, 2);
    file.write((const uint8_t *)"data", 4);
    file.write((const uint8_t *)&data_size, 4);
}

void update_wav_header() {
    if (!app.wav_file) return;
    app.wav_file.seek(0);
    write_wav_header(app.wav_file, REC_SAMPLE_RATE, REC_BITS_PER_SAMPLE, REC_CHANNELS, app.recorded_bytes);
}

void ensure_recordings_dir() {
    if (!SD.exists("/recordings")) {
        SD.mkdir("/recordings");
    }
}

int find_next_file_number() {
    int max_num = 0;
    File dir = SD.open("/recordings");
    if (!dir) return 1;
    File entry;
    while ((entry = dir.openNextFile())) {
        const char *name = entry.name();
        // Match recNNN.wav pattern
        if (strncmp(name, "rec", 3) == 0) {
            int num = atoi(name + 3);
            if (num > max_num) max_num = num;
        }
        entry.close();
    }
    dir.close();
    return max_num + 1;
}

void update_live_ui(uint32_t now_ms) {
    if (now_ms - app.last_ui_update_ms < 50) {
        return;
    }
    app.last_ui_update_ms = now_ms;

    recorder_audio_analysis_update(now_ms);

    uint8_t spectrum[RECORDER_SPECTRUM_BARS];
    recorder_audio_analysis_get_spectrum(spectrum, RECORDER_SPECTRUM_BARS);
    recorder_ui_update_meter(&app.ui, recorder_audio_analysis_get_db(), recorder_audio_analysis_get_level_bar_pct());
    recorder_ui_update_spectrum(&app.ui, spectrum, RECORDER_SPECTRUM_BARS);
}

void start_recording() {
    if (app.recording) return;

    if (!init_sd_card()) {
        lv_label_set_text(app.ui.status_label, "SD Mount Error!");
        return;
    }

    ensure_recordings_dir();
    app.file_counter = find_next_file_number();

    char path[64];
    snprintf(path, sizeof(path), "/recordings/rec%03d.wav", app.file_counter);

    app.wav_file = SD.open(path, FILE_WRITE);
    if (!app.wav_file) {
        lv_label_set_text(app.ui.status_label, "SD Write Error!");
        return;
    }

    // Write placeholder WAV header
    app.recorded_bytes = 0;
    write_wav_header(app.wav_file, REC_SAMPLE_RATE, REC_BITS_PER_SAMPLE, REC_CHANNELS, 0);

    app.recording = true;
    app.record_start_ms = millis();
    recorder_ui_set_recording_visible(&app.ui, true);
    lv_label_set_text(app.ui.record_label, "Stop");
    lv_obj_set_style_border_color(app.ui.record_button, lv_color_hex(RECORDER_COLOR_RECORDING), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(app.ui.status_label, "Recording...");
}

void stop_recording() {
    if (!app.recording) return;

    app.recording = false;
    // Finalize WAV header with actual data size
    update_wav_header();
    app.wav_file.close();

    recorder_ui_set_recording_visible(&app.ui, false);
    lv_label_set_text(app.ui.record_label, "Record");
    lv_obj_set_style_border_color(app.ui.record_button, lv_color_hex(RECORDER_COLOR_RECORDING), LV_PART_MAIN | LV_STATE_DEFAULT);

    char msg[48];
    snprintf(msg, sizeof(msg), "Saved rec%03d.wav", app.file_counter);
    lv_label_set_text(app.ui.status_label, msg);
}

void record_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.recording) {
        stop_recording();
    } else {
        start_recording();
    }
}

void back_button_event(lv_event_t *event) {
    LV_UNUSED(event);
    if (app.recording) {
        stop_recording();
    }
    recorder_audio_deinit();
    recorder_audio_analysis_reset();
    app.active = false;
    if (app.prev_screen) {
        lv_scr_load(app.prev_screen);
    } else {
        loadScreen(SCREEN_ID_SETTINGS);
    }
}

void ensure_initialized() {
    if (app.initialized) return;

    // PA_CTRL is managed by audio_player for playback.
    // Do not touch PA_CTRL here — recorder uses a different signal path.

    recorder_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.record_button, record_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);

    app.initialized = true;
}

} // namespace

extern "C" void recorder_app_init() {
    ensure_initialized();
}

extern "C" void recorder_app_tick() {
    if (!app.active || !recorder_audio_ready) return;

    static uint8_t buf[1024];
    size_t bytes_read = recorder_i2s.readBytes((char *)buf, sizeof(buf));
    const uint32_t now = millis();

    if (bytes_read > 0) {
        const int16_t *samples = reinterpret_cast<const int16_t *>(buf);
        const size_t sample_count = bytes_read / sizeof(int16_t);
        recorder_audio_analysis_feed(samples, sample_count);

        if (app.recording) {
            app.wav_file.write(buf, bytes_read);
            app.recorded_bytes += bytes_read;
        }
    } else {
        static uint32_t last_i2s_err_ms = 0;
        if (now - last_i2s_err_ms >= 1000) {
            Serial.printf("[Recorder] i2s read failed err=%d\n", recorder_i2s.lastError());
            last_i2s_err_ms = now;
        }
    }

    update_live_ui(now);

    if (app.recording) {
        uint32_t elapsed_ms = now - app.record_start_ms;
        uint32_t secs = elapsed_ms / 1000;
        uint32_t mins = secs / 60;
        secs %= 60;
        snprintf(app.time_buf, sizeof(app.time_buf), "%02lu:%02lu", (unsigned long)mins, (unsigned long)secs);
        lv_label_set_text(app.ui.time_label, app.time_buf);
    }
}

extern "C" void recorder_app_open() {
    ensure_initialized();
    // PA_CTRL is managed by audio_player (LOW = enabled); do not touch here.
    app.active = true;
    app.prev_screen = lv_scr_act();
    app.last_ui_update_ms = 0;
    recorder_audio_analysis_reset();

    if (recorder_audio_init()) {
        lv_label_set_text(app.ui.status_label, "Listening...");
    } else {
        lv_label_set_text(app.ui.status_label, "Audio Init Error!");
    }

    recorder_ui_set_recording_visible(&app.ui, false);
    lv_label_set_text(app.ui.record_label, "Record");
    recorder_ui_update_meter(&app.ui, 30.0f, 0);
    uint8_t zero_spectrum[RECORDER_SPECTRUM_BARS] = {};
    recorder_ui_update_spectrum(&app.ui, zero_spectrum, RECORDER_SPECTRUM_BARS);
    lv_scr_load(app.ui.screen);
}

extern "C" bool recorder_app_is_active() {
    return app.active;
}
