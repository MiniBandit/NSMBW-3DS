// NSMBW-3DS - background music.
#pragma once
#include <stdbool.h>

void audio_init(void);        // safe to call without DSP firmware: stays silent
void audio_play_music(void);  // (re)start the course music from the intro
void audio_stop_music(void);
bool audio_ok(void);
void audio_exit(void);
