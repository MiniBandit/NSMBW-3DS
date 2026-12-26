// NSMBW-3DS - rarer enemies and hazards, see critters.h.

#include <math.h>
#include <string.h>
#include "critters.h"
#include "beasts.h"
#include "audio.h"
#include "bits.h"
#include "stereo.h"
#include "act3d.h"

#define GRAVITY  0.28125f
#define FALL_MAX 6.0f
#define PI 3.14159265f

const CritKind g_critkind[] = {
	{ 101, K_BOMB, 0, "bombhei", "bombhei", "walk", 8, -16, 8, 8, 8, .5f, 1, 1 },
	{ 232, K_MECHA, FIREPROOF | EDGES, "mecha_koopa", "mecha_koopa", "walk", 8, -16, 8.5f, 9, 8.5f, .5f, 1, 1 },
	{ 271, K_WALK, 0, "mouse", "mouse", "walk", 8, -16, 8, 8, 8, .5f, 1, 1 },
	{ 200, K_WALK, 0, "kuriboMini", "kuriboMini", "walk", 8, -16, 4, 5, 4, .4f, 1, 1 },
	{ 198, K_SPLIT, 0, "kuribo", "kuribo", "walk", 8, -16, 16, 16, 16, .5f, 2, .8f },
	{ 199, K_SPLIT, 0, "kuribo", "kuribo", "walk", 8, -16, 24, 24, 24, .5f, 3, .6f },
	{ 119, K_BONES, 0, "karon", "karon", "walk", 8, -16, 14, 12, 14, .5f, 2, 1 },
	{ 100, K_SWOOP, 0, "basabasa", "basabasa_fly", "fly", 8, -16, 8, 8, 8, 1, 1, 1 },
	{ 193, K_URCHIN, SPIKY | FIREPROOF, "unizo", "unizo", "wait", 8, -8, 0, 16, 16, 0, 1, 1 },
	{ 194, K_URCHIN, SPIKY | FIREPROOF, "unizoBig", "unizoBig", "wait", 8, -8, 0, 48, 48, 0, 1, 1 },
	{ 264, K_PIRANHA_WALK, SPIKY, "pakkun_walk", "pakkun_walk", "walk", 8, -16, 8, 6, 8, .5f, 1, 1 },
	{ 26, K_CEILING, SPIKY, "togezo", "togezo", "walk", 8, -16, 8, 8, 8, .5f, 1, 1 },
	{ 63, K_BALL, SPIKY | HAZARD, "iron_ball", "iron_ball", NULL, 16, -32, 16, 12, 12, 1, 1, 1 },
	{ 98, K_BALL, SPIKY | HAZARD, "iron_ball", "iron_ballBig", NULL, 8, -16, 32, 27, 27, 1, 1, 1 },
	{ 342, K_STILL, SPIKY | HAZARD, "pakkun_black", "pakkun_black", "attack", 8, -16, 8, 7, 8, 0, .89f, 1 },
	{ 74, K_STILL, SPIKY, "pakkun", "pakkun", "attack", 8, -16, 20, 8, 20, 0, 2, 1 },
	{ 104, K_STILL, SPIKY | HAZARD, "bilikyu", "bilikyu", NULL, 8, -8, 0, 8, 8, 0, 1, 1 },
	{ 137, K_PILLAR, SPIKY | HAZARD, "daikonbou", "daikonbou", NULL, 32, -16, 0, 30, 0, 0, 1, 1 },
	{ 140, K_PILLAR, SPIKY | HAZARD, "daikonbou", "daikonbou", NULL, 32, 0, 0, 30, 0, 0, 1, 1 },
	{ 141, K_PILLAR, SPIKY | HAZARD, "daikonbou", "daikonbou", NULL, 16, -32, 0, 30, 0, 0, 1, 1 },
	{ 142, K_PILLAR, SPIKY | HAZARD, "daikonbou", "daikonbou", NULL, 0, -32, 0, 30, 0, 0, 1, 1 },
	{ 201, K_ICICLE, SPIKY | HAZARD, "obj_turara_kotei", "obj_turara_kotei_S", NULL, 8, 0, -8, 6, 8, 0, 1, 1 },
	{ 265, K_ICICLE, SPIKY | HAZARD, "obj_turara_rakka", "obj_turara_rakka_S", NULL, 8, 0, -8, 6, 8, 0, 1, 1 },
	{ 111, K_BLOOPER, SPIKY, "gesso", "gesso", "swim1", 8, -8, 0, 8, 10, 0, 1, 1 },
	{ 343, K_FUZZY, SPIKY, "chorobon", "chorobon", "run", 8, -8, 0, 13, 13, 1, 1, 1 },
	// beasts.c
	{ 303, K_MOLE, 0, "choropoo", "choropoo", "walk", 8, -16, 7, 7, 8, 1.9f, 1, .8f },
	{ 352, K_WRENCH, 0, "choropoo", "choropoo", "throw_2", 8, -16, 9, 8, 10, 0, 1, 1 },
	{ 60, K_SPIKETOP, SPIKY | FIREPROOF, "met_toge", "met_toge", "walk", 8, -8, 0, 7, 7, .5f, 1, 1 },
	{ 134, K_CROW, 0, "crow", "crow", "fly", 8, -8, 0, 8, 8, 2, 1, 1 },
	{ 170, K_PRICKLY, SPIKY, "kuribo_iga", "kuribo_iga", "walk", 8, -16, 10, 10, 10, .5f, 1, 1 },
	{ 238, K_FOO, 0, "huhu", "huhu", "wait", 8, -16, 12, 8, 12, 0, 1.3f, 1 },
	{ 195, K_CRAB, 0, "kanibo", "kanibo", "wait_L", 8, -16, 8, 8, 8, 1.3f, 1, 1 },
	{ 263, K_SPOUT, SPIKY, "pakkun_water", "pakkun_water", "foo", 8, -8, 12, 8, 12, 0, 1, 1 },
	{ 425, K_JELLY, SPIKY | FIREPROOF, "kurage", "kurage", "wait", 8, -8, 3, 13, 11, 0, 1, 1 },
	{ 196, K_FISHBONE, SPIKY, "fishbone", "fishbone", "swim", 8, -8, 0, 8, 8, .3f, 1, 1 },
	{ 105, K_POKEY, SPIKY, "sanbo", "sanbo_body", NULL, 8, -16, 8, 8, 8, .25f, 1, 1 },
	{ 120, K_SLEDGE, 0, "bros_mega", "bros_mega", "walk", 8, -16, 16, 14, 16, .125f, 1, 1 },
	{ 130, K_WIGGLER, FIREPROOF, "hanachan_head", "hanachan_head", "walk_normal", 8, -16, 10, 7, 10, .5f, 1, 1 },
	{ 240, K_WIGGLER, FIREPROOF | HAZARD, "hanachan_big_head", "hanachan_big_head", "walk_normal", 8, -16, 32, 20, 32, .75f, 1, 1 },
	{ 124, K_LAKITU, 0, "jugem", "jugem", "wait", 8, -8, 12, 12, 14, 2, 1, 1 },
	{ 54, K_LAKITU, 0, "jugem", "jugem", "wait", 8, -8, 12, 12, 14, 2, 1, 1 },
	{ 233, K_ANGLER, SPIKY, "ankou", "ankou", "swim", 8, -8, 0, 14, 14, .5f, 1, 1 },
	{ 258, K_ANGLER, SPIKY, "ankou", "ankou", "swim", 8, -8, 0, 14, 14, .5f, 1, 1 },
	{ 180, K_CHOMPER, SPIKY | FIREPROOF, "bakubaku", "bakubaku", "swim", 8, -8, 0, 20, 20, 1.25f, 1.25f, 1 },
	{ 109, K_MACE, SPIKY | HAZARD, "guru", "guru", "rotate", 8, -8, 0, 16, 16, 0, 1, 1 },
	{ 102, K_BROOZER, 0, "crasher", "crasher", "walk", 8, -16, 16, 12, 16, .5f, 1, 1 },
	{ 158, K_FIRESNAKE, SPIKY | FIREPROOF, "fire_snake", "fire_snake_head", "wait", 8, -16, 6, 4, 6, .5f, 1, 1 },
	{ 269, K_PARABOMB, 0, "bombhei", "bombhei", "para_drop", 8, -8, 10, 8, 14, .5f, 1, 1 },
	{ 270, K_PARABOMB, 0, "bombhei", "bombhei", "para_drop", 8, -8, 10, 8, 14, .5f, 1, 1 },
	{ 125, K_NETKOOPA, 0, "nokonokoB", "nokonokoB", "net_walk1", 8, -8, 0, 10, 14, .5f, 1, 1 },
	{ 126, K_NETKOOPA, 0, "nokonokoB", "nokonokoB", "net_walk1", 8, -8, 0, 10, 14, .5f, 1, 1 },
	{ 61, K_BIGBOO, SPIKY | HAZARD, "teresa", "teresaA", NULL, 8, -8, 0, 44, 44, .5f, 4.65f, 1 },
};
#define K g_critkind
#define KINDS (int)(sizeof g_critkind / sizeof *g_critkind)

