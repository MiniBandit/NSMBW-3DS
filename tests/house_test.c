// The Toad houses' games, played through without a screen (source/house.c).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/house.h"

float coll_ground(const CollMap *m, float px, float from_y, float to_y)
{
	float g = (float)(m->h * LV_TILE - LV_TILE);
	return px > 0 && from_y <= g && to_y >= g ? g : -1;
}
bool coll_box_wall(const CollMap *m, float x, float y, float hw, float hh)
{
	return x - hw < 0 || x + hw > (float)(m->w * LV_TILE) || y - hh < 0;
}
void rail_start(RailRider *r, const Level *lv, float x, float y, float v, bool back) { memset(r, 0, sizeof *r); r->x = x; r->y = y; }
void rail_step(RailRider *r, const Level *lv) { }

static House h;
static Level lv;
static CollMap cm = { .w = 60, .h = 30 };
static Player p;
static int seen[32];

static void step(u32 held, u32 down)
{
	if (p.punch && !house_carries(&h) && ++p.punch > PUNCH_T)
		p.punch = 0;
	house_step(&h, &lv, &cm, &p, held, down, 0);
	for (int i = 0; i < h.nev; i++)
		seen[h.ev[i].what]++;
}

static void begin(void)
{
	memset(seen, 0, sizeof seen);
	memset(&p, 0, sizeof p);
	p.height = 24;
	p.on_ground = true;
	int n = 0;
	while (h.state != HS_PLAY && ++n < 2000)
		step(0, 0);
	assert(n < 600 && seen[HE_BEGIN] == 1);
}

static void hit(int i)
{
	p.climb = CLIMB_NET;
	p.x = h.panel[i].x + 5;
	p.y = h.panel[i].y + p.height * 0.7f;
	p.punch = 1;
	for (int k = 0; k < 90; k++)
		step(0, 0);
	assert(h.panel[i].open && !h.swung && fabsf(p.x - h.panel[i].x - 5) < 0.01f && p.swing == 0);
}

static void to_the_end(void)
{
	int n = 0;
	while (h.state != HS_LEAVE && ++n < 2000)
		step(0, 0);
	assert(h.state == HS_LEAVE);
	for (int i = 0; i < 20; i++)
		step(0, 0);
	assert(h.t >= 17);
}

int main(void)
{
	static LvSprite spr[20];
	lv.spr = spr;
	// three pairs of items, one of Bowsers and one of Jrs
	static const u8 IT[10] = { 0, 2, 6, 7, 8, 0, 2, 6, 7, 8 };
	for (int i = 0; i < 10; i++)
		spr[i] = (LvSprite){ .type = 428, .x = (u16)(100 + 120 * (i % 5)), .y = (u16)(100 + 120 * (i / 5)), .settings = { 0, 0, 0, 0, IT[i], (u8)i } };
	spr[10].type = 430;
	lv.nspr = 11;
	house_open(&h, &lv, 0);
	assert(h.kind == HOUSE_PANELS && h.npanel == 10);
	begin();
	for (int i = 0; i < 3; i++)
		hit(i), hit(i + 5);
	assert(h.got[OWN_MUSHROOM] == 1 && h.got[OWN_FIRE] == 1 && h.got[OWN_STAR] == 1);
	assert(seen[HE_PERFECT] == 1 && seen[HE_PAIR] == 6 && h.state != HS_PLAY);
	to_the_end();
	assert(seen[HE_WIN] == 1 && !seen[HE_LOSE]);
	for (int i = 0; i < 10; i++)
		assert(h.panel[i].open);

	house_open(&h, &lv, 0);
	begin();
	hit(3), hit(0), hit(4), hit(8);      // Bowser, a mushroom, Jr, Bowser again
	assert(seen[HE_PAIR_BOWSER] == 1);
	to_the_end();
	assert(seen[HE_LOSE] == 1 && !h.got[0]);

	// the cannon: straight up at the balloon over it
	memset(spr, 0, sizeof spr);
	spr[0] = (LvSprite){ .type = 429 };
	spr[1] = (LvSprite){ .type = 202, .x = 600, .y = 672 };
	spr[2] = (LvSprite){ .type = 412, .x = 612, .y = 400 };
	lv.nspr = 3;
	house_open(&h, &lv, 0);
	assert(h.kind == HOUSE_CANNONS);
	begin();
	p.x = 612;
	p.y = h.cannon[0].y - 56 * 1.5f;
	step(0, 0);
	assert(h.in == 1 && house_carries(&h));
	step(0, KEY_A);
	to_the_end();
	assert(h.ups == 1 && seen[HE_POP] == 1 && seen[HE_SHOT] == 1 && seen[HE_WIN] == 1);
	// and as far to the side as it goes: he lands and it ends
	house_open(&h, &lv, 0);
	begin();
	p.x = 612;
	p.y = h.cannon[0].y - 56 * 1.5f;
	for (int i = 0; i < 100; i++)
		step(KEY_LEFT, 0);
	assert(h.angle < -1.2f && h.angle > -1.31f);
	step(0, KEY_A);
	to_the_end();
	assert(h.ups == 0 && seen[HE_LOSE] == 1);

	// the chest: from on top of it
	memset(spr, 0, sizeof spr);
	spr[0] = (LvSprite){ .type = 203, .x = 600, .y = 600, .settings = { 0, 0, 0, 0, 0, 7 } };
	lv.nspr = 1;
	house_open(&h, &lv, 0);
	Mover mv[2];
	assert(h.kind == HOUSE_CHEST && house_movers(&h, mv, 0, 2) == 1);
	memset(&p, 0, sizeof p);
	p.on_ground = true;
	p.x = 400;
	step(0, 0);
	assert(!house_holds(&h));
	p.x = h.cx;
	p.y = mv[0].top;
	to_the_end();
	assert(h.got[OWN_STAR] == 1);
	puts("house ok");
	return 0;
}
