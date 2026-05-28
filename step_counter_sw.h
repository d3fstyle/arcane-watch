#pragma once
#include <stdint.h>

void sw_step_counter_init();
void sw_step_counter_reset();
void sw_step_counter_feed(float ax, float ay, float az, uint32_t timestamp_ms);
uint32_t sw_step_counter_get();
