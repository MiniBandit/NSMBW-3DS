// NSMBW-3DS - more enemies, see beasts.h. Speeds, distances and times are the ones in the
// game's program (y goes up there); where it says so, they are my estimate.

#include <math.h>
#include <string.h>
#include "beasts.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"
#include "stereo.h"

#define PI 3.14159265f
#define GRAVITY .28125f              // .1875 of the game's units
#define FALL_MAX 6.0f
#define KIND(c) (&g_critkind[(c)->kind])

static unsigned rnd(int n)
{
	static u32 seed = 77777;
	seed = seed * 1103515245u + 12345u;
	return (seed >> 16) % (unsigned)n;
}

static float dir_of(const Critter *c) { return c->left ? -1.0f : 1.0f; }
static void go(Critter *c, int state) { c->state = (u8)state; c->t = 0; }

static bool toward(float *v, float to, float by)       // true once it is there
{
	*v = *v < to ? fminf(*v + by, to) : fmaxf(*v - by, to);
	return *v == to;
}

static bool solid(const CollMap *m, float x, float y)
{
	int t = coll_type(m, (int)floorf(x / TILE_PX), (int)floorf(y / TILE_PX));
	return t == C_SOLID || t == C_BRICK || t == C_QBLOCK || t == C_HARD || t == C_SLOPE;
}

static bool ahead(const Critter *c, const CollMap *m, float d)
{
	return solid(m, c->x + dir_of(c) * d, c->y - 12);
}

static bool hurts(const Player *p) { return p->invuln == 0 && p->star == 0 && !p->dead; }

static bool touches(const Player *p, float x0, float y0, float x1, float y1)
{
	return !p->dead && p->x + PLAYER_HALF_W - 2 > x0 && p->x - PLAYER_HALF_W + 2 < x1 && p->y - 2 > y0 && p->y - p->height + 4 < y1;
}

static CritShot *throw_it(Critters *s, int kind, float x, float y, float vx, float vy)
{
	for (int i = 0; i < MAX_CRIT_SHOTS; i++)
		if (!s->shot[i].kind) {
			s->shot[i] = (CritShot){ .kind = (u8)kind, .left = vx < 0, .x = x, .y = y, .vx = vx, .vy = vy, .y0 = y };
			return &s->shot[i];
		}
	return NULL;
}

// Falls; true: it stands on something.
static bool settle(Critter *c, const CollMap *m)
{
	c->vy = fminf(c->vy + GRAVITY, FALL_MAX);
	float g = c->vy < 0 ? -1.0f : coll_ground(m, c->x, c->y - 2, c->y + c->vy + 3);
	if (g < 0) {
		c->y += c->vy;
		return false;
	}
	c->y = g;
	c->vy = 0;
	return true;
}

// ------------------------------------------------------------ setting them up

void beast_init(Critters *s, Critter *c, const Player *p)
{
	(void)p;
	const u8 *q = c->set;
	switch (KIND(c)->how) {
	case K_WRENCH:
		c->t = 0;
		break;
	case K_SPIKETOP:                 // which side of a block it is on, and the way round
		c->step = (short)(crit_nyb(q, 11) & 3);
		c->left = crit_nyb(q, 12) & 1;
		break;
	case K_FISHBONE:
		c->left = crit_nyb(q, 11) & 1;
		c->a = (float)(crit_nyb(q, 12) + 1) * 16 * U;
		break;
	case K_POKEY:
		c->parts = (u8)(crit_nyb(q, 12) + 2 > CRIT_PARTS ? CRIT_PARTS : crit_nyb(q, 12) + 2);
		break;
	case K_WIGGLER:
		c->parts = 4;
		for (int i = 0; i < 4; i++) {
			c->seg[i][0] = c->x + (float)(i + 1) * 10.4f * U * (KIND(c)->type == 240 ? 2.95f : 1);
			c->seg[i][1] = c->y;
		}
		break;
	case K_LAKITU:
		if (KIND(c)->type == 54)
			c->t = -600 * crit_nyb(q, 9);
		break;
	case K_ANGLER:
		c->a = (float)(crit_nyb(q, 10) + 1) * 16 * U;
		c->left = KIND(c)->type == 258 ? true : crit_nyb(q, 7) & 1;
		c->vx = dir_of(c) * (crit_nyb(q, 11) & 1 ? .25f : .5f) * U;
		break;
	case K_MACE:
		c->roll = (float)(crit_nyb(q, 12) & 3) * PI / 2;
		c->left = (crit_nyb(q, 11) >> 1) & 1;
		break;
	case K_FIRESNAKE:
		for (int i = 0; i < 4; i++)
			c->seg[i][0] = c->x, c->seg[i][1] = c->y;
		break;
	default:
		break;
	}
	(void)s;
}

// ------------------------------------------------------------ their boxes

static float big(const Critter *c) { return KIND(c)->type == 240 ? 2.95f : 1; }

bool beast_box(const Critter *c, float *x0, float *y0, float *x1, float *y1)
{
	const CritKind *k = KIND(c);
	switch (k->how) {
	case K_POKEY: {
		float h = (float)c->parts * 16 * U;
		*x0 = c->x - 8 * U; *x1 = c->x + 8 * U;
		*y0 = c->y - h; *y1 = c->y;
		return true;
	}
	case K_WIGGLER:                  // all of it
		*x0 = *x1 = c->x;
		*y0 = *y1 = c->y;
		for (int i = 0; i < c->parts; i++) {
			*x0 = fminf(*x0, c->seg[i][0]); *x1 = fmaxf(*x1, c->seg[i][0]);
			*y0 = fminf(*y0, c->seg[i][1]); *y1 = fmaxf(*y1, c->seg[i][1]);
		}
		*x0 -= k->hw * U; *x1 += k->hw * U;
		*y0 -= k->hh * 2 * U;
		return true;
	case K_SPOUT: {                  // the plant, and what it blows up
		*x0 = c->x - 8 * U; *x1 = c->x + 8 * U;
		*y0 = c->y - 24 * U; *y1 = c->y;
		return true;
	}
	case K_MACE: {
		float x = c->x + cosf(c->roll) * 72 * U, y = c->y + sinf(c->roll) * 72 * U;
		*x0 = x - 13 * U; *x1 = x + 13 * U;
		*y0 = y - 13 * U; *y1 = y + 13 * U;
		return true;
	}
	default:
		return false;
	}
}

bool beast_away(const Critter *c)
{
	switch (KIND(c)->how) {
	case K_MOLE:   return c->state < 2;
	case K_WRENCH: return c->state == 0;
	case K_LAKITU: return c->t < 0;
	default:       return false;
	}
}

// ------------------------------------------------------------ what each does

enum { MO_HIDE, MO_SIGN, MO_OUT, MO_LAND, MO_RUN, MO_CRASH, MO_SLIP };

