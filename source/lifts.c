// NSMBW-3DS - more of the course's machinery, see lifts.h. Sizes, speeds and settings are
// the ones in the game's program; where it says so, they are my estimate.

#include <math.h>
#include <string.h>
#include "lifts.h"
#include "act3d.h"
#include "stereo.h"

#define U 1.5f
#define PI 3.14159265f
#define TURN (2 * PI / 65536.0f)

enum {
	L_GEAR = 274, L_SHIP_GEAR = 286, L_SWING = 346, L_SWING_TOP = 345, L_TILT = 331, L_HOLE = 214,
	L_SCALES = 178, L_WATERWHEEL = 129, L_PAIR = 260, L_PAIR_WALL = 460, L_PAIR_LIFT = 354,
	L_SPIN = 172, L_CAP = 228, L_ELASTIC = 219, L_ELASTIC_CLOCK = 312, L_LOG = 173, L_BARREL = 145,
	L_RIDE = 122, L_TRAIN = 297, L_LADDER = 330, L_IVY = 464, L_COLUMN = 103,
	L_ICE = 475, L_ICE_SIDE = 472, L_ICE_WATER = 473, L_BEETLE = 291, L_BEETLE_BIG = 292,
	L_ROCK = 133, L_ROCK_FLOOR = 135, L_CLOUD = 370, L_DONUT = 242, L_GHOSTS = 397, L_HELP = 477,
	L_PALM = 424, L_WEED = 453, L_TORCH = 359, L_SNOW = 374, L_GLOW = 391,
	L_CANNONS = 136, L_CANNON_LIFT = 338, L_BIG_CANNON = 93, L_SHIP_CANNON = 299, L_KING = 326, L_CLAM = 197,
};

static int nyb(const u8 *set, int n)
{
	u8 b = set[(n - 1) / 2];
	return n & 1 ? b >> 4 : b & 15;
}

static const short KNOWN[] = {
	L_GEAR, L_SHIP_GEAR, L_SWING, L_SWING_TOP, L_TILT, L_HOLE, L_SCALES, L_WATERWHEEL, L_PAIR, L_PAIR_WALL,
	L_PAIR_LIFT, L_SPIN, L_CAP, L_ELASTIC, L_ELASTIC_CLOCK, L_LOG, L_BARREL, L_RIDE, L_TRAIN, L_LADDER, L_IVY,
	L_COLUMN, L_ICE, L_ICE_SIDE, L_ICE_WATER, L_BEETLE, L_BEETLE_BIG, L_ROCK, L_ROCK_FLOOR, L_CLOUD, L_DONUT,
	L_GHOSTS, L_HELP, L_PALM, L_WEED, L_TORCH, L_SNOW, L_GLOW,
	L_CANNONS, L_CANNON_LIFT, L_BIG_CANNON, L_SHIP_CANNON, L_KING, L_CLAM,
};

bool lift_handles(int t)
{
	for (unsigned i = 0; i < sizeof KNOWN / sizeof *KNOWN; i++)
		if (KNOWN[i] == t)
			return true;
	return false;
}

bool lift_turns(int t) { return t == L_GEAR || t == L_SWING || t == L_TILT || t == L_HOLE; }

static bool scenery(int t) { return t == L_PALM || t == L_WEED || t == L_TORCH || t == L_SNOW; }

// ------------------------------------------------------------ set-up

#define COLUMN 4                     // lifts of a column on the screen at once
static const u8 ICE_SIZE[14][2] = {  // width and height, units, and the model for each
	{ 48, 48 }, { 64, 64 }, { 80, 80 }, { 64, 48 }, { 80, 64 }, { 112, 96 }, { 255, 176 }, { 176, 128 },
	{ 32, 64 }, { 48, 64 }, { 96, 112 }, { 32, 80 }, { 48, 80 }, { 48, 48 },
};
static const char *const ICE_NAME[14] = {
	"lift_ice_ashiba_3x3", "lift_ice_ashiba_4x4", "lift_ice_ashiba_5x5", "lift_ice_ashiba_3x4", "lift_ice_ashiba_4x5",
	"lift_ice_ashiba_6x7", "lift_ice_ashiba_11x16", "lift_ice_ashiba_8x11", "lift_ice_ashiba_4x2", "lift_ice_ashiba_4x3",
	"lift_ice_ashiba_7x6", "lift_ice_ashiba_5x2", "lift_ice_ashiba_5x3", "lift_ice_ashiba_3x3",
};

// The train: where its first car has been, so that the others can follow.
#define TRAINS 2
#define TRAIL 700
static struct { float at[TRAIL][2]; int n, head; float vx, vy; } g_train[TRAINS];

static float gear_size(const Gim *g)     // its radius without the teeth, units
{
	return g->type == L_GEAR ? (g->look ? 120 : 72) : (float)(32 + 16 * g->look);
}

static void box(Gim *g, float w, float h)    // size in units; from the tile's corner
{
	g->hw = w * U / 2;
	g->hh = h * U / 2;
	g->ox += g->hw;
	g->oy += g->hh;
}