#define nyb crit_nyb
int crit_nyb(const u8 *set, int n)
{
	u8 b = set[(n - 1) / 2];
	return n & 1 ? b >> 4 : b & 15;
}

static int kind_of(int type)
{
	for (int i = 0; i < KINDS; i++)
		if (K[i].type == type)
			return i;
	return -1;
}

bool critters_handles(int type) { return kind_of(type) >= 0; }

static Critter *add(Critters *s, int kind, float x, float y)
{
	Critter *c = NULL;
	if (s->n < MAX_CRITTERS)
		c = &s->c[s->n++];
	for (int i = 0; i < s->n && !c; i++)
		if (!s->c[i].alive && !s->c[i].fall.on)
			c = &s->c[i];
	if (!c)
		return NULL;
	*c = (Critter){ .kind = (u8)kind, .alive = true, .left = true, .x = x, .y = y, .ox = x, .oy = y, .size = 1 };
	return c;
}

Critter *crit_add(Critters *s, int type, float x, float y)
{
	Critter *c = add(s, kind_of(type), x, y);
	if (c) {
		c->active = true;
		c->vx = -K[c->kind].speed * U;
	}
	return c;
}

void critters_init(Critters *s, const Level *lv)
{
	// the Fuzzies' speeds; a column of settings picks one, another the way they go
	static const float FUZZY[8] = { 1, 1.5f, 2, 3.2f, .25f, .5f, .75f, 2.5f };
	memset(s, 0, sizeof *s);
	s->lv = lv;
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *p = &lv->spr[i];
		int k = kind_of(p->type);
		if (k < 0 || s->n >= MAX_CRITTERS)
			continue;
		const u8 *q = p->settings;
		Critter *c = add(s, k, p->x + K[k].dx * U, p->y - K[k].dy * U);
		memcpy(c->set, q, 6);
		c->vx = -K[k].speed * U;
		switch (K[k].how) {
		case K_WALK:
			if (p->type == 271 && nyb(q, 12) == 0) {
				c->left = false;
				c->vx = -c->vx;
			}
			break;
		case K_PIRANHA_WALK:
			c->left = nyb(q, 10) & 1;
			break;
		case K_URCHIN:
			c->left = nyb(q, 10) & 1;
			break;
		case K_BALL:
			c->vx = 0;
			break;
		case K_STILL:
			if (p->type == 74 && nyb(q, 12) == 1) {
				c->roll = PI;
				c->y -= 16 * U;
			}
			break;
		case K_FUZZY: {
			if (nyb(q, 10) & 1)
				c->size = 1.8f;
			rail_start(&c->rail, lv, c->x, c->y, FUZZY[nyb(q, 11) & 7] * U, nyb(q, 12) & 1);
			break;
		}
		default:
			if (K[k].how >= K_MOLE)
				beast_init(s, c, NULL);
			break;
		}
	}
}

