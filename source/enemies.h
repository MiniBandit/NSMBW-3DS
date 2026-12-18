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

#define MAX_ENEMIES 64

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	bool alive;
	bool active;       // starts moving once it comes near the screen
	int squash;        // frames left showing the flattened body
	int anim;
	u8 kind;           // EK_*
	bool hops;         // paratroopa: hops until stomped
	int grace;         // frames a just-kicked shell can't hurt the player
	int down;          // dry bones: frames left lying in a heap
} Enemy;

typedef struct {
	Enemy e[MAX_ENEMIES];
	int count;
	float goal_x;      // < 0 if the course has no goal sprite
	float goal_y;      // ground under the goal, set by main
} Sprites;

// True for sprite ids this module handles by name.
bool sprites_handles(int type);
// raw: per sprite u16 (type, x, y) then 6 settings bytes; stride in u16s
void sprites_init(Sprites *s, const unsigned short *raw, int n, int stride);
// Returns PLAYER_EV_* bits: PLAYER_EV_HURT when an enemy touches the player
// from the side, PLAYER_EV_STOMP when the player lands on one.
u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x);
void sprites_draw(const Sprites *s, float cam_x, float cam_y);
// A Goomba walking out of a pipe at (x, y) feet. Reuses a dead slot.
void sprites_spawn_goomba(Sprites *s, float x, float y, float vx);
// POW: knock out every awake enemy near the screen; returns how many.
int sprites_pow(Sprites *s, float cam_x);
// A fireball at (x, y): knocks out the first enemy within r. Returns true on a hit.
bool sprites_hit(Sprites *s, float x, float y, float r);

#define PLAYER_EV_HURT  8
#define PLAYER_EV_STOMP 16
