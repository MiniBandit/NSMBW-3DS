// NSMBW-3DS - course objects other than walking enemies: coins, star coins,
// red coins, the midway flag, block sprites, moving platforms, piranha plants.
#pragma once

#include <stdbool.h>
#include "level.h"
#include "rail.h"
#include "player.h"
#include "gimmick.h"

#define MAX_OBJECTS 256
#define MAX_BLUE 128
#define MAX_MOVERS 128

#include "enemies.h"

enum { O_SPRING = 148, O_POW = 386, O_BARREL = 388 };    // the rest are in objects.c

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
	Nod nod;             // mushrooms: the spring of the cap
	Fall fall;           // knocked out, falling off the screen
	bool frozen;         // in a block of ice (ice.c)
	u8 hold;             // HOLD_*: in his hands or thrown (carry.h)
} Obj;

typedef struct {
	Obj o[MAX_OBJECTS];
	int count;
	Level *lv;
	// pools: each fills its zone, or the area named in its settings
	struct { u8 kind; float x0, x1, y0, top, y1; } liquid[16];
	int nliquid;
	float water_y;       // water surface where the player is, -1 if none
	float lava_y;        // lava / poison surface (deadly), -1 if none
	bool poison;
	int red_got;         // red coins collected from the ring's set
	Mover mv[MAX_MOVERS];   // what can be stood on near the player, this frame
	int nmv;
	Obj *shot;           // what spawn_proj made last
	RailRider coin_rail; // of the one star coin that travels
	float look_x;        // where the player is, for those who face him
	Gimmicks gim;        // switches, turning and sliding lifts, the scrolling camera
	bool jump_was, dash_was;   // the jump and the run button, a frame ago
	bool crushed;        // the player is squeezed between a block and a wall
	// coins that only exist while a P-switch runs
	struct { u16 x, y; bool taken; } blue[MAX_BLUE];
	int nblue;
	int p_timer;         // frames the P-switch has left
	int coin_cell;       // the area's own coin tile, -1 if it has none
} Objects;

typedef struct {
	int coins;           // coins collected this frame
	int score;
	bool hurt;
	int star;            // bit (1 << coin number) of a star coin just collected
	bool kill;           // fell into lava / poison
	bool pow;            // a POW block went off: knock out enemies on screen
	bool thrown;         // a barrel rolls here: it knocks out what it meets
	float thrown_x, thrown_y, thrown_r;
	bool reward;         // all 8 red coins: power-up (or extra life)
	bool boss_clear;     // the tower / castle boss is beaten
	bool pswitch;        // a P-switch was just pressed
	bool red;            // one of the coins was a red one
	bool door;           // enter_ent is a door's
	bool spring;         // bounced off a spring
	bool spawn_goomba;   // a pipe generator lets a Goomba out at spawn_x/y
	float spawn_x, spawn_y;
	int enter_ent;       // >= 0: the player went into a pipe to this entrance
	int item;            // a turning block gave something (its setting), else -1
	float item_x, item_y;
	bool broke, bump;    // one was broken, or just hit
	bool press;          // a ? or ! switch went down
	bool midway;         // just passed the midway flag
	float midway_x, midway_y;
} ObjEvents;

// Creates objects from the area's sprites; block sprites are written into the
// level's working map/collision.
// star_have: star coins already collected this course (not respawned);
#define MIDWAY_SPRITE 188
// past_midway: the midway flag is already taken.
void objects_init(Objects *s, Level *lv, int star_have, bool past_midway);
// A star or a slide at (x, y): out goes what it touches. row: how many so far.
int objects_freeze(Objects *s, float x, float y, float r, FrozenBox *box);        // as sprites_freeze
int objects_ball(const Objects *s, float x, float y, float r);     // which fire of a foe's is there, -1 none
void objects_star(Objects *s, float x, float y, float r, int *row);
void objects_exit(void);   // frees the cached rolling hill textures
// A P-switch comes out of the block at tile (tx, ty).
void objects_add_pswitch(Objects *s, int tx, int ty);
void objects_add_spring(Objects *s, int tx, int ty);
// Before player_update: move platforms (and the player standing on one).
void objects_move(Objects *s, Player *p, float cam_x, float cam_y);
void objects_arrive(Objects *s, int ent);   // through entrance ent: turns a hill's slot to it
// After player_update: platform landing, pickups, hazards.
void objects_pool(Objects *s, int *pool, float x0, float x1, float top, float bottom);
void objects_update(Objects *s, Player *p, float prev_y, float cam_x, u32 held,
                    ObjEvents *ev);
// Things that sit behind the main layer (piranha plants in pipes).
void objects_preload(const Objects *s);   // loads the models this area needs
void objects_draw_coins(const Objects *s, const u16 *map, float cam_x, float cam_y, u32 frame);   // of one tile layer
void objects_draw_back(const Objects *s, float cam_x, float cam_y, u32 frame);
void objects_draw(const Objects *s, float cam_x, float cam_y, u32 frame);
// Water / lava, drawn over everything.
void objects_draw_front(const Objects *s, float cam_x, float cam_y, u32 frame);

// True for sprite ids this module handles by name.
bool objects_handles(int type);
// A fireball at (x, y) radius r: knocks out an object enemy. Returns true on a hit.
bool objects_hit(Objects *s, float x, float y, float r);

// collision value marking a POW block tile (? block with this item id)
