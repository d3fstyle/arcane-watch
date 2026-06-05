#include "i2s_audio_player.h"

#include <Arduino.h>
#include <SD.h>
#include <Wire.h>
#include <ESP_I2S.h>

#if defined __has_include && __has_include("mp3dec.h")
  #include <mp3dec.h>
  #define HAS_MP3_DECODER 1
#else
  #define HAS_MP3_DECODER 0
#endif

#include "pin_config.h"
#include "recorder/src/es8311.h"

static bool audio_init_done = false;
static volatile bool is_playing_flag = false;
static bool audio_codec_ready = false;
static constexpr bool PA_ACTIVE_LEVEL = HIGH;
static constexpr const char *AUDIO_PLAYER_BUILD_TAG = "waveshare_es8311_v1";
static constexpr int AUDIO_CODEC_VOLUME = 80;
static constexpr uint32_t AUDIO_DRAIN_DELAY_MS = 250;

static I2SClass i2s;
static es8311_handle_t audio_codec = nullptr;
static int16_t *mono_to_stereo_buffer = nullptr;
static size_t mono_to_stereo_buffer_samples = 0;
static audio_player_output_t current_output = AUDIO_PLAYER_OUTPUT_BOTH;

static int8_t get_i2s_slot_mask() {
    switch (current_output) {
        case AUDIO_PLAYER_OUTPUT_LEFT:
            return I2S_STD_SLOT_LEFT;
        case AUDIO_PLAYER_OUTPUT_RIGHT:
            return I2S_STD_SLOT_RIGHT;
        case AUDIO_PLAYER_OUTPUT_BOTH:
        default:
            return I2S_STD_SLOT_BOTH;
    }
}

static const char *get_output_name() {
    switch (current_output) {
        case AUDIO_PLAYER_OUTPUT_LEFT:
            return "LEFT";
        case AUDIO_PLAYER_OUTPUT_RIGHT:
            return "RIGHT";
        case AUDIO_PLAYER_OUTPUT_BOTH:
        default:
            return "BOTH";
    }
}

static bool write_es8311_reg(uint8_t reg, uint8_t value) {
    Wire.beginTransmission(ES8311_ADDRRES_0);
    Wire.write(reg);
    Wire.write(value);
    return Wire.endTransmission() == 0;
}

static uint8_t read_es8311_reg(uint8_t reg) {
    Wire.beginTransmission(ES8311_ADDRRES_0);
    Wire.write(reg);
    Wire.endTransmission(false);

    uint8_t value = 0;
    Wire.requestFrom((uint8_t)ES8311_ADDRRES_0, (uint8_t)1, (uint8_t)true);
    if (Wire.available()) {
        value = Wire.read();
    }
    return value;
}

static void log_es8311_core_regs(const char *tag) {
    Serial.printf("[AudioPlayer] %s ES8311 regs: R01=0x%02X R06=0x%02X R09=0x%02X R0A=0x%02X R0D=0x%02X R32=0x%02X\n",
                  tag,
                  read_es8311_reg(0x01),
                  read_es8311_reg(0x06),
                  read_es8311_reg(0x09),
                  read_es8311_reg(0x0A),
                  read_es8311_reg(0x0D),
                  read_es8311_reg(0x32));
}

static void set_audio_amp_enabled(bool enabled) {
    if (enabled) {
        Serial.println("[AudioPlayer] Enabling audio amp");
        digitalWrite(PA_CTRL_PIN, PA_ACTIVE_LEVEL);
        delay(50);
    } else {
        Serial.println("[AudioPlayer] Disabling audio amp");
        digitalWrite(PA_CTRL_PIN, !PA_ACTIVE_LEVEL);
        delay(10);
    }
}

