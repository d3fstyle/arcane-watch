#include "step_counter_sw.h"
#include <ImuDrv.hpp>

static SensorQMI8658 *sensor = nullptr;
static volatile bool interrupt_pending = false;
static bool pedometer_ready = false;

void sw_step_counter_bind(SensorQMI8658 *imu) {
    sensor = imu;
}

bool sw_step_counter_init() {
    pedometer_ready = false;
    if (!sensor) {
        return false;
    }

    // Same thresholds as before; ped_sig_count=1 for per-step UI updates.
    // Timing windows are sample-count based; vendor pedometer path runs ACC+GYRO @ 112 Hz.
    sensor->configPedometer(
        50,    // ped_sample_cnt
        200,   // ped_fix_peak2peak (200 mg)
        100,   // ped_fix_peak (100 mg)
        200,   // ped_time_up
        20,    // ped_time_low
        10,    // ped_time_cnt_entry
        0,     // ped_fix_precision
        1      // ped_sig_count — update register every step
    );

    pedometer_ready = sensor->enablePedometer(SensorQMI8658::IntPin::PIN1);
    interrupt_pending = false;
    return pedometer_ready;
}

bool sw_step_counter_is_ready() {
    return pedometer_ready;
}

void sw_step_counter_reset() {
    if (!sensor || !pedometer_ready) {
        return;
    }
    sensor->resetStepCount();
}

void sw_step_counter_on_interrupt() {
    interrupt_pending = true;
}

uint32_t sw_step_counter_get() {
    if (!sensor || !pedometer_ready) {
        return 0;
    }

    if (interrupt_pending) {
        interrupt_pending = false;
    }
    sensor->update();
    return sensor->getStepCount();
}