void lift_set_up(Gimmicks *s, Gim *g)
{
	const u8 *q = g->set;
	int k;
	switch (g->type) {
	case L_GEAR: case L_SHIP_GEAR:
		g->look = (u8)(g->type == L_GEAR ? nyb(q, 10) & 1 : nyb(q, 12) > 2 ? 2 : nyb(q, 12));
		g->hw = g->hh = gear_size(g) * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_SWING:                        // its top is where it hangs
		k = nyb(q, 10) & 3;
		g->look = (u8)(k > 2 ? 2 : k);
		g->hw = (float)(32 + 16 * g->look) * U;
		g->hh = 7.5f * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_SWING_TOP:
		g->ox += 12;
		g->oy += 12;
		break;
	case L_TILT:                         // the floor is 72 below its pivot
		g->look = nyb(q, 10) & 1;
		g->hw = (g->look ? 220 : 148) * U;
		g->hh = 20 * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_HOLE:
		g->hw = 200 * U;
		g->hh = 38 * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_SCALES: {                     // two lifts on one rope, over two wheels
		g->ox += 12;
		g->oy += 12;
		g->hw = (float)(nyb(q, 9) + 3) * 8 * U;
		g->hh = 8 * U;
		g->look = 0;
		Gim *o = gim_add(s, L_SCALES, q, g->ox + (float)nyb(q, 12) * 16 * U, g->oy);
		if (o) {
			o->look = 1;
			o->hw = g->hw;
			o->hh = g->hh;
			o->w = g->w = fmaxf(0, (float)(nyb(q, 10) * 16 - 8)) * U;      // the ropes when nobody is on
			o->phase = g->phase = fmaxf(0, (float)(nyb(q, 11) * 16 - 8)) * U;
			o->y = o->oy + o->phase + o->hh;
		}
		g->y = g->oy + g->w + g->hh;
		return;
	}
	case L_WATERWHEEL:                   // four boards at the ends of a cross
		g->ox += 12;
		g->oy += 12;
		g->hw = 25 * U;
		g->hh = 8 * U;
		break;
	case L_PAIR: {                       // moves the walls and lifts of its number
		// (put in the order of the other sliding ones: way, waits, how far, how fast)
		u8 was[6];
		memcpy(was, q, 6);
		g->set[1] = 0;
		g->look = was[2];                // its number
		g->state = 0;
		g->ctrl = nyb(was, 8) & 3;
		g->w = (float)nyb(was, 11) * 16;
		static const float V[4] = { .25f, .5f, 1, 2 };
		g->phase = V[nyb(was, 10) & 3];
		g->timer = 60;                   // how long it rests is my estimate
		break;
	}
	case L_PAIR_WALL: {
		static const u8 W[4] = { 112, 64, 226, 128 };
		g->look = nyb(q, 12) & 3;
		g->ox += 8 * U;
		g->oy += 8 * U;
		g->hw = W[g->look] / 2.0f * U;
		g->hh = 72 * U;
		break;
	}
	case L_PAIR_LIFT:
		box(g, (float)(nyb(q, 12) > 0 ? nyb(q, 12) : 1) * 16, 16);
		break;
	case L_SPIN:                         // rises while someone turns on it
		g->hw = 56 * U;
		g->hh = 8 * U;
		g->ox += 56 * U;
		g->oy += 8 * U;
		break;
	case L_CAP: {                        // a mushroom that grows wide and small again
		float h = (float)(nyb(q, 12) + 3) * 16;
		g->w = h * U;                    // its stem
		g->look = nyb(q, 10) & 1;
		g->hw = 22 * U;
		g->hh = 8 * U;
		g->ox += 12;
		g->oy += 12;
		g->timer = 80;
		break;
	}
	case L_ELASTIC: {
		int a = nyb(q, 11), b = nyb(q, 12);
		g->hh = 8 * U;
		g->w = (float)(a ? a : 8) * 8 * U;       // half its width at the top and below
		g->phase = (float)(b ? b : 8) * 8 * U;
		g->hw = g->w;
		g->ox += 12;
		g->oy += 12;
		g->timer = 120;
		g->ctrl = 64;                    // how far, units: the clock of its number knows
		for (int i = 0; i < s->lv->nspr; i++) {
			const LvSprite *o = &s->lv->spr[i];
			if (o->type == L_ELASTIC_CLOCK && o->settings[2] == q[2] && nyb(o->settings, 10))
				g->ctrl = nyb(o->settings, 10) * 16;
		}
		break;
	}
	case L_LOG:
		g->hw = 152 * U;
		g->hh = 31 * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_BARREL:
		g->hw = 24 * U;
		g->hh = 20 * U;
		g->ox += 12;
		g->oy += 24;
		break;
	case L_RIDE:
		k = nyb(q, 12) + 1;
		g->look = (u8)(nyb(q, 9) == 1);
		box(g, (float)(k < 2 ? 2 : k) * 16, 16);
		break;
	case L_TRAIN: {
		int t = 0;
		for (int i = 0; i < s->n; i++)
			t += &s->g[i] != g && s->g[i].type == L_TRAIN;
		g->look = (u8)(t % TRAINS);
		g->ctrl = nyb(q, 12) + 1;        // cars
		g->hw = 17 * U;
		g->hh = 8 * U;
		g->speed = 1;
		if (g->rider >= 0) {             // on its rail from the start
			rail_start(&s->rail[g->rider], s->lv, g->ox, g->oy, U, false);
			if (s->rail[g->rider].state == RAIL_ON) {
				g->ox = s->rail[g->rider].x;
				g->oy = s->rail[g->rider].y;
			}
		}
		memset(&g_train[g->look], 0, sizeof g_train[0]);
		for (int i = TRAIL - 1; i >= 0; i--) {     // the others wait behind the first
			g_train[g->look].at[TRAIL - 1 - i][0] = g->ox - (float)i * 2;
			g_train[g->look].at[TRAIL - 1 - i][1] = g->oy;
		}
		g_train[g->look].head = TRAIL - 1;
		break;
	}
	case L_LADDER:
		k = nyb(q, 12);
		g->look = (u8)(k > 2 ? 2 : k);
		g->w = (float)(72 + 32 * g->look) * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case L_IVY:
		g->w = 128 * U;                  // its length and its swing are my estimate
		g->ox += q[5] & 1 ? 12 : 0;
		g->phase = q[5] & 1 ? 0 : (float)((int)(g->ox / 24) * 9);
		break;
	case L_COLUMN:                       // a new one each 128 frames
		g->look = nyb(q, 8) & 3;
		g->hw = (float)(nyb(q, 11) > 1 ? nyb(q, 11) : 2) * 8 * U;
		g->hh = 8 * U;
		g->ox += g->hw;
		break;
	case L_ICE: case L_ICE_SIDE: case L_ICE_WATER:
		k = g->type == L_ICE ? nyb(q, 12) : 1;
		g->look = (u8)(k > 13 ? 0 : k);
		g->hw = (g->look == 6 ? 256 : ICE_SIZE[g->look][0]) / 2.0f * U;
		g->hh = ICE_SIZE[g->look][1] / 2.0f * U;
		g->ox += g->hw;
		g->oy += g->hh;
		g->state = 0;
		break;
	case L_BEETLE: case L_BEETLE_BIG:
		k = g->type == L_BEETLE_BIG;
		g->hw = (k ? 44 : 19.5f) * U;
		g->hh = (k ? 14 : 6) * U;
		g->ox += 12;
		g->oy += 12;
		g->look = nyb(q, 11) != 0;       // to the left
		break;
	case L_ROCK: case L_ROCK_FLOOR:
		g->hw = 36 * U;
		g->hh = 19 * U;
		g->ox += 12;
		g->oy += 24 - 19 * U;
		break;
	case L_CLOUD:
		box(g, 16, 16);
		break;
	case L_DONUT:
		box(g, 80, 16);
		break;
	case L_GHOSTS:
		box(g, (float)(nyb(q, 12) + 2) * 16, (float)(nyb(q, 9) + 2) * 16);
		break;
	case L_CANNONS:                      // blocks one on the other, some of them cannons (0x80bda8f0)
		g->look = (u8)((nyb(q, 8) & 7) + 1);
		g->hw = 8 * U;
		g->hh = (float)g->look * 8 * U;
		g->ox += 12;
		g->oy += 24 - g->hh;
		g->state = q[5];                 // which way each looks
		g->timer = 32;
		break;
	case L_CANNON_LIFT: {                // rises and sinks, shoots where it stops
		int a = nyb(q, 11), b = nyb(q, 12);
		g->w = (float)(a > b ? a : b) * 16;
		g->phase = (float)(a > b ? b : a) * 16;
		g->gone_by = g->w;
		g->hw = 8 * U;
		g->ox += 12;
		g->oy += 24;
		g->hh = (g->gone_by + 16) / 2 * U;
		g->timer = 60;
		break;
	}
	case L_BIG_CANNON:                   // (0x80be6000: 64 wide, 82 high)
		g->hw = 32 * U;
		g->hh = 41 * U;
		g->oy += 24 - g->hh;                 // its middle is right on the sprite's x
		g->timer = 60;
		break;
	case L_SHIP_CANNON:                  // on the deck or under a beam (0x80963460)
		g->look = nyb(q, 11) == 1;
		g->ox += 12;
		g->oy += 24 - (g->look ? 24 : 0);
		g->state = nyb(q, 12) & 1;
		g->phase = g->state ? -8192 : 8192;
		g->timer = (nyb(q, 8) + 1) * 30;
		break;
	case L_KING:
		g->timer = nyb(q, 11) * 60;
		break;
	case L_CLAM:
		g->look = nyb(q, 12);
		g->ox += 12;
		g->oy += 24;
		g->timer = 64;
		break;
	case L_GLOW:
		g->ox += 12;
		g->oy += 12;
		g->hw = g->hh = 8 * U;
		break;
	default:
		break;
	}
	g->x = g->ox;
	g->y = g->oy;
}

