// NSMBW-3DS - what follows the fights with Bowser Jr. After the first two Kamek picks him up on his
// broom; after the last there is Peach on the deck of the big airship, and Kamek who takes her away.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include "level.h"
#include "player.h"

#define AIRSHIP_ENTRANCE 8

typedef struct {
	bool on, deck;
	int st, t;
	float cx, cy;        // the middle of the room, pixels
	float px;            // Peach
	int at;              // frames into what she does
	float kx, ky, vx, scale;   // Kamek
	bool caught;
} Airship;

bool airship_here(const Level *lv);              // this area has that deck
void airship_start(Airship *a, const Level *lv, Player *p);
bool airship_pick_up(Airship *a, const Level *lv);   // false: no such scene here
int  airship_movers(const Airship *a, Mover *mv, int n, int max);
// One step; what is to be held for the player. False: it is over.
bool airship_step(Airship *a, Player *p, u32 *held);
void airship_draw(Airship *a, float cam_x, float cam_y);