// ------------------------------------------------------------ spike pillars

static const u16 OUT0[48] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 16, 17, 19, 21, 25, 29, 34, 41, 48, 55, 64,
	74, 84, 94, 104, 114, 124, 134, 144, 154, 164, 174, 184, 194, 204, 214, 224, 234, 244, 254, 256, 256 };
static const u16 OUT1[27] = { 8, 15, 23, 32, 40, 49, 58, 67, 77, 86, 96, 107, 117, 128, 139, 150, 162, 173, 185, 198, 210, 223,
	236, 249, 256, 256, 256 };

// How far out it is, pixels: waits, comes out, stays, goes back.
static float pillar_out(const Critter *c, u32 clock)
{
	static const int T_OUT[3] = { 48, 27, 112 }, T_BACK[3] = { 110, 27, 200 };
	static const float FAR[4] = { 256, 112, 224, 160 };
	int k = nyb(c->set, 5) & 3, wait = c->set[4], hold = c->set[5];
	if (k > 2)
		k = 2;
	int all = wait + T_OUT[k] + hold + T_BACK[k], from = nyb(c->set, 6) & 3;
	int t = (int)((clock + (from == 2 ? (u32)(wait + T_OUT[k]) : 0u)) % (u32)all);
	float e;
	if (t < wait)
		e = 0;
	else if ((t -= wait) < T_OUT[k])
		e = k == 0 ? OUT0[t] : k == 1 ? OUT1[t] : 256.0f * (float)(t + 1) / (float)T_OUT[k];
	else if ((t -= T_OUT[k]) < hold)
		e = 256;
	else {
		t -= hold;
		e = k == 1 ? 256 - OUT1[t] : 256.0f - 256.0f * (float)(t + 1) / (float)T_BACK[k];
	}
	return e / 256.0f * FAR[nyb(c->set, 7) & 3] * U;
}

static void pillar_way(int type, float *dx, float *dy)
{
	*dx = type == 141 ? -1 : type == 142 ? 1 : 0;
	*dy = type == 137 ? 1 : type == 140 ? -1 : 0;
}

// ------------------------------------------------------------ boxes

static void box_of(const Critter *c, float *x0, float *y0, float *x1, float *y1)
{
	int type = K[c->kind].type;
	if (K[c->kind].how >= K_MOLE && beast_box(c, x0, y0, x1, y1))
		return;
	float hw = K[c->kind].hw * U, hh = K[c->kind].hh * U, cy = K[c->kind].cy * U;
	if (K[c->kind].how == K_FUZZY && c->size > 1)
		hw = hh = 25 * U;
	if (K[c->kind].how == K_ICICLE && nyb(c->set, 12) == 1) {
		cy *= 2;
		hh *= 2;
	}
	if (c->roll > 3)
		cy = -cy;
	*x0 = c->x - hw; *x1 = c->x + hw;
	*y0 = c->y - cy - hh; *y1 = c->y - cy + hh;
	if (K[c->kind].how == K_PILLAR) {
		float dx, dy, len = 445 * U;
		pillar_way(type, &dx, &dy);
		*x0 = c->x - (dx > 0 ? len : dx < 0 ? 0 : hw);
		*x1 = c->x + (dx > 0 ? 0 : dx < 0 ? len : hw);
		*y0 = c->y - (dy > 0 ? len : dy < 0 ? 0 : hw);
		*y1 = c->y + (dy > 0 ? 0 : dy < 0 ? len : hw);
	}
}

static bool ceiling_at(const CollMap *m, float x, float y)
{
	int t = coll_type(m, (int)floorf(x / TILE_PX), (int)floorf(y / TILE_PX));
	return t == C_SOLID || t == C_BRICK || t == C_QBLOCK || t == C_HARD;
}

// Walks, turns at walls (and edges), falls. True when it stands on something.
#define walk crit_walk
bool crit_walk(Critter *c, CollMap *m, float bounce)
{
	float hw = K[c->kind].hw * U * 0.75f, h = K[c->kind].hh * 2 * U - 2;
	if (c->vy >= 0 && c->vy <= 1.0f)
		coll_carry(m, &c->x, &c->y, hw, h);
	float vx = coll_walk(m, &c->x, c->y, c->vx, hw, h);
	c->vx = vx == c->vx ? vx : vx * bounce;
	c->vy = fminf(c->vy + GRAVITY, FALL_MAX);
	float g = c->vy < 0 ? -1.0f : coll_ground(m, c->x, c->y, c->y + c->vy + 4.0f);
	if (g < 0) {
		c->y += c->vy;
		return false;
	}
	c->y = g;
	c->vy = 0;
	return true;
}