static bool init_es8311_for_playback(uint32_t sample_rate, uint8_t bits_per_sample) {
    es8311_resolution_t resolution = ES8311_RESOLUTION_16;
    switch (bits_per_sample) {
        case 16: resolution = ES8311_RESOLUTION_16; break;
        case 18: resolution = ES8311_RESOLUTION_18; break;
        case 20: resolution = ES8311_RESOLUTION_20; break;
        case 24: resolution = ES8311_RESOLUTION_24; break;
        case 32: resolution = ES8311_RESOLUTION_32; break;
        default:
            Serial.printf("[AudioPlayer] Unsupported bits per sample: %u\n", (unsigned)bits_per_sample);
            return false;
    }

    if (!audio_codec_ready) {
        Wire.begin(IIC_SDA, IIC_SCL, 100000);
        Wire.beginTransmission(ES8311_ADDRRES_0);
        if (Wire.endTransmission() != 0) {
            Serial.println("[AudioPlayer] ES8311 not found");
            return false;
        }
        audio_codec_ready = true;
    }

    Serial.printf("[AudioPlayer] Configuring ES8311: SR=%lu bps=%u ch=2 slot=%s\n",
                  (unsigned long)sample_rate, (unsigned)bits_per_sample, get_output_name());

    if (!audio_codec) {
        audio_codec = es8311_create(0, ES8311_ADDRRES_0);
    }
    if (!audio_codec) {
        Serial.println("[AudioPlayer] es8311_create failed");
        return false;
    }

    const es8311_clock_config_t clk = {
        .mclk_inverted = false,
        .sclk_inverted = false,
        .mclk_from_mclk_pin = true,
        .mclk_frequency = static_cast<int>(sample_rate * 256),
        .sample_frequency = static_cast<int>(sample_rate),
    };

    esp_err_t err = es8311_init(audio_codec, &clk, resolution, resolution);
    if (err != ESP_OK) {
        Serial.printf("[AudioPlayer] es8311_init failed: %d\n", (int)err);
        return false;
    }

    err = es8311_sample_frequency_config(audio_codec, (int)(sample_rate * 256), (int)sample_rate);
    if (err != ESP_OK) {
        Serial.printf("[AudioPlayer] es8311_sample_frequency_config failed: %d\n", (int)err);
        return false;
    }

    uint8_t reg09 = read_es8311_reg(0x09);
    uint8_t reg0a = read_es8311_reg(0x0A);
    reg09 &= static_cast<uint8_t>(~(0x07 << 2));
    reg0a &= static_cast<uint8_t>(~(0x07 << 2));
    switch (bits_per_sample) {
        case 16: reg09 |= (3 << 2); reg0a |= (3 << 2); break;
        case 18: reg09 |= (2 << 2); reg0a |= (2 << 2); break;
        case 20: reg09 |= (1 << 2); reg0a |= (1 << 2); break;
        case 24: reg09 |= (0 << 2); reg0a |= (0 << 2); break;
        case 32: reg09 |= (4 << 2); reg0a |= (4 << 2); break;
        default: return false;
    }
    if (!write_es8311_reg(0x09, reg09) || !write_es8311_reg(0x0A, reg0a)) {
        Serial.println("[AudioPlayer] Failed to set ES8311 bit depth");
        return false;
    }

    if (!write_es8311_reg(0x01, 0x3F)) return false;
    if (!write_es8311_reg(0x0D, 0x01)) return false;
    if (!write_es8311_reg(0x0E, 0x02)) return false;
    if (!write_es8311_reg(0x12, 0x00)) return false;
    if (!write_es8311_reg(0x13, 0x10)) return false;
    if (!write_es8311_reg(0x1C, 0x6A)) return false;
    if (!write_es8311_reg(0x37, 0x08)) return false;

    int volume_set = 0;
    err = es8311_voice_volume_set(audio_codec, AUDIO_CODEC_VOLUME, &volume_set);
    if (err != ESP_OK) {
        Serial.printf("[AudioPlayer] es8311_voice_volume_set failed: %d\n", (int)err);
        return false;
    }

    Serial.printf("[AudioPlayer] ES8311 configured: SR=%lu vol=%d ch=%u DAC=on\n",
                  (unsigned long)sample_rate, volume_set, 2u);
    log_es8311_core_regs("Post-config");
    return true;
}

