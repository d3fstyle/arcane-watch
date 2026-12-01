#pragma once

#include <stddef.h>
#include <stdint.h>

#define RECORDER_SPECTRUM_BARS 24
#define RECORDER_FFT_SIZE 512

void recorder_audio_analysis_reset(void);
void recorder_audio_analysis_feed(const int16_t *samples, size_t sample_count);
void recorder_audio_analysis_update(uint32_t now_ms);

float recorder_audio_analysis_get_db(void);
uint8_t recorder_audio_analysis_get_level_bar_pct(void);
void recorder_audio_analysis_get_spectrum(uint8_t *bars, size_t count);
