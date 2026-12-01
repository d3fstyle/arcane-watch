#include "recorder_audio_analysis.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace {

constexpr uint32_t kSampleRate = 16000;
constexpr float kDbfsMin = -60.0f;
constexpr float kDbfsMax = 0.0f;
// Approximate SPL: 0 dBFS ≈ 94 dB SPL at 0 dB mic gain (uncalibrated).
// ES7210 MIC PGA is programmed for +37.5 dB (reg 0x43/0x44 = select|14).
constexpr float kSplRefAt0dBGain = 94.0f;
constexpr float kEs7210PgaGainDb = 37.5f;
constexpr float kSplOffset = kSplRefAt0dBGain - kEs7210PgaGainDb;
constexpr float kSplDisplayMin = 30.0f;
constexpr float kSplDisplayMax = 120.0f;
// Absolute spectrum scale in dBFS (mean band magnitude), not peak-relative.
constexpr float kSpecDbMin = -70.0f;
constexpr float kSpecDbMax = -10.0f;
constexpr float kLevelEmaAlpha = 0.15f;
constexpr float kBarEmaAlpha = 0.35f;
constexpr uint32_t kFftIntervalMs = 50;

float fft_real[RECORDER_FFT_SIZE];
float fft_imag[RECORDER_FFT_SIZE];
float hann_window[RECORDER_FFT_SIZE];
float hann_window_sum = 0.0f;
float ring_buffer[RECORDER_FFT_SIZE];
size_t ring_write = 0;
bool ring_full = false;

float smoothed_dbfs = kDbfsMin;
float smoothed_bars[RECORDER_SPECTRUM_BARS] = {};
uint8_t spectrum_bars[RECORDER_SPECTRUM_BARS] = {};

uint16_t bar_bin_low[RECORDER_SPECTRUM_BARS];
uint16_t bar_bin_high[RECORDER_SPECTRUM_BARS];

uint32_t last_fft_ms = 0;
bool windows_ready = false;

