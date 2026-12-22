// NSMBW-3DS - items that come out of ? blocks (the grow power-up).
#pragma once

#include <stdbool.h>
#include "player.h"

#define MAX_ITEMS 8

enum { ITEM_MUSHROOM, ITEM_FIRE, ITEM_1UP, ITEM_STAR };

// what a ? block holds (high byte of its collision value); smaller values
// come from the tilesets and give a power-up
#define BLOCK_PSWITCH 249
#define BLOCK_1UP     250
#define BLOCK_STAR    251
#define BLOCK_POWERUP 252

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	int rise;          // frames left rising out of the block
	bool alive;
	int kind;          // ITEM_*
} Item;

typedef struct {
	Item it[MAX_ITEMS];
} Items;

void items_init(Items *s);
// Spawn a power-up from the block at tile (tx, ty).
void items_spawn(Items *s, int tx, int ty, bool moving_right, int kind);
// Returns PLAYER_EV_POWERUP if the player picked one up.
u32 items_update(Items *s, CollMap *m, Player *p);
void items_draw(const Items *s, float cam_x, float cam_y);

#define PLAYER_EV_POWERUP 32   // mushroom
#define PLAYER_EV_FIRE    64   // fire flower
#define PLAYER_EV_1UP     128
#define PLAYER_EV_STAR    256
