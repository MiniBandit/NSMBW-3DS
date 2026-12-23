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
	X(STOMP_1,    "SE_EMY_FUMU_1") \
	X(STOMP_2,    "SE_EMY_FUMU_2") \
	X(STOMP_3,    "SE_EMY_FUMU_3") \
	X(STOMP_4,    "SE_EMY_FUMU_4") \
	X(STOMP_5,    "SE_EMY_FUMU_5") \
	X(STOMP_6,    "SE_EMY_FUMU_6") \
	X(STOMP_7,    "SE_EMY_FUMU_7") \
	X(DOWN,       "SE_EMY_DOWN") \
	X(DOWN_1,     "SE_EMY_DOWN_COMBO_1") \
	X(DOWN_2,     "SE_EMY_DOWN_COMBO_2") \
	X(DOWN_3,     "SE_EMY_DOWN_COMBO_3") \
	X(DOWN_4,     "SE_EMY_DOWN_COMBO_4") \
	X(DOWN_5,     "SE_EMY_DOWN_COMBO_5") \
	X(DOWN_6,     "SE_EMY_DOWN_COMBO_6") \
	X(DOWN_7,     "SE_EMY_DOWN_COMBO_7") \
	X(SHELL_1,    "SE_EMY_KAME_HIT_1") \
	X(SHELL_2,    "SE_EMY_KAME_HIT_2") \
	X(SHELL_3,    "SE_EMY_KAME_HIT_3") \
	X(SHELL_4,    "SE_EMY_KAME_HIT_4") \
	X(SHELL_5,    "SE_EMY_KAME_HIT_5") \
	X(SHELL_6,    "SE_EMY_KAME_HIT_6") \
	X(SHELL_7,    "SE_EMY_KAME_HIT_7") \
	X(POUNDED,    "SE_EMY_DOWN_HPDP_S") \
	X(SHELL_KICK, "SE_EMY_KAME_KERU") \
	X(SHELL_STOMP, "SE_EMY_KAME_FUMU") \
	X(PLANT_DOWN, "SE_EMY_PAKKUN_DOWN") \
	X(BONES,      "SE_EMY_KALON") \
	X(BONES_BACK, "SE_EMY_KALON_REVIVAL") \
	X(SLIDE,      "SE_PLY_SLIP") \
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
	X(COUNT_UP,   "SE_SYS_SCORE_COUNT") \
	X(FIREWORK,   "SE_OBJ_GOAL_FIREWORKS") \
	X(FIREWORK_END, "SE_OBJ_GOAL_FIREWORKS_FINISH") \
	X(STEP, "SE_PLY_FOOTNOTE_DIRT") \
	X(STEP_L, "SE_PLY_FOOTNOTE_DIRT_L") \
	X(STEP_SNOW, "SE_PLY_FOOTNOTE_SNOW") \
	X(STEP_SAND, "SE_PLY_FOOTNOTE_SAND") \
	X(TOUCHDOWN, "SE_PLY_LAND_DIRT") \
	X(BRAKE, "SE_PLY_BRAKE") \
	X(SPLASH, "SE_PLY_SPLASH") \
	X(SPLASH_OUT, "SE_PLY_SPLASH_OUT") \
	X(VOICE_WALL, "SE_VOC_MA_WALL_KICK") \
	X(VOICE_LIFT, "SE_VOC_MA_MOTIAGE") \
	X(VOICE_THROW, "SE_VOC_MA_NAGERU") \
	X(VOICE_STAR, "SE_VOC_MA_GET_STAR") \
	X(VOICE_LAST, "SE_VOC_MA_DAMAGE_LAST") \
	X(VOICE_CLEAR, "SE_VOC_MA_CLEAR_NORMAL") \
	X(PIPE_PLANT_DOWN, "SE_EMY_DOKAN_PAKKUN_DOWN") \
	X(PLANT_FIRE, "SE_EMY_PAKKUN_FIRE") \
	X(BULLET, "SE_EMY_KILLER_SHOT") \
	X(PODOBOO, "SE_EMY_BUBBLE") \
	X(PODOBOO_IN, "SE_EMY_BUBBLE_SPLASH") \
	X(BOO_STOP, "SE_EMY_TERESA_STOP") \
	X(BOO_DOWN, "SE_EMY_TERESA_DEAD") \
	X(HAMMER, "SE_EMY_HAMMER_BROS_HAMMER") \
	X(BRO_FIRE, "SE_EMY_FIRE_BROS_FIRE") \
	X(BOOMERANG, "SE_EMY_BOOMERANG_BROS_BOOMERANG") \
	X(SWOOP, "SE_EMY_BASABASA") \
	X(THWOMP, "SE_EMY_DOSSUN") \
	X(THWOMP_BIG, "SE_EMY_BIG_DOSSUN") \
	X(SPLIT_M, "SE_EMY_KURIBO_M_SPLIT") \
	X(SPLIT_L, "SE_EMY_KURIBO_L_SPLIT") \
	X(MECHA, "SE_EMY_MECHAKOOPA_DAMAGE") \
	X(MECHA_UP, "SE_EMY_MECHAKOOPA_RESTART") \
	X(FUSE, "SE_EMY_BH_HIBANA") \
	X(BOMB, "SE_EMY_BH_BOMB") \
	X(CHANGE_MINI, "SE_PLY_CHANGE_MAME") \
	X(CHANGE_PROP, "SE_PLY_CHANGE_PRPL") \
	X(CHANGE_PENGUIN, "SE_PLY_CHANGE_PNGN") \
	X(GOT_AGAIN, "SE_PLY_GET_ITEM_AGAIN") \
	X(PROP_UP, "SE_PLY_PRPL_JUMP") \
	X(PROP_VOICE, "SE_VOC_MA_PRPL_JUMP") \
	X(PROP_FLY, "SE_PLY_PRPL_FLY") \
	X(PROP_SPIN, "SE_PLY_PRPL_LETDOWN_SPIN") \
	X(PROP_DRILL, "SE_PLY_PRPL_LETDOWN_FAST") \
	X(PROP_DRILL_LAND, "SE_PLY_PRPL_LETDOWN_FAST_LAND") \
	X(BELLY, "SE_PLY_PNGN_SLIP") \
	X(BELLY_WATER, "SE_PLY_PNGN_WATER_SLIDE") \
	X(BELLY_JUMP, "SE_PLY_PNGN_JUMP") \
	X(PENGUIN_SWIM, "SE_PLY_PNGN_SWIM") \
	X(THROW_ICE, "SE_PLY_THROW_ICEBALL") \
	X(ICE_MISS, "SE_OBJ_PNGN_ICEBALL_DISAPP") \
	X(ICE_FREEZE, "SE_OBJ_PNGN_ICE_FREEZE") \
	X(ICE_THAW, "SE_OBJ_PNGN_ICE_THAW") \
	X(ICE_BREAK, "SE_OBJ_PNGN_ICE_BREAK") \
	X(ICE_LAND, "SE_OBJ_PNGN_ICE_LAND") \
	X(STOMP_MINI, "SE_EMY_MAME_STEP") \
	X(ITEM_PROP, "SE_OBJ_ITEM_PRPL_APPEAR") \
	X(FENCE_HIT, "SE_MG_IH_FENCE_HIT") \
	X(PANEL_HIT, "SE_MG_IH_PANEL_HIT") \
	X(PANEL_OPEN, "SE_MG_IH_PANEL_OPEN") \
	X(NO_PAIR, "SE_MG_IH_NOPAIR_OK") \
	X(PAIR, "SE_MG_IH_PAIR_OK") \
	X(PANEL_BAD, "SE_MG_IH_NOPAIR_NG") \
	X(PAIR_BOWSER, "SE_MG_IH_PAIR_NG") \
	X(PAIR_JR, "SE_MG_IH_PAIR_NG_JR") \
	X(ALL_OPEN, "SE_MG_IH_ALL_PANEL_OPEN") \
	X(ALL_OPENED, "SE_MG_IH_ALL_PANEL_OPEN_FIN") \
	X(PANEL_WIN, "SE_MG_IH_WIN_GR_OPEN") \
	X(PANEL_LOSE, "SE_MG_IH_WIN_BR_OPEN") \
	X(PANEL_ALL, "SE_MG_IH_NICE") \
	X(GAME_CLICK, "SE_MG_CMN_WIN_CLK") \
	X(GAME_CLOSE, "SE_MG_CMN_WIN_CLOSE") \
	X(GAME_WINDOW, "SE_MG_CMN_WIN_T_OPEN") \
	X(GAME_BEGIN, "SE_MG_CMN_FANFARE_BEGIN") \
	X(CANNON_AIM, "SE_MG_UH_RC_CANNON_MOVE") \
	X(CANNON_SHOT, "SE_MG_UH_RC_CANNON_SHOT") \
	X(CANNON_IN, "SE_PLY_CANNON_READY") \
	X(CANNON_VOICE, "SE_VOC_MA_CANNON_SHOT") \
	X(BALLOON_1, "SE_MG_UH_1UP_BALOON_BREAK") \
	X(BALLOON_2, "SE_MG_UH_2UP_BALOON_BREAK") \
	X(BALLOON_3, "SE_MG_UH_3UP_BALOON_BREAK") \
	X(BALLOON_4, "SE_MG_UH_4UP_BALOON_BREAK") \
	X(CANNON_WIN, "SE_MG_UH_NICE") \
	X(CANNON_LOSE, "SE_MG_UH_WIN_BR_OPEN") \
	X(CHEST_OPEN, "SE_OBJ_TREASURE_BOX_OPEN") \
	X(CHEST_ITEM, "SE_OBJ_ITEM_FROM_KINOPIO") \
	X(STOCK, "SE_SYS_STOCK_ITEM") \
	X(STOCK_USE, "SE_SYS_STOCK_ITEM_USE") \
	X(BOSS_JUMP, "SE_BOSS_CMN_JUMP_M") \
	X(BOSS_LAND, "SE_BOSS_CMN_SMART_LAND") \
	X(BOSS_SHELL, "SE_BOSS_CMN_SHELL_IN") \
	X(BOSS_HIT, "SE_BOSS_CMN_STOMPED") \
	X(BOSS_LAST, "SE_BOSS_CMN_STOMPED_LAST1") \
	X(BOSS_MAGIC, "SE_BOSS_CMN_MAGIC_SHOT") \
	X(LARRY_SHOT, "SE_VOC_LAR_MAGIC_SHOT") \
	X(LARRY_OUT, "SE_VOC_LAR_SHELL_OUT") \
	X(LARRY_HURT, "SE_VOC_LAR_DAMAGE_S") \
	X(LARRY_LOSE, "SE_VOC_LAR_LOSE_S1") \
	X(WENDY_SHOT, "SE_VOC_WEN_MAGIC_SHOT") \
	X(WENDY_OUT, "SE_VOC_WEN_SHELL_OUT") \
	X(WENDY_HURT, "SE_VOC_WEN_DAMAGE_S") \
	X(WENDY_LOSE, "SE_VOC_WEN_LOSE_S1") \
	X(IGGY_SHOT, "SE_VOC_IGG_MAGIC_SHOT") \
	X(IGGY_OUT, "SE_VOC_IGG_SHELL_OUT") \
	X(IGGY_HURT, "SE_VOC_IGG_DAMAGE_S") \
	X(IGGY_LOSE, "SE_VOC_IGG_LOSE_S1") \
	X(LEMMY_SHOT, "SE_VOC_LEM_MAGIC_SHOT") \
	X(LEMMY_OUT, "SE_VOC_LEM_SHELL_OUT") \
	X(LEMMY_HURT, "SE_VOC_LEM_DAMAGE_S") \
	X(LEMMY_LOSE, "SE_VOC_LEM_LOSE_S1") \
	X(MORTON_SHOT, "SE_VOC_MOR_MAGIC_SHOT") \
	X(MORTON_OUT, "SE_VOC_MOR_SHELL_OUT") \
	X(MORTON_HURT, "SE_VOC_MOR_DAMAGE_S") \
	X(MORTON_LOSE, "SE_VOC_MOR_LOSE_S1") \
	X(ROY_SHOT, "SE_VOC_ROY_MAGIC_SHOT") \
	X(ROY_OUT, "SE_VOC_ROY_SHELL_OUT") \
	X(ROY_HURT, "SE_VOC_ROY_DAMAGE_S") \
	X(ROY_LOSE, "SE_VOC_ROY_LOSE_S1") \
	X(LUDWIG_SHOT, "SE_VOC_LUD_MAGIC_SHOT_S") \
	X(LUDWIG_OUT, "SE_VOC_LUD_SHELL_OUT") \
	X(LUDWIG_HURT, "SE_VOC_LUD_DAMAGE_S") \
	X(LUDWIG_LOSE, "SE_VOC_LUD_LOSE_S1") \
	X(KAMEK_APP, "SE_BOSS_KAMECK_APP") \
	X(KAMEK_GONE, "SE_BOSS_KAMECK_DISAPP") \
	X(KAMEK_MAGIC, "SE_BOSS_KAMECK_MAGIC_FLY") \
	X(KAMEK_HURT, "SE_VOC_KMC_DAMAGE_L1") \
	X(JR_JUMP, "SE_VOC_JR_JUMP") \
	X(JR_FIRE, "SE_BOSS_JR_FIRE_SHOT") \
	X(JR_HURT, "SE_VOC_JR_DAMAGE_S") \
	X(JR_LOSE, "SE_VOC_JR_DAMAGE_L_LAST") \
	X(BOWSER_JUMP, "SE_VOC_KP_JUMP_S") \
	X(BOWSER_LAND, "SE_BOSS_KOOPA_LAND") \
	X(BOWSER_FIRE, "SE_BOSS_KOOPA_FIRE_SHOT") \
	X(BOWSER_HURT, "SE_VOC_KP_DAMAGE_HPDP") \
	X(BOWSER_LOSE, "SE_VOC_KP_LOSE_BY_FIRE")
