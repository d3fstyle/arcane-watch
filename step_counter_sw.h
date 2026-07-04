#pragma once
#include <stdint.h>

class SensorQMI8658;

void sw_step_counter_bind(SensorQMI8658 *imu);
void sw_step_counter_init();
void sw_step_counter_reset();
uint32_t sw_step_counter_get();
