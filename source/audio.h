// NSMBW-3DS - background music.
#pragma once
#include <stdbool.h>

void audio_init(void);              // safe without DSP firmware: stays silent
// Play the course track for a zone music id (romfs:/music/<id>.mus) from the
// intro. The same track already playing keeps going unless restart is set.
void audio_play_music(int id, bool restart);
void audio_stop_music(void);
bool audio_ok(void);

// Sound effects (romfs:/sfx, tools/mksfx.py)
enum { SFX_COIN, SFX_GROW, SFX_BREAK, SFX_FIRE, SFX_PIPE, SFX_ONEUP, SFX_POW, SFX_POUND,
       SFX_JUMP, SFX_STOMP, SFX_COUNT };
void audio_sfx(int id);

// jingles packed with the music (tools/mkmusic.py MUSIC_IDS)
#define MUSIC_DOWN        90
#define MUSIC_CLEAR       91
#define MUSIC_TOWER_CLEAR 92
#define MUSIC_CASTLE_CLEAR 93
void audio_exit(void);