static bool init_i2s_and_codec(uint32_t sample_rate, uint8_t bits_per_sample, uint8_t channels) {
    (void)channels;

    if (!init_es8311_for_playback(sample_rate, bits_per_sample)) {
        Serial.println("[AudioPlayer] ES8311 init failed");
        return false;
    }

    delay(50);

    i2s_data_bit_width_t bit_width = (bits_per_sample >= 24) ? I2S_DATA_BIT_WIDTH_32BIT : I2S_DATA_BIT_WIDTH_16BIT;
    i2s_slot_mode_t slot_mode = I2S_SLOT_MODE_STEREO;

    i2s.end();
    i2s.setPins(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_DSDIN_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    if (!i2s.begin(I2S_MODE_STD, sample_rate, bit_width, slot_mode, get_i2s_slot_mask())) {
        Serial.printf("[AudioPlayer] I2S begin failed: sr=%lu bps=%u slot=%s err=%d\n",
                      (unsigned long)sample_rate,
                      (unsigned)bits_per_sample,
                      get_output_name(),
                      i2s.lastError());
        return false;
    }

    Serial.printf("[AudioPlayer] I2S ready: SR=%lu bps=%u slot=%s\n",
                  (unsigned long)sample_rate,
                  (unsigned)bits_per_sample,
                  get_output_name());

    return true;
}

static int16_t *ensure_mono_to_stereo_buffer(size_t mono_samples) {
    const size_t stereo_samples = mono_samples * 2;
    if (mono_to_stereo_buffer && mono_to_stereo_buffer_samples >= stereo_samples) {
        return mono_to_stereo_buffer;
    }

    int16_t *new_buffer = (int16_t *)realloc(mono_to_stereo_buffer, stereo_samples * sizeof(int16_t));
    if (!new_buffer) {
        Serial.printf("[AudioPlayer] Failed to allocate mono->stereo buffer for %u samples\n",
                      (unsigned)stereo_samples);
        return nullptr;
    }

    mono_to_stereo_buffer = new_buffer;
    mono_to_stereo_buffer_samples = stereo_samples;
    return mono_to_stereo_buffer;
}

static void play_test_tone(uint32_t sample_rate, uint8_t channels, size_t duration_ms) {
    const size_t samples_per_channel = (sample_rate * duration_ms) / 1000;
    const int16_t amplitude = 16000;
    
    uint8_t *buffer = nullptr;
    size_t buffer_size = 0;
    
    if (channels >= 2) {
        buffer_size = samples_per_channel * 2 * sizeof(int16_t);
        buffer = (uint8_t *)malloc(buffer_size);
        if (!buffer) return;
        int16_t *ptr = (int16_t *)buffer;
        for (size_t i = 0; i < samples_per_channel; i++) {
            float t = (float)i * 1000.0f / (float)sample_rate;
            int16_t sample = (int16_t)(amplitude * sinf(2.0f * 3.14159f * 1000.0f * t));
            *ptr++ = sample;
            *ptr++ = sample;
        }
    } else {
        buffer_size = samples_per_channel * sizeof(int16_t);
        buffer = (uint8_t *)malloc(buffer_size);
        if (!buffer) return;
        int16_t *ptr = (int16_t *)buffer;
        for (size_t i = 0; i < samples_per_channel; i++) {
            float t = (float)i * 1000.0f / (float)sample_rate;
            *ptr++ = (int16_t)(amplitude * sinf(2.0f * 3.14159f * 1000.0f * t));
        }
    }

    size_t written = i2s.write(buffer, buffer_size);
    Serial.printf("[AudioPlayer] Test tone write: %u bytes\n", (unsigned)written);
    if (written != buffer_size) {
        Serial.printf("[AudioPlayer] Test tone I2S write mismatch: wrote %u of %u bytes\n",
                      (unsigned)written, (unsigned)buffer_size);
    }
    free(buffer);
}

#if HAS_MP3_DECODER
static bool play_mp3_from_buffer(uint8_t *src, size_t src_len) {
    if (!src || src_len == 0) return false;

    int16_t outBuf[MAX_NCHAN * MAX_NGRAN * MAX_NSAMP];
    uint8_t *readPtr = src;
    int bytesAvailable = src_len;
    int err = 0, offset = 0;
    MP3FrameInfo frameInfo;
    HMP3Decoder decoder = NULL;
    bool success = false;
    bool configured = false;

    decoder = MP3InitDecoder();
    if (decoder == NULL) {
        Serial.println("[AudioPlayer] Could not allocate MP3 decoder");
        return false;
    }

    do {
        offset = MP3FindSyncWord(readPtr, bytesAvailable);
        if (offset < 0) {
            break;
        }
        readPtr += offset;
        bytesAvailable -= offset;

        err = MP3Decode(decoder, &readPtr, &bytesAvailable, outBuf, 0);
        if (err) {
            Serial.printf("[AudioPlayer] MP3 Decode ERROR: %d\n", err);
            continue;
        } else {
            MP3GetLastFrameInfo(decoder, &frameInfo);

            if (!configured) {
                uint8_t bits  = (uint8_t)frameInfo.bitsPerSample;
                uint8_t chans = (uint8_t)frameInfo.nChans;
                uint32_t rate = (uint32_t)frameInfo.samprate;

                Serial.printf("[AudioPlayer] MP3 Info: SR=%lu bps=%u ch=%u\n",
                              (unsigned long)rate, (unsigned)bits, (unsigned)chans);

                if (!init_i2s_and_codec(rate, bits, chans)) {
                    Serial.println("[AudioPlayer] Failed to configure audio hardware");
                    break;
                }

                configured = true;
            }

            size_t written = 0;
            size_t dataSize = 0;

            if (frameInfo.nChans == 1) {
                static bool loggedMonoMix = false;
                if (!loggedMonoMix) {
                    Serial.println("[AudioPlayer] MP3 mono detected, duplicating to stereo output");
                    loggedMonoMix = true;
                }
                const size_t monoSamples = frameInfo.outputSamps;
                int16_t *stereoBuf = ensure_mono_to_stereo_buffer(monoSamples);
                if (!stereoBuf) {
                    break;
                }
                for (size_t i = 0; i < monoSamples; ++i) {
                    stereoBuf[i * 2] = outBuf[i];
                    stereoBuf[i * 2 + 1] = outBuf[i];
                }
                dataSize = monoSamples * 2 * sizeof(int16_t);
                written = i2s.write((uint8_t *)stereoBuf, dataSize);
            } else {
                dataSize = (frameInfo.bitsPerSample / 8) * frameInfo.outputSamps;
                written = i2s.write((uint8_t *)outBuf, dataSize);
            }

            static bool loggedWriteSize = false;
            if (!loggedWriteSize) {
                Serial.printf("[AudioPlayer] First audio write: %u bytes\n", (unsigned)written);
                loggedWriteSize = true;
            }

            if (written != dataSize) {
                Serial.printf("[AudioPlayer] I2S write mismatch: wrote %u of %u bytes\n",
                              (unsigned)written, (unsigned)dataSize);
            }
            success = true;
        }
    } while (true);

    MP3FreeDecoder(decoder);
    return success;
}
#else
static bool play_mp3_from_buffer(uint8_t *src, size_t src_len) {
    (void)src;
    (void)src_len;
    Serial.println("[AudioPlayer] MP3 decoder not available");
    return false;
}
#endif

extern "C" void audio_player_init() {
    if (audio_init_done) return;

    pinMode(PA_CTRL_PIN, OUTPUT);
    set_audio_amp_enabled(false);
    delay(10);

    i2s.setPins(I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_DSDIN_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);

    bool ok = i2s.begin(I2S_MODE_STD, 44100, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO, get_i2s_slot_mask());
    if (!ok) {
        Serial.println("[AudioPlayer] I2S begin failed");
    } else {
        Serial.println("[AudioPlayer] I2S initialized");
    }

    audio_init_done = true;
    Serial.printf("[AudioPlayer] Init build: %s\n", AUDIO_PLAYER_BUILD_TAG);
#if HAS_MP3_DECODER
    Serial.println("[AudioPlayer] MP3 decoder available");
#else
    Serial.println("[AudioPlayer] MP3 decoder NOT available; test tones can work but MP3 playback will fail");
#endif
    Serial.printf("[AudioPlayer] Pinout: SCLK=%d, LRCK=%d, SDOUT=%d, MCLK=%d\n",
                  I2S_SCLK_PIN, I2S_LRCK_PIN, I2S_ASDOUT_PIN, I2S_MCLK_PIN);
    Serial.printf("[AudioPlayer] PA control: pin=%d active=%s\n",
                  PA_CTRL_PIN,
                  PA_ACTIVE_LEVEL == HIGH ? "HIGH" : "LOW");
    Serial.println("[AudioPlayer] Init complete");
}

extern "C" void audio_player_play_file(const char *path) {
    if (!path || !*path) return;
    if (!SD.exists(path)) {
        Serial.printf("[AudioPlayer] File not found: %s\n", path);
        return;
    }

    File file = SD.open(path, FILE_READ);
    if (!file) {
        Serial.printf("[AudioPlayer] Failed to open: %s\n", path);
        return;
    }

    size_t fileSize = file.size();
    if (fileSize == 0) {
        Serial.printf("[AudioPlayer] Empty file: %s\n", path);
        file.close();
        return;
    }

    Serial.printf("[AudioPlayer] Loading MP3 (%u bytes): %s\n", (unsigned)fileSize, path);

    uint8_t *buffer = (uint8_t *)malloc(fileSize);
    if (!buffer) {
        Serial.println("[AudioPlayer] Failed to allocate memory for MP3");
        file.close();
        return;
    }

    size_t bytesRead = file.read(buffer, fileSize);
    file.close();

    if (bytesRead != fileSize) {
        Serial.println("[AudioPlayer] Failed to read complete file");
        free(buffer);
        return;
    }

    is_playing_flag = true;
    set_audio_amp_enabled(true);

    bool played = play_mp3_from_buffer(buffer, fileSize);

    if (!played) {
        Serial.println("[AudioPlayer] Playback failed");
    }

    delay(AUDIO_DRAIN_DELAY_MS);

    free(buffer);

    is_playing_flag = false;
    set_audio_amp_enabled(false);
    Serial.println("[AudioPlayer] Playback finished");
}

extern "C" void audio_player_set_output(audio_player_output_t output) {
    current_output = output;
    Serial.printf("[AudioPlayer] Output slot set: %s\n", get_output_name());
}

extern "C" void audio_player_play_test_tone() {
    audio_player_play_test_tone_ms(1000);
}

extern "C" void audio_player_play_test_tone_ms(uint32_t duration_ms) {
    if (!init_i2s_and_codec(44100, 16, 2)) {
        Serial.println("[AudioPlayer] Failed to configure for test tone");
        return;
    }

    Serial.printf("[AudioPlayer] Playing 1kHz test tone for %lu ms on %s...\n",
                  (unsigned long)duration_ms, get_output_name());
    set_audio_amp_enabled(true);
    is_playing_flag = true;

    play_test_tone(44100, 2, duration_ms);

    delay(AUDIO_DRAIN_DELAY_MS);

    is_playing_flag = false;
    set_audio_amp_enabled(false);
    Serial.println("[AudioPlayer] Test tone finished");
}

extern "C" void audio_player_stop() {
    is_playing_flag = false;
    set_audio_amp_enabled(false);
}

extern "C" bool audio_player_is_playing() {
    return is_playing_flag;
}

extern "C" void audio_player_task() {
}
