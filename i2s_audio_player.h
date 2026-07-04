#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AUDIO_PLAYER_OUTPUT_BOTH = 0,
    AUDIO_PLAYER_OUTPUT_LEFT = 1,
    AUDIO_PLAYER_OUTPUT_RIGHT = 2,
} audio_player_output_t;

void audio_player_init();
void audio_player_set_output(audio_player_output_t output);
void audio_player_play_file(const char *path);
void audio_player_play_test_tone();
void audio_player_play_test_tone_ms(uint32_t duration_ms);
void audio_player_stop();
bool audio_player_is_playing();
void audio_player_task();
void audio_player_suspend_i2s(void);
void audio_player_resume_i2s(void);

#ifdef __cplusplus
}
#endif