// ------------------------------------------------------------ moving

static bool near_view(const Gim *g, float cam_x, float more)
{
	return g->x > cam_x - more && g->x < cam_x + view_w() + more;
}

static void fire(Gimmicks *s, int kind, float x, float y, float vx, float vy)
{
	if (s->nfire >= 8)
		return;
	s->fire[s->nfire].kind = (u8)kind;
	s->fire[s->nfire].x = x;
	s->fire[s->nfire].y = y;
	s->fire[s->nfire].vx = vx;
	s->fire[s->nfire++].vy = vy;
}

static void train_step(Gimmicks *s, Gim *g, const Player *p)
{
	RailRider *r = g->rider >= 0 ? &s->rail[g->rider] : NULL;
	if (!r)
		return;
	if (g->state == 0) {                 // off once he is on it
		for (int i = 0; i < g->ctrl; i++)
			if (!p->dead && p->on_ground && fabsf(p->x - (g->x - (float)i * 32 * U)) < 17 * U && fabsf(p->y - (g->y - g->hh)) < 6)
				g->state = 1;
		return;
	}
	float x = g->x, y = g->y;
	if (r->state == RAIL_ON) {           // faster downhill, slower up (0x8091de40)
		float slope = atan2f(g_train[g->look].vy, fmaxf(fabsf(g_train[g->look].vx), .01f));
		g->speed = fmaxf(.5f, fminf(8, g->speed + sinf(slope) * .5f * .03125f));
		r->speed = g->speed * U;
	}
	r->stays = false;
	rail_step(r, s->lv);
	g->x = r->x;
	g->y = r->y;
	g_train[g->look].vx = g->x - x;
	g_train[g->look].vy = g->y - y;
	int *h = &g_train[g->look].head;
	*h = (*h + 1) % TRAIL;
	g_train[g->look].at[*h][0] = g->x;
	g_train[g->look].at[*h][1] = g->y;
}

static void car(const Gim *g, int n, float *x, float *y, float *ang)     // the n-th one
{
	int h = g_train[g->look].head;
	float far = (float)n * 32 * U, px = g_train[g->look].at[h][0], py = g_train[g->look].at[h][1];
	*x = px;
	*y = py;
	*ang = atan2f(g_train[g->look].vy, fabsf(g_train[g->look].vx) + .001f);
	for (int i = 1; i < TRAIL && far > 0; i++) {
		int k = (h - i + TRAIL) % TRAIL;
		float qx = g_train[g->look].at[k][0], qy = g_train[g->look].at[k][1], d = hypotf(px - qx, py - qy);
		if (d >= far && d > 0) {
			*x = px + (qx - px) * far / d;
			*y = py + (qy - py) * far / d;
			*ang = atan2f(py - qy, px - qx);
			return;
		}
		far -= d;
		if (d > 0) {
			*ang = atan2f(py - qy, px - qx);
			*x = qx;
			*y = qy;
		}
		px = qx;
		py = qy;
	}
}