#define side_of crit_side
float crit_side(const Critter *c, const Player *p) { return p->x < c->x ? -1.0f : 1.0f; }

static void ball_step(Critter *c, CollMap *m, const Player *p)
{
	static const float TOP[4] = { 2, 1, 1.5f, 2 };
	int way = nyb(c->set, 11) & 3, top = nyb(c->set, 12) & 3;
	float r = K[c->kind].cy * U;
	if (c->state == 0) {
		float dir = way == 0 ? -1.0f : way == 1 ? 1.0f : side_of(c, p);
		if ((nyb(c->set, 10) & 1) && dir != side_of(c, p))
			return;                      // only rolls when he is on that side
		c->state = 1;
		c->vx = top ? dir * TOP[top] * U : 0;
	}
	bool on = walk(c, m, nyb(c->set, 9) & 1 ? 1.0f : 0.5f);
	if (on) {
		float a = coll_ground(m, c->x - 6, c->y - 12, c->y + 14), b = coll_ground(m, c->x + 6, c->y - 12, c->y + 14);
		float slope = a >= 0 && b >= 0 ? (b - a) / 12.0f : 0;
		float s = fabsf(slope), acc = s < 0.15f ? 0 : s < 0.35f ? .0078f : s < 0.7f ? .0156f : s < 1.2f ? .0234f : .0312f;
		c->vx += (slope > 0 ? acc : -acc) * U;
		float max = TOP[top] * U;
		c->vx = fmaxf(-max, fminf(max, c->vx));
	}
	c->roll = fmodf(c->roll + c->vx / r, 2 * PI);
}

static void icicle_step(Critter *c, CollMap *m, const Player *p)
{
	if (K[c->kind].type == 201)
		return;
	c->t++;
	if (c->state == 0 && !p->dead && fabsf(p->x - c->x) <= 64 * U && p->y > c->y) {
		c->state = 1;
		c->t = 0;
	} else if (c->state == 1) {          // shakes, then lets go
		c->x = c->ox + (c->t & 2 ? 1.0f : -1.0f);
		if (c->t > 30) {
			c->x = c->ox;
			c->state = 2;
		}
	} else if (c->state == 2) {
		float len = (nyb(c->set, 12) == 1 ? 32 : 16) * U;
		c->vy = fminf(c->vy + .15625f * U, 4 * U);
		if (coll_ground(m, c->x, c->y + len, c->y + len + c->vy) >= 0 || c->y > m->h * TILE_PX) {
			c->state = 3;                // broken
			c->t = 0;
		}
		c->y += c->vy;
	} else if (c->state == 3 && c->t > 30 && nyb(c->set, 5) == 0) {
		c->state = 4;                    // grows back
		c->t = 0;
		c->vy = 0;
		c->y = c->oy;
	} else if (c->state == 4 && c->t >= 240) {
		c->state = 0;
	}
}

// Bob-ombs and Mechakoopas once stomped: lie there, slide when touched.
static void lying_step(Critter *c, CollMap *m)
{
	bool was = c->vy > 1;
	float vy = c->vy;
	if (walk(c, m, 0.85f) && was && vy > 1.5f)
		c->vy = 0;
	float dec = 0.0625f * U;
	if (c->vy == 0)
		c->vx = fabsf(c->vx) <= dec ? 0 : c->vx - (c->vx > 0 ? dec : -dec);
}

// Knocked out: plants burst, the others fly off.
#define knock crit_knock
void crit_knock(Critter *c, float dir)
{
	int how = K[c->kind].how;
	c->alive = false;
	if (how == K_STILL || how == K_PIRANHA_WALK || how == K_SPOUT) {
		shout(SFX_PLANT_DOWN, FX_BURST, 0, c->x, c->y - K[c->kind].cy * U);
		return;
	}
	c->tick = 0;
	fall_start(&c->fall, dir, c->left);
}

// Takes everything near it along; a Bob-omb it reaches starts to burn.
static void blow_up(Critters *s, Critter *c, Sprites *spr)
{
	float r = 26 * U;
	for (int i = 0; i < spr->count; i++) {
		Enemy *e = &spr->e[i];
		if (e->alive && !e->held && fabsf(e->x - c->x) < r && fabsf(e->y - c->y) < r) {
			enemy_knock(e, e->x < c->x ? -1.0f : 1.0f);
			shout(SFX_DOWN, FX_HIT, 100, e->x, e->y - 10);
		}
	}
	for (int i = 0; i < s->n; i++) {
		Critter *o = &s->c[i];
		if (o == c || !o->alive || (K[o->kind].flags & HAZARD) || fabsf(o->x - c->x) >= r || fabsf(o->y - c->y) >= r)
			continue;
		if (K[o->kind].how != K_BOMB)
			knock(o, o->x < c->x ? -1.0f : 1.0f);
		else if (o->state == 0)
			o->state = 1, o->t = 200;
	}
}

