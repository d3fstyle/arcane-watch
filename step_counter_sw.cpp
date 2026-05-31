#include "step_counter_sw.h"
#include <math.h>
#include <string.h>
#include <Arduino.h>

// Debug: print diagnostics every N samples
static uint32_t debug_sample_count = 0;
static constexpr uint32_t debug_print_interval = 128; // once per second at 128Hz

// ---------------------------------------------------------------------------
// Software step counter — robust peak-detection on accelerometer magnitude
// ---------------------------------------------------------------------------

// Filter coefficients
static constexpr float hp_alpha = 0.85f;   // high-pass: removes gravity/drift
static constexpr float lp_alpha = 0.35f;   // low-pass: preserve walking-frequency peaks better

// Timing constraints
static constexpr uint32_t min_step_interval_ms = 250;
static constexpr uint32_t max_step_interval_ms = 2000;

// Adaptive threshold
static constexpr uint16_t rms_window_size = 128;  // ~1s at 128 Hz — fast adaptation to walking rhythm
static constexpr float threshold_k = 1.1f;        // multiplier on RMS — lower = easier to trigger on normal walking
static constexpr float hysteresis_ratio = 0.25f;  // release = threshold * this
static constexpr float min_energy_floor = 0.015f; // minimum RMS to consider steps — lowered for gentle walking
static constexpr float min_peak_amplitude = 0.02f;// absolute minimum peak height — lowered for light steps

// Cadence validation
static constexpr uint8_t cadence_history_size = 6;
static constexpr float cadence_tolerance = 0.45f; // ±45% of median interval — accommodate irregular gait

// Require the signal to cross negative (below zero) between peaks
// This ensures a full oscillation cycle, not just noise bumps
static constexpr float negative_crossing_threshold = -0.01f;

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------

enum class PeakState : uint8_t {
    PS_IDLE,
    PS_RISING,
    PS_PEAK_CANDIDATE,
    PS_COOLDOWN,
};

static float hp_prev_raw = 0.0f;
static float hp_prev_out = 0.0f;
static float lp_out = 0.0f;

static float rms_buffer[rms_window_size];
static uint16_t rms_index = 0;
static float rms_sum_sq = 0.0f;
static bool rms_filled = false;

static float adaptive_threshold = 0.05f;
static float peak_value = 0.0f;
static PeakState peak_state = PeakState::PS_IDLE;

static uint32_t last_step_time_ms = 0;
static uint32_t step_total = 0;

static uint32_t cadence_intervals[cadence_history_size];
static uint8_t cadence_count = 0;
static uint8_t cadence_index = 0;

// Consecutive valid peaks needed before counting (anti-false-positive)
static constexpr uint8_t bootstrap_required = 2;
static uint8_t pending_steps = 0;
static uint32_t pending_first_time = 0;

// Negative crossing: signal must go below zero between steps
static bool saw_negative_crossing = true;

// Peak amplitude history for consistency check
static constexpr uint8_t peak_amp_history_size = 4;
static float peak_amp_history[peak_amp_history_size];
static uint8_t peak_amp_index = 0;
static uint8_t peak_amp_count = 0;

// Require sustained rising samples before accepting a peak
static uint8_t rising_sample_count = 0;
static constexpr uint8_t min_rising_samples = 2;

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------

static float compute_rms() {
    uint16_t n = rms_filled ? rms_window_size : rms_index;
    if (n == 0) return 0.0f;
    return sqrtf(rms_sum_sq / (float)n);
}

static void update_rms(float sample) {
    float old = rms_buffer[rms_index];
    rms_sum_sq -= old * old;
    rms_buffer[rms_index] = sample;
    rms_sum_sq += sample * sample;
    if (rms_sum_sq < 0.0f) rms_sum_sq = 0.0f;  // numerical safety
    rms_index++;
    if (rms_index >= rms_window_size) {
        rms_index = 0;
        rms_filled = true;
    }
}

static float median_of_cadence() {
    if (cadence_count == 0) return 0.0f;
    uint8_t n = cadence_count < cadence_history_size ? cadence_count : cadence_history_size;
    // Simple insertion sort on small array
    uint32_t sorted[cadence_history_size];
    uint8_t start = (cadence_index + cadence_history_size - n) % cadence_history_size;
    for (uint8_t i = 0; i < n; i++) {
        sorted[i] = cadence_intervals[(start + i) % cadence_history_size];
    }
    for (uint8_t i = 1; i < n; i++) {
        uint32_t key = sorted[i];
        int8_t j = i - 1;
        while (j >= 0 && sorted[j] > key) {
            sorted[j + 1] = sorted[j];
            j--;
        }
        sorted[j + 1] = key;
    }
    return (float)sorted[n / 2];
}