static void mole(Critter *c, CollMap *m, const Player *p)
{
	float side = crit_side(c, p);
	c->t++;
	switch (c->state) {
	case MO_HIDE:
		if (!p->dead && fabsf(p->x - c->x) < 256 * U && fabsf(p->y - c->y) < 160 * U) {
			shout(SFX_MOLE_SIGN, -1, 0, c->x, c->y);
			go(c, MO_SIGN);
		}
		break;
	case MO_SIGN:
		if (c->t % 8 == 1)
			bits_fx(FX_LAND_SMALL, c->ox, c->oy - 4 * U);
		if (c->t >= 30) {
			bits_fx(FX_BURST_SMALL, c->ox, c->oy - 8 * U);
			shout(SFX_MOLE_OUT, -1, 0, c->x, c->y);
			c->vy = -5 * U;
			go(c, MO_OUT);
		}
		break;
	case MO_OUT:
		if (settle(c, m) && c->vy == 0) {
			shout(SFX_MOLE_LAND, FX_LAND_SMALL, 0, c->x, c->y);
			go(c, MO_LAND);
		}
		break;
	case MO_LAND:
		settle(c, m);
		if (c->t == 10)
			c->left = side < 0;
		if (c->t >= 26) {
			c->vx = dir_of(c) * .8f * U;
			go(c, MO_RUN);
		}
		break;
	case MO_RUN: {
		toward(&c->vx, dir_of(c) * 1.9f * U, .014f * U);
		float was = c->vx;
		bool on = crit_walk(c, m, 1);
		if (c->vx != was) {
			c->vx = -.9f * was;
			c->vy = -2.5f * U;
			shout(SFX_MOLE_BUMP, FX_HIT, 0, c->x + dir_of(c) * 10, c->y - 12);
			go(c, MO_CRASH);
		} else if (on && c->t > 10 && side != dir_of(c) && fabsf(p->x - c->x) > 24) {
			go(c, MO_SLIP);
		}
		break;
	}
	case MO_CRASH:
		c->x += solid(m, c->x + (c->vx < 0 ? -12.0f : 12.0f), c->y - 12) ? 0 : c->vx;
		if (settle(c, m)) {
			c->vx = 0;
			go(c, MO_LAND);
		}
		break;
	case MO_SLIP:                        // brakes and turns round
		if ((c->t & 7) == 0)
			bits_fx(FX_BRAKE, c->x, c->y);
		crit_walk(c, m, 0);
		if (toward(&c->vx, 0, .05f * U)) {
			c->left = !c->left;
			c->vx = dir_of(c) * .1f;
			go(c, MO_RUN);
		}
		break;
	}
}

enum { WR_HIDE, WR_PEEK, WR_SEARCH, WR_JUMP, WR_THROW, WR_DOWN };

static void wrench(Critters *s, Critter *c, const CollMap *m, const Player *p)
{
	if (c->a == 0) {                     // the deck he comes out of
		float g = coll_ground(m, c->x, c->y - 24, c->y + 60);
		c->oy = (g >= 0 ? g : c->y) + 14 * U;
		c->a = 1;
	}
	c->t++;
	if (c->state >= WR_PEEK && c->state <= WR_SEARCH)
		c->left = p->x < c->x;
	switch (c->state) {
	case WR_HIDE:
		c->b = 0;
		if (c->t >= 90) {
			shout(SFX_HATCH_OPEN, -1, 0, c->x, c->y);
			go(c, WR_PEEK);
		}
		break;
	case WR_PEEK:
		c->b = fminf(c->b + .75f, 5);
		if (c->t >= 27)
			go(c, WR_SEARCH);
		break;
	case WR_SEARCH:
		if (c->t >= 75) {
			shout(SFX_HATCH_OUT, -1, 0, c->x, c->y);
			go(c, WR_JUMP);
		}
		break;
	case WR_JUMP:                        // hops up on to the edge
		c->b = c->t < 16 ? 5 + 9 * sinf((float)c->t / 16 * PI * .65f) / .891f : 14;
		if (c->t >= 31)
			go(c, WR_THROW);
		break;
	case WR_THROW:
		if (c->t == 47)
			throw_it(s, SHOT_WRENCH, c->x + dir_of(c) * 8, c->oy - 14 * U - 14 * U, dir_of(c) * 1.2f * U, -.5f * U);
		if (c->t >= 97)
			go(c, WR_DOWN);
		break;
	case WR_DOWN:
		c->b = fmaxf(0, 14 - (float)c->t * 14 / 19);
		if (c->t >= 23) {
			shout(SFX_HATCH_CLOSE, FX_LAND_SMALL, 0, c->x, c->oy - 14 * U);
			go(c, WR_HIDE);
		}
		break;
	}
	c->y = c->oy - c->b * U;
}

// Round and round the edges of the blocks. side: 0 stands on top, 1 a wall right of it,
// 2 hangs, 3 a wall left of it.
static const float FOOT[4][2] = { { 0, 1 }, { 1, 0 }, { 0, -1 }, { -1, 0 } };

static void spiketop(Critter *c, const CollMap *m)
{
	const float *f = FOOT[c->step & 3];
	float d = dir_of(c), wx = f[1] * d, wy = -f[0] * d;       // the way it goes
	if (c->down == 0 && !solid(m, c->x + f[0] * 14, c->y + f[1] * 14) && !solid(m, c->x + f[0] * 14 - wx * 10, c->y + f[1] * 14 - wy * 10)) {
		c->step = (short)((c->step + (c->left ? 1 : 3)) & 3);  // over the edge
		const float *g = FOOT[c->step & 3];
		c->x += f[0] * 4 + g[0] * 1;
		c->y += f[1] * 4 + g[1] * 1;
		c->a = 20;
	} else if (solid(m, c->x + wx * 12.5f, c->y + wy * 12.5f)) {
		c->step = (short)((c->step + (c->left ? 3 : 1)) & 3);  // up the wall
	} else {
		c->x += wx * .5f * U;
		c->y += wy * .5f * U;
	}
	// stays on the surface
	f = FOOT[c->step & 3];
	for (int i = 0; i < 2; i++) {
		if (solid(m, c->x + f[0] * 11.5f, c->y + f[1] * 11.5f)) {
			c->x -= f[0] * .5f;
			c->y -= f[1] * .5f;
		} else if (solid(m, c->x + f[0] * 14, c->y + f[1] * 14) && !solid(m, c->x + f[0] * 12.5f, c->y + f[1] * 12.5f)) {
			c->x += f[0] * .5f;
			c->y += f[1] * .5f;
		}
	}
	float to = -(float)(c->step & 3) * PI / 2, by = remainderf(to - c->roll, 2 * PI);
	c->roll += fmaxf(-.12f, fminf(.12f, by));
}

enum { CR_COME, CR_LOOP, CR_DIVE, CR_AWAY };