static void step(Critters *s, Critter *c, CollMap *m, Player *p, Sprites *spr)
{
	float speed = K[c->kind].speed * U;
	switch (K[c->kind].how) {
	case K_BOMB:
		if (c->state == 0) {
			walk(c, m, 1);
		} else if (c->state == 1) {      // the fuse
			lying_step(c, m);
			if (++c->t >= 240) {
				c->state = 2;
				c->t = 0;
				shout(SFX_BOMB, FX_BURST, 0, c->x, c->y - 8 * U);
				blow_up(s, c, spr);
			}
		} else if (++c->t > 8) {
			c->alive = false;
		}
		break;
	case K_MECHA:
		if (c->state == 0) {
			bool on = walk(c, m, 1);
			if (on && coll_ground(m, c->x + (c->vx > 0 ? 8.0f : -8.0f), c->y - 8, c->y + 20) < 0)
				c->vx = -c->vx;
		} else {
			lying_step(c, m);
			if (c->t == 240)
				shout(SFX_MECHA_UP, -1, 0, c->x, c->y);
			if (++c->t >= 300) {
				c->state = 0;
				c->vx = side_of(c, p) * speed;
			}
		}
		break;
	case K_BONES:
		if (c->down > 0) {
			if (--c->down == 0)
				c->vx = side_of(c, p) * speed;
			break;
		}
		walk(c, m, 1);
		break;
	case K_WALK: case K_SPLIT:
		if (walk(c, m, 1) && c->state == 1) {   // thrown out of the bigger one
			c->state = 0;
			c->vx = c->vx < 0 ? -speed : speed;
		}
		break;
	case K_SWOOP:
		if (c->state == 0) {
			if (!p->dead && p->y > c->y && fabsf(p->x - c->x) < 80 * U) {
				c->state = 1;
				c->vx = 0;
				shout(SFX_SWOOP, -1, 0, c->x, c->y);
			}
		} else if (c->state == 1) {      // drops to just above him
			c->vy = fminf(c->vy + GRAVITY, 2 * U);
			c->y += c->vy;
			if (c->y > p->y - 40 * U || coll_ground(m, c->x, c->y, c->y + 56 * U) >= 0) {
				c->state = 2;
				c->vy = 2 * U;
				c->left = p->x < c->x;
			}
		} else {
			c->vy = fmaxf(c->vy - .08f * U, 0);      // (0x80b4c160)
			c->y += c->vy;
			c->vx += c->left ? -.03125f * U : .03125f * U;
			c->vx = fmaxf(-speed, fminf(speed, c->vx));
			c->x += c->vx;
		}
		break;
	case K_URCHIN: {
		float range = (float)nyb(c->set, 11) * 16 * U;
		if (range <= 0)
			break;
		bool up = nyb(c->set, 12) == 0;
		float at = up ? c->oy - c->y : c->x - c->ox;
		float v = fminf(fmaxf(0, range - fabsf(at)) / (16 * U) + .125f, .5f) * U;
		at += c->left ? -v : v;
		if (at >= range)
			c->left = true;
		if (at <= -range)
			c->left = false;
		if (up)
			c->y = c->oy - at;
		else
			c->x = c->ox + at;
		break;
	}
	case K_PIRANHA_WALK: {
		float range = (float)(nyb(c->set, 12) + 1) * 16 * U;
		c->x += c->left ? -speed : speed;
		if (c->x < c->ox - range)
			c->left = false;
		if (c->x > c->ox + range)
			c->left = true;
		c->vx = c->left ? -speed : speed;
		break;
	}
	case K_CEILING:
		if (c->state == 0) {             // upside down under the ceiling
			c->roll = PI;
			float nx = c->x + c->vx, side = c->vx > 0 ? 10.0f : -10.0f;
			if (!ceiling_at(m, nx + side, c->y - 24 - 12) || ceiling_at(m, nx + side, c->y - 12))
				c->vx = -c->vx;
			else
				c->x = nx;
			if (!p->dead && p->y > c->y && fabsf(p->x - c->x) < 64 * U)
				c->state = 1;
		} else {
			c->roll = c->state == 1 ? c->roll : 0;
			float vx = c->vx;
			if (c->state == 1)
				c->vx = 0;
			if (walk(c, m, 1) && c->state == 1) {
				c->state = 2;
				vx = side_of(c, p) * speed;
			}
			if (c->state == 1 || vx != c->vx)
				c->vx = c->vx == 0 ? vx : c->vx;
		}
		break;
	case K_BALL: ball_step(c, m, p); break;
	case K_ICICLE: icicle_step(c, m, p); break;
	case K_PILLAR: {
		float dx, dy, e = pillar_out(c, s->clock);
		pillar_way(K[c->kind].type, &dx, &dy);
		c->x = c->ox + dx * e;
		c->y = c->oy + dy * e;
		break;
	}
	case K_BLOOPER: {                // up in a slant towards him, a rest, down a little (0x80ba28e0)
		static const float X[4] = { 0, 2.2f, 0, 0 }, UP[4] = { 0, 2.7f, 0, -.5f };
		float wx = X[c->state] * (c->left ? -1.0f : 1.0f), wy = UP[c->state], ax = .06f, ay = .125f;
		int t = c->t++;
		if (c->state == 1 && t < 18)
			ax = .25f, ay = .35f;
		else if (c->state == 1)
			wx = c->left ? -.5f : .5f, wy = -.55f;
		wx *= U;
		wy *= -U;
		c->vx += fmaxf(-ax * U, fminf(ax * U, wx - c->vx));
		c->vy += fmaxf(-ay * U, fminf(ay * U, wy - c->vy));
		float nx = c->x + c->vx, ny = c->y + c->vy;
		bool wall = ceiling_at(m, nx + (c->vx < 0 ? -12.0f : 12.0f), c->y);
		if (!wall)
			c->x = nx;
		if (s->water_y >= 0 && ny < s->water_y + 15)
			ny = s->water_y + 15;
		if (c->vy < 0 ? !ceiling_at(m, c->x, ny - 15) : !ceiling_at(m, c->x, ny + 15))
			c->y = ny;
		else
			c->vy = 0;
		bool below = p->y - p->height / 2 > c->y;
		if (c->state == 0 && t >= 34) {
			c->state = 1;
			c->t = 0;
			c->left = p->x < c->x;
		} else if (c->state == 1 && t >= 33) {
			c->state = 2;
			c->t = 0;
		} else if (c->state == 2 && t >= 36) {
			c->state = below ? 3 : 0;
			c->t = 0;
		} else if (c->state == 3 && t >= 18 && !below) {
			c->state = 0;
			c->t = 0;
		}
		return;
	}
	case K_FUZZY:
		rail_step(&c->rail, s->lv);
		c->x = c->rail.x;
		c->y = c->rail.y;
		break;
	default:
		break;
	}
	if (c->vx != 0 && K[c->kind].how != K_SWOOP)
		c->left = c->vx < 0;
}

