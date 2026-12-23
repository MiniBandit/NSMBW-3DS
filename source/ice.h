// NSMBW-3DS - what an ice ball leaves behind: an enemy in a block of ice, to stand on,
// carry about, throw and break. Movement as in the Wii program.
#pragma once

#include "critters.h"
#include "enemies.h"
#include "objects.h"
#include "player.h"

#define MAX_ICE 8
#define ICE_ID  1000             // Mover.id of the first block

typedef struct {
	u8 state;                    // ICE_*
	u8 owner;                    // whose list the enemy is in: ICE_OF_*
	short idx;                   // and where
	bool fixed;                  // grows out of a pipe or swims: stays where it is
	float x, y, vx, vy;          // middle of its foot, pixels
	float ox, oy;                // the enemy's own place, from there
	float hw, h;
	int t;                       // frames until it thaws
	int grace;                   // frames it doesn't touch who threw it
} IceBlock;

enum { ICE_NONE, ICE_STILL, ICE_HELD, ICE_THROWN };
enum { ICE_OF_ENEMY, ICE_OF_CRITTER, ICE_OF_OBJECT };

typedef struct {
	IceBlock b[MAX_ICE];
	struct { float x, y, vx, vy, ang; int t, kind; } piece[24];
	int next_piece;
	Sprites *spr;
	Critters *crit;
	Objects *objs;
} Ice;

void ice_init(Ice *s, Sprites *spr, Critters *crit, Objects *objs);
// An ice ball at (x, y). True: it hit something, frozen or not.
bool ice_ball(Ice *s, float x, float y, float r);
// Fire on a block thaws it.
bool ice_fire(Ice *s, float x, float y, float r);
int ice_movers(const Ice *s, Mover *mv, int n, int max);
// After player_update. down: buttons just pressed.
void ice_update(Ice *s, const CollMap *m, Player *p, u32 held, u32 down, float cam_x);
void ice_draw(const Ice *s, float cam_x, float cam_y, bool back);   // its far walls, before the enemies; then the front
void ice_draw_player(const Player *p, float cam_x, float cam_y, bool back);
