// NSMBW-3DS - extra course actors whose sprite ids are not built in: Kamek,
// Bowser Jr., Bowser and the spinning castle gears. The ids of this game's
// sprites are not known to this repository, so they are mapped by a text
// file on the SD card:
//
//   sdmc:/3ds/nsmbw-3ds/sprites.cfg
//     <sprite id> <kind> [<arc> <brres file> <model> [<animation>]]
//     kinds: kamek, bowserjr, bowser, gear.   '#' starts a comment.
//     e.g.   300 kamek kameck kameck.brres kameck wait
//
// Every sprite the game does not handle is written to
// sdmc:/3ds/nsmbw-3ds/unhandled.txt with its course, position and count, so
// the ids can be found by where they appear (the tower and castle bosses).
// Without a model line the actor is drawn as a simple shape.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include "level.h"
#include "player.h"
#include "excfg.h"

#define MAX_EXTRAS 24
#define MAX_EXTRA_SHOTS 8

typedef struct {
	bool alive, active;
	u8 kind;
	int cfg;             // index into the config (model)
	float x, y;          // feet centre (gear: centre)
	float ox, oy;        // spawn point
	float vx, vy;
	bool left, ground;
	int hp, timer, hurt_t, anim, dying;
	float r;             // gear radius
	float spin;
	bool hidden;         // Kamek between two places
	bool boss;           // beating it clears the course
} Extra;

typedef struct {
	float x, y, vx, vy;
	int life;
	bool fire;           // breath (flat) rather than a magic orb
} ExShot;

typedef struct {
	Extra e[MAX_EXTRAS];
	int count;
	ExShot shot[MAX_EXTRA_SHOTS];
} Extras;

typedef struct {
	bool hurt;
	bool stomp;          // the player landed on one: bounce already applied
	int score;
	bool boss_clear;     // Bowser Jr. / Bowser beaten
} ExtraEvents;

// Read sprites.cfg once. Safe if it does not exist.
void extras_config_load(void);
bool extras_handles(int sprite_type);
void extras_init(Extras *x, const Level *lv);
void extras_update(Extras *x, Player *p, CollMap *cm, float cam_x, ExtraEvents *ev);
void extras_draw(const Extras *x, float cam_x, float cam_y);
// A fireball at (x, y) radius r. True on a hit.
bool extras_hit(Extras *x, float cx, float cy, float r);

// Append the sprite types in this area that no module handles to unhandled.txt.
// `known` says whether a type is handled elsewhere.
void extras_log_unhandled(const Level *lv, const char *area, bool (*known)(int type));
