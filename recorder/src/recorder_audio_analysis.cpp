#include "recorder_audio_analysis.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

namespace {

constexpr uint32_t kSampleRate = 16000;
constexpr float kDbfsMin = -90.0f;
constexpr float kDbfsMax = 0.0f;
// Approximate SPL (uncalibrated): typical MEMS mic gives -26 dBFS at 94 dB SPL
// with 0 dB gain; ES7210 MIC PGA is programmed for +24 dB (reg 0x43/0x44 = select|8).
constexpr float kMicSensitivityDbfs = -26.0f;
constexpr float kEs7210PgaGainDb = 24.0f;
constexpr float kSplOffset = 94.0f - kMicSensitivityDbfs - kEs7210PgaGainDb;
constexpr float kSplDisplayMin = 30.0f;
constexpr float kSplDisplayMax = 120.0f;
// Level bar maps dB above a tracked ambient baseline (more responsive than absolute SPL).
constexpr float kLevelExcessFullScaleDb = 40.0f;
constexpr float kAmbientDownAlpha = 0.20f;
constexpr float kAmbientUpAlpha = 0.01f;
constexpr float kSpecFloorInitDb = -50.0f;
constexpr float kSpecFloorDownAlpha = 0.15f;
constexpr float kSpecFloorUpAlpha = 0.02f;
constexpr float kSpecSnrGateDb = 8.0f;
constexpr float kSpecDisplayRangeDb = 30.0f;
constexpr float kLevelAttackAlpha = 0.55f;
constexpr float kLevelReleaseAlpha = 0.18f;
constexpr float kDisplayHysteresisDb = 0.35f;
constexpr float kBarAttackAlpha = 0.45f;
constexpr float kBarReleaseAlpha = 0.22f;
constexpr uint32_t kFftIntervalMs = 20;
// Waveshare S3 AMOLED mic audio is on the RIGHT I2S slot.
constexpr int kMicChannel = 1;

float fft_real[RECORDER_FFT_SIZE];
float fft_imag[RECORDER_FFT_SIZE];
float hann_window[RECORDER_FFT_SIZE];
float hann_window_sum = 0.0f;
float ring_buffer[RECORDER_FFT_SIZE];
size_t ring_write = 0;
bool ring_full = false;

float smoothed_dbfs = kDbfsMin;
float ambient_dbfs = kDbfsMin;
bool level_seeded = false;
int mic_prev_sample = 0;
uint32_t mic_spikes_rejected = 0;
float last_l_dbfs = kDbfsMin;
float last_r_dbfs = kDbfsMin;
int displayed_spl = -1;
int last_peak_bin = 0;
int last_peak_bar = 0;
float noise_floor_db = kSpecFloorInitDb;
float smoothed_bars[RECORDER_SPECTRUM_BARS] = {};
uint8_t spectrum_bars[RECORDER_SPECTRUM_BARS] = {};

uint16_t bar_bin_low[RECORDER_SPECTRUM_BARS];
uint16_t bar_bin_high[RECORDER_SPECTRUM_BARS];

uint32_t last_fft_ms = 0;
bool windows_ready = false;

constexpr int kClipThreshold = 29000;
constexpr int kJumpThreshold = 20000;

struct RawChannelStats {
    int16_t min_value;
    int16_t max_value;
    int16_t prev;
    double sum;
    double sum_sq;
    uint32_t clips;
    uint32_t jumps;
};

RawChannelStats raw_stats[2];
uint32_t raw_frames = 0;
uint32_t raw_stats_start_ms = 0;

void raw_stats_reset() {
    for (RawChannelStats &stats : raw_stats) {
        stats.min_value = INT16_MAX;
        stats.max_value = INT16_MIN;
        stats.sum = 0.0;
        stats.sum_sq = 0.0;
        stats.clips = 0;
        stats.jumps = 0;
    }
    raw_frames = 0;
}

void raw_stats_accumulate(RawChannelStats &stats, int16_t sample) {
    if (sample < stats.min_value) {
        stats.min_value = sample;
    }
    if (sample > stats.max_value) {
        stats.max_value = sample;
    }
    stats.sum += sample;
    stats.sum_sq += (double)sample * (double)sample;
    if (abs(sample) > kClipThreshold) {
        ++stats.clips;
    }
    if (raw_frames > 0 && abs((int)sample - (int)stats.prev) > kJumpThreshold) {
        ++stats.jumps;
    }
    stats.prev = sample;
}

void raw_stats_maybe_log() {
    const uint32_t now_ms = millis();
    if (raw_stats_start_ms == 0) {
        raw_stats_start_ms = now_ms;
    }
    if (now_ms - raw_stats_start_ms < 1000 || raw_frames == 0) {
        return;
    }
    float dc[2];
    float rms[2];
    for (int ch = 0; ch < 2; ++ch) {
        const double mean = raw_stats[ch].sum / raw_frames;
        const double var = raw_stats[ch].sum_sq / raw_frames - mean * mean;
        dc[ch] = (float)mean;
        rms[ch] = (float)sqrt(var > 0.0 ? var : 0.0);
    }
    Serial.printf(
        "[Recorder] raw n=%lu L: min=%d max=%d dc=%.0f rms=%.0f clip=%lu jump=%lu | "
        "R: min=%d max=%d dc=%.0f rms=%.0f clip=%lu jump=%lu | mic=%c spikes_fixed=%lu\n",
        (unsigned long)raw_frames,
        raw_stats[0].min_value, raw_stats[0].max_value, dc[0], rms[0],
        (unsigned long)raw_stats[0].clips, (unsigned long)raw_stats[0].jumps,
        raw_stats[1].min_value, raw_stats[1].max_value, dc[1], rms[1],
        (unsigned long)raw_stats[1].clips, (unsigned long)raw_stats[1].jumps,
        kMicChannel == 0 ? 'L' : 'R', (unsigned long)mic_spikes_rejected);
    mic_spikes_rejected = 0;
    raw_stats_reset();
    raw_stats_start_ms = now_ms;
}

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

float linear_to_dbfs(float linear) {
    float dbfs = 20.0f * log10f(linear + 1e-9f);
    if (dbfs < kDbfsMin) {
        dbfs = kDbfsMin;
    }
    if (dbfs > kDbfsMax) {
        dbfs = kDbfsMax;
    }
    return dbfs;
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

void update_ambient_baseline(float dbfs) {
    // Track quiet baseline quickly downward, slowly upward so shouts don't raise it.
    if (dbfs < ambient_dbfs) {
        ambient_dbfs += kAmbientDownAlpha * (dbfs - ambient_dbfs);
    } else {
        ambient_dbfs += kAmbientUpAlpha * (dbfs - ambient_dbfs);
    }
}

float excess_to_bar_pct(float dbfs) {
    const float excess = dbfs - ambient_dbfs;
    if (excess <= 0.5f) {
        return 0.0f;
    }
    const float norm = excess / kLevelExcessFullScaleDb;
    if (norm >= 1.0f) {
        return 100.0f;
    }
    return norm * 100.0f;
}

float spl_with_display_hysteresis(float spl) {
    const int candidate = (int)lroundf(spl);
    if (displayed_spl < 0) {
        displayed_spl = candidate;
        return (float)displayed_spl;
    }

    if (candidate > displayed_spl && spl >= (float)displayed_spl + kDisplayHysteresisDb) {
        displayed_spl = candidate;
    } else if (candidate < displayed_spl && spl <= (float)displayed_spl - kDisplayHysteresisDb) {
        displayed_spl = candidate;
    }
    return (float)displayed_spl;
}

float quiet_half_mean(const float *band_db) {
    float sorted[RECORDER_SPECTRUM_BARS];
    memcpy(sorted, band_db, sizeof(sorted));
    // Simple insertion sort — N=24.
    for (int i = 1; i < RECORDER_SPECTRUM_BARS; ++i) {
        const float key = sorted[i];
        int j = i - 1;
        while (j >= 0 && sorted[j] > key) {
            sorted[j + 1] = sorted[j];
            --j;
        }
        sorted[j + 1] = key;
    }
    const int n = RECORDER_SPECTRUM_BARS / 2;
    float sum = 0.0f;
    for (int i = 0; i < n; ++i) {
        sum += sorted[i];
    }
    return sum / (float)n;
}

void update_noise_floor_from_quiet(float quiet_db) {
    if (quiet_db < noise_floor_db) {
        noise_floor_db += kSpecFloorDownAlpha * (quiet_db - noise_floor_db);
    } else {
        noise_floor_db += kSpecFloorUpAlpha * (quiet_db - noise_floor_db);
    }
}

float band_db_to_gated_pct(float band_db, float floor_db, bool gate_open) {
    if (!gate_open) {
        return 0.0f;
    }
    const float above = band_db - floor_db;
    if (above <= 1.0f) {
        return 0.0f;
    }
    const float norm = (above - 1.0f) / kSpecDisplayRangeDb;
    if (norm >= 1.0f) {
        return 100.0f;
    }
    return sqrtf(norm) * 100.0f;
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

    const float mag_scale = 2.0f / hann_window_sum;
    float band_db[RECORDER_SPECTRUM_BARS];
    float peak_db = -120.0f;
    float global_peak_power = 0.0f;
    int global_peak_bin = 1;

    const int max_bin = (RECORDER_FFT_SIZE / 2) - 1;
    for (int bin = 1; bin <= max_bin; ++bin) {
        const float re = fft_real[bin] * mag_scale;
        const float im = fft_imag[bin] * mag_scale;
        const float power = re * re + im * im;
        if (power > global_peak_power) {
            global_peak_power = power;
            global_peak_bin = bin;
        }
    }

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float max_power = 0.0f;
        const int bin_low = (int)bar_bin_low[b];
        const int bin_high = (int)bar_bin_high[b];
        for (int bin = bin_low; bin <= bin_high; ++bin) {
            const float re = fft_real[bin] * mag_scale;
            const float im = fft_imag[bin] * mag_scale;
            const float power = re * re + im * im;
            if (power > max_power) {
                max_power = power;
            }
        }
        const float db = 10.0f * log10f(max_power + 1e-12f);
        band_db[b] = db;
        if (db > peak_db) {
            peak_db = db;
            last_peak_bar = b;
        }
    }

    last_peak_bin = global_peak_bin;

    // Floor from the quieter half of bands — a whistle raises peak, not the quiet mean.
    const float quiet_db = quiet_half_mean(band_db);
    update_noise_floor_from_quiet(quiet_db);
    const float snr_db = peak_db - noise_floor_db;
    const bool gate_open = snr_db >= kSpecSnrGateDb;
    uint8_t max_bar = 0;

    for (int b = 0; b < RECORDER_SPECTRUM_BARS; ++b) {
        float target = band_db_to_gated_pct(band_db[b], noise_floor_db, gate_open);
        const float alpha = (target > smoothed_bars[b]) ? kBarAttackAlpha : kBarReleaseAlpha;
        smoothed_bars[b] += alpha * (target - smoothed_bars[b]);
        if (smoothed_bars[b] < 0.5f) {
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

    static uint32_t last_debug_ms = 0;
    const uint32_t now_ms = millis();
    if (now_ms - last_debug_ms >= 1000) {
        const float bin_hz = (float)kSampleRate / (float)RECORDER_FFT_SIZE;
        const float peak_hz = (float)last_peak_bin * bin_hz;
        Serial.printf(
            "[Recorder] L=%.1f R=%.1f dbfs=%.1f amb=%.1f excess=%.1f spl=%.1f "
            "spec_peak=%.1f quiet=%.1f floor=%.1f snr=%.1f gate=%d peak_hz=%.0f peak_bar=%d max_bar=%u\n",
            last_l_dbfs,
            last_r_dbfs,
            smoothed_dbfs,
            ambient_dbfs,
            smoothed_dbfs - ambient_dbfs,
            dbfs_to_spl(smoothed_dbfs),
            peak_db,
            quiet_db,
            noise_floor_db,
            snr_db,
            gate_open ? 1 : 0,
            peak_hz,
            last_peak_bar,
            (unsigned)max_bar);
        last_debug_ms = now_ms;
    }
}

} // namespace

void recorder_audio_analysis_reset(void) {
    init_windows_and_bins();
    ring_write = 0;
    ring_full = false;
    smoothed_dbfs = kDbfsMin;
    ambient_dbfs = kDbfsMin;
    level_seeded = false;
    mic_prev_sample = 0;
    mic_spikes_rejected = 0;
    last_l_dbfs = kDbfsMin;
    last_r_dbfs = kDbfsMin;
    displayed_spl = -1;
    last_peak_bin = 0;
    last_peak_bar = 0;
    noise_floor_db = kSpecFloorInitDb;
    memset(smoothed_bars, 0, sizeof(smoothed_bars));
    memset(spectrum_bars, 0, sizeof(spectrum_bars));
    last_fft_ms = 0;
    raw_stats_reset();
    raw_stats_start_ms = 0;
}

void recorder_audio_analysis_feed(const int16_t *samples, size_t sample_count) {
    if (!samples || sample_count == 0) {
        return;
    }

    init_windows_and_bins();

    double sum_l = 0.0;
    double sum_r = 0.0;
    double sum_sq_l = 0.0;
    double sum_sq_r = 0.0;
    size_t frames = 0;

    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        sum_l += (double)samples[i] / 32768.0;
        sum_r += (double)samples[i + 1] / 32768.0;
        raw_stats_accumulate(raw_stats[0], samples[i]);
        raw_stats_accumulate(raw_stats[1], samples[i + 1]);
        ++raw_frames;
        ++frames;
    }
    raw_stats_maybe_log();

    if (frames == 0) {
        return;
    }

    const double mean_l = sum_l / (double)frames;
    const double mean_r = sum_r / (double)frames;

    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        const float left = (float)samples[i] / 32768.0f;
        const float right = (float)samples[i + 1] / 32768.0f;
        const double cl = (double)left - mean_l;
        const double cr = (double)right - mean_r;
        sum_sq_l += cl * cl;
        sum_sq_r += cr * cr;
    }