static void crow(Critter *c, const Player *p, float cam_x)
{
	c->t++;
	switch (c->state) {
	case CR_COME:
		if (c->tick == 1)
			c->left = p->x < c->x;
		c->x += dir_of(c) * 2 * U;
		c->a = 2;
		if (fabsf(c->x - (cam_x + view_w() / 2)) < 32 * U)
			go(c, CR_LOOP);
		break;
	case CR_LOOP: {                      // a flat circle over him, then down
		float ang = (float)c->t * 2 * PI / 256;
		toward(&c->a, 3, .0078f);
		float vx = cosf(ang) * c->a * U;
		c->x += dir_of(c) * vx;
		c->y -= sinf(ang) * .375f * c->a * U;
		c->b = ang;
		if (c->t >= 256 && !p->dead) {
			c->left = p->x < c->x;
			c->a = fmaxf(40 * U, fminf(p->y - 16 - c->y, 152 * U));
			c->oy = c->y;
			shout(SFX_CROW, -1, 0, c->x, c->y);
			go(c, CR_DIVE);
		}
		break;
	}
	case CR_DIVE: {                      // the arc is mine: there it is put together from tables
		float T = 50 + c->a * .22f, y = c->oy + c->a * sinf((float)c->t / T * PI);
		c->vy = y - c->y;
		c->y = y;
		c->x += dir_of(c) * 2.4f * U;
		if ((float)c->t >= T * .92f)
			go(c, CR_AWAY);
		break;
	}
	case CR_AWAY:
		c->vy = fmaxf(c->vy - GRAVITY * .4f, -4 * U);
		c->x += dir_of(c) * 2 * U;
		c->y += c->vy;
		if (c->t > 240)
			c->alive = false;
		break;
	}
}

enum { FO_WAIT, FO_IN, FO_BLOW, FO_END, FO_OUT };

static void foo(Critter *c, const CollMap *m, const Player *p)
{
	settle(c, m);
	c->t++;
	if (c->state != FO_OUT)
		c->left = p->x < c->x;
	switch (c->state) {
	case FO_WAIT:
		if (c->t >= 180) {
			shout(SFX_FOO_IN, -1, 0, c->x, c->y);
			go(c, FO_IN);
		}
		break;
	case FO_IN:
		if (c->t >= 105) {
			shout(SFX_FOO_OUT, -1, 0, c->x, c->y);
			go(c, FO_BLOW);
		}
		break;
	case FO_BLOW:
		if (c->t % 5 == 0)
			bits_fx(FX_LAND, c->x + dir_of(c) * (18 + (float)rnd(20)), c->y - 14 - (float)rnd(18));
		if (c->t >= 180)
			go(c, FO_END);
		break;
	case FO_END:
		if (c->t >= (c->left ? 60 : 40))
			go(c, FO_WAIT);
		break;
	}
}

enum { CB_WAIT, CB_THROW, CB_HOP };

static void crab(Critters *s, Critter *c, CollMap *m, const Player *p)
{
	c->t++;
	switch (c->state) {
	case CB_WAIT:
		settle(c, m);
		if (c->t == 1)
			c->left = p->x < c->x;
		if (c->t >= 80)
			go(c, CB_THROW);
		break;
	case CB_THROW:
		settle(c, m);
		if (c->t == 43) {                // how fast it rolls is my estimate
			shout(SFX_CRAB_THROW, -1, 0, c->x, c->y);
			throw_it(s, SHOT_ROCK, c->x + dir_of(c) * 14, c->y - 18, dir_of(c) * 1.5f * U, -1.5f * U);
		}
		if (c->t >= 79) {
			c->a = c->x + (c->left ? 24.0f : -24.0f);
			c->vy = -3.45f * U;
			go(c, CB_HOP);
		}
		break;
	case CB_HOP: {                       // a hop back from where it stood
		float d = c->a - c->x, v = 1.3f * U;
		if (!solid(m, c->x + (d < 0 ? -14.0f : 14.0f), c->y - 12))
			c->x += fmaxf(-v, fminf(v, d));
		if (settle(c, m))
			go(c, CB_WAIT);
		break;
	}
	}
}

static void spout(const Critters *s, Critter *c)
{
	if (s->water_y >= 0)                 // it floats
		c->y = s->water_y + 3 * U + sinf((float)c->tick * .05f);
	c->t++;
	if (c->t >= 240)
		go(c, c->state ^ 1);
	toward(&c->a, c->state == 0 ? 48.0f + 8 * sinf((float)c->tick * .1f) : 6, 1);   // how high the ball is
}

static void jelly(Critter *c, const Critters *s, const Player *p)
{
	c->t++;
	switch (c->state) {
	case 0:                              // hangs there, 4 units up and down
		c->y = c->oy - 4 * U * sinf((float)c->t * .05f);
		if (c->t > 200 && !p->dead && fabsf(p->x - c->x) < 160 * U) {
			c->a = c->y;
			go(c, p->y < c->y ? 1 : 2);
		}
		break;
	case 1:                              // up, a stroke long
		c->y -= (c->t < 45 ? 1.0f : .4f) * U;
		if (c->t >= 62 || (s->water_y >= 0 && c->y < s->water_y + 24))
			go(c, 2);
		break;
	case 2:
		c->y += .4f * U;
		if (c->y >= c->oy) {
			c->y = c->oy;
			go(c, 0);
		}
		break;
	}
}

enum { FB_SWIM, FB_SEE, FB_DASH };

static void fishbone(Critter *c, const CollMap *m, const Player *p)
{
	float d = dir_of(c);
	c->t++;
	switch (c->state) {
	case FB_SWIM:
		c->vx = d * .3f * U;
		c->x += c->vx;
		if ((c->left ? c->x < c->ox - c->a : c->x > c->ox + c->a) || ahead(c, m, 14))
			c->left = !c->left;
		if (!p->dead && (p->x - c->x) * d > 0 && fabsf(p->x - c->x) < 112 * U && fabsf(p->y - 12 - c->y) < 64 * U) {
			shout(SFX_FISHBONE_SEE, -1, 0, c->x, c->y);
			go(c, FB_SEE);
		}
		toward(&c->roll, 0, .04f);
		break;
	case FB_SEE:
		if (c->t == 1) {
			float dx = p->x - c->x, dy = p->y - p->height / 2 - c->y, l = sqrtf(dx * dx + dy * dy) + .01f;
			c->vx = dx / l;
			c->vy = dy / l;
		}
		toward(&c->roll, atan2f(c->vy, fabsf(c->vx)) * d, .06f);
		if (c->t >= 40) {
			c->b = 2;
			go(c, FB_DASH);
		}
		break;
	case FB_DASH:
		toward(&c->b, 1.2f, .025f);
		c->x += c->vx * c->b * U;
		c->y += c->vy * c->b * U;
		if (solid(m, c->x + c->vx * 14, c->y + c->vy * 10)) {     // against a wall it falls to pieces
			shout(SFX_FISHBONE_BREAK, FX_BURST_SMALL, 0, c->x, c->y);
			c->alive = false;
		}
		break;
	}
}

static void pokey(Critter *c, CollMap *m, const Player *p)
{
	static const float V[9] = { .4375f, .375f, .3125f, .25f, .1875f, .125f, .0625f, .03125f, .03125f };    // by its height
	if (c->tick == 1)
		c->left = p->x < c->x;
	c->vx = dir_of(c) * V[c->parts ? c->parts - 1 : 0] * U;
	if (crit_walk(c, m, 1) && coll_ground(m, c->x + dir_of(c) * 10, c->y - 12, c->y + 14) < 0)
		c->left = !c->left;
	else if (c->vx != 0)
		c->left = c->vx < 0;
	if (c->b > 0)                        // the upper ones come down on those below
		c->b = fmaxf(0, c->b - 3);
}