void lift_step(Gimmicks *s, Gim *g, const Player *p, float cam_x)
{
	const u8 *q = g->set;
	int me = (int)(g - s->g);
	switch (g->type) {
	case L_GEAR:
		if (g->ctrl < 0) {               // nothing turns it: it does so itself (0x808be080)
			float v = 32.0f * (float)(nyb(q, 7) + 1) / (g->look ? .75f : .45f);
			g->ang = fmodf(g->ang + (nyb(q, 9) & 1 ? -v : v) * TURN, 2 * PI);
		}
		break;
	case L_SHIP_GEAR: {                  // (0x80964990)
		static const float SCALE[3] = { .2f, .3f, .4f };
		float v = 32.0f * (float)(nyb(q, 10) + 1) / SCALE[g->look];
		g->ang = fmodf(g->ang + (nyb(q, 11) & 1 ? v : -v) * TURN, 2 * PI);
		break;
	}
	case L_SCALES: {
		if (g->look)                     // the second goes by the first
			break;
		Gim *o = me + 1 < s->n ? &s->g[me + 1] : NULL;
		if (!o || o->type != L_SCALES || !o->look)
			break;
		bool a = gim_stood_on(g, p), b = gim_stood_on(o, p);
		if (g->state == 0) {
			if (a && !b)
				g->speed = fminf(3.5f, g->speed + .020752f);
			else if (b && !a)
				g->speed = fmaxf(-3.5f, g->speed - .020752f);
			else
				g->speed = g->speed > 0 ? fmaxf(0, g->speed - .078125f) : fminf(0, g->speed + .078125f);
			g->gone_by += g->speed * U;
			if (g->gone_by >= g->phase || g->gone_by <= -g->w) {      // no more rope: both let go
				g->gone_by = fmaxf(-g->w, fminf(g->phase, g->gone_by));
				g->state = o->state = 1;
				g->timer = 16;
				g->speed = 0;
			}
			g->y = g->oy + g->w + g->gone_by + g->hh;
			o->y = o->oy + o->phase - g->gone_by + o->hh;
		} else if (g->timer > 0) {
			g->timer--;
		} else {
			g->speed = fminf(4, g->speed + .1875f);
			g->y += g->speed * U;
			o->y += g->speed * U;
			if (g->y > (float)(s->lv->h * LV_TILE) + 100 && o->y > (float)(s->lv->h * LV_TILE) + 100)
				g->gone = o->gone = true;
		}
		break;
	}
	case L_WATERWHEEL: {                 // whoever stands on a board turns it (0x80912e10)
		float turn = 0;
		for (int i = 0; i < 4; i++) {
			float a = g->ang + (float)i * PI / 2, x = g->x + cosf(a) * 56 * U, y = g->y + sinf(a) * 56 * U;
			if (!p->dead && p->on_ground && fabsf(p->x - x) < g->hw + 8 && fabsf(p->y - (y - g->hh)) < 6)
				turn = x > g->x + 4 ? 12 : x < g->x - 4 ? -12 : 0;
		}
		g->speed = turn != 0 ? fmaxf(-256, fminf(256, g->speed + turn)) :
		           g->speed > 0 ? fmaxf(0, g->speed - 2) : fminf(0, g->speed + 2);
		g->ang = fmodf(g->ang + g->speed * TURN, 2 * PI);
		break;
	}
	case L_PAIR: {                       // out, a rest, back, a rest; soft at both ends
		if (g->w <= 0)
			break;
		if (g->state == 0 || g->state == 2) {
			if (--g->timer <= 0) {
				g->state++;
				g->speed = 0;
			}
			break;
		}
		float top = g->phase, acc = top * top / 16, left = g->state == 1 ? g->w - g->gone_by : g->gone_by;
		g->speed = fminf(fminf(g->speed + acc, top), sqrtf(2 * acc * left) + acc);
		if (g->speed >= left) {
			g->gone_by = g->state == 1 ? g->w : 0;
			g->state = g->state == 1 ? 2 : 0;
			g->timer = 60;
		} else {
			g->gone_by += g->state == 1 ? g->speed : -g->speed;
		}
		break;
	}
	case L_PAIR_WALL: case L_PAIR_LIFT: {
		int id = q[2];
		for (int i = 0; i < s->n; i++) {
			const Gim *c = &s->g[i];
			if (c->type != L_PAIR || c->look != id)
				continue;
			float d = c->gone_by * U;    // 0 right, 1 left, 2 up, 3 down
			g->x = g->ox + (c->ctrl == 0 ? d : c->ctrl == 1 ? -d : 0);
			g->y = g->oy + (c->ctrl == 2 ? -d : c->ctrl == 3 ? d : 0);
			break;
		}
		break;
	}
	case L_SPIN: {                       // 0x8090ecf0: up at 2 while it is turned, down at a fifth
		float most = 16.0f * (float)(nyb(q, 9) + nyb(q, 7) + 4);
		if (p->bolt_t > 0 && gim_stood_on(g, p)) {
			g->gone_by = fminf(most, g->gone_by + 2);
			g->phase += 45;
		} else {
			g->gone_by = fmaxf(0, g->gone_by - .2f);
		}
		g->y = g->oy - g->gone_by * U;
		break;
	}
	case L_CAP: {                        // grows for 46 frames, a rest, shrinks, a rest
		if (g->timer > 0) {
			g->timer--;
		} else {
			g->gone_by += (g->state ? -712 : 712) / 32768.0f;
			if (g->gone_by >= 1 || g->gone_by <= 0) {
				g->gone_by = g->gone_by >= 1 ? 1 : 0;
				g->state ^= 1;
				g->timer = 112;
			}
		}
		float grow = (1 - cosf(g->gone_by * PI)) / 2;
		g->hw = (22 + (g->look ? 32 : 64) / 2 * grow) * U;
		break;
	}
	case L_ELASTIC: {                    // wide above, narrow below, or the other way round
		float to = (float)g->ctrl;
		if (g->timer > 0) {
			g->timer--;
		} else {
			g->gone_by += g->state ? 1.0f : -1.0f;
			if (g->gone_by <= -to || g->gone_by >= 0) {
				g->gone_by = g->gone_by >= 0 ? 0 : -to;
				g->state ^= 1;
				g->timer = 120;
			}
		}
		g->y = g->oy + g->gone_by * U;
		g->hw = g->phase + (g->w - g->phase) * -g->gone_by / to;
		break;
	}
	case L_LOG: {                        // rolls under his feet (0x80c00e00)
		bool on = gim_stood_on(g, p);
		g->speed = on ? fminf(2048, g->speed + (g->speed < 128 ? 2 : 4)) : fmaxf(0, g->speed - 2);
		g->ang = fmodf(g->ang + g->speed * TURN, 2 * PI);
		g->y = g->oy + 2 * sinf((float)g->timer++ * .04f);
		break;
	}
	case L_BARREL:                       // goes under with him, comes up again
		if (gim_stood_on(g, p)) {
			g->speed = fminf(1, g->speed + .03125f);
			if (g->y > g->oy + 64 * U)
				g->hw = 0;
		} else {
			g->speed = g->y > g->oy ? fmaxf(-1, g->speed - .0625f) : 0;
		}
		g->y = fmaxf(g->oy, g->y + g->speed * U);
		if (g->y == g->oy && g->hw == 0)
			g->hw = 24 * U;
		break;
	case L_RIDE: {                       // waits for him, then never stops until it is there
		static const float V[4] = { 1, .5f, .25f, .25f };
		static const signed char WAY[5][2] = { { 0, -1 }, { 0, 1 }, { 1, 0 }, { -1, 0 }, { 1, 1 } };
		int dir = nyb(q, 8) & 7;
		float v = V[nyb(q, 6) & 3], most = (float)nyb(q, 7) * 16;
		if (g->state == 0 && gim_stood_on(g, p))
			g->state = 1;
		if (g->state == 1) {
			g->gone_by += v;
			if (most > 0 && g->gone_by >= most) {
				g->gone_by = most;
				g->state = 2;
			}
			g->x = g->ox + WAY[dir > 4 ? 4 : dir][0] * g->gone_by * U;
			g->y = g->oy + WAY[dir > 4 ? 4 : dir][1] * g->gone_by * U;
		}
		break;
	}
	case L_TRAIN:
		train_step(s, g, p);
		break;
	case L_IVY:
		g->phase += 1;
		g->ang = .35f * sinf(g->phase * .035f);
		break;
	case L_COLUMN:                       // one unit a frame, up or down
		g->gone_by = fmodf(g->gone_by + 1, 128);
		break;
	case L_ICE:                          // along its rail
		if (g->state == 0 && near_view(g, cam_x, 60)) {
			g->state = 1;
			if (g->rider >= 0) {
				rail_start(&s->rail[g->rider], s->lv, g->x, g->y - g->hh, .5f * U, false);
				if (s->rail[g->rider].state != RAIL_ON)
					g->state = 2;            // none there: it stays
			}
		}
		if (g->state == 1 && g->rider >= 0) {
			rail_step(&s->rail[g->rider], s->lv);
			g->x = s->rail[g->rider].x;
			g->y = s->rail[g->rider].y + g->hh;
		}
		break;
	case L_ICE_SIDE: case L_ICE_WATER:   // drift past one after the other, 144 frames apart
		g->gone_by = fmodf(g->gone_by + .5f * U, 144 * U);
		break;
	case L_BEETLE: case L_BEETLE_BIG: {
		bool on = gim_stood_on(g, p), wide = g->type == L_BEETLE_BIG;
		if (g->state == 0) {
			if (!near_view(g, cam_x, 80))
				break;
			g->state = 1;
		}
		// slowly down under him and up without; the small ones climb with him
		float to = on ? (wide ? .5f : -1) : 0;
		if (on && g->timer == 0)
			g->speed = wide ? 1 : 1.25f;     // gives way at first
		g->timer = on;
		g->speed += fmaxf(-.0625f, fminf(.0625f, to - g->speed));
		g->x += (g->look ? -.25f : .25f) * (float)(nyb(q, 10) + 1) * U;
		g->y += g->speed * U;
		break;
	}
	case L_ROCK: case L_ROCK_FLOOR: {    // tips over to the side he stands on
		bool on = !p->dead && p->on_ground && fabsf(p->x - g->x) < g->hw + 6 && fabsf(p->y - (g->y - g->hh)) < 26;
		if (g->state == 2) {
			g->dy = 0;
			g->speed = fminf(1.8f, g->speed + .22f);
			g->y += g->speed * U;
			if (g->y > (float)(s->lv->h * LV_TILE) + 200)
				g->gone = true;
			break;
		}
		float a = on ? (p->x - g->x) / g->hw * 64 : g->ang > .01f ? -24 : g->ang < -.01f ? 24 : 0;
		g->phase = fmaxf(-96, fminf(96, (g->phase + a * .125f) * (on ? 1 : .9f)));
		g->ang += g->phase * TURN;
		if (fabsf(g->ang) > 10752 * TURN)
			g->state = 2;
		break;
	}
	case L_DONUT:                        // gives way 90 frames after he stepped on (0x80b79600)
		if (g->state == 0) {
			g->timer = gim_stood_on(g, p) ? g->timer + 1 : 0;
			g->x = g->ox + (g->timer > 74 ? (g->timer & 2 ? 1 : -1) : 0);
			if (g->timer >= 90)
				g->state = 1, g->speed = 0;
		} else {
			g->speed = fminf(4, g->speed + .1875f);
			g->y += g->speed * U;
			if (g->y > g->oy + 700) {
				g->y = g->oy;
				g->state = 0;
				g->timer = 0;
			}
		}
		break;
	case L_CANNONS: {
		if (--g->timer > 0)
			break;
		if (g->look & 0x80) {            // they turned: a moment, then the next shot
			g->look &= 0x7f;
			g->state ^= 0xff;
			g->timer = 32;
			break;
		}
		int all = nyb(q, 9) << 4 | nyb(q, 10);
		for (int k = 0; k < g->look && near_view(g, cam_x, 40); k++)
			if (all >> k & 1) {
				float d = g->state >> k & 1 ? -1 : 1;
				fire(s, GSHOT_BILL, g->x + d * 14 * U, g->y + g->hh - (float)(k * 16 + 8) * U, d * U, 0);
			}
		g->look |= 0x80;
		g->timer = 64 + 24;
		break;
	}
	case L_CANNON_LIFT: {
		float v = (float)(nyb(q, 10) + 1) * .5f;
		int shoots = nyb(q, 9) & 3 ? nyb(q, 9) & 3 : 3;
		if (g->timer > 0) {
			if (--g->timer == 20 && (shoots & (g->state == 0 ? 2 : 1)) && near_view(g, cam_x, 40)) {
				float d = p->x < g->x ? -1 : 1;
				fire(s, GSHOT_BILL, g->x + d * 14 * U, g->y - g->hh + 12 * U, d * U, 0);
			}
			break;
		}
		g->gone_by += g->state ? v : -v;
		if (g->gone_by <= g->phase || g->gone_by >= g->w) {
			g->gone_by = g->state ? g->w : g->phase;
			g->state ^= 1;
			g->timer = 60;
			g->state = g->gone_by >= g->w ? 0 : 1;
		}
		g->hh = (g->gone_by + 16) / 2 * U;
		g->y = g->oy - g->hh;
		break;
	}
	case L_BIG_CANNON:
		if (--g->timer <= 0) {           // each 192 frames, towards him
			int way = nyb(q, 10);
			float d = way == 1 ? -1 : way == 2 ? 1 : p->x < g->x ? -1 : 1;
			g->timer = 192;
			if (near_view(g, cam_x, 60) && fabsf(p->x - g->x) > g->hw + 24) {
				g->look = 55;
				fire(s, GSHOT_BIG, g->x + d * 30 * U, g->y - 4 * U, d * U, 0);
			}
		}
		if (g->look)
			g->look--;
		break;
	case L_SHIP_CANNON:                  // looks one way, shoots, turns over to the other
		if (g->timer > 0) {
			if (--g->timer == 24 && near_view(g, cam_x, 20)) {
				float a = g->phase * TURN, up = g->look ? 1 : -1;
				float dx = -sinf(a), dy = cosf(a) * up;
				fire(s, GSHOT_BALL, g->x + dx * 24 * U, g->y + up * 14 * U + dy * 24 * U, dx * 2 * U, dy * 2 * U);
			}
		} else {
			float to = g->state ? 8192 : -8192;
			g->phase += to > g->phase ? 512 : -512;
			if (g->phase == to) {
				g->state ^= 1;
				g->timer = 60;
			}
		}
		break;
	case L_KING: {                       // as he comes past, from beyond the view (0x80bef5a0)
		if (g->state == 0 && !p->dead && p->x > g->ox)
			g->state = 1;
		if (g->state != 1 || g->timer-- > 0)
			break;
		int way = nyb(q, 12) & 3;        // to the left, to the right, down, up
		float v = (float)(nyb(q, 10) + 1) * .5f * U, far = 134 * U;
		float x = way == 0 ? cam_x + view_w() + far : way == 1 ? cam_x - far : g->ox;
		float y = way == 2 ? p->y - view_h() - far : way == 3 ? p->y + view_h() + far : g->oy;
		fire(s, GSHOT_KING, x, y, way == 0 ? -v : way == 1 ? v : 0, way == 2 ? v : way == 3 ? -v : 0);
		g->state = 2;
		break;
	}
	case L_CLAM: {                       // open, warns, shuts, opens (0x80b41de0 and on)
		static const u8 LONG[4] = { 0, 40, 46, 105 };
		if (g->state == 0) {
			if (g->timer > 0)
				g->timer--;
			else if (!p->dead && fabsf(p->x - g->x) < 40 * U && p->y > g->y - 60 * U && p->y < g->y + 24)
				g->state = 1, g->phase = 0;
		} else if (++g->phase >= LONG[g->state]) {
			g->phase = 0;
			g->state = g->state == 3 ? 0 : g->state + 1;
			g->timer = 16;
		}
		break;
	}
	case L_GHOSTS: {                     // goes on while someone is on it, then back (0x80042b40)
		static const signed char WAY[4][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 } };
		const signed char *w = WAY[nyb(q, 7) & 3];
		if (gim_stood_on(g, p))
			g->gone_by += (float)(nyb(q, 8) + 1) / 8;
		else
			g->gone_by = fmaxf(0, g->gone_by - .25f);
		g->x = g->ox + w[0] * g->gone_by * U;
		g->y = g->oy + w[1] * g->gone_by * U;
		break;
	}
	default:
		break;
	}
}