// Stomped: what is left of it.
static void stomped(Critters *s, Critter *c, Sprites *spr)
{
	switch (K[c->kind].how) {
	case K_BOMB: case K_MECHA:
		c->state = 1;
		c->t = 0;
		c->vx = 0;
		c->grace = 12;
		break;
	case K_BONES:
		c->down = 240;
		c->vx = 0;
		break;
	case K_SPLIT: {
		int type = K[c->kind].type;
		float x = c->x, y = c->y;
		c->alive = false;
		for (int d = -1; d <= 1; d += 2) {
			if (type == 199) {
				Critter *n = add(s, kind_of(198), x + (float)d * 12, y);
				if (n) {
					n->active = true;
					n->state = 1;
					n->vx = (float)d * .75f * U;
					n->vy = -3.5f * U;
					n->grace = 20;
				}
			} else {
				sprites_spawn_goomba(spr, x + (float)d * 12, y - 12, (float)d * .75f);
			}
		}
		break;
	}
	default:                       // drops off the screen
		knock(c, 1);
		c->fall.vx = c->fall.vy = 0;
	}
}

// In his hands, until he lets go of the button (as the shells, enemies.c).
static void carried(Critter *c, Player *p)
{
	player_hands(p, &c->x, &c->y);
	c->vx = c->vy = 0;
	c->grace = 20;
	c->left = p->facing_left;
	if (p->dead || p->in_water || p->climb) {
		c->held = p->carry = false;
	} else if (p->throw_t >= THROW_LEAVES) {
		float dir = p->facing_left ? -1.0f : 1.0f;
		c->held = p->carry = false;
		c->vx = dir * 2.5f * U + (p->vx * dir > 0 ? 0.35f * p->vx : 0);
		c->vy = -0.2f * U;
	}
}