enum { SL_WALK, SL_THROW, SL_JUMP, SL_LAND, SL_CROUCH, SL_POUND, SL_QUAKE };

static u32 sledge(Critters *s, Critter *c, CollMap *m, Player *p)
{
	c->t++;
	bool on = settle(c, m);
	switch (c->state) {
	case SL_WALK:
		c->left = p->x < c->x;
		if (c->a == 0)
			c->a = .125f * U, c->b = 48 + (float)rnd(15);
		if (fabsf(c->x + c->a - c->ox) > 10 * U)
			c->a = -c->a;
		c->x += c->a;
		if (c->t % 16 == 12)
			bits_fx(FX_LAND_SMALL, c->x, c->y);
		if ((float)c->t > c->b) {
			c->b = 48 + (float)rnd(15);
			unsigned what = rnd(5);
			go(c, what < 3 ? SL_THROW : SL_CROUCH);
			c->step = what == 3 ? SL_JUMP : SL_POUND;
		}
		break;
	case SL_THROW:                       // the arc of the hammer is my estimate
		if (c->t == 28) {
			shout(SFX_SLEDGE_THROW, -1, 0, c->x, c->y);
			throw_it(s, SHOT_HAMMER, c->x + dir_of(c) * 14, c->y - 40 * U, dir_of(c) * 1.4f * U, -3.4f * U);
		}
		if (c->t >= 54)
			go(c, SL_WALK);
		break;
	case SL_CROUCH:
		if (c->t >= 18) {
			c->vy = (c->step == SL_JUMP ? -5.5f : -5.75f) * U;
			go(c, c->step);
		}
		break;
	case SL_JUMP: case SL_POUND:
		if (c->state == SL_JUMP && c->t == 28)
			throw_it(s, SHOT_HAMMER, c->x + dir_of(c) * 14, c->y - 40 * U, dir_of(c) * 1.4f * U, -2 * U);
		if (on && c->t > 2) {
			bits_fx(FX_LAND, c->x - 16, c->y);
			bits_fx(FX_LAND, c->x + 16, c->y);
			if (c->state == SL_POUND) {  // whoever stands on the ground is shaken
				shout(SFX_SLEDGE_QUAKE, -1, 0, c->x, c->y);
				s->quake = 20;
				if (p->on_ground && !p->dead && fabsf(p->x - c->x) < 240 * U)
					p->stun = 60;
			}
			go(c, c->state == SL_POUND ? SL_QUAKE : SL_LAND);
		}
		break;
	case SL_LAND: case SL_QUAKE:
		if (c->t >= (c->state == SL_LAND ? 26 : 82))
			go(c, SL_WALK);
		break;
	}
	return 0;
}

enum { WG_WALK, WG_HIT, WG_RUN };

static u32 wiggler(Critter *c, CollMap *m, Player *p)
{
	float k = big(c), gap = 10.4f * U * k, speed = (k > 1 ? KIND(c)->speed * (crit_nyb(c->set, 12) & 1 ? 1.0f : .667f) : c->state == WG_RUN ? 1 : .5f) * U;
	c->t++;
	if (c->state == WG_HIT) {            // stops, turns red and is off
		if (c->t >= 60) {
			c->left = p->x < c->x;
			go(c, WG_RUN);
		}
	} else {
		float y = c->y, d = dir_of(c);
		bool on = settle(c, m);
		float edge = coll_ground(m, c->x + d * 14 * k, y - 20 * k, y + 14);
		if (solid(m, c->x + d * (10 + 8 * k), c->y - 16) && coll_ground(m, c->x + d * (10 + 8 * k), c->y - 14, c->y + 4) < 0)
			c->left = !c->left;
		else if (on && edge < 0 && k == 1)
			c->left = !c->left;
		else
			c->x += d * speed;
		if (c->state == WG_RUN && c->t % 75 == 0)      // turns after him now and then
			c->left = p->x < c->x;
	}
	float px = c->x, py = c->y;
	for (int i = 0; i < c->parts; i++) { // the rest follows
		float *q = c->seg[i], dx = px - q[0];
		if (fabsf(dx) > gap)
			q[0] += dx > 0 ? dx - gap : dx + gap;
		else if (c->state != WG_HIT && fabsf(dx) < gap * .6f)
			q[0] += dx > 0 ? -speed * .1f : speed * .1f;
		float g = coll_ground(m, q[0], fminf(q[1], py) - 16 * k, fmaxf(q[1], py) + 20 * k);
		q[1] += fmaxf(-3, fminf(3, (g >= 0 ? g : py) - q[1]));
		px = q[0];
		py = q[1];
	}
	// where he touches it: the box in the list only says he is near
	u32 ev = 0;
	if (c->grace > 0 || p->dead)
		return 0;
	for (int i = -1; i < c->parts; i++) {
		float x = i < 0 ? c->x : c->seg[i][0], y = i < 0 ? c->y : c->seg[i][1], hw = KIND(c)->hw * U, h = KIND(c)->hh * 2 * U;
		if (!touches(p, x - hw, y - h, x + hw, y))
			continue;
		if (p->star > 0 && k == 1) {
			crit_knock(c, -crit_side(c, p));
			shout(SFX_DOWN, FX_HIT, 200, x, y - h / 2);
			break;
		}
		if (p->vy > .5f && p->y < y - h * .5f) {
			player_bounce(p);
			p->on_ground = false;
			p->pound = POUND_NONE;
			ev = PLAYER_EV_STOMP;
			c->grace = 10;
			shout(SFX_WIGGLER, FX_HIT, c->state == WG_WALK ? 200 : 0, p->x, p->y);
			if (k == 1 && c->state != WG_HIT)
				go(c, WG_HIT);
		} else if (hurts(p)) {
			ev = PLAYER_EV_HURT;
		}
		break;
	}
	return ev;
}

static void lakitu(Critters *s, Critter *c, const Player *p, float cam_x)
{
	if (++c->t < 0)
		return;
	if (c->state == 0) {
		c->state = 1;
		c->x = cam_x + view_w() + 20 * U;
		c->vx = -2 * U;
		c->a = -2;
		c->step = 150;
		shout(SFX_LAKITU, -1, 0, c->x, c->y);
	}
	// over and past him, then back
	if (c->a < 0 ? c->x < p->x - 24 * U : c->x > p->x + 24 * U)
		if (toward(&c->vx, c->a * U, .0234f * U))
			c->a = -c->a;
	toward(&c->vx, c->a * U, .0234f * U);
	c->x = fmaxf(cam_x - 40, fminf(cam_x + view_w() + 40, c->x + c->vx));
	c->y = s->cam_y + 40 * U + 3 * U * sinf((float)c->tick * .06f);     // near the top of the view
	c->left = p->x < c->x;
	if (--c->step <= 0 && c->state == 1 && !p->dead) {     // how often is my estimate
		c->state = 2;
		c->step = 73;
	} else if (c->state == 2 && c->step == 30) {
		int n = 0;
		for (int i = 0; i < s->spr->count; i++)
			n += s->spr->e[i].alive && s->spr->e[i].active && s->spr->e[i].kind == EK_SPINY && fabsf(s->spr->e[i].x - p->x) < 300;
		if (n < 4) {
			shout(SFX_EGG_THROW, -1, 0, c->x, c->y);
			throw_it(s, SHOT_EGG, c->x, c->y - 24 * U, dir_of(c) * .5f * U, -3 * U);
		}
	} else if (c->state == 2 && c->step <= 0) {
		c->state = 1;
		c->step = 150;
	}
}

