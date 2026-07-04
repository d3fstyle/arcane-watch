#include "step_counter_sw.h"
#include <SensorQMI8658.hpp>

static SensorQMI8658 *sensor = nullptr;

void sw_step_counter_bind(SensorQMI8658 *imu) {
    sensor = imu;
}

void sw_step_counter_init() {
    if (!sensor) return;
    sensor->configPedometer(
        200,      // ped_sample_cnt: sample window
        0x00CC,   // ped_fix_peak2peak: ~200mg threshold
        0x0066,   // ped_fix_peak: ~100mg peak threshold
        256,      // ped_time_up: ~2s timeout @ 125Hz
        32,       // ped_time_low: ~256ms quiet time @ 125Hz
        2,        // ped_time_cnt_entry: 2 steps bootstrap (was 10)
        0x00,     // ped_fix_precision: 0 recommended
        1         // ped_sig_count: update every 1 step (was 4)
    );
    sensor->enablePedometer(SensorQMI8658::INTERRUPT_PIN_DISABLE);
}

void sw_step_counter_reset() {
    if (!sensor) return;
    sensor->clearPedometerCounter();
}

uint32_t sw_step_counter_get() {
    if (!sensor) return 0;
    return sensor->getPedometerCounter();
}