static bool cadence_valid(uint32_t interval_ms) {
    if (cadence_count < 2) return true;  // bootstrap phase
    float med = median_of_cadence();
    if (med <= 0.0f) return true;
    float ratio = (float)interval_ms / med;
    return ratio >= (1.0f - cadence_tolerance) && ratio <= (1.0f + cadence_tolerance);
}

static void record_cadence(uint32_t interval_ms) {
    cadence_intervals[cadence_index] = interval_ms;
    cadence_index = (cadence_index + 1) % cadence_history_size;
    if (cadence_count < cadence_history_size) cadence_count++;
}

static void record_peak_amplitude(float amp) {
    peak_amp_history[peak_amp_index] = amp;
    peak_amp_index = (peak_amp_index + 1) % peak_amp_history_size;
    if (peak_amp_count < peak_amp_history_size) peak_amp_count++;
}

// Reject peaks whose amplitude is wildly different from recent peaks
static bool peak_amplitude_consistent(float amp) {
    if (peak_amp_count < 2) return true;
    float sum = 0;
    uint8_t n = peak_amp_count < peak_amp_history_size ? peak_amp_count : peak_amp_history_size;
    for (uint8_t i = 0; i < n; i++) sum += peak_amp_history[i];
    float avg = sum / (float)n;
    if (avg <= 0.0f) return true;
    float ratio = amp / avg;
    // Accept if within 0.3x .. 3x of recent average
    return ratio >= 0.3f && ratio <= 3.0f;
}

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void sw_step_counter_init() {
    sw_step_counter_reset();
}

void sw_step_counter_reset() {
    hp_prev_raw = 0.0f;
    hp_prev_out = 0.0f;
    lp_out = 0.0f;
    memset(rms_buffer, 0, sizeof(rms_buffer));
    rms_index = 0;
    rms_sum_sq = 0.0f;
    rms_filled = false;
    adaptive_threshold = 0.05f;
    peak_value = 0.0f;
    peak_state = PeakState::PS_IDLE;
    last_step_time_ms = 0;
    step_total = 0;
    cadence_count = 0;
    cadence_index = 0;
    pending_steps = 0;
    pending_first_time = 0;
    saw_negative_crossing = true;
    memset(peak_amp_history, 0, sizeof(peak_amp_history));
    peak_amp_index = 0;
    peak_amp_count = 0;
    rising_sample_count = 0;
}