static void angler(Critter *c, const CollMap *m, float cam_x)
{
	float top = (crit_nyb(c->set, 11) & 1 && KIND(c)->type == 233 ? .25f : .5f) * U;
	if (KIND(c)->type == 258) {              // comes in from the side, again and again
		c->x += c->vx = -top;
		if (c->x < cam_x - 60 * U) {
			c->x = cam_x + view_w() + 60 * U;
			c->y = c->oy;
		}
		return;
	}
	if ((c->left ? c->x < c->ox - c->a : c->x > c->ox + c->a) || ahead(c, m, 24))
		c->left = !c->left;
	toward(&c->vx, dir_of(c) * top, .0156f * U);
	c->x += c->vx;
}

enum { CH_WAIT, CH_COME, CH_BITE, CH_REST };

static void chomper(Critter *c, const CollMap *m, const Player *p, const Critters *s)
{
	float dx = p->x - c->x, dy = p->y - p->height / 2 - c->y, l = sqrtf(dx * dx + dy * dy) + .01f, v = 0;
	c->t++;
	switch (c->state) {
	case CH_WAIT:
		c->y = c->oy + 3 * sinf((float)c->t * .05f);
		if (!p->dead && l < 120 * U)
			go(c, CH_COME);
		break;
	case CH_COME:
		v = 1.25f;
		if (l < 80 * U) {
			c->a = .75f;
			go(c, CH_BITE);
		}
		break;
	case CH_BITE:                        // sucks him in, then snaps
		if (c->t == 16)
			shout(SFX_CHOMPER_IN, -1, 0, c->x, c->y);
		if (c->t == 42)
			shout(SFX_CHOMPER_BITE, -1, 0, c->x, c->y);
		toward(&c->a, c->t > 33 && c->t < 42 ? 2 : .5f, .5f);
		v = c->t > 20 ? c->a : 0;
		if (c->t >= 81)
			go(c, CH_REST);
		break;
	case CH_REST:
		if (c->t >= 90)
			go(c, CH_COME);
		break;
	}
	if (v > 0) {
		if (c->t % 8 == 0 || c->state != CH_BITE)
			c->left = dx < 0;
		float nx = c->x + dx / l * v * U, ny = c->y + dy / l * v * U;
		if (!solid(m, nx + (dx < 0 ? -28.0f : 28.0f), c->y))
			c->x = nx;
		if (!solid(m, c->x, ny + (dy < 0 ? -26.0f : 26.0f)) && (s->water_y < 0 || ny > s->water_y + 26))
			c->y = ny;
	}
}

enum { BZ_WALK, BZ_JUMP, BZ_RUN, BZ_HURT };

static void broozer(Critters *s, Critter *c, CollMap *m, const Player *p)
{
	float side = crit_side(c, p), d = dir_of(c);
	c->t++;
	switch (c->state) {
	case BZ_WALK: {
		if (c->t == 1)
			c->b = c->x;
		c->vx = d * .5f * U;
		crit_walk(c, m, 1);
		c->left = c->vx < 0;
		if ((c->x - c->b) * d > 48 * U)
			c->left = !c->left;
		if (!p->dead && side == d && fabsf(p->x - c->x) < 240 * U && fabsf(p->y - c->y) < 80 * U) {
			c->vy = -2 * U;
			go(c, BZ_JUMP);
		}
		break;
	}
	case BZ_JUMP:
		c->left = side < 0;
		c->vx = 0;
		if (settle(c, m) && c->t > 2)
			go(c, BZ_RUN);
		break;
	case BZ_RUN: {                       // fists going, through whatever is in the way
		if (c->t % 12 == 1 && fabsf(p->x - c->x) < 300)
			shout(SFX_BROOZER, -1, 0, c->x, c->y);
		if (side != d) {
			if (++c->step >= 32)
				c->left = side < 0, c->step = 0;
		} else {
			c->step = 0;
		}
		toward(&c->vx, dir_of(c) * 1.5f * U, .03125f * U);
		int tx = (int)floorf((c->x + dir_of(c) * 22) / TILE_PX), ty = (int)floorf((c->y - 6) / TILE_PX);
		for (int i = 0; i < 2; i++) {
			int t = coll_type(m, tx, ty - i);
			if (t == C_BRICK || t == C_HARD) {
				level_cut((Level *)s->lv, (ty - i) * m->w + tx);
				bits_break(tx, ty - i);
				shout(SFX_BREAK, -1, 0, c->x, c->y);
			}
		}
		crit_walk(c, m, 0);
		break;
	}
	case BZ_HURT:
		settle(c, m);
		if (c->t >= 78) {
			c->left = side < 0;
			go(c, BZ_RUN);
		}
		break;
	}
}

enum { FS_WAIT, FS_READY, FS_HOP };

static void firesnake(Critter *c, const CollMap *m, const Player *p)
{
	static const float UP[3] = { 2, 2.2f, 2.6f };
	c->t++;
	switch (c->state) {
	case FS_WAIT:
		if (c->t >= 40) {
			c->left = p->x < c->x;
			go(c, FS_READY);
		}
		break;
	case FS_READY:
		if (c->t >= 10) {
			c->vx = dir_of(c) * .5f * U;
			c->vy = -UP[rnd(3)] * U;
			go(c, FS_HOP);
		}
		break;
	case FS_HOP: {
		if (!ahead(c, m, 9))
			c->x += c->vx;
		c->vy = fminf(c->vy + .0625f * U, 4 * U);
		float g = c->vy < 0 ? -1.0f : coll_ground(m, c->x, c->y - 2, c->y + c->vy + 1);
		if (c->vy < 0 && solid(m, c->x, c->y - 20))
			c->vy *= -.2f;
		c->y = g >= 0 ? g : c->y + c->vy;
		if (g >= 0) {
			c->vx = c->vy = 0;
			go(c, FS_WAIT);
			c->t = 22;
		}
		break;
	}
	}
	float x = c->x, y = c->y - 6;        // its tail
	for (int i = 0; i < 4; i++) {
		c->seg[i][0] += (x - c->seg[i][0]) * .22f;
		c->seg[i][1] += (y - c->seg[i][1]) * .22f;
		x = c->seg[i][0];
		y = c->seg[i][1];
	}
}