// ------------------------------------------------------------ standing on them

static float hang(const Gim *g)          // how far its box is below the point it turns about
{
	return g->type == L_TILT ? 92 * U : g->type == L_HOLE ? -10 * U : g->type == L_SWING ? 7.5f * U : 0;
}

void lift_touch(Gimmicks *s, Gim *g, Player *p, GimEvents *ev)
{
	(void)s;
	if (g->type != L_CLAM || p->dead || fabsf(p->x - g->x) > 32 * U || p->y < g->y - 36 * U || p->y - p->height > g->y)
		return;
	if (g->state == 2 && g->phase >= 4 && g->phase <= 10) {
		ev->hurt = true;
	} else if (g->look && g->state < 2 && fabsf(p->x - g->x) < 18 * U) {     // what lies in it
		g->look = 0;
		ev->coins += 2;
		ev->score += 100;
	}
}

static float wrap_y(const Gim *g, int i, float cam)          // the i-th lift of a column
{
	float d = (g->look == 1 ? g->gone_by : -g->gone_by) * U, step = 128 * U;
	float first = floorf((cam - 130 - g->oy - d) / step) * step + g->oy + d;
	return first + (float)(i + 1) * step;
}

int lift_movers(const Gimmicks *s, int i, const Player *p, Mover *mv, int n, int max)
{
	const Gim *g = &s->g[i];
	if (scenery(g->type) || g->type == L_GLOW || g->hw <= 0 || fabsf(g->x - p->x) > g->hw + (g->type == L_TRAIN ? 1500 : 500))
		return n;
	int from = n;
	switch (g->type) {
	case L_GEAR: case L_SHIP_GEAR: {
		float r = gear_size(g) * U;
		if (n < max && fabsf(g->y - p->y) < r + 400)
			mv[n++] = (Mover){ .round = true, .solid = true, .cx = g->x, .cy = g->y, .r = r, .omega = g->dang,
			                   .x0 = g->x - r, .x1 = g->x + r, .top = g->y - r, .bottom = g->y + r, .dx = g->dx, .dy = g->dy };
		int teeth = g->type == L_SHIP_GEAR ? 0 : g->look ? 8 : 4;
		for (int k = 0; k < teeth && n < max; k++) {
			float a = g->ang + (float)k * 2 * PI / (float)teeth, d = r + 12 * U;
			float x = g->x + sinf(a) * d, y = g->y - cosf(a) * d, was = a - g->dang;
			if (fabsf(x - p->x) > 120 || fabsf(y - p->y) > 140)
				continue;
			mv[n++] = mover_tilted(x, y, 24 * U, 20 * U, a, x - (g->x - g->dx + sinf(was) * d), y - (g->y - g->dy - cosf(was) * d), g->dang);
		}
		break;
	}
	case L_SWING: case L_TILT: case L_HOLE: {
		float h = hang(g), was = g->ang - g->dang;
		float x = g->x - h * sinf(g->ang), y = g->y + h * cosf(g->ang);
		float ox = g->x - g->dx - h * sinf(was), oy = g->y - g->dy + h * cosf(was);
		if (n < max)
			mv[n++] = mover_tilted(x, y, g->hw, g->hh, g->ang, x - ox, y - oy, g->dang);
		break;
	}
	case L_WATERWHEEL:
		for (int k = 0; k < 4 && n < max; k++) {
			float a = g->ang + (float)k * PI / 2, was = a - g->dang, d = 56 * U;
			float x = g->x + cosf(a) * d, y = g->y + sinf(a) * d;
			mv[n++] = (Mover){ .x0 = x - g->hw, .x1 = x + g->hw, .top = y - g->hh, .bottom = y + g->hh,
			                   .dx = x - g->x - cosf(was) * d, .dy = y - g->y - sinf(was) * d };
		}
		break;
	case L_COLUMN:
		for (int k = 0; k < 6 && n < max; k++) {
			float y = wrap_y(g, k, p->y - 300);
			mv[n++] = (Mover){ .solid = true, .x0 = g->x - g->hw, .x1 = g->x + g->hw, .top = y - g->hh, .bottom = y + g->hh,
			                   .dy = g->look == 1 ? U : -U };
		}
		break;
	case L_TRAIN:
		for (int k = 0; k < g->ctrl && n < max; k++) {
			float x, y, a;
			car(g, k, &x, &y, &a);
			if (fabsf(x - p->x) > 200)
				continue;
			float v = g->state ? g->speed * U : 0;
			mv[n++] = (Mover){ .solid = true, .x0 = x - g->hw, .x1 = x + g->hw, .top = y - g->hh, .bottom = y + g->hh,
			                   .dx = k ? v * cosf(a) : g->dx, .dy = k ? v * sinf(a) : g->dy };
		}
		break;
	case L_ICE_SIDE: case L_ICE_WATER:
		for (int k = 0; k < 9 && n < max; k++) {
			float x = g->ox - (float)k * 144 * U - g->gone_by;
			if (fabsf(x - p->x) < 300)
				mv[n++] = (Mover){ .solid = true, .x0 = x - g->hw, .x1 = x + g->hw, .top = g->y - g->hh, .bottom = g->y + g->hh, .dx = -.5f * U };
		}
		break;
	case L_ROCK: case L_ROCK_FLOOR:
		if (n < max)
			mv[n++] = mover_tilted(g->x, g->y, g->hw, g->hh, g->ang, g->dx, g->dy, g->dang);
		break;
	default: {
		bool through = g->type == L_CAP || g->type == L_ELASTIC || g->type == L_BEETLE || g->type == L_BEETLE_BIG ||
		               g->type == L_CLOUD || g->type == L_SPIN || g->type == L_SCALES || g->type == L_BARREL;
		if (n < max)
			mv[n++] = (Mover){ .solid = !through, .x0 = g->x - g->hw, .x1 = g->x + g->hw, .top = g->y - g->hh, .bottom = g->y + g->hh,
			                   .dx = g->dx, .dy = g->dy };
		break;
	}
	}
	for (int k = from; k < n; k++)
		mv[k].id = i + 1;
	return n;
}

