// NSMBW-3DS - the end of the last castle: Bowser on his bridge, the switch that drops it,
// Kamek who was not the princess, the giant that comes out of the lava and breaks his way
// through the castle, the big switch and Peach.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include "level.h"
#include "player.h"

#define BRIDGE_PIECES 11
#define MAX_FLAMES 6

typedef struct {
	bool on, big;
	float x, y, vx, vy, to_y;
	int t;
} Flame;

typedef struct {
	bool on, big, scene, left, go_left;
	int st, t, next, steps;
	const char *anim;
	float frame, scale;
	bool loop;
	float x, y, vx, vy, turn;             // feet, pixels; units a frame, up is positive
	float drop[BRIDGE_PIECES], fall[BRIDGE_PIECES];
	Flame flame[MAX_FLAMES];
	int side_t;                           // until the next flame on the way to him
	bool pressed, big_pressed;
	int switch_t, big_switch_t;
	int lady, lady_t;                     // the princess who is not one
	float lady_x, lady_y;
	int peach, peach_t;
	float cage_y, peach_x, peach_y;
	int shots;
	float view;
	int shake;
	bool loaded;
} Bowser;

typedef struct { bool hurt, clear; int score; } BowserEvents;

bool bowser_handles(int type);
void bowser_init(Bowser *b, const Level *lv);
int  bowser_movers(Bowser *b, Mover *mv, int n, int max);
bool bowser_hold(const Bowser *b, const Player *p, u32 *held, u32 *down);
void bowser_update(Bowser *b, Player *p, Level *lv, CollMap *cm, float cam_x, float view_w, BowserEvents *ev);
bool bowser_hit(Bowser *b, float x, float y, float r);
// Seen from `mid` and `top` (-1: from the player); view: 0 as ever, 1 wide, more is wider yet.
bool bowser_view(const Bowser *b, float *mid, float *top);
void bowser_draw(Bowser *b, float cam_x, float cam_y);