static void netkoopa(Critter *c, const CollMap *m, const Player *p, bool *off)
{
	bool up = KIND(c)->type == 126;
	float v = .5f * U, dx = up ? 0 : dir_of(c), dy = up ? -dir_of(c) : 0;
	*off = false;
	if (c->t > 0) {                      // turns round the edge to the other side of the net
		if (--c->t == 16)
			c->state ^= 1, c->left = !c->left;
		return;
	}
	float nx = c->x + dx * 16, ny = c->y + dy * 22;
	if (coll_type(m, (int)floorf(nx / TILE_PX), (int)floorf(ny / TILE_PX)) != C_FENCE)
		c->t = 32;
	else
		c->x += dx * v, c->y += dy * v;
	if (p->climb == CLIMB_NET && p->punch == PUNCH_HIT && fabsf(p->x - c->x) < 26 && fabsf(p->y - 16 - c->y) < 30)
		*off = true;                     // a fist from the other side
}

static void bigboo(Critter *c, const Player *p)
{
	bool look = (p->x < c->x) != p->facing_left;       // he faces it
	if (look && !c->state) {
		shout(SFX_BOO_STOP, -1, 0, c->x, c->y);
		c->state = 1;
	} else if (!look) {
		c->state = 0;
	}
	float dx = p->x - c->x, dy = p->y - p->height / 2 - c->y, l = sqrtf(dx * dx + dy * dy) + .01f;
	float v = look || p->dead ? 0 : .5f * U;           // how fast is my estimate
	toward(&c->vx, dx / l * v, .02f);
	toward(&c->vy, dy / l * v, .02f);
	c->x += c->vx;
	c->y += c->vy;
	c->left = dx < 0;
	toward(&c->a, look ? 1 : 0, .08f);
}

u32 beast_step(Critters *s, Critter *c, Sprites *spr, CollMap *m, Player *p, float cam_x)
{
	switch (KIND(c)->how) {
	case K_MOLE:      mole(c, m, p); break;
	case K_WRENCH:    wrench(s, c, m, p); break;
	case K_SPIKETOP:  spiketop(c, m); break;
	case K_CROW:      crow(c, p, cam_x); break;
	case K_PRICKLY:
		crit_walk(c, m, 1);
		c->left = c->vx < 0;
		break;
	case K_FOO:       foo(c, m, p); break;
	case K_CRAB:      crab(s, c, m, p); break;
	case K_SPOUT: {
		spout(s, c);
		float y = c->y - (24 + c->a) * U;
		if (touches(p, c->x - 7 * U, y - 7 * U, c->x + 7 * U, y + 7 * U) && hurts(p))
			return PLAYER_EV_HURT;
		break;
	}
	case K_JELLY:     jelly(c, s, p); break;
	case K_FISHBONE:  fishbone(c, m, p); break;
	case K_POKEY:     pokey(c, m, p); break;
	case K_SLEDGE:    return sledge(s, c, m, p);
	case K_WIGGLER: {
		u32 ev = wiggler(c, m, p);
		if (c->grace == 0)
			c->grace = 1;                // done here; the list needn't look at it
		return ev;
	}
	case K_LAKITU:    lakitu(s, c, p, cam_x); break;
	case K_ANGLER:    angler(c, m, cam_x); break;
	case K_CHOMPER:   chomper(c, m, p, s); break;
	case K_MACE:
		c->roll = fmodf(c->roll + (c->left ? -1 : 1) * 128 * 2 * PI / 65536, 2 * PI);
		break;
	case K_BROOZER:   broozer(s, c, m, p); break;
	case K_FIRESNAKE: firesnake(c, m, p); break;
	case K_PARABOMB: {                   // floats down, then walks on without
		c->t++;
		c->x += sinf((float)c->t * .04f) * .5f;
		c->vy = .75f * U;                // my estimate
		float g = coll_ground(m, c->x, c->y - 2, c->y + c->vy + 2);
		c->y += c->vy;
		if (g >= 0) {
			c->alive = false;
			Critter *n = crit_add(s, 101, c->x, g);
			if (n && p->x > n->x)
				n->vx = -n->vx, n->left = false;
		}
		break;
	}
	case K_NETKOOPA: {
		bool off;
		netkoopa(c, m, p, &off);
		if (off) {
			crit_knock(c, dir_of(c));
			shout(SFX_DOWN, FX_HIT, 200, c->x, c->y);
		}
		break;
	}
	case K_BIGBOO:    bigboo(c, p); break;
	}
	(void)spr;
	return 0;
}

// ------------------------------------------------------------ hit

bool beast_stomped(Critters *s, Critter *c, Sprites *spr, Player *p)
{
	(void)s;
	(void)spr;
	switch (KIND(c)->how) {
	case K_BROOZER:                      // takes three
		if (++c->hits >= 3 || p->pound)
			return false;
		c->vx = 0;
		c->grace = 30;
		go(c, BZ_HURT);
		return true;
	case K_FOO:
		shout(SFX_FOO_DOWN, FX_BURST_SMALL, 0, c->x, c->y - 16);
		c->alive = false;
		return true;
	case K_PARABOMB:
		c->alive = false;
		crit_add(s, 101, c->x, c->y);
		return true;
	default:
		return false;
	}
}

bool beast_hit(Critters *s, Critter *c, Sprites *spr, float y)
{
	(void)s;
	switch (KIND(c)->how) {
	case K_POKEY: {                      // out goes the one it hit
		int i = (int)((c->y - y) / (16 * U));
		i = i < 0 ? 0 : i >= c->parts ? c->parts - 1 : i;
		shout(SFX_DOWN, FX_BURST_SMALL, c->parts == 1 ? 200 : 0, c->x, c->y - (float)i * 16 * U - 12);
		c->a = (float)i;                 // those from here on have a way to fall
		c->b = 16 * U;
		if (--c->parts == 0)
			c->alive = false;
		else if (i == c->parts)
			c->b = 0;
		return true;
	}
	case K_PRICKLY:                      // its coat burns off
		shout(SFX_PRICKLY_BURN, FX_BURST_SMALL, 0, c->x, c->y - 12);
		c->alive = false;
		sprites_spawn_goomba(spr, c->x, c->y, c->vx / U < 0 ? -.5f * U : .5f * U);
		return true;
	case K_BROOZER:
		if (++c->hits >= 3)
			return false;
		shout(SFX_DOWN, FX_HIT, 0, c->x, c->y - 20);
		return true;
	case K_PARABOMB: {
		Critter *n = crit_add(s, 101, c->x, c->y);
		if (n)
			n->state = 1;
		c->alive = false;
		return true;
	}
	default:
		return false;
	}
}

// ------------------------------------------------------------ what they throw