    last_l_dbfs = linear_to_dbfs(sqrtf((float)(sum_sq_l / (double)frames)));
    last_r_dbfs = linear_to_dbfs(sqrtf((float)(sum_sq_r / (double)frames)));

    // Isolated single-sample glitches are replaced by the previous sample so they
    // can't dominate the RMS or whiten the spectrum.
    const size_t mic = (size_t)kMicChannel;
    double sum_ch = 0.0;
    double sum_sq = 0.0;
    for (size_t i = 0; i + 1 < sample_count; i += 2) {
        int sample = samples[i + mic];
        const bool has_next = i + 3 < sample_count;
        const int next = has_next ? samples[i + 2 + mic] : sample;
        if (has_next && abs(sample - mic_prev_sample) > kJumpThreshold && abs(sample - next) > kJumpThreshold) {
            sample = mic_prev_sample;
            ++mic_spikes_rejected;
        }
        mic_prev_sample = sample;
        const float mono = (float)sample / 32768.0f;
        sum_ch += mono;
        sum_sq += (double)mono * (double)mono;
        push_mono_sample(mono);
    }

    const double mean_ch = sum_ch / (double)frames;
    const double var = sum_sq / (double)frames - mean_ch * mean_ch;
    const float rms = sqrtf((float)(var > 0.0 ? var : 0.0));
    const float dbfs = linear_to_dbfs(rms);