u32 critters_update(Critters *s, Sprites *spr, CollMap *m, Player *p, float cam_x)
{
	u32 ev = 0;
	s->clock++;
	s->spr = spr;
	int n = s->n;
	for (int i = 0; i < n; i++) {
		Critter *c = &s->c[i];
		if (!c->alive) {
			if (c->fall.on)
				fall_step(&c->fall, &c->x, &c->y, (float)(m->h * TILE_PX + 120));
			continue;
		}
		if (c->frozen)
			continue;
		int how = K[c->kind].how, flags = K[c->kind].flags;
		if (!c->active) {
			if (how != K_PILLAR && (c->x > cam_x + view_w() + 96 || c->x < cam_x - 96))
				continue;
			c->active = true;
		}
		c->tick++;
		if (c->grace > 0)
			c->grace--;
		if (c->held)
			carried(c, p);
		if (how >= K_MOLE)
			ev |= beast_step(s, c, spr, m, p, cam_x);
		else
			step(s, c, m, p, spr);
		if (c->y > (float)(m->h * TILE_PX + 400) && how != K_PILLAR)
			c->alive = false;
		if (!c->alive || (how == K_ICICLE && c->state >= 3) || (how >= K_MOLE && beast_away(c)))
			continue;

		float x0, y0, x1, y1;
		box_of(c, &x0, &y0, &x1, &y1);
		// a sliding shell takes it along
		for (int k = 0; k < spr->count && !(flags & HAZARD); k++) {
			Enemy *e = &spr->e[k];
			if (e->alive && (e->kind == EK_SHELL || e->kind == EK_BUZZY_SHELL) && fabsf(e->vx) > 1 &&
			    e->x + 9 > x0 && e->x - 9 < x1 && e->y > y0 && e->y - 16 < y1) {
				knock(c, e->vx < 0 ? -1.0f : 1.0f);
				shout_nth(SFX_SHELL_1, e->row++, FX_HIT, c->x, (y0 + y1) / 2);
				break;
			}
		}
		if (c->held && (!c->alive || c->state != 1))   // it went off, or walks again
			c->held = p->carry = false;
		if (!c->alive || p->dead || c->grace > 0 || c->down > 0 || c->held)
			continue;
		if (how == K_BOMB && c->state == 2) {      // going off
			float dx = p->x - c->x, dy = p->y - p->height / 2 - (c->y - 8 * U);
			if (dx * dx + dy * dy < 30 * 30 * U && p->invuln == 0 && p->star == 0)
				ev |= PLAYER_EV_HURT;
			continue;
		}
		if (p->x + PLAYER_HALF_W - 2 < x0 || p->x - PLAYER_HALF_W + 2 > x1 || p->y - 2 < y0 || p->y - p->height + 4 > y1)
			continue;
		if ((p->star > 0 || (p->slide == SLIDE_GO && !(flags & (SPIKY | FIREPROOF)))) && !(flags & HAZARD)) {
			knock(c, -side_of(c, p));
			shout_nth(SFX_DOWN_1, spr->knocks++, FX_HIT, c->x, (y0 + y1) / 2);
			continue;
		}
		if ((how == K_BOMB || how == K_MECHA) && c->state == 1 && p->dash && !p->carry && !p->throw_t && !p->in_water &&
		    !p->climb && !p->pound && !player_mini(p)) {
			c->held = p->carry = true;              // running: picks it up
		} else if ((how == K_BOMB || how == K_MECHA) && c->state == 1) {   // lying there: he kicks it
			c->vx = -side_of(c, p) * 2.5f * U;
			c->vy = -2 * U;
			c->grace = 20;
			shout(SFX_SHELL_KICK, FX_HIT, 0, c->x, c->y - 8);
		} else if (!(flags & SPIKY) && p->vy > 0.5f && p->y < y0 + (y1 - y0) * 0.6f && player_mini(p) && p->pound != POUND_FALL) {
			player_bounce(p);                       // too light: he only bounces off
			p->on_ground = false;
			shout(SFX_STOMP_MINI, -1, 0, c->x, c->y);
		} else if (!(flags & SPIKY) && p->vy > 0.5f && p->y < y0 + (y1 - y0) * 0.6f) {
			if (p->pound != POUND_FALL)
				player_bounce(p);
			p->on_ground = false;
			ev |= PLAYER_EV_STOMP;
			shout(p->pound ? SFX_POUNDED : how == K_BONES ? SFX_BONES : how == K_MECHA ? SFX_MECHA : how == K_SPLIT ? (K[c->kind].type == 199 ? SFX_SPLIT_L : SFX_SPLIT_M) : SFX_STOMP, -1, 0, c->x, c->y);
			shout_nth(p->ride ? SFX_YOSHI_STOMP_1 : SFX_STOMP_1, spr->stomps++, FX_HIT, p->x, p->y);
			if (how < K_MOLE || !beast_stomped(s, c, spr, p))
				stomped(s, c, spr);
		} else if (p->invuln == 0 && p->star == 0) {
			ev |= PLAYER_EV_HURT;
		}
	}
	bool fuse = false;
	for (int i = 0; i < s->n; i++)
		fuse |= s->c[i].alive && K[s->c[i].kind].how == K_BOMB && s->c[i].state == 1 && fabsf(s->c[i].x - cam_x - view_w() / 2) < view_w() / 2 + 60;
	audio_sfx_while(SFX_FUSE, fuse);
	return ev | beasts_shots(s, spr, m, p, cam_x);
}

bool critters_bomb(const Critter *c) { return K[c->kind].how == K_BOMB; }

int critters_freeze(Critters *s, float x, float y, float r, FrozenBox *box)
{
	for (int i = 0; i < s->n; i++) {
		Critter *c = &s->c[i];
		int how = K[c->kind].how;
		if (!c->alive || !c->active || c->frozen || (how == K_ICICLE && c->state >= 3) || (how >= K_MOLE && beast_away(c)))
			continue;
		float x0, y0, x1, y1;
		box_of(c, &x0, &y0, &x1, &y1);
		if (x + r < x0 || x - r > x1 || y + r < y0 || y - r > y1)
			continue;
		if (how == K_WIGGLER || how == K_POKEY || how == K_LAKITU || how == K_CROW)
			return FREEZE_NOTHING;
		if ((K[c->kind].flags & HAZARD) || how == K_FUZZY || (how == K_BOMB && c->state == 2) || y1 - y0 > 80)
			return FREEZE_NOTHING;
		*box = (FrozenBox){ (x0 + x1) / 2, y1, c->x, c->y, fmaxf((x1 - x0) / 2 + 3, 15), fmaxf(y1 - y0 + 6, 30),
		                    how == K_STILL || how == K_PIRANHA_WALK || how == K_URCHIN };
		return i;
	}
	return FREEZE_MISS;
}

bool critters_hit(Critters *s, float x, float y, float r)
{
	for (int i = 0; i < s->n; i++) {
		Critter *c = &s->c[i];
		if (!c->alive || !c->active || c->frozen || (K[c->kind].how == K_ICICLE && c->state >= 3) || (K[c->kind].how >= K_MOLE && beast_away(c)))
			continue;
		float x0, y0, x1, y1;
		box_of(c, &x0, &y0, &x1, &y1);
		if (x + r < x0 || x - r > x1 || y + r < y0 || y - r > y1)
			continue;
		if (K[c->kind].how == K_BONES) {
			stomped(s, c, NULL);
			shout(SFX_BONES, -1, 0, c->x, c->y);
		}
		else if (K[c->kind].how == K_BOMB)
			c->state = c->state ? c->state : 1;      // lights it
		else if (K[c->kind].how >= K_MOLE && beast_hit(s, c, s->spr, y))
			;
		else if (!(K[c->kind].flags & (FIREPROOF | HAZARD))) {
			knock(c, x < c->x ? 1.0f : -1.0f);
			shout(SFX_DOWN, FX_HIT, 0, x, y);
		}
		return true;
	}
	return false;
}

