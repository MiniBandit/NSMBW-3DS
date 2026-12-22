// NSMBW-3DS - the rails some lifts, enemies and coins travel on. They are map tiles
// (C_RAIL), each one a line or a piece of a circle, 32 kinds as in the game's
// dLineMng_c. Straight ones run along the tiles' lower and right edges.
#pragma once

#include <stdbool.h>
#include "level.h"

typedef struct {
	float x, y;          // where it is now, pixels
	float vx, vy;        // while falling, and how far it went last while riding
	float speed;         // pixels a frame
	bool stays;          // stops at an end stop instead of turning round
	int state;           // RAIL_*
	int tx, ty, seg;     // the piece it is on
	float at;            // how far along it
	float end_x, end_y;  // where it fell off
	int dir;             // 1: towards the piece's end, -1: back
} RailRider;

enum { RAIL_NONE = 0, RAIL_ON, RAIL_FALL, RAIL_STOPPED };

// Puts it on the rail nearest to (x, y), off to the right (or up), or the other way
// when back is set. With no rail near it starts to fall.
void rail_start(RailRider *r, const Level *lv, float x, float y, float speed, bool back);
void rail_step(RailRider *r, const Level *lv);