    const float alpha = (dbfs > smoothed_dbfs) ? kLevelAttackAlpha : kLevelReleaseAlpha;
    smoothed_dbfs += alpha * (dbfs - smoothed_dbfs);
    if (!level_seeded) {
        smoothed_dbfs = dbfs;
        ambient_dbfs = dbfs;
        level_seeded = true;
    }
    update_ambient_baseline(smoothed_dbfs);
}

void recorder_audio_analysis_update(uint32_t now_ms) {
    if (last_fft_ms != 0 && (now_ms - last_fft_ms) < kFftIntervalMs) {
        return;
    }
    last_fft_ms = now_ms;
    compute_spectrum();
}

float recorder_audio_analysis_get_db(void) {
    // Label: absolute SPL estimate with light hysteresis.
    return spl_with_display_hysteresis(dbfs_to_spl(smoothed_dbfs));
}

uint8_t recorder_audio_analysis_get_level_bar_pct(void) {
    // Bar: dB above ambient baseline so quiet→shout moves clearly.
    return (uint8_t)(excess_to_bar_pct(smoothed_dbfs) + 0.5f);
}

void recorder_audio_analysis_get_spectrum(uint8_t *bars, size_t count) {
    if (!bars || count == 0) {
        return;
    }
    const size_t n = count < RECORDER_SPECTRUM_BARS ? count : RECORDER_SPECTRUM_BARS;
    memcpy(bars, spectrum_bars, n);
}