u32 beasts_shots(Critters *s, Sprites *spr, CollMap *m, Player *p, float cam_x)
{
	u32 ev = 0;
	bool wrenches = false;
	if (s->quake > 0)
		s->quake--;
	for (int i = 0; i < MAX_CRIT_SHOTS; i++) {
		CritShot *o = &s->shot[i];
		if (!o->kind)
			continue;
		o->t++;
		o->x += o->vx;
		o->y += o->vy;
		float r = 6;
		switch (o->kind) {
		case SHOT_WRENCH:
			wrenches = true;
			o->ang += o->left ? -.196f : .196f;
			if (o->y <= o->y0 - 12 * U)
				o->y = o->y0 - 12 * U, o->vy = 0;
			break;
		case SHOT_ROCK: {
			o->ang += o->vx / (7 * U);
			r = 9;
			o->vy = fminf(o->vy + GRAVITY, FALL_MAX);
			float g = o->vy < 0 ? -1.0f : coll_ground(m, o->x, o->y - 4, o->y + 10.5f + o->vy);
			if (g >= 0)
				o->y = g - 10.5f, o->vy = o->vy > 2.5f ? -o->vy * .4f : 0;
			if (solid(m, o->x + (o->vx < 0 ? -11.0f : 11.0f), o->y - 2)) {
				bits_fx(FX_BURST_SMALL, o->x, o->y);
				o->kind = SHOT_NONE;
			}
			break;
		}
		case SHOT_EGG: {
			o->ang += .15f;
			r = 8;
			o->vy = fminf(o->vy + GRAVITY, FALL_MAX);
			float g = o->vy < 0 ? -1.0f : coll_ground(m, o->x, o->y, o->y + 10 + o->vy);
			if (g >= 0) {                    // hatches where it comes down
				sprites_spawn_spiny(spr, o->x, g, p->x < o->x ? -.5f * U : .5f * U);
				shout(SFX_EGG_HATCH, -1, 0, o->x, g);
				o->kind = SHOT_NONE;
			}
			break;
		}
		case SHOT_HAMMER:
			o->ang += o->left ? -.2f : .2f;
			r = 12;
			o->vy = fminf(o->vy + GRAVITY * .7f, FALL_MAX);
			break;
		}
		if (o->x < cam_x - 120 || o->x > cam_x + view_w() + 120 || o->y > (float)(m->h * TILE_PX + 60) || o->t > 900)
			o->kind = SHOT_NONE;
		if (o->kind && touches(p, o->x - r, o->y - r, o->x + r, o->y + r) && hurts(p))
			ev |= PLAYER_EV_HURT;
	}
	audio_sfx_while(SFX_WRENCH, wrenches);
	return ev;
}

// ------------------------------------------------------------ drawing

static void model(const char *arc, const char *name, const char *anim)
{
	static const float none[1][2];
	act3d_copies(arc, name, anim, none, 0, 0, 0);
}

void beast_preload(const Critter *c)
{
	switch (KIND(c)->how) {
	case K_MOLE:    audio_need(SFX_MOLE_SIGN, SFX_MOLE_BUMP); model("choropoo", "choropoo_hole", NULL); break;
	case K_WRENCH:  audio_need(SFX_HATCH_OPEN, SFX_WRENCH); model("choropoo", "manhole", NULL); model("choropoo", "spanner", NULL); break;
	case K_CROW:    audio_need(SFX_CROW, SFX_CROW); break;
	case K_PRICKLY: audio_need(SFX_PRICKLY_BURN, SFX_PRICKLY_BURN); act3d_goomba(-999, -999, true, 0, false); break;
	case K_FOO:     audio_need(SFX_FOO_IN, SFX_FOO_DOWN); break;
	case K_CRAB:    audio_need(SFX_CRAB_THROW, SFX_CRAB_THROW); model("kanibo", "kanibo_rock", NULL); break;
	case K_SPOUT:   model("pakkun_water", "pakkun_water_ball", NULL); break;
	case K_FISHBONE: audio_need(SFX_FISHBONE_SEE, SFX_FISHBONE_BREAK); break;
	case K_POKEY:   model("sanbo", "sanbo_head", NULL); break;
	case K_SLEDGE:  audio_need(SFX_SLEDGE_THROW, SFX_SLEDGE_QUAKE); model("bros_mega", "mega_hammer", NULL); break;
	case K_WIGGLER:
		audio_need(SFX_WIGGLER, SFX_WIGGLER);
		if (KIND(c)->type == 240)
			model("hanachan_big_body", "hanachan_big_body", "walk_normal");
		else
			model("hanachan_body", "hanachan_body", "walk_normal");
		break;
	case K_LAKITU:
		audio_need(SFX_LAKITU, SFX_LAKITU);
		audio_need(SFX_EGG_THROW, SFX_EGG_HATCH);
		model("jugem", "cloud", "cloud_wait");
		model("paipo", "paipo", NULL);
		model("togezo", "togezo", "walk");
		break;
	case K_CHOMPER: audio_need(SFX_CHOMPER_IN, SFX_CHOMPER_BITE); break;
	case K_BROOZER: audio_need(SFX_BROOZER, SFX_BROOZER); break;
	case K_FIRESNAKE: model("fire_snake", "fire_snake_body", NULL); break;
	case K_PARABOMB:
		model("bombhei", "parachute", NULL);
		model("bombhei", "bombhei", "walk");
		break;
	case K_BIGBOO: model("teresa", "teresaB", NULL); break;
	}
}

static void one(const char *arc, const char *name, float x, float y, float yaw, float roll, float scale)
{
	act3d_actor(arc, name, NULL, x, y, scale, yaw, roll, 0, false);
}