bool lift_climb(const Gimmicks *s, const Player *p, float *x, float *top, float *bottom)
{
	for (int i = 0; i < s->n; i++) {
		const Gim *g = &s->g[i];
		if ((g->type != L_LADDER && g->type != L_IVY) || p->y < g->oy || p->y - p->height > g->oy + g->w)
			continue;
		float down = fmaxf(0, p->y - p->height / 2 - g->oy), at = g->ox - (g->type == L_IVY ? sinf(g->ang) * down : 0);
		if (fabsf(at - p->x) > 30)
			continue;
		*x = at;
		*top = g->oy;
		*bottom = g->oy + g->w;
		return true;
	}
	return false;
}

// ------------------------------------------------------------ drawing

float lift_reach(const Gim *g)
{
	switch (g->type) {
	case L_GEAR: return 260;
	case L_TILT: return 480;
	case L_HOLE: return 360;
	case L_SWING: case L_TRAIN: return 900;
	case L_SCALES: return 400;
	case L_WATERWHEEL: case L_ROCK: case L_ROCK_FLOOR: return 230;
	case L_PAIR_WALL: return 260;
	case L_CAP: case L_ICE: case L_IVY: case L_LADDER: case L_LOG: return 330;
	case L_COLUMN: case L_ICE_SIDE: case L_ICE_WATER: return 100000;
	case L_GHOSTS: return 420;
	default: return 160 + g->hw;
	}
}

static void rope(float x0, float y0, float x1, float y1)     // the chain of a swing
{
	static float at[60][2];
	float d = hypotf(x1 - x0, y1 - y0), a = atan2f(y1 - y0, x1 - x0);
	int n = 0;
	for (float k = 0; k < d - 6 && n < 60; k += 8 * U) {
		float x = x0 + (x1 - x0) * k / d, y = y0 + (y1 - y0) * k / d;
		if (x < -20 || y < -20 || x > view_w() + 20 || y > view_h() + 20)
			continue;
		at[n][0] = x;
		at[n++][1] = y;
	}
	if (n || gim_loading())
		gim_copies("lift_huriko", "lift_huriko_kusari", NULL, at, n, a, 0);
}