int critters_pow(Critters *s, float cam_x)
{
	int n = 0;
	for (int i = 0; i < s->n; i++) {
		Critter *c = &s->c[i];
		if (!c->alive || !c->active || (K[c->kind].flags & HAZARD) || c->x < cam_x - 24 || c->x > cam_x + view_w() + 24)
			continue;
		knock(c, c->left ? 1.0f : -1.0f);
		shout(SFX_DOWN, FX_HIT, 0, c->x, c->y - 10);
		n++;
	}
	return n;
}

// ------------------------------------------------------------ drawing

static const char *model_of(const Critter *c)
{
	if (K[c->kind].how == K_ICICLE && nyb(c->set, 12) == 1)
		return K[c->kind].type == 201 ? "obj_turara_kotei_L" : "obj_turara_rakka_L";
	if (K[c->kind].how == K_SWOOP && c->state == 0)
		return "basabasa_wait";
	return K[c->kind].model;
}

void critters_preload(const Critters *s)
{
	static const float none[1][2];
	for (int i = 0; i < s->n; i++) {
		const Critter *c = &s->c[i];
		if (K[c->kind].how >= K_MOLE)
			beast_preload(c);
		act3d_copies(K[c->kind].arc, model_of(c), K[c->kind].anim, none, 0, 0, 0);
		if (K[c->kind].how == K_SWOOP)
			act3d_copies("basabasa", "basabasa_fly", "fly", none, 0, 0, 0);
	}
}

static void draw_pass(const Critters *s, float cam_x, float cam_y, bool back)
{
	for (int i = 0; i < s->n; i++) {
		const Critter *c = &s->c[i];
		int how = K[c->kind].how, type = K[c->kind].type;
		if (c->inside || (!c->alive && !c->fall.on) || (how == K_ICICLE && c->state == 3))
			continue;
		float x0, y0, x1, y1;
		box_of(c, &x0, &y0, &x1, &y1);
		if (x1 < cam_x - 60 || x0 > cam_x + view_w() + 60 || y1 < cam_y - 60 || y0 > cam_y + view_h() + 60)
			continue;
		if (back != (how == K_WRENCH && c->alive))      // down in their holes
			continue;
		if (how >= K_MOLE) {
			beast_draw(s, c, cam_x, cam_y);
			continue;
		}
		float x = c->x - cam_x, y = c->y - cam_y, yaw = c->left ? -45 : 45, roll = c->roll;
		float scale = K[c->kind].scale * c->size, tick = (float)c->tick * K[c->kind].rate;
		const char *anim = K[c->kind].anim;
		bool once = false;
		switch (how) {
		case K_BOMB:
			if (c->state) {
				anim = "stop";
				if (c->state == 2)
					scale *= 1 + (float)c->t * 0.12f;
			}
			break;
		case K_MECHA:
			if (c->state) {
				anim = "damage";
				tick = (float)c->t;
				once = true;
			}
			break;
		case K_BONES:
			if (c->down) {
				anim = "big_stop";
				tick = (float)(240 - c->down);
				once = true;
			}
			break;
		case K_SWOOP:
			if (c->state == 0)
				anim = "wait";
			break;
		case K_BALL:                 // turns about its middle
			y -= K[c->kind].cy * U;
			yaw = 0;
			break;
		case K_STILL: case K_URCHIN: case K_FUZZY:
			yaw = 0;
			if (type == 342) {
				yaw = -90;
				tick = (float)s->clock;
			}
			break;
		case K_ICICLE:
			yaw = 0;
			if (c->state == 4)
				scale *= (float)c->t / 240.0f;
			break;
		case K_PILLAR: {
			float dx, dy;
			pillar_way(type, &dx, &dy);
			x -= dx * 224 * U;
			y -= dy * 224 * U;
			yaw = 0;
			roll = dy > 0 ? 0 : dy < 0 ? PI : dx < 0 ? PI / 2 : -PI / 2;
			break;
		}
		case K_BLOOPER: {
			static const char *const SWIM[4] = { "swim_up", "swim2", "swim3", "swim4" };
			yaw = 0;
			anim = SWIM[c->state];
			tick = (float)c->t;
			roll = c->state == 1 ? (c->left ? -.5f : .5f) : 0;
			break;
		}
		case K_CEILING:
			if (c->state == 0 || c->state == 1)
				y -= 16 * U;         // stands on the ceiling
			break;
		}
		if (c->fall.on)
			act3d_tumble(c->fall.pitch, K[c->kind].cy * U * c->size, 0);
		act3d_actor(K[c->kind].arc, model_of(c), anim, x, y, scale, yaw + c->fall.yaw, roll, tick, once);
		act3d_tumble(0, 0, 0);
	}
	if (!back)
		beasts_draw_shots(s, cam_x, cam_y);
}

void critters_draw(const Critters *s, float cam_x, float cam_y)
{
	draw_pass(s, cam_x, cam_y, false);
}

void critters_draw_back(const Critters *s, float cam_x, float cam_y)
{
	draw_pass(s, cam_x, cam_y, true);
}
