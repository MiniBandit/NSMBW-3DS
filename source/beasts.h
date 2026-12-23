// NSMBW-3DS - more of the course's enemies, those that need more than walking about:
// moles, Wigglers, Pokeys, Lakitu ... They live in the list of critters.c, which calls
// this for the kinds from K_MOLE on.
#pragma once

#include "critters.h"

#define U 1.5f                       // the game's units to our pixels

enum { SPIKY = 1, FIREPROOF = 2, HAZARD = 4, EDGES = 8 };   // HAZARD: nothing hurts it
enum { K_WALK, K_BOMB, K_MECHA, K_BONES, K_SPLIT, K_SWOOP, K_URCHIN, K_PIRANHA_WALK, K_CEILING,
       K_BALL, K_STILL, K_PILLAR, K_ICICLE, K_FUZZY, K_BLOOPER,
       K_MOLE, K_WRENCH, K_SPIKETOP, K_CROW, K_PRICKLY, K_FOO, K_CRAB, K_SPOUT, K_JELLY, K_FISHBONE,
       K_POKEY, K_SLEDGE, K_WIGGLER, K_LAKITU, K_ANGLER, K_CHOMPER, K_MACE, K_BROOZER, K_FIRESNAKE,
       K_PARABOMB, K_NETKOOPA, K_BIGBOO };

typedef struct {
	u16 type;
	u8 how, flags;
	const char *arc, *model, *anim;
	float dx, dy;                 // from the tile's corner to its position (y up)
	float cy, hw, hh;             // its box: middle above the position, half sizes
	float speed, scale, rate;     // rate: of its animation
} CritKind;
extern const CritKind g_critkind[];

// critters.c
bool crit_walk(Critter *c, CollMap *m, float bounce);     // walks, turns at walls, falls; true: it stands
void crit_knock(Critter *c, float dir);
Critter *crit_add(Critters *s, int type, float x, float y);
int crit_nyb(const u8 *set, int n);
float crit_side(const Critter *c, const Player *p);       // -1: he is left of it

void beast_init(Critters *s, Critter *c, const Player *p);
u32 beast_step(Critters *s, Critter *c, Sprites *spr, CollMap *m, Player *p, float cam_x);  // PLAYER_EV_*
bool beast_box(const Critter *c, float *x0, float *y0, float *x1, float *y1);      // false: the table's
bool beast_away(const Critter *c);                        // not there to be touched at the moment
bool beast_stomped(Critters *s, Critter *c, Sprites *spr, Player *p);     // false: it simply falls
bool beast_hit(Critters *s, Critter *c, Sprites *spr, float y);           // fire; false: out it goes
u32 beasts_shots(Critters *s, Sprites *spr, CollMap *m, Player *p, float cam_x);
void beast_preload(const Critter *c);
void beast_draw(const Critters *s, const Critter *c, float cam_x, float cam_y);
void beasts_draw_shots(const Critters *s, float cam_x, float cam_y);