bool lift_draw(const Gimmicks *s, const Gim *g, float x, float y, float cam_x, float cam_y, u32 frame)
{
	float at[8][2] = { { x, y } };
	switch (g->type) {
	case L_GEAR:
		return gim_copies("obj_gear", g->look ? "obj_gear_L" : "obj_gear_S", NULL, at, 1, g->ang, 0);
	case L_SHIP_GEAR: {
		static const char *const M[3] = { "obj_Hgear_S", "obj_Hgear_M", "obj_Hgear_L" };
		return gim_copies("obj_Hgear", M[g->look], NULL, at, 1, g->ang, 0);
	}
	case L_SWING: {
		static const char *const M[3][2] = { { "lift_huriko_S", "lift_huriko_ring_S" }, { "lift_huriko_M", "lift_huriko_ring_M" }, { "lift_huriko_L", "lift_huriko_ring_L" } };
		if (g->ctrl >= 0 || gim_loading()) {
			const Gim *c = &s->g[g->ctrl >= 0 ? g->ctrl : 0];
			float tx = c->ox - cam_x, ty = c->oy - cam_y, co = cosf(g->ang), sn = sinf(g->ang), e = g->hw;
			rope(tx, ty, x - e * co + 10 * sn, y - e * sn - 10 * co);
			rope(tx, ty, x + e * co + 10 * sn, y + e * sn - 10 * co);
		}
		gim_copies("lift_huriko", M[g->look][1], NULL, at, 1, g->ang, 0);
		return gim_copies("lift_huriko", M[g->look][0], NULL, at, 1, g->ang, 0);
	}
	case L_SWING_TOP:
		return gim_copies("lift_huriko", "lift_huriko_tomegu", NULL, at, 1, 0, 0);
	case L_TILT:
		return gim_copies("lift_katamukiyuka", g->look ? "lift_katamukiyuka_L" : "lift_katamukiyuka_S", NULL, at, 1, g->ang, 0);
	case L_HOLE:
		return gim_copies("lift_freehole", "lift_freehole", NULL, at, 1, g->ang, 0);
	case L_SCALES: {
		float wheel[1][2] = { { x, g->oy - cam_y } };
		static float r[40][2];
		int n = 0;
		if (g->state == 0) {
			for (float d = 0; d < y - g->hh - wheel[0][1] && n < 39; d += 16 * U, n++)
				r[n][0] = x, r[n][1] = fminf(wheel[0][1] + d + 8 * U, y - g->hh - 8 * U + 4);
			gim_copies("lift_tenbin", "lift_tenbin_lineA", NULL, r, n, 0, 0);
		}
		if (!g->look) {
			n = 0;
			for (float d = 8 * U; d < (float)nyb(g->set, 12) * 16 * U && n < 39; d += 16 * U, n++)
				r[n][0] = x + d, r[n][1] = wheel[0][1] - 5 * U;
			gim_copies("lift_tenbin", "lift_tenbin_lineB", NULL, r, n, 0, 0);
		}
		gim_copies("lift_tenbin", "lift_tenbin_kassha", NULL, wheel, 1, g->gone_by * .1f, 0);
		return gim_pieces(g, "lift_han_wood", "lift_han_wood_", (int)(g->hw / 12 + .5f), 1, false, x, y);
	}
	case L_WATERWHEEL:
		gim_copies("lift_suisha", "lift_suisha_4line", NULL, at, 1, g->ang, 0);
		for (int k = 0; k < 4; k++) {
			float a = g->ang + (float)k * PI / 2;
			at[k][0] = x + cosf(a) * 56 * U;
			at[k][1] = y + sinf(a) * 56 * U;
		}
		return gim_copies("lift_suisha", "lift_suisha_ashiba", NULL, at, 4, 0, 0);
	case L_PAIR_WALL: {
		static const char *const M[4] = { "lift_zen_shiro_A", "lift_zen_shiro_B", "lift_zen_shiro_C", "lift_zen_shiro_D" };
		return gim_copies("lift_zen_shiro", M[g->look], NULL, at, 1, 0, 0);
	}
	case L_PAIR_LIFT: case L_RIDE: case L_COLUMN: {
		bool stone = g->type == L_PAIR_LIFT || g->look;
		if (g->type == L_COLUMN) {
			for (int k = 0; k < COLUMN + 1; k++) {
				float cy = wrap_y(g, k, cam_y) - cam_y;
				if (cy > -30 && cy < view_h() + 30 && x > -g->hw - 30 && x < view_w() + g->hw + 30)
					gim_pieces(g, "lift_han_wood", "lift_han_wood_", (int)(g->hw / 12 + .5f), 1, false, x, cy);
			}
			return gim_loading() ? gim_pieces(g, "lift_han_wood", "lift_han_wood_", 3, 1, false, x, y) : true;
		}
		return gim_pieces(g, stone ? "lift_han_stone" : "lift_han_wood", stone ? "lift_han_stone_" : "lift_han_wood_",
		                  (int)(g->hw / 12 + .5f), 1, false, x, y);
	}
	case L_SPIN:
		gim_copies("lift_spin_kinoko", "lift_spin_kinoko_B", NULL, at, 1, 0, 0);
		at[1][0] = x;
		at[1][1] = y - g->hh;
		act3d_copies_yaw(g->phase);
		gim_copies("bolt", "bolt", NULL, at + 1, 1, 0, 0);
		return gim_copies("lift_spin_kinoko", "lift_spin_kinoko_A", NULL, at, 1, 0, 0);
	case L_CAP: case L_ELASTIC: {
		static float mid[20][2];
		float in = g->hw - 8 * U;
		if (g->type == L_CAP) {
			int n = 0;
			for (float d = 12 * U; d < g->w && n < 19; d += 16 * U, n++)
				mid[n][0] = x, mid[n][1] = y + d;
			gim_copies("lift_kinoko_yoko", "lift_kinoko_yoko_kuki_U", NULL, mid + 1, n > 1 ? n - 1 : 0, 0, 0);
			gim_copies("lift_kinoko_yoko", "lift_kinoko_yoko_kuki_T", NULL, mid, 1, 0, 0);
		}
		float l[1][2] = { { x - in, y } }, r[1][2] = { { x + in, y } };
		int n = (int)ceilf(fmaxf(0, 2 * in - 16 * U) / (16 * U));
		for (int k = 0; k < n && k < 20; k++) {
			mid[k][0] = n < 2 ? x : x - in + 16 * U + (2 * in - 32 * U) * (float)k / (float)(n - 1);
			mid[k][1] = y;
		}
		gim_copies("lift_kinoko_yoko", "lift_kinoko_yoko_M", NULL, mid, n > 20 ? 20 : n, 0, 0);
		return gim_copies("lift_kinoko_yoko", "lift_kinoko_yoko_L", NULL, l, 1, 0, 0) &&
		       gim_copies("lift_kinoko_yoko", "lift_kinoko_yoko_R", NULL, r, 1, 0, 0);
	}
	case L_LOG:
		if (gim_loading())
			return gim_copies("lift_maruta", "lift_maruta", NULL, at, 0, 0, 0);
		act3d_tumble(g->ang, 0, 0);
		act3d_actor("lift_maruta", "lift_maruta", NULL, x, y, 1, 0, 0, 0, false);
		act3d_tumble(0, 0, 0);
		return true;
	case L_BARREL:
		if (gim_loading())
			return gim_copies("lift_taru", "lift_taru", NULL, at, 0, 0, 0);
		act3d_tumble(PI / 2, 0, 0);
		act3d_actor("lift_taru", "lift_taru", NULL, x, y, 1, 0, 0, 0, false);
		act3d_tumble(0, 0, 0);
		return true;
	case L_TRAIN:
		for (int k = g->ctrl - 1; k >= 0; k--) {
			static const char *const M[3] = { "lift_torokkoA", "lift_torokkoB", "lift_torokkoC" };
			float cx, cy, a;
			car(g, k, &cx, &cy, &a);
			at[0][0] = cx - cam_x;
			at[0][1] = cy - cam_y;
			if (gim_loading() || (at[0][0] > -60 && at[0][0] < view_w() + 60 && at[0][1] > -60 && at[0][1] < view_h() + 60))
				gim_copies("lift_torokko", M[k == 0 ? 0 : 1 + (k & 1)], NULL, at, 1, a, 0);
		}
		return true;
	case L_LADDER: {
		static const char *const M[3] = { "hashigoA", "hashigoB", "hashigoC" };
		return gim_copies("hashigo", M[g->look], NULL, at, 1, 0, 0);
	}
	case L_IVY:
		return gim_copies("tarzantsuta", "tarzantsuta", NULL, at, 1, g->ang, 0);
	case L_ICE:
		at[0][1] = y + g->hh;
		return gim_copies("lift_ice_ashiba", ICE_NAME[g->look], NULL, at, 1, 0, 0);
	case L_ICE_SIDE: case L_ICE_WATER: {
		int n = 0;
		for (int k = 0; k < 9; k++) {
			float cx = g->ox - (float)k * 144 * U - g->gone_by - cam_x;
			if (cx > -80 && cx < view_w() + 80 && n < 7) {
				at[n][0] = cx;
				at[n++][1] = y + g->hh;
			}
		}
		return !n && !gim_loading() ? true : gim_copies("lift_ice_ashiba", ICE_NAME[g->look], NULL, at, n, 0, 0);
	}
	case L_BEETLE: case L_BEETLE_BIG: {
		bool wide = g->type == L_BEETLE_BIG;
		const char *m = wide ? "met_pataBig" : "met_pata";
		if (gim_loading())
			return gim_copies(m, m, NULL, at, 0, 0, 0);
		return act3d_actor(m, m, NULL, x, y, 1, g->look ? -60 : 60, 0, (float)frame, false);
	}
	case L_ROCK: case L_ROCK_FLOOR: {
		float c = cosf(g->ang), sn = sinf(g->ang);
		at[0][0] = x - sn * g->hh;
		at[0][1] = y + c * g->hh;
		at[1][0] = g->ox - cam_x;
		at[1][1] = g->oy + g->hh - cam_y;
		gim_copies("lift_guraIwa", "lift_guraIwa_ziku", NULL, at + 1, 1, 0, 0);
		return gim_copies("lift_guraIwa", "lift_guraIwa", NULL, at, 1, g->ang, 0);
	}
	case L_CLOUD: return gim_copies("block_cloud", "block_cloud", NULL, at, 1, 0, 0);
	case L_DONUT: return gim_pieces(g, "lift_han_wood", "lift_han_wood_", 5, 1, false, x, y);
	case L_CANNONS:
		for (int k = 0; k < (g->look & 0x7f); k++) {
			bool gun = (nyb(g->set, 9) << 4 | nyb(g->set, 10)) >> k & 1;
			const char *m = gun ? "killer_rot_houdai_a" : "killer_rot_houdai_b";
			float yaw = g->state >> k & 1 ? -90 : 90;
			if (g->look & 0x80 && g->timer < 32)     // turning over
				yaw += (float)(32 - g->timer) * 180 / 32;
			if (gim_loading())
				gim_copies("killer_rot_houdai", m, NULL, at, 0, 0, 0);
			else
				act3d_actor("killer_rot_houdai", m, NULL, x, y + g->hh - (float)k * 16 * U, 1, yaw, 0, 0, false);
		}
		if (gim_loading())
			act3d_prop_preload(A3_BULLET);
		return true;
	case L_CANNON_LIFT: {
		static float body[20][2];
		int n = 0;
		for (float d = 0; d < g->gone_by && n < 20; d += 16, n++) {
			body[n][0] = x;
			body[n][1] = y + g->hh - d * U;
		}
		at[0][1] = y - g->hh + 24 * U;
		if (gim_loading())
			act3d_prop_preload(A3_BULLET);
		gim_copies("killer_houdai", "killer_houdai_c", NULL, body, n, 0, 0);
		return gim_copies("killer_houdai", "killer_houdai_b", NULL, at, 1, 0, 0);
	}
	case L_BIG_CANNON:
		if (gim_loading()) {
			gim_copies("killer_mag", "killer_mag", NULL, at, 0, 0, 0);
			return gim_copies("killer_mag_houdai", "killer_mag_houdai", NULL, at, 0, 0, 0);
		}
		return act3d_actor("killer_mag_houdai", "killer_mag_houdai", g->look ? "shot" : NULL, x, y + g->hh, 1, 0, 0,
		                   (float)(55 - g->look), true);
	case L_SHIP_CANNON: {
		float up = g->look ? 1 : -1, a = g->look ? PI + g->phase * TURN : -g->phase * TURN;
		at[1][0] = x;
		at[1][1] = y + up * 14 * U;
		if (gim_loading())
			gim_copies("houdai_ball", "houdai_ball", NULL, at, 0, 0, 0);
		gim_copies("houdai_slope", "houdai_slope", NULL, at, 1, g->look ? PI : 0, 0);
		return gim_copies("houdai_rot", "houdai_rot", NULL, at + 1, 1, a, 0);
	}
	case L_KING:
		return gim_loading() ? gim_copies("killer_king", "killer_king", NULL, at, 0, 0, 0) : true;
	case L_CLAM: {
		static const char *const A[4] = { "close", "close_signal", "close", "open" };
		if (g->look && !gim_loading() && g->state != 2)
			act3d_prop(A3_COIN, x, y - 6, false, (int)frame);
		if (gim_loading())
			return gim_copies("shell_fish", "shell_fish", "close", at, 0, 0, 0);
		return act3d_actor("shell_fish", "shell_fish", A[g->state], x, y, 1, 0, 0, g->phase, true);
	}
	case L_GHOSTS: {                     // blocks of the ghost house, a tile a piece
		static float cell[3][3][60][2];
		int n[3][3] = { { 0 } }, w = (int)(g->hw / 12 + .5f), h = (int)(g->hh / 12 + .5f);
		for (int r = 0; r < h; r++)
			for (int c = 0; c < w; c++) {
				int a = r == 0 ? 0 : r == h - 1 ? 2 : 1, b = c == 0 ? 0 : c == w - 1 ? 2 : 1;
				float cx = x - g->hw + 12 + 24 * (float)c, cy = y - g->hh + 12 + 24 * (float)r;
				if (cx < -20 || cx > view_w() + 20 || cy < -20 || cy > view_h() + 20 || n[a][b] >= 60)
					continue;
				cell[a][b][n[a][b]][0] = cx;
				cell[a][b][n[a][b]++][1] = cy;
			}
		static const char *const M[3][3] = {
			{ "lift_obake_chikei_L1", "lift_obake_chikei_M1", "lift_obake_chikei_R1" },
			{ "lift_obake_chikei_L2", "lift_obake_chikei_M2", "lift_obake_chikei_R2" },
			{ "lift_obake_chikei_L3", "lift_obake_chikei_M3", "lift_obake_chikei_R3" },
		};
		bool ok = true;
		for (int a = 0; a < 3; a++)
			for (int b = 0; b < 3; b++)
				if (n[a][b] || gim_loading())
					ok &= gim_copies("lift_obake_chikei", M[a][b], NULL, cell[a][b], n[a][b], 0, 0);
		return ok;
	}
	case L_GLOW: return gim_copies("block_light", "block_light", NULL, at, 1, 0, 0);
	default:
		return true;
	}
}

