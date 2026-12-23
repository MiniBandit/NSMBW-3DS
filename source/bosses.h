// NSMBW-3DS - the fights at the end of towers, castles and airships: the seven Koopalings,
// Kamek, Bowser Jr. in his clown car and Bowser, with the scenes before and after them and
// what their rooms are made of. States, speeds and times are those of the game's program
// (numbers in its units: 1.5 pixels, 60 frames a second).
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include "level.h"
#include "player.h"

#define MAX_BOSS_SHOTS 16
#define MAX_BOSS_BLOCKS 6

typedef struct {
	bool on;
	u8 kind;
	float x, y, vx, vy;      // pixels; units a frame, up is positive
	float spin;
	int t;
} BossShot;

// A piece of a castle boss's room.
typedef struct {
	float x, y, hw, dy;      // middle of its top, half its width (pixels); how far it went
	float phase;
	int delay;
} BossBlock;

typedef struct {
	bool on;
	u8 who, variant;         // BO_*; Bowser Jr.'s three fights
	bool castle, awake;
	int world;
	int st, t, step;         // what he does, for how many frames, which part of it
	const char *anim;
	float frame, rate;
	bool loop;
	float x, y, ox, oy;      // feet
	float vx, vy;
	float cx, floor, left_wall, right_wall;    // of the room
	float turn;              // degrees he is turned: 45 to the right, -45 to the left
	float roll, spin, spin_v, squash, alpha;
	bool left, ground, shelled;
	int hits, heat, jumps, shots, wait, safe;   // heat: fireballs since the last hit; safe: frames nothing hurts him
	int pick;
	float px, py;            // where he is off to
	BossShot shot[MAX_BOSS_SHOTS];
	BossBlock block[MAX_BOSS_BLOCKS];
	int nblock;
	float dent[MAX_BOSS_BLOCKS];
	float water;             // course pixels, 0 none
	int water_t, water_st, pool;
	int shake, stun;
	float view;              // 0 to 1: how far the camera has gone to the middle of the room
	// the scenes
	bool scene, magic;       // he is held; the room turns into what it will be
	float kx, ky, kturn, kframe;       // Kamek on his broom
	const char *kanim;
	float key_x, key_y, key_v;
	bool key;
	bool loaded;
} Bosses;

typedef struct {
	bool hurt, clear;
	int score;
} BossEvents;

bool bosses_handles(int type);
void bosses_init(Bosses *b, const Level *lv);
int  bosses_movers(Bosses *b, Mover *mv, int n, int max);         // before the player moves
bool bosses_hold(const Bosses *b, const Player *p, u32 *held, u32 *down);   // true: a scene moves him
void bosses_update(Bosses *b, Player *p, CollMap *cm, BossEvents *ev);
bool bosses_hit(Bosses *b, float x, float y, float r, bool ice);  // a ball of fire or ice
bool bosses_view(const Bosses *b, float *mid);                    // the whole room is shown
void bosses_draw(Bosses *b, float cam_x, float cam_y);
