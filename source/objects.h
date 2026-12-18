// NSMBW-3DS - course objects other than walking enemies: coins, star coins,
// red coins, the midway flag, block sprites, moving platforms, piranha plants.
#pragma once

#include <stdbool.h>
#include "level.h"
#include "player.h"

#define MAX_OBJECTS 256

typedef struct {
	u16 type;
	u8 state;
	bool alive;
	float x, y;          // pixels: top-left of the sprite's tile
	float ox, oy;        // starting position
	float vx, vy;
	float w;             // platforms: width in pixels
	float range;         // platforms: travel distance in pixels
	int timer;
	int anim;
	// rolling hills
	float cx, cy, r;     // circle centre and radius, pixels
	float ang, omega;    // rotation (radians, clockwise) and speed per frame
	u8 tex;              // which hill texture
	u8 pipes;            // pipes around the rim (0, 1 or 8)
	int ent;             // entrance id the pipes lead into
	int hp;              // bosses
} Obj;

typedef struct {
	Obj o[MAX_OBJECTS];
	int count;
	Level *lv;
	float water_y;       // water surface, -1 if none
	float lava_y;        // lava / poison surface (deadly), -1 if none
	bool poison;
	int red_got;         // red coins collected from the ring's set
	int riding;          // platform the player stands on, or -1
} Objects;

typedef struct {
	int coins;           // coins collected this frame
	int score;
	bool hurt;
	int star;            // bit (1 << coin number) of a star coin just collected
	bool kill;           // fell into lava / poison
	bool pow;            // a POW block was hit: knock out enemies on screen
	bool reward;         // all 8 red coins: power-up (or extra life)
	bool boss_clear;     // the tower / castle boss is beaten
	bool spawn_goomba;   // a pipe generator lets a Goomba out at spawn_x/y
	float spawn_x, spawn_y;
	int enter_ent;       // >= 0: the player went into a pipe to this entrance
	bool midway;         // just passed the midway flag
	float midway_x, midway_y;
} ObjEvents;

// Creates objects from the area's sprites; block sprites are written into the
// level's working map/collision.
// star_have: star coins already collected this course (not respawned);
// past_midway: the midway flag is already taken.
void objects_init(Objects *s, Level *lv, int star_have, bool past_midway);
void objects_exit(void);   // frees the cached rolling hill textures
// Before player_update: move platforms (and the player standing on one).
void objects_move(Objects *s, Player *p);
// After player_update: platform landing, pickups, hazards.
void objects_update(Objects *s, Player *p, float prev_y, float cam_x, u32 held,
                    ObjEvents *ev);
// Things that sit behind the main layer (piranha plants in pipes).
void objects_draw_back(const Objects *s, float cam_x, float cam_y, u32 frame);
void objects_draw(const Objects *s, float cam_x, float cam_y, u32 frame);
// Water / lava, drawn over everything.
void objects_draw_front(const Objects *s, float cam_x, float cam_y, u32 frame);

// True for sprite ids this module handles by name.
bool objects_handles(int type);
// A fireball at (x, y) radius r: knocks out an object enemy. Returns true on a hit.
bool objects_hit(Objects *s, float x, float y, float r);

// collision value marking a POW block tile (? block with this item id)
#define POW_TILE (C_QBLOCK | (255 << 8))
