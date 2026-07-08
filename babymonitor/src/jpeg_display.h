#pragma once

#include <Arduino.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool babymonitor_jpeg_display_init();
void babymonitor_jpeg_display_deinit();
bool babymonitor_jpeg_display_frame(const uint8_t *jpeg, size_t jpeg_len, int *out_w, int *out_h);
const uint16_t *babymonitor_jpeg_display_buffer();
void babymonitor_jpeg_display_to_screen(int x, int y, int w, int h);

#ifdef __cplusplus
}
#endif