void beast_draw(const Critters *s, const Critter *c, float cam_x, float cam_y)
{
	const CritKind *k = KIND(c);
	float x = c->x - cam_x, y = c->y - cam_y, yaw = c->left ? -45 : 45, roll = 0, scale = k->scale, f = (float)c->tick * k->rate;
	const char *arc = k->arc, *name = k->model, *anim = k->anim;
	bool once = false;
	(void)s;
	switch (k->how) {
	case K_MOLE:
		if (c->state >= MO_OUT)
			one(arc, "choropoo_hole", c->ox - cam_x, c->oy - 8 * U - cam_y, 0, 0, 1);
		if (c->state < MO_OUT)
			return;
		if (c->state == MO_OUT || c->state == MO_LAND) {
			anim = c->state == MO_OUT ? "go_out_st" : "go_out_ed";
			f = (float)c->t;
			once = true;
		}
		break;
	case K_WRENCH: {
		static const char *const A[6] = { NULL, "throw_1", "throw_2", "throw_3", "throw_4_right_hand", "throw_5" };
		float lid = c->oy - 14 * U - cam_y;
		one(arc, "manhole", x + (c->state >= WR_JUMP && c->state <= WR_THROW ? dir_of(c) * -14 * U : 0),
		    lid - (c->state == WR_PEEK || c->state == WR_SEARCH ? 3 * U + c->b * U : 1), 0, 0, 1);
		if (c->state == WR_HIDE)
			return;
		if (c->state < WR_JUMP)          // only his head is out
			y += 4 * U;
		anim = c->state == WR_THROW && c->left ? "throw_4_left_hand" : A[c->state];
		f = (float)c->t;
		once = true;
		break;
	}
	case K_SPIKETOP: {
		const float *g = FOOT[c->step & 3];
		x += g[0] * 8 * U;
		y += g[1] * 8 * U;
		roll = c->roll;
		yaw = c->left ? -80 : 80;
		break;
	}
	case K_CROW:
		yaw = c->state == CR_LOOP && cosf(c->b) < 0 ? -yaw : yaw;
		if (c->state == CR_DIVE) {
			anim = c->t < 50 ? "attack1" : "attack2";
			roll = dir_of(c) * atan2f(c->vy, 3.6f);
			f = (float)c->t;
		}
		break;
	case K_FOO: {
		static const char *const L[4] = { "wait", "attack_L_st", "attack_L_md", "attack_L_ed" }, *const R[4] = { "wait", "attack_R_st", "attack_R_md", "attack_R_ed" };
		anim = c->fall.on ? "dead_02" : c->left ? L[c->state & 3] : R[c->state & 3];
		f = (float)c->t;
		once = c->state == FO_IN || c->state == FO_END;
		yaw = c->left ? -20 : 20;
		break;
	}
	case K_CRAB:
		anim = c->state == CB_THROW ? (c->left ? "throw_L1" : "throw_R1") : c->left ? "wait_L" : "wait_R";
		yaw = 0;
		if (c->state == CB_THROW) {
			f = (float)c->t;
			once = true;
			if (c->t >= 17 && c->t < 43)
				one(arc, "kanibo_rock", x + dir_of(c) * 6 * U, y - (float)(c->t < 30 ? c->t - 6 : 24) * U, 0, 0, 1);
		}
		break;
	case K_SPOUT: {
		yaw = 0;
		anim = c->state == 0 ? "foo_up" : "foo";
		float by = y - (24 + c->a) * U;
		one(arc, "pakkun_water_ball", x, by, (float)c->tick * 4, 0, 1);
		break;
	}
	case K_JELLY:
		yaw = 0;
		anim = c->state == 1 ? "swim_up" : c->state == 2 ? "swim_down" : "wait";
		f = (float)c->t;
		break;
	case K_FISHBONE:
		yaw = c->left ? -90 : 90;
		roll = c->roll;
		anim = c->state == FB_SWIM ? "swim" : c->state == FB_SEE ? "attack_st" : "attack";
		if (c->state)
			f = (float)c->t;
		once = c->state == FB_SEE;
		break;
	case K_POKEY:
		for (int i = c->parts - 1; i >= 0; i--) {
			float up = ((float)i * 16 + 8) * U + (i >= (int)c->a ? c->b : 0);
			float sway = sinf((float)c->tick * .06f + (float)i * .9f) * 2 * U;
			one(arc, i == c->parts - 1 ? "sanbo_head" : "sanbo_body", x + sway, y - up, i == c->parts - 1 ? yaw : 0, 0, 1);
		}
		return;
	case K_SLEDGE: {
		static const char *const A[7] = { "walk", "throw_R", "jump_throw_R", "jump_ed", "jump_st", "jump_attack", "jump_attack_stop" };
		anim = A[c->state];
		if (c->state == SL_THROW && c->left)
			anim = "throw_L";
		if (c->state == SL_JUMP && c->left)
			anim = "jump_throw_L";
		if (c->state == SL_QUAKE && c->t > 60)
			anim = "jump_attack_ed";
		if (c->state) {
			f = (float)(c->state == SL_QUAKE && c->t > 60 ? c->t - 60 : c->t);
			once = true;
		}
		break;
	}
	case K_WIGGLER: {
		bool large = k->type == 240;
		const char *body = large ? "hanachan_big_body" : "hanachan_body", *walk = c->state && !large ? "walk_angly" : "walk_normal";
		for (int i = c->parts - 1; i >= 0; i--) {
			float px = i ? c->seg[i - 1][0] : c->x;
			act3d_actor(body, body, walk, c->seg[i][0] - cam_x, c->seg[i][1] - cam_y, scale,
			            fabsf(px - c->seg[i][0]) < 6 ? yaw : px < c->seg[i][0] ? -45 : 45, 0, c->state == WG_HIT ? 0 : 2 * floorf(f / 2) + 4 * (float)(i + 1), false);     // each pose serves twice
		}
		anim = walk;
		if (c->state == WG_HIT)
			f = 0;
		break;
	}
	case K_LAKITU:
		if (c->t < 0)
			return;
		if (c->alive)
			act3d_actor(arc, "cloud", "cloud_wait", x, y, 1.25f, 0, 0, f, false);
		if (c->state == 2) {
			anim = c->step > 42 ? "throw_st" : "throw";
			f = (float)(c->step > 42 ? 73 - c->step : 42 - c->step);
			once = true;
		}
		y -= 2 * U;
		break;
	case K_ANGLER:
		yaw = c->left ? -80 : 80;
		break;
	case K_CHOMPER:
		yaw = c->left ? -70 : 70;
		if (c->state == CH_BITE) {
			anim = "attack";
			f = (float)c->t;
			once = true;
		}
		break;
	case K_MACE:
		yaw = 0;
		roll = c->roll;
		break;
	case K_BROOZER:
		anim = c->state == BZ_RUN || c->state == BZ_JUMP ? "run" : c->state == BZ_HURT ? "damage" : "walk";
		if (c->state == BZ_HURT)
			f = (float)c->t, once = true;
		yaw = c->left ? -60 : 60;
		break;
	case K_FIRESNAKE: {
		static const char *const L[3] = { "wait", "L_jump_st", "L_jump" }, *const R[3] = { "wait", "R_jump_st", "R_jump" };
		for (int i = 3; i >= 0; i--)
			one(arc, "fire_snake_body", c->seg[i][0] - cam_x, c->seg[i][1] + (6 - (float)i) - cam_y, 0, 0, 1 - .16f * (float)i);
		anim = c->left ? L[c->state] : R[c->state];
		if (c->state)
			f = (float)c->t, once = true;
		yaw = 0;
		break;
	}
	case K_PARABOMB:
		roll = sinf((float)c->t * .04f) * .25f;
		one(arc, "parachute", x - sinf(-roll) * 20 * U, y - 20 * U, 0, roll, 1);
		break;
	case K_NETKOOPA:
		// (its back to us on the near side)
		anim = c->t > 0 ? (c->t > 16 ? "net_turn_st" : "net_turn_ed") : k->type == 126 ? "net_walk2" : "net_walk1";
		if (c->t > 0)
			f = (float)(c->t > 16 ? 32 - c->t : 16 - c->t), once = true;
		yaw = c->state ? 0 : 180;
		y += 16 * U;
		break;
	case K_BIGBOO:
		name = c->a > .5f ? "teresaB" : "teresaA";
		anim = c->a > .5f ? "shay_teresaB_wait" : "wait";
		y += 11 * U * scale;
		break;
	}
	if (c->fall.on)
		act3d_tumble(c->fall.pitch, k->cy * U, 0);
	act3d_actor(arc, name, anim, x, y, scale, yaw + c->fall.yaw, roll, f, once);
	act3d_tumble(0, 0, 0);
}

void beasts_draw_shots(const Critters *s, float cam_x, float cam_y)
{
	static const char *const M[5][2] = { { 0 }, { "choropoo", "spanner" }, { "kanibo", "kanibo_rock" }, { "paipo", "paipo" }, { "bros_mega", "mega_hammer" } };
	for (int i = 0; i < MAX_CRIT_SHOTS; i++) {
		const CritShot *o = &s->shot[i];
		if (o->kind)
			one(M[o->kind][0], M[o->kind][1], o->x - cam_x, o->y - cam_y, 0, o->ang, 1);
	}
}
