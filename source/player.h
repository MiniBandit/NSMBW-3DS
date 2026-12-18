// NSMBW-3DS - player (placeholder) movement and tile collision.
#pragma once

#include <stdbool.h>
#include <3ds.h>

// collision types, keep in sync with tools/mkcoll.py
enum {
	C_EMPTY = 0,
	C_SOLID,
	C_ONEWAY,
	C_SLOPE,
	C_COIN,
	C_QBLOCK,
	C_BRICK,
};

#define TILE_PX 24

typedef struct {
	u16 *cells;          // per map cell: low byte type, high byte height id (RAM copy)
	const u8 *heights;   // 24 bytes per height id
	int w, h;            // map size in tiles
} CollMap;

typedef struct {
	float x, y;          // feet centre, world pixels
	float vx, vy;
	bool on_ground;
	bool facing_left;
	bool jump_held;      // still holding A since the jump started
	int coins;
	int anim;            // frame counter for the walk animation
	int bumped_tx, bumped_ty, bump_timer;  // last block hit from below
	bool dead;
	bool big;            // after a mushroom: taller, survives one hit
	bool fire;           // after a fire flower (implies big): throws fireballs
	float height;        // current hitbox height
	int invuln;          // frames of flashing invulnerability after a hit
	bool in_water;       // set by the caller each frame: swim physics
	bool at_surface;
	int wall_dir;
	int star;            // frames of star invincibility left        // in the air against a wall: -1 left, 1 right, 0 none     // set by the caller: head out of the water (A jumps out)
} Player;

void player_init(Player *p, float x, float y);
void player_set_big(Player *p, bool big);
// Runs one 60 Hz step. Returns a bitmask of PLAYER_EV_* events.
u32 player_update(Player *p, CollMap *m, u32 held, u32 down);

#define PLAYER_EV_COIN   1   // collected a coin tile (cell already cleared)
#define PLAYER_EV_BUMP   2   // hit a ? block or brick from below (see bumped_tx/ty)
#define PLAYER_EV_FELL   4   // fell out of the level
#define PLAYER_EV_JUMP  512  // left the ground with a jump (sound)
// 8 and 16 are used by enemies.h

// Hitbox (pixels): half width and height above the feet point.
#define PLAYER_HALF_W 8.0f
#define PLAYER_HEIGHT 22.0f       // small
#define PLAYER_HEIGHT_BIG 40.0f

int  coll_type(const CollMap *m, int tx, int ty);
// Highest floor surface under column px between from_y and to_y, or -1.
float coll_ground(const CollMap *m, float px, float from_y, float to_y);
// True if a box (feet at x,y) overlaps a wall, ignoring the bottom step.
bool coll_box_wall(const CollMap *m, float x, float y, float half_w, float height);
// Find a sensible spawn point: first column with ground, standing on it.
void coll_find_spawn(const CollMap *m, float *x, float *y);
