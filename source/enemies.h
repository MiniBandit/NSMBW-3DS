// NSMBW-3DS - course sprites: walking enemies and the goal.
#pragma once

#include <stdbool.h>
#include "player.h"

// NSMBW sprite type ids used here
#define SPR_GOOMBA 20
#define SPR_GOAL   113

#define MAX_ENEMIES 64

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	bool alive;
	bool active;       // starts moving once it comes near the screen
	int squash;        // frames left showing the flattened body
	int anim;
} Enemy;

typedef struct {
	Enemy e[MAX_ENEMIES];
	int count;
	float goal_x;      // < 0 if the course has no goal sprite
	float goal_y;      // ground under the goal, set by main
} Sprites;

// sprites: COLL_SPRITES records of u16 (type, x, y)
void sprites_init(Sprites *s, const unsigned short *raw, int n);
// Returns PLAYER_EV_* bits: PLAYER_EV_HURT when an enemy touches the player
// from the side, PLAYER_EV_STOMP when the player lands on one.
u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x);
void sprites_draw(const Sprites *s, float cam_x, float cam_y);

#define PLAYER_EV_HURT  8
#define PLAYER_EV_STOMP 16
