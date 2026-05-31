#include "recorder_app.h"

#include <Arduino.h>
#include <lvgl.h>
#include <string.h>
#include <SPI.h>
#include <SD.h>
#include <driver/i2s.h>
#include <Wire.h>

#include "../../ui/ui.h"
#include "../../ui/screens.h"
#include "../ui/recorder_ui.h"
#include "../../pin_config.h"

// ES7210 I2C address
#define ES7210_ADDR 0x40

// I2S configuration for recording
#define I2S_REC_PORT I2S_NUM_1
#define REC_SAMPLE_RATE 44100
#define REC_BITS_PER_SAMPLE 16
#define REC_CHANNELS 1
#define REC_DMA_BUF_COUNT 8
#define REC_DMA_BUF_LEN 512

// WAV header size
#define WAV_HEADER_SIZE 44

// SD card via SPI
static SPIClass sd_spi(HSPI);
static bool sd_ready = false;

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
};

RecorderAppState app;

// --- ES7210 register setup via I2C ---

void es7210_write_reg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(ES7210_ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
}

void es7210_init() {
    // Reset
    es7210_write_reg(0x00, 0xFF);
    delay(10);
    es7210_write_reg(0x00, 0x41);  // Normal operation

    // Clock configuration for 44.1kHz
    es7210_write_reg(0x01, 0x20);  // CLK ON
    es7210_write_reg(0x02, 0xC1);  // Master mode, MCLK from pin
    es7210_write_reg(0x03, 0x04);  // LRCK divider high
    es7210_write_reg(0x04, 0x01);  // LRCK divider low (MCLK/LRCK = 256)
    es7210_write_reg(0x05, 0x00);  // SCLK divider

    // ADC configuration
    es7210_write_reg(0x06, 0x00);  // I2S mode, 16-bit
    es7210_write_reg(0x07, 0x20);  // TDM mode off, left-justified
    es7210_write_reg(0x08, 0x10);  // Mono - use MIC1 channel

    // Analog configuration - MIC1 input
    es7210_write_reg(0x40, 0x42);  // MIC1 preamp gain +24dB
    es7210_write_reg(0x41, 0x70);  // MIC bias
    es7210_write_reg(0x42, 0x42);  // Analog gain MIC1
    es7210_write_reg(0x43, 0x1E);  // ADC digital gain
    es7210_write_reg(0x44, 0x03);  // ADC power on, MIC1 on

    // Power up
    es7210_write_reg(0x4B, 0x0F);  // Power up MIC1-4
    es7210_write_reg(0x4C, 0x0F);  // ADC power up
}

void i2s_rec_init() {
    i2s_config_t i2s_config = {};
    i2s_config.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX);
    i2s_config.sample_rate = REC_SAMPLE_RATE;
    i2s_config.bits_per_sample = I2S_BITS_PER_SAMPLE_16BIT;
    i2s_config.channel_format = I2S_CHANNEL_FMT_ONLY_LEFT;
    i2s_config.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    i2s_config.intr_alloc_flags = ESP_INTR_FLAG_LEVEL1;
    i2s_config.dma_buf_count = REC_DMA_BUF_COUNT;
    i2s_config.dma_buf_len = REC_DMA_BUF_LEN;
    i2s_config.use_apll = true;
    i2s_config.tx_desc_auto_clear = false;
    i2s_config.fixed_mclk = REC_SAMPLE_RATE * 256;

    i2s_driver_install(I2S_REC_PORT, &i2s_config, 0, NULL);

    i2s_pin_config_t pin_config = {};
    pin_config.mck_io_num = I2S_MCLK_PIN;
    pin_config.bck_io_num = I2S_SCLK_PIN;
    pin_config.ws_io_num = I2S_LRCK_PIN;
    pin_config.data_in_num = I2S_DSDIN_PIN;
    pin_config.data_out_num = I2S_PIN_NO_CHANGE;

    i2s_set_pin(I2S_REC_PORT, &pin_config);
    i2s_zero_dma_buffer(I2S_REC_PORT);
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

    // Start I2S
    i2s_start(I2S_REC_PORT);

    app.recording = true;
    app.record_start_ms = millis();
    lv_label_set_text(app.ui.record_label, "Stop");
    lv_obj_set_style_border_color(app.ui.record_button, lv_color_hex(RECORDER_COLOR_RECORDING), LV_PART_MAIN | LV_STATE_DEFAULT);
    lv_label_set_text(app.ui.status_label, "Recording...");
}

void stop_recording() {
    if (!app.recording) return;

    app.recording = false;
    i2s_stop(I2S_REC_PORT);

    // Finalize WAV header with actual data size
    update_wav_header();
    app.wav_file.close();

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
    // Disable mic power amplifier to save power
    digitalWrite(PA_CTRL_PIN, LOW);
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

    // Enable PA_CTRL to power microphone bias/amplifier circuit
    pinMode(PA_CTRL_PIN, OUTPUT);
    digitalWrite(PA_CTRL_PIN, HIGH);
    delay(10);  // Allow power to stabilize before configuring ADC

    recorder_ui_create(&app.ui);
    lv_obj_add_event_cb(app.ui.record_button, record_button_event, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(app.ui.back_button, back_button_event, LV_EVENT_CLICKED, nullptr);

    // Initialize ES7210 ADC via I2C (Wire already started by main sketch)
    es7210_init();

    // Initialize I2S for recording
    i2s_rec_init();
    i2s_stop(I2S_REC_PORT); // Keep stopped until recording starts

    app.initialized = true;
}

} // namespace

extern "C" void recorder_app_init() {
    ensure_initialized();
}

extern "C" void recorder_app_tick() {
    if (!app.active || !app.recording) return;

    // Read audio data from I2S and write to SD
    static uint8_t buf[1024];
    size_t bytes_read = 0;
    esp_err_t err = i2s_read(I2S_REC_PORT, buf, sizeof(buf), &bytes_read, 0);
    if (err == ESP_OK && bytes_read > 0) {
        app.wav_file.write(buf, bytes_read);
        app.recorded_bytes += bytes_read;
    }

    // Update time display
    uint32_t elapsed_ms = millis() - app.record_start_ms;
    uint32_t secs = elapsed_ms / 1000;
    uint32_t mins = secs / 60;
    secs %= 60;
    snprintf(app.time_buf, sizeof(app.time_buf), "%02lu:%02lu", (unsigned long)mins, (unsigned long)secs);
    lv_label_set_text(app.ui.time_label, app.time_buf);
}

extern "C" void recorder_app_open() {
    ensure_initialized();
    // Re-enable mic power in case it was disabled on back
    digitalWrite(PA_CTRL_PIN, HIGH);
    delay(5);
    app.active = true;
    app.prev_screen = lv_scr_act();
    lv_label_set_text(app.ui.status_label, "Ready");
    lv_label_set_text(app.ui.time_label, "00:00");
    lv_label_set_text(app.ui.record_label, "Record");
    lv_indev_reset(NULL, NULL);
    lv_scr_load_anim(app.ui.screen, LV_SCR_LOAD_ANIM_FADE_IN, 200, 0, false);
}

extern "C" bool recorder_app_is_active() {
    return app.active;
}
