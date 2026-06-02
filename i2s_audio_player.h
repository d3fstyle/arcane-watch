#pragma once

#ifdef __cplusplus
extern "C" {
#endif

void audio_player_init();
void audio_player_play_file(const char *path);
void audio_player_stop();
bool audio_player_is_playing();
void audio_player_task();

#ifdef __cplusplus
}
#endif
