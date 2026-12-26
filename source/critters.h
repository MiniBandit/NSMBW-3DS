// NSMBW-3DS - the rarer enemies and hazards. One table says what each kind is (model,
// size, what hurts it); sizes, speeds and settings are the ones in the game's program.
#pragma once

#include <stdbool.h>
#include "enemies.h"
#include "level.h"
#include "rail.h"

#define MAX_CRITTERS 208         // 9-7 has 147 black Piranha Plants alone

#define CRIT_PARTS 9

typedef struct {
	u8 kind;                  // index in the table
	u8 state;
	u8 set[6];
	bool alive, active, left;
	float x, y, ox, oy;       // the game's position of it, pixels
	float vx, vy, roll;
	float size;               // 1, or 2 for the big ones
	int t, tick;              // frames in this state, and since it woke up
	int grace;                // frames in which touching it does nothing
	int down;                 // frames it stays knocked down
	bool frozen, inside;      // in a block of ice (ice.c) or on Yoshi's tongue; in his mouth
	RailRider rail;
	Fall fall;                // knocked out, falling off the screen
	bool held;                // in his hands
	short step;               // beasts.c: the part of what it does, frames
	u8 parts, hits;           // how many it is made of; how often it was hit
	float a, b;               // what a kind wants to keep
	float seg[CRIT_PARTS][2]; // its other parts, pixels
} Critter;

// What they throw.
typedef struct {
	u8 kind;                  // SHOT_*, 0 none
	bool left;
	float x, y, vx, vy, ang, y0;
	int t;
} CritShot;
enum { SHOT_NONE, SHOT_WRENCH, SHOT_ROCK, SHOT_EGG, SHOT_HAMMER };
#define MAX_CRIT_SHOTS 16

typedef struct {
	Critter c[MAX_CRITTERS];
	int n;
	const Level *lv;
	u32 clock;
	Sprites *spr;
	int quake;                // frames the ground still shakes
	CritShot shot[MAX_CRIT_SHOTS];
	float cam_y;              // the view's top: set before critters_update
	float water_y;            // the surface, -1 without: set before critters_update
} Critters;

bool critters_handles(int type);
void critters_init(Critters *s, const Level *lv);
// PLAYER_EV_* bits, as sprites_update
u32 critters_update(Critters *s, Sprites *spr, CollMap *m, Player *p, float cam_x);
bool critters_hit(Critters *s, float x, float y, float r);   // a fireball
int critters_freeze(Critters *s, float x, float y, float r, FrozenBox *box);     // as sprites_freeze
bool critters_bomb(const Critter *c);      // a Bob-omb, not going off yet
int critters_pow(Critters *s, float cam_x);
void critters_preload(const Critters *s);
void critters_draw(const Critters *s, float cam_x, float cam_y);
void critters_draw_back(const Critters *s, float cam_x, float cam_y);   // behind the course
