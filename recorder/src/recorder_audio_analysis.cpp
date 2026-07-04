#include "recorder_audio_analysis.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace {

constexpr uint32_t kSampleRate = 16000;
constexpr float kDbfsMin = -60.0f;
constexpr float kDbfsMax = 0.0f;
constexpr float kSplOffset = 94.0f;
constexpr float kSplDisplayMin = 30.0f;
constexpr float kSplDisplayMax = 120.0f;
constexpr float kSpecPeakThreshold = 1e-6f;
constexpr float kLevelEmaAlpha = 0.15f;
constexpr float kBarEmaAlpha = 0.35f;
constexpr uint32_t kFftIntervalMs = 50;

float fft_real[RECORDER_FFT_SIZE];
float fft_imag[RECORDER_FFT_SIZE];
float hann_window[RECORDER_FFT_SIZE];
float ring_buffer[RECORDER_FFT_SIZE];
size_t ring_write = 0;
bool ring_full = false;

float smoothed_dbfs = kDbfsMin;
float smoothed_bars[RECORDER_SPECTRUM_BARS] = {};
uint8_t spectrum_bars[RECORDER_SPECTRUM_BARS] = {};

uint8_t bar_bin_low[RECORDER_SPECTRUM_BARS];
uint8_t bar_bin_high[RECORDER_SPECTRUM_BARS];

uint32_t last_fft_ms = 0;
bool windows_ready = false;

void init_windows_and_bins() {
    if (windows_ready) {
        return;
    }

    for (int i = 0; i < RECORDER_FFT_SIZE; ++i) {
        hann_window[i] = 0.5f * (1.0f - cosf(2.0f * PI * (float)i / (float)(RECORDER_FFT_SIZE - 1)));
    }

    const float f_min = 80.0f;
    const float f_max = 7500.0f;
    const float bin_hz = (float)kSampleRate / (float)RECORDER_FFT_SIZE;
    const float log_ratio = logf(f_max / f_min);

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        const float f_low = f_min * expf(log_ratio * (float)b / (float)RECORDER_SPECTRUM_BARS);
        const float f_high = f_min * expf(log_ratio * (float)(b + 1) / (float)RECORDER_SPECTRUM_BARS);
        int bin_low = (int)floorf(f_low / bin_hz);
        int bin_high = (int)ceilf(f_high / bin_hz);
        if (bin_low < 1) {
            bin_low = 1;
        }
        if (bin_high > (RECORDER_FFT_SIZE / 2) - 1) {
            bin_high = (RECORDER_FFT_SIZE / 2) - 1;
        }
        if (bin_high < bin_low) {
            bin_high = bin_low;
        }
        bar_bin_low[b] = (uint8_t)bin_low;
        bar_bin_high[b] = (uint8_t)bin_high;
    }

    windows_ready = true;
}

void bit_reverse(float *real, float *imag, int n) {
    int j = 0;
    for (int i = 1; i < n; ++i) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            const float tr = real[i];
            const float ti = imag[i];
            real[i] = real[j];
            imag[i] = imag[j];
            real[j] = tr;
            imag[j] = ti;
        }
    }
}

void fft_inplace(float *real, float *imag, int n) {
    bit_reverse(real, imag, n);

    for (int len = 2; len <= n; len <<= 1) {
        const float angle = -2.0f * PI / (float)len;
        const float wlen_re = cosf(angle);
        const float wlen_im = sinf(angle);
        for (int i = 0; i < n; i += len) {
            float w_re = 1.0f;
            float w_im = 0.0f;
            for (int j = 0; j < len / 2; ++j) {
                const float u_re = real[i + j];
                const float u_im = imag[i + j];
                const float v_re = real[i + j + len / 2] * w_re - imag[i + j + len / 2] * w_im;
                const float v_im = real[i + j + len / 2] * w_im + imag[i + j + len / 2] * w_re;

                real[i + j] = u_re + v_re;
                imag[i + j] = u_im + v_im;
                real[i + j + len / 2] = u_re - v_re;
                imag[i + j + len / 2] = u_im - v_im;

                const float next_w_re = w_re * wlen_re - w_im * wlen_im;
                w_im = w_re * wlen_im + w_im * wlen_re;
                w_re = next_w_re;
            }
        }
    }
}

void push_mono_sample(float sample) {
    ring_buffer[ring_write] = sample;
    ring_write = (ring_write + 1) % RECORDER_FFT_SIZE;
    if (ring_write == 0) {
        ring_full = true;
    }
}