void lift_draw_back(const Gimmicks *s, float cam_x, float cam_y, u32 frame)
{
	bool snow = false;
	for (int i = 0; i < s->n; i++) {
		const Gim *g = &s->g[i];
		if (!scenery(g->type))
			continue;
		snow |= g->type == L_SNOW;
		float x = g->ox - cam_x + 12, y = g->oy - cam_y;
		if (!gim_loading() && (x < -80 || x > view_w() + 80 || y < -280 || y > view_h() + 280))
			continue;
		float at[1][2] = { { x, y } };
		if (g->type == L_PALM) {
			at[0][1] = y - 80 * U;           // the model hangs from its crown
			gim_copies("obj_yashi", "obj_yashi", NULL, at, 1, 0, 0);
		} else if (g->type == L_WEED) {
			at[0][1] = y + 24;
			if (gim_loading())
				gim_copies("obj_sea_wakame", "obj_sea_wakame", "wait", at, 0, 0, 0);
			else
				act3d_actor("obj_sea_wakame", "obj_sea_wakame", "wait", x, y + 24, 1, 0, 0, (float)frame, false);
		} else if (g->type == L_TORCH) {
			at[0][1] = y + 24;
			gim_copies("obj_torch", "obj_torch", NULL, at, 1, 0, 0);
			if (gim_loading())
				gim_copies("center_fire", "center_fire", "center_fire", at, 0, 0, 0);
			else
				act3d_actor("center_fire", "center_fire", "center_fire", x, y - 8, 1, 0, 0, (float)frame, false);
		}
	}
	(void)snow;
}
