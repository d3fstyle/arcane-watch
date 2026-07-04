#pragma once
#include <stdint.h>

class SensorQMI8658;

void sw_step_counter_bind(SensorQMI8658 *imu);
bool sw_step_counter_init();
bool sw_step_counter_is_ready();
void sw_step_counter_reset();
void sw_step_counter_on_interrupt();
uint32_t sw_step_counter_get();