void compute_spectrum() {
    size_t start = ring_full ? ring_write : 0;
    const size_t count = ring_full ? RECORDER_FFT_SIZE : ring_write;
    if (count < RECORDER_FFT_SIZE) {
        return;
    }

    for (int i = 0; i < RECORDER_FFT_SIZE; ++i) {
        const size_t idx = (start + (size_t)i) % RECORDER_FFT_SIZE;
        fft_real[i] = ring_buffer[idx] * hann_window[i];
        fft_imag[i] = 0.0f;
    }

    fft_inplace(fft_real, fft_imag, RECORDER_FFT_SIZE);

    float band_linear[RECORDER_SPECTRUM_BARS];
    float peak = 0.0f;

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float sum_sq = 0.0f;
        for (int bin = bar_bin_low[b]; bin <= bar_bin_high[b]; ++bin) {
            const float re = fft_real[bin];
            const float im = fft_imag[bin];
            sum_sq += re * re + im * im;
        }
        band_linear[b] = sqrtf(sum_sq);
        if (band_linear[b] > peak) {
            peak = band_linear[b];
        }
    }

    static uint32_t last_debug_ms = 0;
    uint8_t max_bar = 0;

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float target = 0.0f;
        if (peak > kSpecPeakThreshold) {
            target = 100.0f * band_linear[b] / peak;
            target = sqrtf(target / 100.0f) * 100.0f;
        }
        smoothed_bars[b] += kBarEmaAlpha * (target - smoothed_bars[b]);
        if (smoothed_bars[b] < 0.0f) {
            smoothed_bars[b] = 0.0f;
        }
        if (smoothed_bars[b] > 100.0f) {
            smoothed_bars[b] = 100.0f;
        }
        spectrum_bars[b] = (uint8_t)smoothed_bars[b];
        if (spectrum_bars[b] > max_bar) {
            max_bar = spectrum_bars[b];
        }
    }

    const uint32_t now_ms = millis();
    if (now_ms - last_debug_ms >= 1000) {
        Serial.printf("[Recorder] spectrum peak=%.6f max_bar=%u\n", peak, (unsigned)max_bar);
        last_debug_ms = now_ms;
    }
}

float dbfs_to_spl(float dbfs) {
    float spl = dbfs + kSplOffset;
    if (spl < kSplDisplayMin) {
        spl = kSplDisplayMin;
    }
    if (spl > kSplDisplayMax) {
        spl = kSplDisplayMax;
    }
    return spl;
}

float spl_to_bar_pct(float spl) {
    const float norm = (spl - kSplDisplayMin) / (kSplDisplayMax - kSplDisplayMin);
    if (norm <= 0.0f) {
        return 0.0f;
    }
    if (norm >= 1.0f) {
        return 100.0f;
    }
    return norm * 100.0f;
}

} // namespace

void recorder_audio_analysis_reset(void) {
    init_windows_and_bins();
    ring_write = 0;
    ring_full = false;
    smoothed_dbfs = kDbfsMin;
    memset(smoothed_bars, 0, sizeof(smoothed_bars));
    memset(spectrum_bars, 0, sizeof(spectrum_bars));
    last_fft_ms = 0;
}

void recorder_audio_analysis_feed(const int16_t *samples, size_t sample_count) {
    if (!samples || sample_count == 0) {
        return;
    }

    init_windows_and_bins();

    double sum_sq = 0.0;
    size_t mono_count = 0;

    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        // Waveshare watch routes microphones to the ES7210 right slot.
        const int16_t mic_sample = samples[i + 1];
        const float mono = (float)mic_sample / 32768.0f;
        sum_sq += (double)mono * (double)mono;
        ++mono_count;
        push_mono_sample(mono);
    }

    if (mono_count == 0) {
        return;
    }

    const float rms = sqrtf((float)(sum_sq / (double)mono_count));
    float dbfs = 20.0f * log10f(rms + 1e-9f);
    if (dbfs < kDbfsMin) {
        dbfs = kDbfsMin;
    }
    if (dbfs > kDbfsMax) {
        dbfs = kDbfsMax;
    }
    smoothed_dbfs += kLevelEmaAlpha * (dbfs - smoothed_dbfs);
}

void recorder_audio_analysis_update(uint32_t now_ms) {
    if (last_fft_ms != 0 && (now_ms - last_fft_ms) < kFftIntervalMs) {
        return;
    }
    last_fft_ms = now_ms;
    compute_spectrum();
}

float recorder_audio_analysis_get_db(void) {
    return dbfs_to_spl(smoothed_dbfs);
}

uint8_t recorder_audio_analysis_get_level_bar_pct(void) {
    return (uint8_t)spl_to_bar_pct(dbfs_to_spl(smoothed_dbfs));
}

void recorder_audio_analysis_get_spectrum(uint8_t *bars, size_t count) {
    if (!bars || count == 0) {
        return;
    }
    const size_t n = count < RECORDER_SPECTRUM_BARS ? count : RECORDER_SPECTRUM_BARS;
    memcpy(bars, spectrum_bars, n);
}