#define X(id, name) SFX_##id,
enum { SFX_LIST(X) SFX_COUNT };
#define SFX_BOSSES SFX_FENCE_HIT      // from here on only loaded where they are needed: the Toad houses', the bosses'
#undef X
void audio_sfx(int id);
void audio_need(int first, int last);   // loads these sounds of the bosses

// The story scenes' own sounds (tools/mksfx.py --film), by their number in the game.
// They are only in memory while a scene plays.
#define AUDIO_FILM_MAX 96
void audio_film_load(const int *ids, int n);
void audio_film_need(const int *ids, int n);   // keep only these; reads a bit of the missing ones, call it often
void audio_film_play(int id);
void audio_film_free(void);
void audio_sfx_while(int id, bool on);   // one that goes on for as long as its reason does; call every frame
void audio_sfx_stop(int id);   // cut one short that is still playing

// jingles packed with the music (tools/mkmusic.py MUSIC_IDS)
#define MUSIC_OPENING     96
#define MUSIC_ENDING      97
#define MUSIC_HOUSE_WON   88
#define MUSIC_HOUSE_LOST  89
#define MUSIC_DOWN        90
#define MUSIC_CLEAR       91
#define MUSIC_TOWER_CLEAR 92
#define MUSIC_CASTLE_CLEAR 93
#define MUSIC_TITLE       94
#define MUSIC_MENU        95
#define MUSIC_MAP        100          // + world 1-9
void audio_update(void);      // once a picture: loads more of the music
void audio_exit(void);
