#include "i2s_audio_player.h"

#include <Arduino.h>
#include <SD.h>
#include <ESP_I2S.h>

#include "pin_config.h"
#include "recorder/src/es8311.h"

// Uncomment the next line if you have ESP32-audioI2S (Schreibfaul) available:
// #define HAS_ESP32_AUDIO_I2S 1

#if HAS_ESP32_AUDIO_I2S
#include "Audio.h"
#endif

static bool audio_init_done = false;
static volatile bool is_playing_flag = false;

static I2SClass audio_i2s;
static es8311_handle_t audio_codec = nullptr;

static constexpr int AUDIO_SAMPLE_RATE = 44100;
static constexpr int AUDIO_BITS = 16;
static constexpr int AUDIO_CHANNELS = 2;

static File current_file;
static uint8_t audio_buffer[1024];

static esp_err_t init_es8311_output(int sample_rate) {
    if (!audio_codec) {
        audio_codec = es8311_create(0, ES8311_ADDRRES_0);
        if (!audio_codec) {
            Serial.println("[AudioPlayer] es8311_create failed");
            return ESP_FAIL;
        }
    }
    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = sample_rate * 256,
        .sample_frequency = sample_rate,
    };
    esp_err_t err = es8311_init(audio_codec, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16);
    if (err != ESP_OK) {
        Serial.printf("[AudioPlayer] es8311_init failed: %d\n", (int)err);
        return err;
    }
    err = es8311_sample_frequency_config(audio_codec, clk.mclk_frequency, clk.sample_frequency);
    if (err != ESP_OK) {
        Serial.printf("[AudioPlayer] es8311_sample_frequency_config failed: %d\n", (int)err);
        return err;
    }
    // Set output volume (0..100) — start conservatively to avoid clipping
    int vol_set = 0;
    es8311_voice_volume_set(audio_codec, 75, &vol_set);
    return ESP_OK;
}

static void init_i2s_output() {
    audio_i2s.setPins(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_DSDIN_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    if (!audio_i2s.begin(I2S_MODE_STD, AUDIO_SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        Serial.printf("[AudioPlayer] I2S begin failed, err=%d\n", audio_i2s.lastError());
    } else {
        Serial.println("[AudioPlayer] I2S init OK");
    }
}

extern "C" void audio_player_init() {
    if (audio_init_done) return;

    // Enable PA_CTRL to power headphone/speaker output
    pinMode(PA_CTRL_PIN, OUTPUT);
    digitalWrite(PA_CTRL_PIN, HIGH);
    delay(10);

    init_i2s_output();

#if !HAS_ESP32_AUDIO_I2S
    if (init_es8311_output(AUDIO_SAMPLE_RATE) != ESP_OK) {
        Serial.println("[AudioPlayer] ES8311 init failed, audio may not work");
    }
#endif

    audio_init_done = true;
    Serial.println("[AudioPlayer] Init complete");
}

static bool skip_wav_header(File &file) {
    file.seek(0);
    char buf[4];
    if (file.read((uint8_t*)buf, 4) != 4 || strncmp(buf, "RIFF", 4) != 0) {
        return true; // Not a WAV, assume raw PCM at beginning
    }
    file.seek(0);
    uint8_t search[512];
    size_t n = file.read(search, sizeof(search));
    for (size_t i = 0; i + 4 < n; ++i) {
        if (search[i] == 'd' && search[i+1] == 'a' && search[i+2] == 't' && search[i+3] == 'a') {
            (void)*(uint32_t*)&search[i+4];
            file.seek(i + 8);
            return true;
        }
    }
    file.seek(44);
    return true;
}

extern "C" void audio_player_play_file(const char *path) {
    if (!path || !*path) return;
    if (!SD.exists(path)) {
        Serial.printf("[AudioPlayer] File not found: %s\n", path);
        return;
    }

    audio_player_stop();

#if HAS_ESP32_AUDIO_I2S
    // ESP32-audioI2S handles I2S init and ES8311 internally
    // Not implemented in this skeleton
    (void)path;
    Serial.println("[AudioPlayer] ESP32-audioI2S mode not implemented in this build");
#else
    current_file = SD.open(path);
    if (!current_file) {
        Serial.printf("[AudioPlayer] Failed to open: %s\n", path);
        return;
    }
    // For now, assume WAV or raw PCM. MP3 would need a software decoder like helix.
    skip_wav_header(current_file);
    is_playing_flag = true;
    Serial.printf("[AudioPlayer] Playing (raw I2S): %s\n", path);
#endif
}

extern "C" void audio_player_stop() {
    is_playing_flag = false;
    if (current_file) {
        current_file.close();
    }
}

extern "C" bool audio_player_is_playing() {
    return is_playing_flag;
}

extern "C" void audio_player_task() {
#if !HAS_ESP32_AUDIO_I2S
    if (!is_playing_flag || !current_file) return;
    size_t bytes_read = current_file.read(audio_buffer, sizeof(audio_buffer));
    if (bytes_read == 0) {
        is_playing_flag = false;
        current_file.close();
        Serial.println("[AudioPlayer] Playback finished");
        return;
    }
    // Blocking write; I2S has small FIFO so this is okay.
    audio_i2s.write(audio_buffer, bytes_read);
#endif
}
