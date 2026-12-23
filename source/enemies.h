// NSMBW-3DS - course sprites: walking enemies and the goal.
#pragma once

#include <stdbool.h>
#include "player.h"

// NSMBW sprite type ids used here
#define TYPE_GOOMBA 20
#define TYPE_GOAL   113
#define TYPE_KOOPA  57
#define TYPE_PARATROOPA 58
#define TYPE_DRYBONES 118
#define TYPE_PARAGOOMBA 21
#define TYPE_BUZZY 24
#define TYPE_SPINY 25

enum { EK_GOOMBA, EK_KOOPA, EK_SHELL, EK_DRYBONES, EK_SPINY, EK_BUZZY, EK_BUZZY_SHELL };

#define MAX_GOALS 2
#define MAX_ENEMIES 64

// Knocked out by a star, a shell, fire, a slide or the POW block: flies up, turning
// over, and falls off the screen (0x800a16a0, 0x800a1830 in the game).
typedef struct {
	bool on;
	float vx, vy, pitch, yaw;      // radians, degrees
} Fall;
void fall_start(Fall *f, float dir, bool facing_left);
bool fall_step(Fall *f, float *x, float *y, float bottom);     // false once it is gone

// What enemies did in this step: sounds, effects, points. main plays and empties it.
typedef struct {
	int sfx, fx, score;            // sound and effect, -1: none; score -1: a life
	float x, y;
} Shout;
#define MAX_SHOUTS 16
extern Shout g_shout[MAX_SHOUTS];
extern int g_nshout;
void shout(int sfx, int fx, int score, float x, float y);
// The n-th (from 0) enemy in a row: its note, first is SFX_STOMP_1, SFX_DOWN_1 or SFX_SHELL_1.
void shout_nth(int first, int n, int fx, float x, float y);

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	bool alive;
	bool active;       // starts moving once it comes near the screen
	Fall fall;
	int turn;          // frames it stands and turns round
	int row;           // a shell: how many it has knocked out
	int squash;        // frames left showing the flattened body
	int anim;
	u8 kind;           // EK_*
	bool hops;         // winged: hops until stomped
	u8 hop;            // winged Goomba: which hop it is on
	int hop_wait;      // and frames it walks before the next
	int grace;         // frames a just-kicked shell can't hurt the player
	bool held;         // in Mario's hands
	bool frozen;       // in a block of ice (ice.c), which moves it, or on Yoshi's tongue
	bool inside;       // and in his mouth
	int sleep;         // a shell: frames until whoever is inside comes out, 0 never
	int down;          // dry bones: frames left lying in a heap
} Enemy;

typedef struct {
	Enemy e[MAX_ENEMIES];
	int count;
	int stomps, knocks;    // in a row: without landing, with one star or slide
	struct { float x, y; bool secret; } goal[MAX_GOALS];   // the pole, and the ground under it (set by main)
	int ngoal;
} Sprites;

// True for sprite ids this module handles by name.
bool sprites_handles(int type);
// raw: per sprite u16 (type, x, y) then 6 settings bytes; stride in u16s
void sprites_init(Sprites *s, const unsigned short *raw, int n, int stride);
void enemy_knock(Enemy *e, float dir);       // out, flying to that side (-1 left)
// Returns PLAYER_EV_* bits: PLAYER_EV_HURT when an enemy touches the player
// from the side, PLAYER_EV_STOMP when the player lands on one.
u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x);
void sprites_preload(const Sprites *s);   // loads the models this area needs
void sprites_draw(const Sprites *s, float cam_x, float cam_y);
// A Goomba walking out of a pipe at (x, y) feet. Reuses a dead slot.
void sprites_spawn_goomba(Sprites *s, float x, float y, float vx);
void sprites_spawn_spiny(Sprites *s, float x, float y, float vx);      // or hatching from an egg
// POW: knock out every awake enemy near the screen; returns how many.
int sprites_pow(Sprites *s, float cam_x);
// A fireball at (x, y): knocks out the first enemy within r. Returns true on a hit.
bool sprites_hit(Sprites *s, float x, float y, float r);

// An ice ball at (x, y): which enemy it freezes, and the size of the ice round it.
typedef struct { float x, foot, own_x, own_y, hw, h; bool fixed; } FrozenBox;
enum { FREEZE_MISS = -1, FREEZE_NOTHING = -2 };      // the second: hit one that can't be frozen
int sprites_freeze(Sprites *s, float x, float y, float r, FrozenBox *box);

#define PLAYER_EV_HURT  8
#define PLAYER_EV_STOMP 16
