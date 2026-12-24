// NSMBW-3DS - items that come out of ? blocks (the grow power-up).
#pragma once

#include <stdbool.h>
#include "player.h"

#define MAX_ITEMS 8

enum { ITEM_MUSHROOM, ITEM_FIRE, ITEM_1UP, ITEM_STAR, ITEM_PROPELLER, ITEM_ICE, ITEM_PENGUIN, ITEM_MINI, ITEM_EGG,
       ITEM_COIN, ITEM_COINS, ITEM_VINE, ITEM_SPRING };     // these don't come out as an item

// What a ? block holds (high byte of its collision value). 1 to 9: a hidden one,
// 16 and up a ? block, 32 and up a brick, with the numbers of the tileset (0x802eff20);
// BLOCK_SPRITE + 0 to 15 is the setting of a block that is a sprite.
#define BLOCK_SPRITE  224
#define BLOCK_COINS   239      // + coins left in one with ten of them, 1 to 9
#define BLOCK_PSWITCH 249
#define BLOCK_1UP     250
#define BLOCK_STAR    251
#define BLOCK_POWERUP 252

typedef struct {
	float x, y;        // feet centre, pixels
	float vx, vy;
	bool right;
	int flutter;       // the propeller mushroom: frames in the air, 0 it is another
	int rise;          // frames left rising out of the block
	bool alive, held;  // held: on Yoshi's tongue
	int hangs;         // from the reserve: frames left at the top, over him,
	float through;     // then down through everything as far as this, 0 it is there
	int kind;          // ITEM_*
} Item;

typedef struct {
	Item it[MAX_ITEMS];
	float top;         // of the picture
	int got;           // what PLAYER_EV_POWERUP is about
	bool hatched;      // an egg broke, here
	float hatch_x, hatch_y;
} Items;

// What comes out for him: most power-ups are a mushroom while he is small.
int block_item(int code, const Player *p);
int items_form(int kind);  // the FORM_* it gives, -1 none

void items_init(Items *s);
// Spawn a power-up from the block at tile (tx, ty).
void items_spawn(Items *s, int tx, int ty, bool moving_right, int kind);
// Returns PLAYER_EV_POWERUP if the player picked one up.
u32 items_update(Items *s, CollMap *m, Player *p);
void items_drop(Items *s, float x, float y, int kind);     // out of an egg
bool items_fall(Items *s, int kind);       // from the reserve; false: no room
int form_item(int form);                                   // what gives it, -1 none
u32 items_take(Items *s, int kind);                        // what it does for him, as items_update
void items_draw(const Items *s, float cam_x, float cam_y);

#define PLAYER_EV_POWERUP 32   // anything that changes what he is: Items.got
#define PLAYER_EV_THREW   64   // put down or threw a block of ice
#define PLAYER_EV_1UP     128
#define PLAYER_EV_STAR    256
