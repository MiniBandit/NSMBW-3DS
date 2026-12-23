// NSMBW-3DS - background music.
#pragma once
#include <stdbool.h>

void audio_init(void);              // safe without DSP firmware: stays silent
// Play the course track for a zone music id (romfs:/music/<id>.mus) from the
// intro. The same track already playing keeps going unless restart is set.
void audio_play_music(int id, bool restart);
void audio_stop_music(void);
void audio_free_music(void);          // stop, and give the track's memory back
bool audio_ok(void);
void audio_volume(int music, int sound);   // 0 to 10 each

// Sound effects: the game's own, played from its sound archive into PCM by
// tools/mksfx.py, which reads this list. X(id, sound in the archive); the file is
// romfs:/sfx/<sound>.pcm. A sound that cannot be converted is silent.
#define SFX_LIST(X) \
	X(COIN,       "SE_OBJ_GET_COIN") \
	X(RED_COIN,   "SE_OBJ_GET_RED_COIN") \
	X(STAR_COIN,  "SE_OBJ_GET_DRAGON_COIN") \
	X(ONEUP,      "SE_SYS_ONE_UP") \
	X(COINS_100,  "SE_SYS_100COIN_ONE_UP") \
	X(MIDWAY,     "SE_SYS_MID_POINT") \
	X(JUMP,       "SE_PLY_JUMP") \
	X(JUMP_SMALL, "SE_PLY_JUMP_S") \
	X(JUMP_2,     "SE_PLY_2NDJUMP") \
	X(JUMP_2_SMALL, "SE_PLY_2NDJUMP_S") \
	X(JUMP_3,     "SE_PLY_3RDJUMP") \
	X(JUMP_3_SMALL, "SE_PLY_3RDJUMP_S") \
	X(VOICE_2,    "SE_VOC_MA_JUMP_2ND") \
	X(VOICE_3,    "SE_VOC_MA_JUMP_3RD") \
	X(GOAL_CATCH, "SE_VOC_MA_GOAL_POLE_CATCH") \
	X(GOAL_FLAG,  "SE_SYS_GOAL_FLAG") \
	X(WALL_KICK,  "SE_PLY_KABE_KICK") \
	X(SWIM,       "SE_PLY_SWIM") \
	X(SPRING,     "SE_PLY_JUMPDAI") \
	X(GROW,       "SE_PLY_CHANGE_BIG") \
	X(SHRINK,     "SE_PLY_CHANGE_SMALL") \
	X(FIRE,       "SE_PLY_THROW_FIRE") \
	X(PIPE,       "SE_PLY_DOKAN_IN_OUT") \
	X(POUND,      "SE_PLY_HIP_ATTACK") \
	X(SPIN_JUMP,  "SE_PLY_SPIN_JUMP") \
	X(TWIRL,      "SE_PLY_SPIN_ONCE") \
	X(DOOR,       "SE_OBJ_DOOR_OPEN") \
	X(STOMP,      "SE_EMY_KURIBO_FUMU") \
	X(BUMP,       "SE_PLY_HIT_BLOCK") \
	X(BREAK,      "SE_OBJ_BLOCK_BREAK") \
	X(ITEM,       "SE_OBJ_ITEM_APPEAR") \
	X(POW,        "SE_OBJ_POW_BLOCK_QUAKE") \
	X(SWITCH,     "SE_OBJ_STEP_ON_SWITCH") \
	X(CURSOR,     "SE_SYS_CURSOR") \
	X(DECIDE,     "SE_SYS_DECIDE") \
	X(BACK,       "SE_SYS_BACK") \
	X(PAUSE,      "SE_SYS_PAUSE") \
	X(START,      "SE_SYS_GAME_START") \
	X(COURSE_IN,  "SE_SYS_COURSE_IN") \
	X(LETS_GO,    "SE_VOC_MA_CS_COURSE_IN") \
	X(MAP_STOP,   "SE_PLY_CS_LAND_POINT") \
	X(COUNT_UP,   "SE_SYS_SCORE_COUNT")
#define X(id, name) SFX_##id,
enum { SFX_LIST(X) SFX_COUNT };
#undef X
void audio_sfx(int id);
// The story scenes' own sounds (tools/mksfx.py --film), by their number in the game.
// They are only in memory while a scene plays.
#define AUDIO_FILM_MAX 96
void audio_film_load(const int *ids, int n);
void audio_film_need(const int *ids, int n);   // keep only these; reads a bit of the missing ones, call it often
void audio_film_play(int id);
void audio_film_free(void);
void audio_sfx_stop(int id);   // cut one short that is still playing

// jingles packed with the music (tools/mkmusic.py MUSIC_IDS)
#define MUSIC_OPENING     96
#define MUSIC_ENDING      97
#define MUSIC_DOWN        90
#define MUSIC_CLEAR       91
#define MUSIC_TOWER_CLEAR 92
#define MUSIC_CASTLE_CLEAR 93
#define MUSIC_TITLE       94
#define MUSIC_MENU        95
#define MUSIC_MAP        100          // + world 1-9
void audio_update(void);      // once a picture: loads more of the music
void audio_exit(void);
