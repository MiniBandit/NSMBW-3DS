// NSMBW-3DS - Yoshi: out of his egg, ridden, his tongue and what he has in his mouth, and
// the fruit he eats. How he moves with Mario on his back is in player.c.
#pragma once

#include "critters.h"
#include "enemies.h"
#include "items.h"
#include "level.h"
#include "objects.h"
#include "player.h"

#define MAX_FRUIT 40
#define MAX_BUSH  64

enum { YOSHI_NONE, YOSHI_OUT, YOSHI_STAND, YOSHI_WAIT, YOSHI_RIDDEN, YOSHI_RUN };
enum { CATCH_NONE, CATCH_ENEMY, CATCH_CRITTER, CATCH_OBJECT, CATCH_ITEM, CATCH_FRUIT, CATCH_FIRE };

typedef struct {
	u8 state;                    // YOSHI_*
	float x, y, vx, vy;          // feet, pixels
	bool left, air;
	int t;                       // frames in this state
	int grace;                   // before Mario can get on again
	int fruit;                   // eaten so far; the fifth makes an egg
	bool egg;                    // which he lays once he has swallowed
	u8 what;                     // CATCH_*: on his tongue or in his mouth,
	short idx;                   // and where in its list
	bool keeps;                  // it stays in his mouth until he spits it out
	bool fire;                   // he just spat fire
	struct { float x, y; bool gone; } food[MAX_FRUIT];
	int nfood;
	struct { float x, y; u8 size; } bush[MAX_BUSH];
	int nbush;
	Sprites *spr;
	Critters *crit;
	Objects *objs;
	Items *items;
} Yoshi;

bool yoshi_handles(int type);
// ridden: Mario came through a pipe on him.
void yoshi_init(Yoshi *s, const Level *lv, Sprites *spr, Critters *crit, Objects *objs, Items *items, bool ridden);
void yoshi_preload(const Yoshi *s, bool eggs);
// Before player_update: getting off, the tongue. Takes the buttons it uses out of *down.
void yoshi_buttons(Yoshi *s, Player *p, u32 *down);
// After the enemies and the items; PLAYER_EV_* bits.
u32 yoshi_update(Yoshi *s, const CollMap *m, Player *p, float cam_x);
// Mario is hit: off he falls, and Yoshi runs.
void yoshi_lose(Yoshi *s, Player *p);
void yoshi_draw_bushes(const Yoshi *s, float cam_x, float cam_y);
void yoshi_draw(const Yoshi *s, float cam_x, float cam_y, u32 frame);
