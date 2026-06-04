#include "i2s_audio_player.h"

#include <Arduino.h>
#include <SD.h>
#include <Audio.h>
#include <ESP_I2S.h>
#include <Wire.h>

#include "pin_config.h"
#include "recorder/src/es8311.h"

static bool audio_init_done = false;
static volatile bool is_playing_flag = false;
static bool audio_pcm_probe_logged = false;
static bool audio_output_started = false;
static bool audio_codec_rate_synced = false;
static bool audio_i2s_ready = false;
static uint32_t audio_i2s_rate = 0;
static constexpr bool PA_ACTIVE_LEVEL = HIGH;
static constexpr const char *AUDIO_PLAYER_BUILD_TAG = "sound-fix-v7";
static constexpr unsigned int ES8311_I2C_NUM = 0;
static constexpr int AUDIO_CODEC_VOLUME = 60;

static Audio audio;
static I2SClass audio_i2s;
static es8311_handle_t audio_codec = nullptr;
static int16_t mono_expand_buffer[4608];

static bool init_es8311_output();

static bool init_i2s_output(uint32_t sample_rate) {
    if (audio_i2s_ready && audio_i2s_rate == sample_rate) return true;

    if (audio_i2s_ready) {
        audio_i2s.end();
        audio_i2s_ready = false;
    }

    audio_i2s.setPins(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_DSDIN_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    if (!audio_i2s.begin(I2S_MODE_STD, sample_rate, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, I2S_STD_SLOT_BOTH)) {
        Serial.printf("[AudioPlayer] I2S begin failed: rate=%lu err=%d\n",
                      (unsigned long)sample_rate,
                      audio_i2s.lastError());
        return false;
    }

    audio_i2s_rate = sample_rate;
    audio_i2s_ready = true;
    Serial.printf("[AudioPlayer] I2S ready (%s): SR=%lu\n", AUDIO_PLAYER_BUILD_TAG, (unsigned long)sample_rate);
    return true;
}

static void set_audio_amp_enabled(bool enabled) {
    digitalWrite(PA_CTRL_PIN, enabled ? PA_ACTIVE_LEVEL : !PA_ACTIVE_LEVEL);
}

void audio_process_i2s(int16_t *outBuff, int32_t validSamples, bool *continueI2S) {
    if (continueI2S) *continueI2S = false;
    if (!outBuff || validSamples <= 0) return;

    if (!audio_pcm_probe_logged) {
        int16_t peak = 0;
        for (int32_t i = 0; i < validSamples; ++i) {
            int16_t sample = outBuff[i];
            int16_t abs_sample = sample < 0 ? (int16_t)-sample : sample;
            if (abs_sample > peak) peak = abs_sample;
        }

        Serial.printf("[AudioPlayer] PCM probe: samples=%ld peak=%d\n", (long)validSamples, (int)peak);
        audio_pcm_probe_logged = true;
    }

    if (!audio_codec_rate_synced) {
        uint32_t sample_rate = audio.getSampleRate();
        uint8_t bits_per_sample = audio.getBitsPerSample();
        if (sample_rate == 0 || bits_per_sample == 0) return;

        if (!init_i2s_output(sample_rate) || !init_es8311_output()) {
            Serial.println("[AudioPlayer] Failed to sync I2S/ES8311 from PCM callback");
            return;
        }

        audio_codec_rate_synced = true;
        Serial.printf("[AudioPlayer] Codec synced (%s): SR=%lu bps=%u ch=%u\n",
                      AUDIO_PLAYER_BUILD_TAG,
                      (unsigned long)sample_rate,
                      (unsigned)bits_per_sample,
                      (unsigned)audio.getChannels());
    }

    if (!audio_i2s_ready) return;

    int channels = audio.getChannels();
    if (channels <= 1) {
        int32_t frames = validSamples;
        if (frames > static_cast<int32_t>(sizeof(mono_expand_buffer) / (2 * sizeof(int16_t)))) {
            frames = static_cast<int32_t>(sizeof(mono_expand_buffer) / (2 * sizeof(int16_t)));
        }
        for (int32_t i = 0; i < frames; ++i) {
            mono_expand_buffer[i * 2] = outBuff[i];
            mono_expand_buffer[i * 2 + 1] = outBuff[i];
        }
        audio_i2s.write(reinterpret_cast<const uint8_t *>(mono_expand_buffer), frames * 2 * sizeof(int16_t));
        return;
    }

    audio_i2s.write(reinterpret_cast<const uint8_t *>(outBuff), validSamples * sizeof(int16_t));
}

static void audio_info_log(Audio::msg_t msg) {
    if (!msg.msg) return;

    switch (msg.e) {
        case Audio::evt_eof:
            is_playing_flag = false;
            Serial.printf("[AudioPlayer] EOF: %s\n", msg.msg);
            break;
        case Audio::evt_log:
            Serial.printf("[AudioPlayer] %s\n", msg.msg);
            break;
        default:
            Serial.printf("[AudioPlayer] %s: %s\n", msg.s ? msg.s : "event", msg.msg);
            break;
    }
}

static bool init_es8311_output() {
    if (!audio_codec) {
        audio_codec = es8311_create(ES8311_I2C_NUM, ES8311_ADDRRES_0);
        if (!audio_codec) {
            Serial.println("[AudioPlayer] es8311_create failed");
            return false;
        }
    }

    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = static_cast<int>(audio_i2s_rate * 256),
        .sample_frequency = static_cast<int>(audio_i2s_rate),
    };

    if (es8311_init(audio_codec, &clk, ES8311_RESOLUTION_16, ES8311_RESOLUTION_16) != ESP_OK) {
        Serial.println("[AudioPlayer] es8311_init failed");
        return false;
    }
    if (es8311_sample_frequency_config(audio_codec, clk.mclk_frequency, clk.sample_frequency) != ESP_OK) {
        Serial.println("[AudioPlayer] es8311_sample_frequency_config failed");
        return false;
    }
    if (es8311_microphone_config(audio_codec, false) != ESP_OK) {
        Serial.println("[AudioPlayer] es8311_microphone_config failed");
        return false;
    }
    if (es8311_voice_volume_set(audio_codec, AUDIO_CODEC_VOLUME, NULL) != ESP_OK) {
        Serial.println("[AudioPlayer] es8311_voice_volume_set failed");
        return false;
    }

    Serial.printf("[AudioPlayer] ES8311 configured (%s): SR=%lu vol=%d\n",
                  AUDIO_PLAYER_BUILD_TAG,
                  (unsigned long)audio_i2s_rate,
                  AUDIO_CODEC_VOLUME);
    return true;
}