void sw_step_counter_feed(float ax, float ay, float az, uint32_t timestamp_ms) {
    debug_sample_count++;

    // 1. Compute magnitude (orientation-independent)
    float mag = sqrtf(ax * ax + ay * ay + az * az);

    // 2. High-pass filter (remove gravity ~1g and slow drift)
    float hp_out = hp_alpha * (hp_prev_out + mag - hp_prev_raw);
    hp_prev_raw = mag;
    hp_prev_out = hp_out;

    // 3. Low-pass smoothing
    lp_out = lp_out + lp_alpha * (hp_out - lp_out);
    float filtered = lp_out;

    // 4. Update RMS and adaptive threshold
    update_rms(filtered);
    float rms = compute_rms();
    adaptive_threshold = threshold_k * rms;
    if (adaptive_threshold < min_energy_floor) {
        adaptive_threshold = min_energy_floor;
    }
    float release_threshold = adaptive_threshold * hysteresis_ratio;

    // Debug: periodic diagnostic output
    if (debug_sample_count % debug_print_interval == 0) {
        Serial.printf("[STEP-DBG] mag=%.4f hp=%.4f filt=%.4f rms=%.4f thresh=%.4f rel=%.4f state=%d negX=%d steps=%lu\n",
                      mag, hp_out, filtered, rms, adaptive_threshold, release_threshold,
                      (int)peak_state, (int)saw_negative_crossing, (unsigned long)step_total);
    }

    // 5. Track negative crossing (signal must oscillate below zero between peaks)
    if (filtered < negative_crossing_threshold) {
        saw_negative_crossing = true;
    }

    // 6. Energy gate — ignore if signal too weak
    if (rms < min_energy_floor) {
        peak_state = PeakState::PS_IDLE;
        rising_sample_count = 0;
        return;
    }

    // 7. Peak detection state machine
    switch (peak_state) {
        case PeakState::PS_IDLE:
            if (filtered > adaptive_threshold && saw_negative_crossing) {
                peak_state = PeakState::PS_RISING;
                peak_value = filtered;
                rising_sample_count = 1;
                Serial.printf("[STEP-DBG] -> RISING filt=%.4f thresh=%.4f\n", filtered, adaptive_threshold);
            }
            break;

        case PeakState::PS_RISING:
            if (filtered > peak_value) {
                peak_value = filtered;
                rising_sample_count++;
            } else {
                // Slope reversed — require minimum sustained rise
                if (rising_sample_count >= min_rising_samples) {
                    peak_state = PeakState::PS_PEAK_CANDIDATE;
                    Serial.printf("[STEP-DBG] -> PEAK_CAND peak=%.4f rise=%d\n", peak_value, rising_sample_count);
                } else {
                    peak_state = PeakState::PS_COOLDOWN;
                    Serial.printf("[STEP-DBG] -> COOLDOWN (short rise=%d)\n", rising_sample_count);
                }
            }
            break;

        case PeakState::PS_PEAK_CANDIDATE: {
            if (filtered > peak_value) {
                // False reversal, keep rising
                peak_value = filtered;
                rising_sample_count++;
                peak_state = PeakState::PS_RISING;
                break;
            }

            // Wait for signal to drop below release threshold (deep hysteresis)
            if (filtered > release_threshold) {
                break;
            }

            // --- Peak confirmed, apply multi-layer validation ---

            // Absolute minimum peak amplitude
            if (peak_value < min_peak_amplitude) {
                Serial.printf("[STEP-DBG] REJECT: peak %.4f < min %.4f\n", peak_value, min_peak_amplitude);
                peak_state = PeakState::PS_COOLDOWN;
                break;
            }

            // Peak amplitude consistency vs recent history
            if (!peak_amplitude_consistent(peak_value)) {
                Serial.printf("[STEP-DBG] REJECT: amplitude inconsistent peak=%.4f\n", peak_value);
                peak_state = PeakState::PS_COOLDOWN;
                break;
            }

            uint32_t interval = timestamp_ms - last_step_time_ms;

            // Debounce: too soon
            if (last_step_time_ms != 0 && interval < min_step_interval_ms) {
                Serial.printf("[STEP-DBG] REJECT: debounce %lums\n", (unsigned long)interval);
                peak_state = PeakState::PS_COOLDOWN;
                break;
            }

            // Too long gap — reset cadence & bootstrap (user stopped walking)
            if (last_step_time_ms != 0 && interval > max_step_interval_ms) {
                cadence_count = 0;
                cadence_index = 0;
                pending_steps = 0;
                peak_amp_count = 0;
                peak_amp_index = 0;
            }

            // Cadence validation
            if (last_step_time_ms != 0 && interval <= max_step_interval_ms) {
                if (!cadence_valid(interval)) {
                    Serial.printf("[STEP-DBG] REJECT: cadence %lums median=%.0f\n", (unsigned long)interval, median_of_cadence());
                    peak_state = PeakState::PS_COOLDOWN;
                    break;
                }
                record_cadence(interval);
            }

            record_peak_amplitude(peak_value);
            saw_negative_crossing = false;  // require new crossing before next peak

            // Bootstrap: require several consistent peaks before counting
            if (pending_steps < bootstrap_required) {
                pending_steps++;
                if (pending_steps == 1) {
                    pending_first_time = timestamp_ms;
                }
                Serial.printf("[STEP-DBG] BOOTSTRAP %d/%d peak=%.4f interval=%lums\n",
                              pending_steps, bootstrap_required, peak_value, (unsigned long)interval);
                if (pending_steps >= bootstrap_required) {
                    step_total += pending_steps;
                    Serial.printf("[STEP-DBG] BOOTSTRAP COMPLETE, counted %d steps, total=%lu\n",
                                  bootstrap_required, (unsigned long)step_total);
                }
                last_step_time_ms = timestamp_ms;
                peak_state = PeakState::PS_COOLDOWN;
                break;
            }

            // Accept step
            step_total++;
            Serial.printf("[STEP-DBG] STEP ACCEPTED peak=%.4f interval=%lums total=%lu\n",
                          peak_value, (unsigned long)interval, (unsigned long)step_total);
            last_step_time_ms = timestamp_ms;
            peak_state = PeakState::PS_COOLDOWN;
            break;
        }

        case PeakState::PS_COOLDOWN:
            if (filtered < release_threshold) {
                peak_state = PeakState::PS_IDLE;
                peak_value = 0.0f;
                rising_sample_count = 0;
            }
            break;
    }
}

uint32_t sw_step_counter_get() {
    return step_total;
}