void init_windows_and_bins() {
    if (windows_ready) {
        return;
    }

    hann_window_sum = 0.0f;
    for (int i = 0; i < RECORDER_FFT_SIZE; ++i) {
        hann_window[i] = 0.5f * (1.0f - cosf(2.0f * PI * (float)i / (float)(RECORDER_FFT_SIZE - 1)));
        hann_window_sum += hann_window[i];
    }
    if (hann_window_sum < 1.0f) {
        hann_window_sum = (float)RECORDER_FFT_SIZE;
    }

    const float f_min = 80.0f;
    const float f_max = 7500.0f;
    const float bin_hz = (float)kSampleRate / (float)RECORDER_FFT_SIZE;
    const float log_ratio = logf(f_max / f_min);
    const int max_bin = (RECORDER_FFT_SIZE / 2) - 1;

    int edges[RECORDER_SPECTRUM_BARS + 1];
    for (int b = 0; b <= RECORDER_SPECTRUM_BARS; ++b) {
        const float freq = f_min * expf(log_ratio * (float)b / (float)RECORDER_SPECTRUM_BARS);
        int edge = (int)lroundf(freq / bin_hz);
        if (edge < 1) {
            edge = 1;
        }
        if (edge > max_bin + 1) {
            edge = max_bin + 1;
        }
        edges[b] = edge;
    }

    // Force strictly increasing exclusive edges so bars never share bins.
    for (int b = 1; b <= RECORDER_SPECTRUM_BARS; ++b) {
        if (edges[b] <= edges[b - 1]) {
            edges[b] = edges[b - 1] + 1;
        }
    }
    if (edges[RECORDER_SPECTRUM_BARS] > max_bin + 1) {
        edges[RECORDER_SPECTRUM_BARS] = max_bin + 1;
        for (int b = RECORDER_SPECTRUM_BARS - 1; b >= 0; --b) {
            if (edges[b] >= edges[b + 1]) {
                edges[b] = edges[b + 1] - 1;
            }
            if (edges[b] < 1) {
                edges[b] = 1;
            }
        }
    }

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        int bin_low = edges[b];
        int bin_high = edges[b + 1] - 1;
        if (bin_high < bin_low) {
            bin_high = bin_low;
        }
        if (bin_high > max_bin) {
            bin_high = max_bin;
        }
        bar_bin_low[b] = (uint16_t)bin_low;
        bar_bin_high[b] = (uint16_t)bin_high;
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

float band_db_to_bar_pct(float band_db) {
    const float norm = (band_db - kSpecDbMin) / (kSpecDbMax - kSpecDbMin);
    if (norm <= 0.0f) {
        return 0.0f;
    }
    if (norm >= 1.0f) {
        return 100.0f;
    }
    return norm * 100.0f;
}

void compute_spectrum() {
    size_t start = ring_full ? ring_write : 0;
    const size_t count = ring_full ? RECORDER_FFT_SIZE : ring_write;
    if (count < RECORDER_FFT_SIZE) {
        return;
    }

    float mean = 0.0f;
    for (int i = 0; i < RECORDER_FFT_SIZE; ++i) {
        const size_t idx = (start + (size_t)i) % RECORDER_FFT_SIZE;
        mean += ring_buffer[idx];
    }
    mean /= (float)RECORDER_FFT_SIZE;

    for (int i = 0; i < RECORDER_FFT_SIZE; ++i) {
        const size_t idx = (start + (size_t)i) % RECORDER_FFT_SIZE;
        fft_real[i] = (ring_buffer[idx] - mean) * hann_window[i];
        fft_imag[i] = 0.0f;
    }

    fft_inplace(fft_real, fft_imag, RECORDER_FFT_SIZE);

    // Coherent gain of Hann window → approximate peak-normalized bin magnitude.
    const float mag_scale = 2.0f / hann_window_sum;
    float band_db[RECORDER_SPECTRUM_BARS];
    float peak_db = kSpecDbMin;

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float sum_power = 0.0f;
        const int bin_low = (int)bar_bin_low[b];
        const int bin_high = (int)bar_bin_high[b];
        const int n_bins = bin_high - bin_low + 1;
        for (int bin = bin_low; bin <= bin_high; ++bin) {
            const float re = fft_real[bin] * mag_scale;
            const float im = fft_imag[bin] * mag_scale;
            sum_power += re * re + im * im;
        }
        const float mean_power = sum_power / (float)n_bins;
        const float db = 10.0f * log10f(mean_power + 1e-12f);
        band_db[b] = db;
        if (db > peak_db) {
            peak_db = db;
        }
    }

    static uint32_t last_debug_ms = 0;
    uint8_t max_bar = 0;

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float target = band_db_to_bar_pct(band_db[b]);
        smoothed_bars[b] += kBarEmaAlpha * (target - smoothed_bars[b]);
        if (smoothed_bars[b] < 0.0f) {
            smoothed_bars[b] = 0.0f;
        }
        if (smoothed_bars[b] > 100.0f) {
            smoothed_bars[b] = 100.0f;
        }
        spectrum_bars[b] = (uint8_t)(smoothed_bars[b] + 0.5f);
        if (spectrum_bars[b] > max_bar) {
            max_bar = spectrum_bars[b];
        }
    }

    const uint32_t now_ms = millis();
    if (now_ms - last_debug_ms >= 1000) {
        Serial.printf("[Recorder] spectrum peak_db=%.1f max_bar=%u\n", peak_db, (unsigned)max_bar);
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

    double sum = 0.0;
    double sum_sq = 0.0;
    size_t mono_count = 0;

    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        // Waveshare watch routes microphones to the ES7210 right slot.
        const int16_t mic_sample = samples[i + 1];
        const float mono = (float)mic_sample / 32768.0f;
        sum += (double)mono;
        ++mono_count;
        push_mono_sample(mono);
    }

    if (mono_count == 0) {
        return;
    }

    const double mean = sum / (double)mono_count;
    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        const float mono = (float)samples[i + 1] / 32768.0f;
        const double centered = (double)mono - mean;
        sum_sq += centered * centered;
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