extern "C" void audio_player_init() {
    if (audio_init_done) return;

    pinMode(PA_CTRL_PIN, OUTPUT);
    set_audio_amp_enabled(false);
    delay(10);

    Audio::audio_info_callback = audio_info_log;
    audio.setVolume(21);

    audio_init_done = true;
    Serial.printf("[AudioPlayer] Init build: %s\n", AUDIO_PLAYER_BUILD_TAG);
    Serial.println("[AudioPlayer] Init complete");
}

extern "C" void audio_player_play_file(const char *path) {
    if (!path || !*path) return;
    if (!SD.exists(path)) {
        Serial.printf("[AudioPlayer] File not found: %s\n", path);
        return;
    }

    if (audio_output_started || is_playing_flag || audio.isRunning()) {
        audio_player_stop();
    }
    audio_pcm_probe_logged = false;
    audio_codec_rate_synced = false;
    delay(100);

    init_i2s_output(44100);
    set_audio_amp_enabled(true);
    delay(10);
    if (!init_es8311_output()) {
        Serial.println("[AudioPlayer] ES8311 init failed before playback");
    }
    audio.setPinout(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    delay(20);

    delay(50);
    
    if (!audio.connecttoFS(SD, path)) {
        Serial.printf("[AudioPlayer] Failed to start decode: %s\n", path);
        audio_output_started = false;
        return;
    }

    audio_output_started = true;
    is_playing_flag = true;
    Serial.printf("[AudioPlayer] Playing (MP3): %s\n", path);
}

extern "C" void audio_player_stop() {
    if (audio_output_started || audio.isRunning()) {
        audio.stopSong();
    }
    set_audio_amp_enabled(false);
    if (audio_i2s_ready) {
        audio_i2s.end();
        audio_i2s_ready = false;
        audio_i2s_rate = 0;
    }
    audio_codec_rate_synced = false;
    audio_output_started = false;
    is_playing_flag = false;
}

extern "C" bool audio_player_is_playing() {
    return is_playing_flag && audio.isRunning();
}

extern "C" void audio_player_task() {
    if (!is_playing_flag) return;

    audio.loop();
    
    if (!audio.isRunning()) {
        set_audio_amp_enabled(false);
        audio_codec_rate_synced = false;
        audio_output_started = false;
        is_playing_flag = false;
        Serial.println("[AudioPlayer] Playback finished");
    }
}
