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

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	bool alive;
	bool active;       // starts moving once it comes near the screen
	int squash;        // frames left showing the flattened body
	int anim;
	u8 kind;           // EK_*
	bool hops;         // winged: hops until stomped
	u8 hop;            // winged Goomba: which hop it is on
	int hop_wait;      // and frames it walks before the next
	int grace;         // frames a just-kicked shell can't hurt the player
	bool held;         // in Mario's hands
	int sleep;         // a shell: frames until whoever is inside comes out, 0 never
	int down;          // dry bones: frames left lying in a heap
} Enemy;

typedef struct {
	Enemy e[MAX_ENEMIES];
	int count;
	struct { float x, y; bool secret; } goal[MAX_GOALS];   // the pole, and the ground under it (set by main)
	int ngoal;
} Sprites;

// True for sprite ids this module handles by name.
bool sprites_handles(int type);
// raw: per sprite u16 (type, x, y) then 6 settings bytes; stride in u16s
void sprites_init(Sprites *s, const unsigned short *raw, int n, int stride);
// Returns PLAYER_EV_* bits: PLAYER_EV_HURT when an enemy touches the player
// from the side, PLAYER_EV_STOMP when the player lands on one.
u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x);
void sprites_preload(const Sprites *s);   // loads the models this area needs
void sprites_draw(const Sprites *s, float cam_x, float cam_y);
// A Goomba walking out of a pipe at (x, y) feet. Reuses a dead slot.
void sprites_spawn_goomba(Sprites *s, float x, float y, float vx);
// POW: knock out every awake enemy near the screen; returns how many.
int sprites_pow(Sprites *s, float cam_x);
// A fireball at (x, y): knocks out the first enemy within r. Returns true on a hit.
bool sprites_hit(Sprites *s, float x, float y, float r);

#define PLAYER_EV_HURT  8
#define PLAYER_EV_STOMP 16
