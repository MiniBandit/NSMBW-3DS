// NSMBW-3DS - course machinery, see gimmick.h.

#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <citro2d.h>
#include "gimmick.h"
#include "lifts.h"
#include "stereo.h"
#include "act3d.h"

#define U 1.5f                       // the game's units to our pixels
#define TURN (6.2831853f / 65536.0f) // its angles to radians

enum {                               // the game's sprite numbers
	G_FLAGON = 33, G_AND = 34, G_OR = 35, G_CHAIN = 37, G_WHERE = 38, G_RANDOM = 39,
	G_SWITCH = 40, G_BIG_SWITCH = 43,
	G_FALL = 50, G_SCROLL = 91, G_SWAY = 96, G_SPIN = 149, G_BLOCKS = 191,
	G_COIN = 253, G_QBLOCK = 255, G_BRICK = 256, G_SINK = 257,
	G_ROCK = 361, G_COLOUR = 362, G_CUBE = 366, G_SINK_WOOD = 396,
	G_ICE = 280, G_RAFT = 275,
	G_WATER = 205, G_MUSHROOM = 231, G_MUSH_TIME = 313, G_HAMMER = 455, G_WHEEL = 457, G_FENCE = 458,
	G_NET = 376, G_CRATE = 289, G_BOLT = 315, G_CUBES = 316, G_BOLT_LIFT = 469, G_BOLT_WIRE = 470,
	G_LINE_CUBE = 367, G_LINE_LIFT = 106, G_SNAKE = 166, G_ICE_BLOCK = 385,
	G_KAMEK = 383, G_JR_A = 211, G_JR_B = 405, G_JR_C = 406,   // bosses that bring the floor along
	G_PIPE_UP = 377, G_PIPE_DOWN = 378, G_ZOOM_UP = 339, G_ZOOM_DOWN = 353,
	G_TRAMP = 78, G_TILT_LIFT = 333, G_HIDDEN = 221,
	G_LAVA_JET = 268, G_SAND_JET = 229,
	G_PIECE = 1000,                      // a piece of it (not one of the game's numbers)
	G_SPIKES = 462, G_LAVA_LIFT = 466, G_GATE = 467, G_POT = 471,
};

static int nyb(const u8 *set, int n)    // nybbles as Reggie counts them, 5 to 12 here
{
	u8 b = set[(n - 1) / 2];
	return n & 1 ? b >> 4 : b & 15;
}

static bool is_logic(int t)
{
	return (t >= G_FLAGON && t <= G_OR) || (t >= G_CHAIN && t <= G_RANDOM);
}

static bool is_slider(int t)
{
	return t == G_SPIKES || t == G_LAVA_LIFT || t == G_GATE || t == G_POT;
}

static bool is_turned(int t)            // hangs from a turning point
{
	return t == G_COIN || t == G_QBLOCK || t == G_BRICK || t == G_ROCK || t == G_COLOUR ||
	       t == G_CUBE || t == G_HAMMER || t == G_WHEEL || t == G_FENCE || lift_turns(t);
}

static bool on_bolt(int t)              // goes as far as a bolt of its number is turned
{
	return t == G_CUBES || t == G_BOLT_LIFT || t == G_BOLT_WIRE;
}

static bool on_rail(int t) { return t == 297 || t == 475 || t == G_LINE_CUBE || t == G_LINE_LIFT || t == G_TILT_LIFT; }
static bool is_pipe(int t) { return t == G_PIPE_UP || t == G_PIPE_DOWN || t == G_ZOOM_UP || t == G_ZOOM_DOWN; }
static bool is_jet(int t) { return t == G_LAVA_JET || t == G_SAND_JET; }
static bool pipe_hangs(int t) { return t == G_PIPE_DOWN || t == G_ZOOM_DOWN; }
static bool is_sinker(int t) { return t == G_FALL || t == G_SINK || t == G_SINK_WOOD; }

bool gimmick_handles(int t)
{
	return lift_handles(t) || is_logic(t) || is_slider(t) || is_turned(t) || is_sinker(t) || t == G_SWITCH ||
	       on_rail(t) || t == G_SNAKE || t == G_ICE_BLOCK || is_pipe(t) || is_jet(t) || t == G_TRAMP || t == G_HIDDEN || t == G_NET || t == G_CRATE || t == G_BOLT || on_bolt(t) ||
	       t == G_BIG_SWITCH || t == G_ICE || t == G_RAFT ||
	       t == G_WATER || t == G_MUSHROOM || t == G_MUSH_TIME || t == G_SCROLL || t == G_SWAY || t == G_SPIN || t == G_BLOCKS;
}

// ------------------------------------------------------------ events

bool gimmick_event(const Gimmicks *s, int ev)
{
	return ev >= 1 && ev <= 64 && (s->events >> (ev - 1) & 1);
}

void gimmick_set_event(Gimmicks *s, int ev, bool on)
{
	if (ev < 1 || ev > 64)
		return;
	u64 bit = 1ull << (ev - 1);
	s->events = on ? s->events | bit : s->events & ~bit;
}

// The game's setter: at once, or for a while, or after a while (delay counts 10
// frames each).
static void set_event(Gimmicks *s, int ev, int delay, bool on, bool delayed)
{
	if (delay == 0) {
		gimmick_set_event(s, ev, on);
		return;
	}
	gimmick_set_event(s, ev, delayed ? !on : on);
	for (int i = 0; i < MAX_DELAYS; i++)
		if (s->later[i].frames <= 0) {
			s->later[i].frames = delay * 10;
			s->later[i].ev = (u8)ev;
			s->later[i].on = delayed ? on : !on;
			return;
		}
}

static bool can_be_set(const Level *lv, int ev)      // does anything here set it?
{
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *p = &lv->spr[i];
		if ((is_logic(p->type) && (p->settings[1] == ev || p->settings[0] == ev)) ||
		    ((p->type == G_SWITCH || p->type == G_BIG_SWITCH || p->type == 41 || p->type == G_LINE_CUBE) && p->settings[1] == ev))
			return true;
	}
	return false;
}

static void logic_step(Gimmicks *s, const Player *p, float cam_x, float cam_y)
{
	for (int i = 0; i < MAX_DELAYS; i++)
		if (s->later[i].frames > 0 && --s->later[i].frames == 0)
			gimmick_set_event(s, s->later[i].ev, s->later[i].on);
	for (int i = 0; i < s->nlogic; i++) {
		const u8 *q = s->logic[i].set;
		int type = s->logic[i].type;
		if (s->logic[i].done)
			continue;
		bool now;
		if (type == G_FLAGON) {
			float x = s->logic[i].x - (cam_x - (WII_W - view_w()) / 2), y = s->logic[i].y - (cam_y - (WII_H - view_h()) / 2);
			if (!(q[5] & 1) && x > 0 && x < WII_W && y > 0 && y < WII_H) {
				bool on = nyb(q, 11) & 1;
				gimmick_set_event(s, q[0], on);
				set_event(s, q[1], q[2], on, false);
				s->logic[i].done = true;
			}
			continue;
		}
		if (type == G_CHAIN) {
			now = gimmick_event(s, q[0]) != (nyb(q, 8) != 0);
			if (now && !s->logic[i].was)
				set_event(s, q[1], q[2], true, nyb(q, 7) == 0);
			s->logic[i].was = now;
			continue;
		}
		if (type == G_RANDOM) {
			now = gimmick_event(s, q[1]);
			if (now && !s->logic[i].was) {
				static const u8 from[4] = { 0, 2, 3, 4 };
				s->rnd = s->rnd * 1103515245u + 12345u;
				gimmick_set_event(s, q[from[s->rnd >> 16 & 3]], true);
			}
			s->logic[i].was = now;
			continue;
		}
		if (type == G_WHERE) {
			const LvLoc *l = level_loc(s->lv, q[2]);
			now = l && !p->dead && p->x > l->x && p->x < l->x + l->w && p->y > l->y && p->y - p->height < l->y + l->h;
		} else {
			static const u8 in[4] = { 0, 2, 3, 4 };
			int used = 0, on = 0;
			for (int k = 0; k < 4; k++)
				if (q[in[k]]) {
					used++;
					on += gimmick_event(s, q[in[k]]);
				}
			now = type == G_AND ? used && on == used : on > 0;
		}
		int mode = nyb(q, 11);             // once, each time, both ways
		bool out = !(q[5] & 1);
		if (now && !s->logic[i].was) {
			gimmick_set_event(s, q[1], out);
			if (mode == 0)
				s->logic[i].done = true;
		} else if (!now && s->logic[i].was && mode == 2) {
			gimmick_set_event(s, q[1], !out);
		}
		s->logic[i].was = now;
	}
}

// ------------------------------------------------------------ set-up

static const float ROCK_SIZE[3][2] = { { 192, 160 }, { 256, 160 }, { 336, 96 } };
static const float SPIKE_SIZE[5][2] = { { 288, 448 }, { 288, 256 }, { 288, 656 }, { 288, 752 }, { 384, 496 } };

static void place(Gim *g, float w, float h, bool from_corner)   // size in units
{
	g->hw = w * U / 2;
	g->hh = h * U / 2;
	if (from_corner) {
		g->ox += g->hw;
		g->oy += g->hh;
	}
}

static void pipe_size(Gim *g)           // grows from (ox, oy), its foot
{
	g->hh = (g->gone_by + 16) / 2 * U;
	g->x = g->ox;
	g->y = g->oy + (pipe_hangs(g->type) ? g->hh : -g->hh);
}

// Bursts of lava (0x809d1e60) and sand (0x808c4920). gone_by is how far the model is
// stretched, speed what that changes by, phase the speed it is heading for, ctrl how many
// swings are left. The height is the model's own mark for its top.
enum { JET_REST, JET_BEGIN, JET_SIMMER, JET_RISE, JET_TOP, JET_SINK };
#define LAVA_TOP 108.44f                  // units, unstretched
#define SAND_TOP 168.2f

static float jet_height(const Gim *g) { return g->gone_by * (g->type == G_LAVA_JET ? LAVA_TOP : SAND_TOP) * U; }

static float jet_full(const Gim *g)
{
	static const float LAVA[8] = { 1.35f, 1.215f, 1.08f, 0.945f, 0.81f, 0.675f, 0.0675f, 0.675f };
	return g->type == G_LAVA_JET ? LAVA[nyb(g->set, 9) & 7] : 0.95f;
}

static void jet_go(Gim *g, int state)
{
	bool lava = g->type == G_LAVA_JET;
	int n = nyb(g->set, state == JET_SIMMER ? 10 : 11) & 7;
	g->state = (u8)state;
	g->timer = 0;
	g->ctrl = n ? n : 3;
	switch (state) {
	case JET_REST: g->timer = 150; g->gone_by = g->speed = g->phase = 0; break;
	case JET_BEGIN: g->speed = g->phase = lava ? 0.0075f : 0.017f; g->gone_by = 0; break;
	case JET_RISE: g->speed = 0.4f * 0.017f; g->phase = 0.017f; break;
	case JET_TOP: g->phase = 0; g->timer = 120; break;
	case JET_SINK: g->speed = 0; g->phase = -0.08f; break;
	default: g->phase = 0; break;
	}
}

// Swings through the height it hovers at. True when it turns at the top.
static bool jet_hover(Gim *g, float at, float swing, float acc)
{
	float was = g->gone_by, v = g->speed;
	bool top = false;
	g->speed = v < g->phase ? fminf(v + acc, g->phase) : fmaxf(v - acc, g->phase);
	g->gone_by += g->speed;
	if (g->speed == 0) {
		top = v > 0;
		if (v != 0)
			g->phase = v > 0 ? -swing : swing;
	}
	if ((was < at && g->gone_by >= at) || (was > at && g->gone_by <= at))
		g->phase = 0;
	return top;
}

static void jet_step(Gim *g)
{
	bool lava = g->type == G_LAVA_JET;
	float full = jet_full(g);
	switch (g->state) {
	case JET_REST:
		if (--g->timer <= 0)
			jet_go(g, JET_BEGIN);
		break;
	case JET_BEGIN:
		if (!lava && g->gone_by >= 0.8f * full)
			g->phase = 0.25f * 0.017f;
		g->speed = g->speed < g->phase ? fminf(g->speed + 0.0008f, g->phase) : fmaxf(g->speed - 0.0008f, g->phase);
		g->gone_by += g->speed;
		if (g->gone_by >= (lava ? 0.18f : full)) {
			g->gone_by = lava ? 0.18f : full;
			jet_go(g, lava ? JET_SIMMER : JET_TOP);
		}
		break;
	case JET_SIMMER: {
		float v = g->speed;
		jet_hover(g, 0.18f, 0.0075f, 0.0002f);
		if (g->speed == 0 && v < 0 && --g->ctrl <= 0)
			jet_go(g, JET_RISE);
		break;
	}
	case JET_RISE:
		g->speed = g->speed < g->phase ? fminf(g->speed + 0.0003f, g->phase) : fmaxf(g->speed - 0.0003f, g->phase);
		g->gone_by += g->speed;
		if (g->gone_by >= full - 0.28f)
			g->phase = 0.6f * 0.017f;
		if (g->gone_by >= full) {
			g->gone_by = full;
			jet_go(g, JET_TOP);
		}
		break;
	case JET_TOP:
		if (lava) {
			if (jet_hover(g, full, 0.6f * 0.017f, 0.0003f) && --g->ctrl <= 0)
				jet_go(g, JET_SINK);
		} else {
			bool top = jet_hover(g, full, 0.017f, 0.00015f);
			if (g->timer > 0)
				g->timer--;
			else if (top)
				jet_go(g, JET_SINK);
		}
		break;
	case JET_SINK:
		if (lava) {
			g->speed = fmaxf(g->speed - 0.0006f, g->phase);
			g->gone_by += g->speed;
			if (g->gone_by <= 0)
				jet_go(g, JET_REST);
		} else if (++g->timer >= 100) {      // the model's own animation of it falling apart
			jet_go(g, JET_REST);
		}
		break;
	}
	// sand carries him: what he stands on is 6 below its top
	float h = jet_height(g) - 6 * U;
	bool solid = !lava && h > 0 && (g->state != JET_SINK || g->timer < 20);
	g->hw = solid ? 32 * U : 0;
	g->hh = solid ? 2 : 0;
	g->x = g->ox;
	g->y = g->oy - (solid ? h - 2 : 0);
}

static void set_up(Gimmicks *s, Gim *g)
{
	const u8 *q = g->set;
	int k;
	if (lift_handles(g->type)) {
		lift_set_up(s, g);
		return;
	}
	switch (g->type) {
	case G_COIN: case G_SWAY: case G_SPIN: case G_WHEEL: case G_FENCE:
		g->ox += 12;
		g->oy += 12;
		break;
	case G_HAMMER:                       // the pivot is near its top
		g->ox += 12;
		g->oy += 12;
		g->hw = 32 * U;
		g->hh = 88 * U;
		break;
	case G_ICE_BLOCK:                    // 16 to 40 units wide and high
		place(g, 16 + (float)(q[5] & 3) * 8, 16 + (float)(q[5] >> 4 & 3) * 8, true);
		break;
	case G_QBLOCK: case G_BRICK:
		place(g, 16, 16, true);
		break;
	case G_ROCK:
		k = nyb(q, 10) & 3;
		g->look = (u8)(k > 2 ? 2 : k);
		place(g, ROCK_SIZE[g->look][0], ROCK_SIZE[g->look][1], true);
		break;
	case G_CUBE:
		g->look = nyb(q, 10) & 1;
		place(g, g->look ? 240 : 80, g->look ? 240 : 80, true);
		break;
	case G_COLOUR:
		g->look = nyb(q, 7) & 3;
		place(g, (float)(nyb(q, 9) + 3) * 16, (float)(nyb(q, 10) + 3) * 16, true);
		break;
	case G_FALL: {
		int n = nyb(q, 12) + 1;
		g->look = nyb(q, 7);
		if (nyb(q, 11) == 0) {            // hangs from its middle
			place(g, (float)n * 16, 16, false);
			g->ox += n & 1 ? 12 : 24;
			g->oy += 12;
		} else {
			place(g, (float)n * 16, 16, true);
		}
		break;
	}
	case G_SINK:
		k = q[5] & 3;
		g->look = (u8)(k > 2 ? 2 : k);
		place(g, k == 0 ? 64 : k == 1 ? 96 : 192, 144, true);
		break;
	case G_SINK_WOOD:
		k = nyb(q, 12);
		place(g, (float)(k < 2 ? 2 : k) * 16, 16, true);
		break;
	case G_SPIKES:
		k = nyb(q, 12);
		g->look = (u8)(k > 9 ? 9 : k);
		place(g, SPIKE_SIZE[g->look / 2][0], SPIKE_SIZE[g->look / 2][1], true);
		break;
	case G_NET:                          // to and fro past where it starts
		g->look = nyb(q, 9) & 3;
		g->state = nyb(q, 10) & 1;       // 1: down or left first
		break;
	case G_PIPE_UP: case G_PIPE_DOWN:    // 0x80045590; the moving ones 0x80063f80
	case G_ZOOM_UP: case G_ZOOM_DOWN:
		k = g->type == G_PIPE_UP || g->type == G_PIPE_DOWN;
		g->look = nyb(q, k ? 11 : 8) & 3;              // its colour
		g->gone_by = (float)(nyb(q, 12) + 1) * 16;     // how long without its mouth, units
		g->hw = 16 * U;
		g->ox += 24;
		g->oy += pipe_hangs(g->type) ? 0 : 24;
		pipe_size(g);
		break;
	case G_TRAMP:                        // 0x80c6ff20: 64 or 128 units wide
		g->look = nyb(q, 9) & 1;
		place(g, g->look ? 128 : 64, 16, true);
		break;
	case G_LAVA_JET: case G_SAND_JET:    // (+8, -16 units; the lava another 8 up)
		g->ox += 8 * U;
		g->oy += (g->type == G_LAVA_JET ? 8 : 16) * U;
		if (g->type == G_LAVA_JET && (nyb(q, 12) & 1)) {
			g->gone_by = 0.1631f;            // some have begun already
			jet_go(g, JET_RISE);
		} else {
			jet_go(g, JET_REST);
			g->timer = 60;
		}
		break;
	case G_HIDDEN:                       // not there until he hits it from below
		g->ox += 12;
		g->oy += 12;
		break;
	case G_TILT_LIFT:
		g->hw = 36 * U;
		g->hh = 8 * U;
		g->ox += 32 * U;
		g->oy += 8 * U;
		break;
	case G_CRATE:
		g->look = nyb(q, 11) & 3;
		place(g, g->look & 2 ? 64 : 32, g->look & 1 ? 64 : 32, true);
		break;
	case G_BOLT:
		place(g, 32, 16, true);
		break;
	case G_CUBES:
		place(g, (float)(nyb(q, 12) + 2) * 16, (float)(nyb(q, 11) + 2) * 16, true);
		break;
	case G_BOLT_LIFT:
		place(g, (float)(nyb(q, 12) + 2) * 16, 16, true);
		break;
	case G_BOLT_WIRE:
		g->ox += 8 * U;
		g->oy -= 112 * U;
		break;
	case G_LINE_CUBE:                    // a block of mushroom, 128 units a side
		place(g, 128, 128, true);
		break;
	case G_LINE_LIFT:                    // hangs on its rail by the middle
		k = nyb(q, 12);
		g->look = (u8)(k ? k : 4);
		g->hw = (float)(g->look * 16 + 8) / 2 * U;
		g->hh = 8 * U;
		g->ox += 32 * U;
		g->oy += 16 * U;
		break;
	case G_LAVA_LIFT: place(g, 144, 48, true); break;
	case G_GATE:      place(g, 48, 32, true); break;
	case G_ICE:       place(g, 64, 64, true); break;
	case G_POT:       place(g, 32, 48, true); break;
	case G_WATER:                        // a ball, a wide one, a tall one
		k = nyb(q, 9) & 3;
		g->look = (u8)(k == 3 ? 0 : k);
		g->w = nyb(q, 11) * 16.0f * U;   // how far it drifts to either side
		g->state = nyb(q, 10) == 1;      // on its way back
		g->ox += 12;
		g->oy += 12;
		break;
	case G_MUSHROOM:                     // rocks about the middle of its stem
		g->hw = (float)((q[4] >> 4) + 1) * 8 * U;
		g->hh = 8 * U;
		g->ox += 12;
		g->oy += 12;
		break;
	case G_RAFT:                         // its boards are 12 units above its middle
		g->hw = 192 * U;
		g->hh = 12 * U;
		g->ox += 192 * U;
		g->oy += 6 * U;
		g->state = nyb(q, 10) & 1;       // 1: waits for someone to step on
		break;
	case G_SWITCH:
	case G_BIG_SWITCH:
		g->look = g->type == G_BIG_SWITCH;
		g->state = 0;
		g->ox += 12;
		g->oy += 12;
		break;
	}
	g->x = g->ox;
	g->y = g->oy;
	if (is_pipe(g->type))
		pipe_size(g);
	if (is_slider(g->type))
		g->timer = (nyb(q, 7) + 1) * 16;
	if (g->type == G_SPIN)
		g->phase = g->gone_by = (nyb(q, 9) & 1 ? -1.0f : 1.0f) * (float)nyb(q, 5) * 4096.0f;
}

Gim *gim_add(Gimmicks *s, int type, const u8 *set, float x, float y)
{
	if (s->n >= MAX_GIMS)
		return NULL;
	Gim *g = &s->g[s->n++];
	memset(g, 0, sizeof *g);
	g->type = (u16)type;
	memcpy(g->set, set, 6);
	g->ctrl = g->rider = -1;
	g->x = g->ox = x;
	g->y = g->oy = y;
	return g;
}

// What the bosses' rooms stand on is not in the map: Bowser Jr. lays a row of boards
// (0x80da0820, 0x808b5ec0), Kamek 29 blocks (table at 0x80a35e70). look: which model.
static const char *const PIECE[5][2] = {
	{ "boss_koopaJr_down_asiba", "boss_koopaJr_down_asiba" }, { "boss_koopaJr_move_asiba", "boss_koopaJr_move_asiba" },
	{ "boss_kameck_block", "boss_kameck_block_S" }, { "boss_kameck_block", "boss_kameck_block_M" },
	{ "boss_kameck_block", "boss_kameck_block_L" },
};

static void lay(Gimmicks *s, float x, float y, float w, float h, int look)   // corner, size in pixels
{
	if (s->n >= MAX_GIMS)
		return;
	Gim *g = &s->g[s->n++];
	g->type = G_PIECE;
	g->ctrl = g->rider = -1;
	g->look = (u8)look;
	g->hw = w / 2;
	g->hh = h / 2;
	g->x = g->ox = x + g->hw;
	g->y = g->oy = y + g->hh;
}

static const signed char KAMEK_ROOM[29][5] = {    // tiles from the room's corner, size, kind
	{ 0, 14, 6, 2, 2 }, { 6, 14, 2, 1, 0 }, { 10, 14, 6, 2, 2 }, { 8, 14, 2, 1, 0 }, { 20, 14, 4, 2, 1 }, { 18, 14, 2, 1, 0 },
	{ 24, 14, 6, 2, 2 }, { 30, 14, 2, 1, 0 }, { 34, 14, 4, 2, 1 }, { 38, 14, 2, 1, 0 }, { 40, 14, 2, 1, 0 }, { 42, 14, 6, 2, 2 },
	{ 1, 5, 4, 2, 1 }, { 4, 11, 2, 1, 0 }, { 7, 8, 2, 1, 0 }, { 9, 5, 6, 2, 2 }, { 13, 10, 2, 1, 0 }, { 19, 11, 2, 1, 0 },
	{ 20, 5, 2, 1, 0 }, { 21, 8, 4, 2, 1 }, { 26, 5, 2, 1, 0 }, { 28, 4, 2, 1, 0 }, { 27, 10, 2, 1, 0 }, { 29, 8, 4, 2, 1 },
	{ 33, 5, 4, 2, 1 }, { 37, 11, 2, 1, 0 }, { 39, 8, 4, 2, 1 }, { 41, 4, 6, 2, 2 }, { 47, 5, 2, 1, 0 },
};

static bool boss_floor(Gimmicks *s, const LvSprite *p)
{
	if (p->type == G_KAMEK) {
		for (int i = 0; i < 29; i++) {
			const signed char *k = KAMEK_ROOM[i];
			lay(s, p->x + k[0] * 24.0f, p->y + k[1] * 24.0f, k[2] * 24.0f, k[3] * 24.0f, 2 + k[4]);
		}
		return true;
	}
	if (p->type != G_JR_A && p->type != G_JR_B && p->type != G_JR_C)
		return false;
	// the middle of the room: 120 units to his left, in the last fight where he is
	float mid = p->x + 12.0f - (p->type == G_JR_C ? 0 : 180.0f), foot = p->y + 24.0f;
	int n = p->type == G_JR_C ? 14 : 7;
	float w = 672.0f / (float)n, top = p->type == G_JR_C ? foot + 132.0f : foot;
	for (int i = 0; i < n; i++)
		lay(s, mid - 336.0f + (float)i * w, top, w, 24, p->type == G_JR_C);
	return true;
}

static void snake_init(Gimmicks *s, const LvSprite *p)
{
	static const float SPEED[4] = { .5f, 1, 1.4f, 1 };
	const LvPath *path = level_path(s->lv, nyb(p->settings, 11));
	if (s->nsnake >= 2 || !path || path->count < 2)
		return;
	Snake *k = &s->snake[s->nsnake++];
	k->path = path;
	k->n = nyb(p->settings, 12) + 2;
	k->how = nyb(p->settings, 5) & 3;
	k->speed = SPEED[nyb(p->settings, 10) & 3] * U;
	k->ice = nyb(p->settings, 7) & 1;
	k->hx = path->node[0].x + 12.0f + (float)(k->n * 24);   // its tail is where the path begins
	k->hy = path->node[0].y + 12.0f;
	for (int i = 0; i < k->n; i++) {
		k->at[i][0] = k->hx - (float)(i * 24);
		k->at[i][1] = k->hy;
	}
	k->tx = k->hx - (float)(k->n * 24);
	k->ty = k->hy;
}

void gimmick_init(Gimmicks *s, Level *lv)
{
	memset(s, 0, sizeof *s);
	s->lv = lv;
	s->rnd = 20091112;
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *p = &lv->spr[i];
		if (is_logic(p->type) && s->nlogic < MAX_LOGIC) {
			int k = s->nlogic++;
			s->logic[k].type = p->type;
			memcpy(s->logic[k].set, p->settings, 6);
			s->logic[k].x = p->x + 12.0f;
			s->logic[k].y = p->y + 12.0f;
			continue;
		}
		if (boss_floor(s, p))
			continue;
		if (is_logic(p->type) || !gimmick_handles(p->type) || s->n >= MAX_GIMS)
			continue;
		if (p->type == G_SNAKE) {
			snake_init(s, p);
			continue;
		}
		if (p->type == G_SCROLL) {
			const LvPath *path = level_path(lv, nyb(p->settings, 12));
			if (path && path->count > 1 && s->nscroll < MAX_SCROLLS) {
				int k = s->nscroll++, how = nyb(p->settings, 7);
				s->scrolls[k].path = path;
				s->scrolls[k].state = 1;
				s->scrolls[k].x = path->node[0].x;
				s->scrolls[k].y = path->node[0].y;
				s->scrolls[k].start_ev = how == 0 && can_be_set(lv, p->settings[1]) ? p->settings[1] : 0;
				s->scrolls[k].end_ev = how == 1 ? p->settings[0] : 0;
				s->scrolls[k].free_y = nyb(p->settings, 8) != 4;
				s->scrolls[k].w = WII_W;
				s->scrolls[k].h = WII_H;
				for (int z = 0; z < lv->nzone; z++)    // the path is the way of the view's top left corner
					if (lv->zone[z].id == p->zone) {
						s->scrolls[k].h = (float)level_view(lv, z);
						s->scrolls[k].w = s->scrolls[k].h * 16.0f / 9.0f;
					}
			}
			continue;
		}
		Gim *g = &s->g[s->n++];
		g->type = p->type;
		memcpy(g->set, p->settings, 6);
		g->ctrl = -1;
		g->rider = on_rail(p->type) && s->nrail < MAX_RAILS ? s->nrail++ : -1;
		g->ox = p->x;
		g->oy = p->y;
		if (g->type == G_SWITCH && (p->settings[5] & 1))
			g->ang = 3.14159265f;            // on the ceiling
		set_up(s, g);
		if (g->rider >= 0 && !lift_handles(g->type)) {
			static const float LIFT[8] = { 1, 1.5f, 2, 3, .5f, .75f, 1, 1 };
			bool lift = g->type == G_LINE_LIFT;
			float v = (lift ? LIFT[nyb(g->set, 6) & 7] : (float)(nyb(g->set, 10) + 1) * 0.125f) * U;
			rail_start(&s->rail[g->rider], lv, g->ox, g->oy, v, lift && (nyb(g->set, 8) & 1));
			if (g->type == G_TILT_LIFT)
				s->rail[g->rider].speed = 0;
			s->rail[g->rider].stays = !lift && (nyb(g->set, 8) & 1);
		}
	}
	for (int i = 0; i < s->n; i++)
		for (int k = 0; is_turned(s->g[i].type) && k < s->n; k++)
			if ((s->g[k].type == G_SWAY || s->g[k].type == G_SPIN) && s->g[k].set[5] == s->g[i].set[5] &&
			    (s->g[i].type != 274 || s->g[i].set[5])) {
				s->g[i].ctrl = k;
				break;
			}
}

// ------------------------------------------------------------ moving

// 96 swings to and fro, 149 goes round. gone_by: the angle in 65536ths, the game's
// way round (anticlockwise).
static void turn_step(const Gimmicks *s, Gim *g)
{
	static const float speeds[8] = { 64, 128, 192, 256, 32, 512, 1024, 0 };
	const u8 *q = g->set;
	if (g->type == G_SWAY) {
		if (g->timer > 0) {
			g->timer--;
			return;
		}
		float before = g->phase, step = (float)nyb(q, 7) * 32.0f;
		g->phase = fmodf(before + step, 65536.0f);
		g->gone_by = (float)nyb(q, 5) * 2048.0f * sinf(g->phase * TURN);
		// it rests at the ends of the swing, or in the middle
		float at = before + (nyb(q, 9) & 1 ? 0.0f : 16384.0f);
		if (step > 0 && floorf(at / 32768.0f) != floorf((at + step) / 32768.0f))
			g->timer = nyb(q, 8) * 16;
		return;
	}
	float sign = nyb(q, 9) & 1 ? -1.0f : 1.0f, v = speeds[nyb(q, 7) & 7];
	bool on = gimmick_event(s, q[1]);
	if (nyb(q, 8) & 3) {
		g->gone_by = fmodf(g->gone_by + (on ? -sign : sign) * v, 65536.0f);
	} else {                             // a part turn when its event comes
		float want = g->phase + (on ? sign * (float)nyb(q, 6) * 4096.0f : 0.0f), d = want - g->gone_by;
		g->gone_by += fabsf(d) <= v ? d : d > 0 ? v : -v;
	}
}

// The sliding lifts: out, a wait, back, a wait; they gather speed over 8 units and
// lose it again the same way.
static void slide_step(Gim *g)
{
	static const float speeds[4] = { 0.25f, 0.5f, 1.0f, 2.0f };
	const u8 *q = g->set;
	float top = speeds[nyb(q, 10) & 3], acc = top * top / 16.0f, len = (float)nyb(q, 9) * 16.0f;
	int dir = g->type == G_POT ? 2 : g->type == G_LAVA_LIFT ? nyb(q, 6) & 3 : nyb(q, 6) & 1;
	if (len <= 0)
		return;
	if (g->state == 0 || g->state == 2) {
		if (--g->timer <= 0) {
			g->state++;
			g->speed = 0;
		}
	} else {
		float left = g->state == 1 ? len - g->gone_by : g->gone_by;
		g->speed = fminf(fminf(g->speed + acc, top), sqrtf(2 * acc * left) + acc);
		if (g->speed >= left) {
			g->gone_by = g->state == 1 ? len : 0;
			g->timer = (nyb(q, g->state == 1 ? 8 : 7) + 1) * 16;
			g->state = g->state == 1 ? 2 : 0;
		} else {
			g->gone_by += g->state == 1 ? g->speed : -g->speed;
		}
	}
	float d = g->gone_by * U;
	g->x = g->ox + (dir == 0 ? d : dir == 1 ? -d : 0);
	g->y = g->oy + (dir == 2 ? -d : dir == 3 ? d : 0);
}

#define stood_on gim_stood_on
bool gim_stood_on(const Gim *g, const Player *p)
{
	return !p->dead && p->on_ground && p->x + PLAYER_HALF_W > g->x - g->hw && p->x - PLAYER_HALF_W < g->x + g->hw &&
	       fabsf(p->y - (g->y - g->hh)) < 2.0f;
}

// 333: waits for a quarter turn's half to one side, then gathers speed along its rail
// until that ends (0x80959620, 0x809597f0). phase: how fast it gathers it.
static void tilt_lift_step(Gimmicks *s, Gim *g, const Player *p)
{
	RailRider *r = &s->rail[g->rider];
	if (g->state == 0) {
		if (!stood_on(g, p) || fabsf(s->tilt) < 0.7853982f)
			return;
		rail_start(r, s->lv, g->x, g->y, 0, s->tilt < 0);
		r->stays = true;
		g->phase = 0;
		if (r->state != RAIL_ON)
			return;
		g->state = 1;
	}
	g->phase = fminf(g->phase + 0.01f, 32);
	r->speed = fminf(r->speed + g->phase * U, 6 * U);
	rail_step(r, s->lv);
	g->x = r->x;
	g->y = r->y;
	if (r->state != RAIL_ON)
		g->state = 0;
}

// The same for something that turns.
static bool stood_on_turned(const Gim *g, const Player *p)
{
	if (p->dead || !p->on_ground)
		return false;
	float c = cosf(g->ang), sn = sinf(g->ang);
	for (int k = -1; k <= 1; k++) {
		float x = p->x + (float)k * PLAYER_HALF_W - g->x, y = p->y + 3 - g->y;
		if (fabsf(x * c + y * sn) < g->hw + 2 && fabsf(y * c - x * sn) < g->hh + 2)
			return true;
	}
	return false;
}

// 367: turns all the time; along its rail once someone is on it.
static void line_cube_step(Gimmicks *s, Gim *g, const Player *p)
{
	RailRider *r = &s->rail[g->rider];
	float way = nyb(g->set, 12) & 1 ? -1.0f : 1.0f;     // clockwise first
	g->ang = fmodf(g->ang + way * (float)(nyb(g->set, 9) + 1) * 64.0f * TURN + 6.2831853f, 6.2831853f);
	if (g->state == 0 && r->state == RAIL_FALL)
		rail_step(r, s->lv);                 // down on to its rail first
	else if (g->state == 0 && stood_on_turned(g, p)) {
		g->state = 1;
		gimmick_set_event(s, g->set[1], true);
	}
	if (g->state == 1)
		rail_step(r, s->lv);
	g->x = r->x;
	g->y = r->y;
}

static void sink_step(Gim *g, const Player *p, float floor_y)
{
	bool on = stood_on(g, p);
	if (g->type != G_FALL) {             // off once he stands on it (0x80042b40 to 0x80042e80)
		static const signed char WAY[4][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 } };
		const signed char *way = WAY[nyb(g->set, 7) & 3];
		float v = (float)(nyb(g->set, 8) + 1) * 0.125f * U;
		bool back = nyb(g->set, 10) & 1;     // this kind returns when he is gone
		if (on || (g->state && !back)) {
			g->state = 1;
			g->x += (float)way[0] * v;
			g->y += (float)way[1] * v;
			if (g->y > floor_y + 200)
				g->gone = true;
		} else if (back) {
			g->x += fmaxf(fminf(g->ox - g->x, 0.25f * U), -0.25f * U);
			g->y += fmaxf(fminf(g->oy - g->y, 0.25f * U), -0.25f * U);
		}
		return;
	}
	bool gently = nyb(g->set, 11) != 0;
	if (g->state == 0 && on) {
		g->state = 1;
		g->timer = 0;
	}
	if (g->state == 1) {                 // shakes, or just gives way
		if (gently || ++g->timer > 50) {
			g->state = 2;
			g->x = g->ox;
		} else {
			if (g->timer % 3 == 1)       // somewhere else every three frames
				g->x = g->ox + (float)(rand() % 31 - 15) * 0.1f;
		}
	} else if (g->state == 2) {
		g->speed = fminf(g->speed + (gently ? 0.02f : 0.125f), gently ? 0.7f : 4.0f);
		g->y += g->speed * U;
		if (g->y > floor_y + 100)
			g->gone = true;
	}
}

static int step6(const u8 *q)            // a speed in the last six bits, with its sign
{
	int v = q[5] & 63;
	return (v >= 32 ? v - 64 : v) * 64;
}

// A big mushroom on a stem: it rocks, and some grow and shrink as well. Those that
// share a number go by one clock.
// The spring under a mushroom's cap (0x800df890), kicked whenever who stands on it
// changes (0x809424f0, 0x808e3f80).
void nod_step(Nod *n, bool on, bool thick)
{
	if (on != n->on)
		n->push = thick ? 64 : 128;
	n->on = on;
	int push = n->push - n->at / 16, slow = thick ? 8 : 32;
	push = push > 0 ? push - 1 : push < 0 ? push + 1 : 0;
	if (push > -slow && push < slow) {           // nearly still: back to the middle
		n->at += n->at < 0 ? slow : -slow;
		if (n->at > -16 && n->at < 16)
			n->at = 0, push = 0;
	} else {
		n->at += push;
	}
	n->push = push;
}

float nod_dip(const Nod *n, bool thick)
{
	return (thick ? 37.0f : 18.0f) * U * sinf((float)n->at * TURN);
}

static void mushroom_step(const Gimmicks *s, Gim *g)
{
	const u8 *q = g->set;
	if (q[2] >> 4) {
		for (int i = 0; i < s->n; i++)
			if (s->g[i].type == G_MUSH_TIME && s->g[i].set[2] >> 4 == q[2] >> 4)
				g->phase = s->g[i].phase;
	} else {
		g->phase = fmodf(g->phase + (float)step6(q) + 65536.0f, 65536.0f);
	}
	float base = q[3] & 4 ? 88.0f : 56.0f, more = (float)(q[3] & 3) * 16.0f, foot, tall;
	if (q[3] & 0x20) {
		tall = base + more * 0.5f * (1.0f - cosf(2.0f * g->phase * TURN));
		foot = g->oy + base * U;
	} else {
		tall = base + more;
		foot = g->oy + tall * U;
	}
	g->ang = -(float)(q[4] & 7) * 2048.0f * sinf(g->phase * TURN) * TURN;
	g->w = tall * U;
	g->x = g->ox + tall * 0.5f * U * sinf(g->ang);
	g->y = foot - tall * 0.5f * U - tall * 0.5f * U * cosf(g->ang);
}

// A ball of water drifts to and fro, slower towards the ends.
static void water_step(Gim *g)
{
	float at = g->gone_by, most = g->w / U;
	if (most > 0) {
		float v = fminf((at > 0 ? most - at : at + most) / 16.0f + 0.125f, 0.5f);
		at += g->state ? -v : v;
		if (at > most) {
			at = most;
			g->state = 1;
		} else if (at < -most) {
			at = -most;
			g->state = 0;
		}
		g->gone_by = at;
	}
	bool across = nyb(g->set, 12) != 0;
	g->phase = fmodf(g->phase + 1024.0f, 65536.0f);
	g->x = g->ox + (across ? at * U : 0);
	g->y = g->oy - (across ? 0 : at * U);
}

static const float WATER_R[3][2] = { { 64, 64 }, { 80, 40 }, { 40, 80 } };

float gimmick_water(const Gimmicks *s, float x, float y)
{
	for (int i = 0; i < s->n; i++) {
		const Gim *g = &s->g[i];
		if (g->type != G_WATER)
			continue;
		float dx = (x - g->x) / (WATER_R[g->look][0] * U), ry = WATER_R[g->look][1] * U;
		if (fabsf(dx) >= 1)
			continue;
		float half = ry * sqrtf(1 - dx * dx);
		if (y > g->y - half - 16 && y < g->y + half)
			return g->y - half;
	}
	return -1;
}

// The raft of 5-4: off once someone is on it, still while it carries more than it can.
// 376: half a unit a frame, a rest and a shake at either end (AC_WIRE_MOVE).
static const u8 NET_SIZE[4][2] = { { 72, 64 }, { 72, 128 }, { 72, 224 }, { 194, 64 } };

static void net_step(Gimmicks *s, Gim *g)
{
	const u8 *q = g->set;
	bool side = nyb(q, 12) & 1;
	float far = (float)nyb(q, 11) * 16, dir = g->state ? -1.0f : 1.0f;
	if (far > 0 && g->timer > 0) {
		if (--g->timer == 0)
			g->state ^= 1;
	} else if (far > 0) {
		g->speed = fminf(g->speed + 0.25f, 0.5f);
		g->gone_by += dir * g->speed;
		if (g->gone_by * dir >= far) {
			g->gone_by = far * dir;
			g->speed = 0;
			g->timer = 34;
		}
	}
	float x = g->x, y = g->y, shake = g->timer > 30 ? (g->timer & 1 ? 1.0f : -1.0f) : 0;
	g->x = g->ox + (side ? g->gone_by + shake : 0) * U;
	g->y = g->oy - (side ? 0 : g->gone_by + shake) * U;
	if (s->nnets < MAX_NETS)
		s->nets[s->nnets++] = (NetBox){ g->x, g->y, NET_SIZE[g->look][0] * U / 2, NET_SIZE[g->look][1] * U / 2, g->x - x, g->y - y };
}

// 289: a crate falls until something holds it, the course or anything of ours.
static void crate_step(Gimmicks *s, Gim *g)
{
	const Level *lv = s->lv;
	CollMap cm = { .cells = lv->coll, .heights = lv->heights, .w = lv->w, .h = lv->h };
	bool iron = nyb(g->set, 10);
	float v = fminf(g->speed + (iron ? 0.375f : 0.1875f), 4.0f), foot = g->y + g->hh, best = -1, dx = 0;
	for (int k = -1; k <= 1; k++) {
		float y = coll_ground(&cm, g->x + (float)k * (g->hw - 4), foot, foot + v * U);
		if (y >= 0 && (best < 0 || y < best))
			best = y;
	}
	for (int i = 0; i < s->n; i++) {
		const Gim *o = &s->g[i];
		if (o == g || o->gone || o->hw <= 0 || fabsf(o->x - g->x) >= o->hw + g->hw - 1)
			continue;
		float top = o->y - o->hh;
		if (top >= foot - 6 && top <= foot + v * U && (best < 0 || top < best)) {
			best = top;
			dx = o->type == G_CRATE ? 0 : o->dx;
		}
	}
	g->speed = best >= 0 ? 0 : v;
	g->y = (best >= 0 ? best : foot + v * U) - g->hh;
	g->x += dx;
	if (g->y > (float)(lv->h * LV_TILE) + 100)
		g->gone = true;
}

// 315: up a unit a frame while someone turns on it, back down by a fifth of that.
static void bolt_step(Gim *g, const Player *p)
{
	float most = (float)nyb(g->set, 12) * 16;
	if (p->bolt_t > 0 && stood_on(g, p)) {
		if (g->gone_by < most)
			g->phase += 45.0f;
		g->gone_by = fminf(g->gone_by + 1.0f, most);
	} else {
		if (g->gone_by > 0)
			g->phase -= 4.5f;
		g->gone_by = fmaxf(g->gone_by - 0.2f, 0);
	}
}

static void bolted_step(const Gimmicks *s, Gim *g)
{
	static const float way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 } };
	int id = nyb(g->set, 5), dir = g->type == G_CUBES ? nyb(g->set, 6) & 3 : 3;
	for (int i = 0; i < s->n && (nyb(g->set, 10) & 1); i++)
		if (s->g[i].type == G_BOLT && nyb(s->g[i].set, 5) == id) {
			g->x = g->ox + way[dir][0] * s->g[i].gone_by * U;
			g->y = g->oy + way[dir][1] * s->g[i].gone_by * U;
			return;
		}
}

static void raft_step(Gim *g, const Player *p)
{
	static const float way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, -1 }, { 0, 1 } };
	const u8 *q = g->set;
	int riders = stood_on(g, p), most = nyb(q, 11), dir = nyb(q, 9) & 3;
	float v = nyb(q, 8) & 1 ? 1.0f : 0.5f;
	if (g->state == 1 && riders)
		g->state = 0;
	g->look = (u8)(riders > 5 ? 5 : riders);     // the number it shows
	if (g->state == 0 && riders <= most) {
		g->ox += way[dir][0] * v * U;
		g->oy += way[dir][1] * v * U;
	}
	g->phase = fmodf(g->phase - 256.0f + 65536.0f, 65536.0f);
	g->x = g->ox;
	g->y = g->oy - 2.0f * U * sinf(g->phase * TURN);
}

// Blocks an event brings (or takes away): they are map tiles.
static void blocks_step(Gimmicks *s, Gim *g, const Player *p)
{
	const u8 *q = g->set;
	bool on = gimmick_event(s, q[1]), vanish = nyb(q, 10) & 1;
	if (g->state && on == g->was_on)
		return;
	if (g->state && nyb(q, 7) && g->was_on)  // only ever once
		return;
	bool there = on != vanish;
	Level *lv = s->lv;
	int kind = nyb(q, 9), tx0 = (int)g->ox / LV_TILE, ty0 = (int)g->oy / LV_TILE;
	u16 cell = kind < 5 ? lv->event_cell[kind] : lv->event_cell[0];
	for (int ty = ty0; ty <= ty0 + nyb(q, 11); ty++)
		for (int tx = tx0; tx <= tx0 + nyb(q, 12); tx++) {
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			bool in = there && p->x + PLAYER_HALF_W > tx * LV_TILE && p->x - PLAYER_HALF_W < (tx + 1) * LV_TILE &&
			          p->y > ty * LV_TILE && p->y - p->height < (ty + 1) * LV_TILE;
			if (in)                          // never close on the player
				continue;
			lv->coll[ty * lv->w + tx] = !there ? C_EMPTY : kind == 1 ? C_BRICK : C_SOLID;
			lv->map[ty * lv->w + tx] = there ? cell : LV_EMPTY;
		}
	g->state = 1;
	g->was_on = on;
}

static void scroll_step(Gimmicks *s, const Player *p, float cam_x, float cam_y)
{
	if (s->scroll.state >= 2 && !p->dead &&
	    (p->x < s->scroll.x - 400 || p->x > s->scroll.x + s->scroll.w + 400 ||
	     p->y < s->scroll.y - 700 || p->y > s->scroll.y + s->scroll.h + 700))
		s->scroll.state = 0;                 // a pipe took him somewhere else
	for (int k = 0; k < s->nscroll && s->scroll.state != 2; k++) {
		// once its event is there and the view has come to where the path starts
		float x = s->scrolls[k].x, y = s->scrolls[k].y;
		if (s->scrolls[k].state != 1 || (s->scrolls[k].start_ev && !gimmick_event(s, s->scrolls[k].start_ev)))
			continue;
		if (cam_x + view_w() < x || cam_x > x + s->scrolls[k].w ||
		    (!s->scrolls[k].free_y && (cam_y + view_h() < y || cam_y > y + s->scrolls[k].h)))
			continue;
		s->scrolls[k].state = 3;             // each only once
		s->scroll = s->scrolls[k];
		s->scroll.state = 2;
		s->scroll.wait = s->scroll.path->node[0].wait;
	}
	if (s->scroll.state != 2)
		return;
	s->scroll.ease++;
	if (p->dead || s->scroll.wait > 0) {
		if (!p->dead)
			s->scroll.wait--;
		return;
	}
	const LvPath *path = s->scroll.path;
	const LvNode *a = &path->node[s->scroll.node];
	int next = s->scroll.node + 1;
	if (next >= path->count) {
		if (path->flags & 2) {
			next = 0;
		} else {
			s->scroll.state = 3;
			if (s->scroll.end_ev)
				gimmick_set_event(s, s->scroll.end_ev, true);
			return;
		}
	}
	const LvNode *b = &path->node[next];
	if (a->accel > 0)
		s->scroll.speed += fmaxf(-a->accel, fminf(a->accel, a->speed - s->scroll.speed));
	else
		s->scroll.speed = a->speed;
	float dx = b->x - s->scroll.x, dy = b->y - s->scroll.y, d = sqrtf(dx * dx + dy * dy);
	float v = s->scroll.speed > 0.05f ? s->scroll.speed : 0.05f;
	if (d <= v) {
		s->scroll.x = b->x;
		s->scroll.y = b->y;
		s->scroll.node = next;
		s->scroll.wait = b->wait;
	} else {
		s->scroll.x += dx / d * v;
		s->scroll.y += dy / d * v;
	}
}

// Which way from the head's tile to the next corner; false at the path's end.
static bool snake_turn(Snake *k)
{
	while (++k->node < 1000) {
		int i = k->node;
		if (i >= k->path->count)
			return false;
		float dx = k->path->node[i].x + 12.0f - k->hx, dy = k->path->node[i].y + 12.0f - k->hy;
		if (fabsf(dx) < 12 && fabsf(dy) < 12)
			continue;
		k->node--;                       // still on the way there
		bool across = fabsf(dx) >= fabsf(dy);
		k->dx = !across ? 0 : dx > 0 ? 1.0f : -1.0f;
		k->dy = across ? 0 : dy > 0 ? 1.0f : -1.0f;
		return true;
	}
	return false;
}

static void snake_tail(Snake *k)         // follows the last piece
{
	float dx = k->at[k->n - 1][0] - k->tx, dy = k->at[k->n - 1][1] - k->ty;
	k->tdx = dx > 1 ? 1.0f : dx < -1 ? -1.0f : 0;
	k->tdy = dy > 1 ? 1.0f : dy < -1 ? -1.0f : 0;
}

static bool on_box(const Player *p, float x, float y)
{
	return !p->dead && p->on_ground && fabsf(p->x - x) < 12 + PLAYER_HALF_W && fabsf(p->y - (y - 12)) < 2.5f;
}

static int snake_step(Snake *k, const Player *p, Mover *mv, int n, int max)
{
	float hx = k->hx, hy = k->hy, tx = k->tx, ty = k->ty;
	k->t++;
	if (k->state == 0) {
		bool on = on_box(p, k->hx, k->hy) || on_box(p, k->tx, k->ty);
		for (int i = 0; i < k->n; i++)
			on |= on_box(p, k->at[i][0], k->at[i][1]);
		if (on) {
			k->state = 1;
			k->t = 0;
			snake_turn(k);
			snake_tail(k);
		}
	} else if (k->state == 1) {
		float far = fminf((float)k->t * k->speed, 24);
		k->hx = k->at[0][0] + k->dx * far;
		k->hy = k->at[0][1] + k->dy * far;
		float bx = k->at[k->n - 1][0] - k->tdx * (24 - far), by = k->at[k->n - 1][1] - k->tdy * (24 - far);
		k->tx = bx;
		k->ty = by;
		if (far >= 24) {                 // a whole tile on
			memmove(k->at[1], k->at[0], sizeof k->at[0] * (size_t)(k->n - 1));
			k->at[0][0] = k->hx;
			k->at[0][1] = k->hy;
			snake_tail(k);
			k->t = 0;
			if (!snake_turn(k) && k->how != 1)
				k->state = k->how == 0 ? 2 : 3;
		}
	} else if (k->state == 3 && k->t >= 60) {
		k->state = 4;
		k->t = 0;
	} else if (k->state == 4) {
		k->hvy = fminf(k->hvy + .1875f * U, 4 * U);
		k->hy += k->hvy;
		for (int i = 0; i < k->n; i++)
			if (k->how == 3 || k->t > i * 8) {
				k->vy[i] = fminf(k->vy[i] + .1875f * U, 4 * U);
				k->at[i][1] += k->vy[i];
			}
		if (k->how == 3 || k->t > k->n * 8) {
			k->tvy = fminf(k->tvy + .1875f * U, 4 * U);
			k->ty += k->tvy;
		}
	}
	for (int i = -2; i < k->n && n < max; i++) {
		float x = i == -2 ? k->hx : i == -1 ? k->tx : k->at[i][0], y = i == -2 ? k->hy : i == -1 ? k->ty : k->at[i][1];
		if (fabsf(x - p->x) > 120 || fabsf(y - p->y) > 200)
			continue;
		mv[n++] = (Mover){ .solid = true, .x0 = x - 12, .x1 = x + 12, .top = y - 12, .bottom = y + 12,
		                   .dx = i == -2 ? k->hx - hx : i == -1 ? k->tx - tx : 0,
		                   .dy = i == -2 ? k->hy - hy : i == -1 ? k->ty - ty : k->state == 4 ? k->vy[i] : 0 };
	}
	return n;
}

int gimmick_move(Gimmicks *s, const Player *p, float cam_x, float cam_y, Mover *mv, int n, int max)
{
	s->nfire = 0;
	logic_step(s, p, cam_x, cam_y);
	scroll_step(s, p, cam_x, cam_y);
	for (int i = 0; i < s->n; i++)
		if (s->g[i].type == G_SWAY || s->g[i].type == G_SPIN)
			turn_step(s, &s->g[i]);
		else if (s->g[i].type == G_MUSH_TIME)
			s->g[i].phase = fmodf(s->g[i].phase + (float)step6(s->g[i].set) + 65536.0f, 65536.0f);
	for (int i = 0; i < s->nsnake; i++)
		n = snake_step(&s->snake[i], p, mv, n, max);
	s->nnets = 0;
	for (int i = 0; i < s->n; i++)       // bolts before what hangs on them
		if (s->g[i].type == G_BOLT)
			bolt_step(&s->g[i], p);
	for (int i = 0; i < s->n; i++) {
		Gim *g = &s->g[i];
		if (g->gone)
			continue;
		float px = g->x, py = g->y, pa = g->ang;
		if (g->type == G_BLOCKS) {
			blocks_step(s, g, p);
			continue;
		}
		if (is_turned(g->type)) {
			float a = 0, bx = g->ox, by = g->oy;
			if (g->ctrl >= 0) {              // the course's y goes up, ours down
				const Gim *c = &s->g[g->ctrl];
				a = -c->gone_by * TURN;
				float dx = g->ox - c->ox, dy = g->oy - c->oy;
				bx = c->ox + dx * cosf(a) - dy * sinf(a);
				by = c->oy + dx * sinf(a) + dy * cosf(a);
			}
			g->x = bx;
			g->y = by;
			if (g->ctrl >= 0 || !lift_turns(g->type))
				g->ang = a;
			if (lift_turns(g->type))
				lift_step(s, g, p, cam_x);
		} else if (lift_handles(g->type)) {
			lift_step(s, g, p, cam_x);
		} else if (is_slider(g->type)) {
			slide_step(g);
		} else if (is_sinker(g->type)) {
			sink_step(g, p, (float)(s->lv->h * LV_TILE));
		} else if (g->type == G_RAFT) {
			raft_step(g, p);
		} else if (g->type == G_MUSHROOM) {
			mushroom_step(s, g);
			nod_step(&g->nod, stood_on_turned(g, p), false);
		} else if (g->type == G_WATER) {
			water_step(g);
		} else if (g->type == G_NET) {
			net_step(s, g);
		} else if (g->type == G_LINE_CUBE) {
			if (g->rider >= 0)
				line_cube_step(s, g, p);
		} else if (g->type == G_LINE_LIFT) {
			if (g->rider >= 0) {
				RailRider *r = &s->rail[g->rider];
				if (g->state == 0 && (!(nyb(g->set, 7) & 1) || stood_on(g, p)))
					g->state = 1;            // some wait for someone to step on
				if (g->state == 1 && fabsf(g->x - cam_x - view_w() / 2) < 1200)
					rail_step(r, s->lv);
				g->x = r->x;
				g->y = r->y;
			}
		} else if (is_jet(g->type)) {
			jet_step(g);
		} else if (g->type == G_TILT_LIFT) {
			if (g->rider >= 0)
				tilt_lift_step(s, g, p);
		} else if (g->type == G_CRATE) {
			if (fabsf(g->x - p->x) < 900)
				crate_step(s, g);
		} else if (on_bolt(g->type)) {
			bolted_step(s, g);
		}
		g->dx = g->x - px;
		g->dy = g->y - py;
		if (g->type == G_ZOOM_UP || g->type == G_ZOOM_DOWN) {   // in and out without a rest
			float to = (float)(nyb(g->set, g->state ? 12 : 11) + 1) * 16, was = g->gone_by;
			float v = (float)(nyb(g->set, 10) + 1) * 0.5f, d = to - was;
			g->gone_by += fabsf(d) <= v ? d : d > 0 ? v : -v;
			if (g->gone_by == to)
				g->state ^= 1;
			pipe_size(g);
			g->dy = (g->gone_by - was) * (g->type == G_ZOOM_UP ? -U : U);   // of the mouth
		}
		g->dang = g->ang - pa;
		if (g->dang > 3.14159265f) g->dang -= 6.2831853f;
		if (g->dang < -3.14159265f) g->dang += 6.2831853f;
		if (lift_handles(g->type)) {
			n = lift_movers(s, i, p, mv, n, max);
			continue;
		}
		if (g->type == G_ICE_BLOCK && (fabsf(g->x - p->x) > 200 || fabsf(g->y - p->y) > 200))
			continue;                    // there are heaps of them
		if (g->hw <= 0 || n >= max || fabsf(g->x - p->x) > g->hw + g->hh + 500 || fabsf(g->y - p->y) > g->hw + g->hh + 400)
			continue;
		float cx = g->x, cy = g->y;
		if (g->type == G_HAMMER) {           // its middle is below the pivot
			cx -= 72 * U * sinf(g->ang);
			cy += 72 * U * cosf(g->ang);
		}
		Mover m;
		if (fabsf(sinf(g->ang)) > 0.001f || g->dang != 0) {
			float ddx = g->dx, ddy = g->dy;
			if (g->type == G_HAMMER) {
				float wx = g->x - g->dx - 72 * U * sinf(pa), wy = g->y - g->dy + 72 * U * cosf(pa);
				ddx = cx - wx;
				ddy = cy - wy;
			}
			m = mover_tilted(cx, cy, g->hw, g->hh, g->ang, ddx, ddy, g->dang);
		} else {
			m = (Mover){ .solid = !is_sinker(g->type) || g->type == G_SINK, .x0 = cx - g->hw, .x1 = cx + g->hw,
			             .top = cy - g->hh, .bottom = cy + g->hh, .dx = g->dx, .dy = g->dy };
		}
		m.id = i + 1;
		mv[n++] = m;
	}
	return n;
}

// ------------------------------------------------------------ touching

static bool touches(const Player *p, float l, float t, float r, float b)
{
	return !p->dead && p->x + PLAYER_HALF_W > l && p->x - PLAYER_HALF_W < r && p->y > t && p->y - p->height < b;
}

void gimmick_update(Gimmicks *s, Player *p, const CollMap *cm, GimEvents *ev)
{
	memset(ev, 0, sizeof *ev);
	ev->item = -1;
	p->on_bolt = false;
	for (int i = 0; i < 24; i++)
		if (s->bits[i].t > 0) {
			s->bits[i].t--;
			s->bits[i].vy += 0.1875f * U;
			s->bits[i].x += s->bits[i].vx;
			s->bits[i].y += s->bits[i].vy;
			s->bits[i].ang += s->bits[i].spin;
		}
	for (int i = 0; i < s->n; i++) {
		Gim *g = &s->g[i];
		if (g->gone || fabsf(g->x - p->x) > 700 + g->hw)
			continue;
		if (lift_handles(g->type)) {
			lift_touch(s, g, p, ev);
		} else if (g->type == G_COIN) {
			if (touches(p, g->x - 8, g->y - 10, g->x + 8, g->y + 10)) {
				g->gone = true;
				ev->coins++;
				ev->score += 50;
			}
		} else if ((g->type == G_QBLOCK || g->type == G_BRICK) && p->bumped_mover == i + 1) {
			int c = nyb(g->set, 12);
			if (g->state) {
				ev->bump = true;
			} else if (g->type == G_QBLOCK || c) {
				g->state = c != 10 || ++g->timer >= 10;      // ten coins in that one
				ev->bump = true;
				ev->item = c;
				ev->item_x = g->x;
				ev->item_y = g->y;
			} else if (p->big) {
				g->gone = true;
				ev->broke = true;
				ev->score += 50;
			} else {
				ev->bump = true;
			}
		} else if (g->type == G_TRAMP) {     // the faster he runs, the flatter it throws him (0x80bfa080)
			if (g->timer > 0)
				g->timer--;
			if (stood_on(g, p)) {
				int soft = nyb(g->set, 10);
				float a = atan2f(p->vx / U * (soft ? 1.0f / (float)soft : 0.5f), 5.2f);
				p->vy = -5.2f * (cosf(a) + 0.5f * (1 - cosf(a))) * U;
				p->vx = 5.2f * sinf(a) * U;
				p->on_ground = false;
				g->timer = 150;
				ev->spring = true;
			}
		} else if (is_jet(g->type)) {
			float h = jet_height(g), up = g->oy - p->y;       // how far his feet are above its foot
			if (p->dead || h <= 0)
				continue;
			if (g->type == G_LAVA_JET) {
				if (fabsf(p->x - g->ox) < 18 * U + PLAYER_HALF_W && up < h * 0.9f && up + p->height > 0)
					ev->hurt = true;
			} else if (fabsf(p->x - g->ox) < 32 * U && up < h - 10 * U && up + p->height > 0 && g->hh > 0) {
				p->vy = -4.0f * U;               // 0x808c5590
				p->on_ground = false;
			}
		} else if (g->type == G_HIDDEN && g->state == 0) {
			float head = p->y - p->height;
			if (!p->dead && p->vy < 0 && fabsf(p->x - g->x) < 12 + PLAYER_HALF_W && head < g->y + 12 &&
			    head - p->vy >= g->y + 8) {
				g->state = 1;
				g->hw = g->hh = 12;
				p->y = g->y + 12 + p->height;
				p->vy = 0;
				ev->bump = true;
				ev->item = nyb(g->set, 12);
				ev->item_x = g->x;
				ev->item_y = g->y;
			}
		} else if (g->type == G_BOLT) {
			p->on_bolt |= stood_on(g, p);
		} else if (g->type == G_CRATE && p->pounded_mover == i + 1 && nyb(g->set, 10) == 0) {
			g->gone = ev->broke = true;
			if (nyb(g->set, 12)) {
				ev->item = nyb(g->set, 12);
				ev->item_x = g->x;
				ev->item_y = g->y;
			}
			for (int k = 0; k < 24; k++) {
				float a = (float)k * 2.4f, r = (float)(k % 5) / 5.0f;
				s->bits[k].x = g->x + cosf(a) * r * g->hw;
				s->bits[k].y = g->y + sinf(a) * r * g->hh;
				s->bits[k].vx = cosf(a) * (1.0f + r) * U;
				s->bits[k].vy = (sinf(a) - 1.5f) * U;
				s->bits[k].ang = a;
				s->bits[k].spin = k & 1 ? 0.12f : -0.12f;
				s->bits[k].part = k % 3;
				s->bits[k].t = k < (g->look == 0 ? 9 : g->look == 3 ? 24 : 15) ? 90 : 0;
			}
		} else if (g->type == G_SWITCH || g->type == G_BIG_SWITCH) {
			float r = g->look ? 24.0f : 13.0f, top = g->y + 12 - (g->look ? 48.0f : 26.0f);
			bool ceiling = g->ang != 0;
			if (g->state == 0 && !p->dead && fabsf(p->x - g->x) < r + PLAYER_HALF_W &&
			    (ceiling ? p->vy <= 0 && p->y - p->height < g->y + 14 && p->y - p->height > g->y - 12
			             : p->vy > 0 && p->y > top && p->y < top + 18)) {
				g->state = 1;
				g->timer = 0;
				ev->press = true;
				gimmick_set_event(s, g->set[1], !gimmick_event(s, g->set[1]));
			}
			if (g->state)
				g->timer++;
		} else if (g->type == G_SPIKES) {    // spikes along one side
			bool right = !(g->look & 1);
			float edge = right ? g->x + g->hw : g->x - g->hw;
			if (!p->dead && p->y > g->y - g->hh + 6 && p->y - p->height < g->y + g->hh - 6 &&
			    (right ? p->x > g->x && p->x - PLAYER_HALF_W * 1.5f < edge + 5
			           : p->x < g->x && p->x + PLAYER_HALF_W * 1.5f > edge - 5))
				ev->hurt = true;
		}
	}
	if (s->scroll.state == 2 && !p->dead && s->scroll.ease > 60) {       // the edges push him along
		float l = s->scroll.x + 12, r = s->scroll.x + s->scroll.w - 12, x = fminf(fmaxf(p->x, l), r);
		if (x != p->x) {
			if (coll_box_wall(cm, x, p->y, PLAYER_HALF_W, p->height))
				ev->kill = true;             // squeezed against a wall
			p->x = x;
			if ((x == l) == (p->vx < 0))
				p->vx = 0;
		}
		if (!s->scroll.free_y && p->y - p->height > s->scroll.y + s->scroll.h + 12)
			ev->kill = true;
	}
}

void gimmick_camera(const Gimmicks *s, float *cam_x, float *cam_y)
{
	if (s->scroll.state != 2)
		return;
	float t = s->scroll.ease < 60 ? (float)s->scroll.ease / 60.0f : 1.0f;
	float more_x = fmaxf(s->scroll.w - view_w(), 0), more_y = fmaxf(s->scroll.h - view_h(), 0);
	float x = fminf(fmaxf(*cam_x, s->scroll.x), s->scroll.x + more_x);
	float y = s->scroll.free_y ? *cam_y : fminf(fmaxf(*cam_y, s->scroll.y), s->scroll.y + more_y);
	*cam_x += (x - *cam_x) * t;
	*cam_y += (y - *cam_y) * t;
}

// ------------------------------------------------------------ drawing

static bool g_load_only;             // gimmick_preload(): fetch the models, draw nothing

#define copies gim_copies
bool gim_loading(void) { return g_load_only; }

bool gim_copies(const char *arc, const char *model, const char *anim, const float (*at)[2], int n, float roll, int tick)
{
	return act3d_copies(arc, model, anim, at, g_load_only ? 0 : n, roll, tick);
}

// Pieces of 16 units a side laid out as w x h of them; corners, edges and middle are
// models of their own: base + L/M/R (+ 1/2/3 from the top when rows is set).
#define draw_pieces gim_pieces
bool gim_pieces(const Gim *g, const char *arc, const char *base, int w, int h, bool rows, float cx, float cy)
{
	static float at[200][2];
	float c = cosf(g->ang), sn = sinf(g->ang);
	bool ok = true;
	for (int row = 0; row < (rows ? 3 : 1) && ok; row++)
		for (int col = 0; col < 3 && ok; col++) {
			int n = 0;
			int y0 = row == 0 ? 0 : row == 1 ? 1 : h - 1, y1 = row == 0 ? 1 : row == 1 ? h - 1 : h;
			int x0 = col == 0 ? 0 : col == 1 ? 1 : w - 1, x1 = col == 0 ? 1 : col == 1 ? w - 1 : w;
			for (int y = y0; y < y1; y++)
				for (int x = x0; x < x1 && n < 200; x++) {
					float dx = ((float)x + 0.5f - (float)w / 2) * 24, dy = ((float)y + 0.5f - (float)h / 2) * 24;
					float px = cx + dx * c - dy * sn, py = cy + dx * sn + dy * c;
					if (px < -40 || px > view_w() + 40 || py < -40 || py > view_h() + 40)
						continue;
					at[n][0] = px;
					at[n++][1] = py;
				}
			char name[48];
			int len = (int)strlen(base);
			memcpy(name, base, (size_t)len);
			name[len++] = "LMR"[col];
			if (rows)
				name[len++] = (char)('1' + row);
			if (g->type == G_COLOUR) {           // four colours
				name[len++] = '#';
				name[len++] = (char)('0' + g->look);
			}
			name[len] = 0;
			if (n || g_load_only)
				ok = copies(arc, name, NULL, at, n, g->ang, 0);
		}
	return ok;
}


static void draw_tile(const Level *lv, int cell, const Gim *g, float x, float y, u32 frame)
{
	if (g_load_only || cell < 0 || cell >= LV_EMPTY)
		return;
	cell = level_anim_cell(lv, (u16)cell, frame);
	if (cell >= lv->ntiles)
		return;
	C2D_Image img = { lv->img.tex, &lv->subs[cell] };
	C2D_DrawImageAtRotated(img, x, y, 0.0f, g->ang, NULL, 1.0f, 1.0f);
}

static void draw_all(const Gimmicks *s, float cam_x, float cam_y, u32 frame)
{
	static const char *const rock[3] = { "lift_zen_chika_poriS", "lift_zen_chika_poriM", "lift_zen_chika_poriL" };
	static const char *const sink[3] = { "lift_zen_yogan_down_S", "lift_zen_yogan_down_M", "lift_zen_yogan_down_L" };
	static const char *const spikes[10] = {
		"lift_zen_toge_A_left", "lift_zen_toge_A_right", "lift_zen_toge_B_left", "lift_zen_toge_B_right",
		"lift_zen_toge_C_left", "lift_zen_toge_C_right", "lift_zen_toge_D_left", "lift_zen_toge_D_right",
		"lift_zen_toge_E_left", "lift_zen_toge_E_right",
	};
	for (int i = 0; i < s->nsnake; i++) {
		const Snake *k = &s->snake[i];
		const char *arc = k->ice ? "block_snake_ice" : "block_snake";
		float at[SNAKE_MAX + 2][2], shake = k->state == 3 && (k->t & 2) ? 1.0f : 0;
		int n = 0;
		for (int j = k->n + 1; j >= 0; j--) {
			float x = (j == 0 ? k->hx : j == 1 ? k->tx : k->at[j - 2][0]) - cam_x + shake;
			float y = (j == 0 ? k->hy : j == 1 ? k->ty : k->at[j - 2][1]) - cam_y;
			if (x > -24 && x < 424 && y > -24 && y < 264) {
				at[n][0] = x;
				at[n++][1] = y;
			}
		}
		if (n || g_load_only)
			copies(arc, arc, NULL, at, n, 0, 0);
	}
	for (int i = 0; i < s->n; i++) {
		const Gim *g = &s->g[i];
		float x = g->x - cam_x, y = g->y - cam_y;
		float r = lift_handles(g->type) ? lift_reach(g) : g->type == G_WHEEL ? 190.0f : g->type == G_FENCE ? 270.0f : g->type == G_POT ? 640.0f :
		          g->type == G_HAMMER ? 250.0f : g->type == G_NET ? 200.0f : g->type == G_BOLT_WIRE ? 230.0f : g->type == G_MUSHROOM ? 260.0f : sqrtf(g->hw * g->hw + g->hh * g->hh) + 30.0f;
		if (!g_load_only && (g->gone || x < -r || x > view_w() + r || y < -r || y > view_h() + r))
			continue;
		float at[3][2] = { { x, y } };
		bool ok = true;
		if (lift_handles(g->type))
			ok = lift_draw(s, g, x, y, cam_x, cam_y, frame);
		else switch (g->type) {
		case G_COIN:
			if (g_load_only)
				act3d_prop_preload(A3_COIN);
			else
				act3d_prop(A3_COIN, x, y + 12, false, (int)frame);
			break;
		case G_QBLOCK: draw_tile(s->lv, g->state ? s->lv->used_block_cell : s->lv->qblock_cell, g, x, y, frame); break;
		case G_BRICK:  draw_tile(s->lv, g->state ? s->lv->used_block_cell : s->lv->brick_cell, g, x, y, frame); break;
		case G_ROCK:   ok = copies("lift_zen_chika_pori", rock[g->look], NULL, at, 1, g->ang, 0); break;
		case G_CUBE:
			ok = copies("cube_kinoko", g->look ? "cube_kinoko_L" : "cube_kinoko_S", NULL, at, 1, g->ang, 0);
			break;
		case G_LINE_LIFT: {
			static float mid[16][2];
			int k = g->look, m = 0;
			for (int j = 1; j < k - 1 && m < 16; j++, m++) {
				mid[m][0] = x + ((float)j - (float)(k - 1) / 2) * 24;
				mid[m][1] = y;
			}
			float l[1][2] = { { x - (float)(k - 1) * 12, y } }, e[1][2] = { { x + (float)(k - 1) * 12, y } };
			ok = copies("lift_up_down", "lift_up_down_L", NULL, l, 1, 0, 0) &&
			     copies("lift_up_down", "lift_up_down_M", NULL, mid, m, 0, 0) &&
			     copies("lift_up_down", "lift_up_down_R", NULL, e, 1, 0, 0) &&
			     copies("lift_up_down", "lift_up_down_plate", NULL, at, 1, 0, 0);
			break;
		}
		case G_PIPE_UP: case G_PIPE_DOWN:
		case G_ZOOM_UP: case G_ZOOM_DOWN: {
			static float body[18][2];
			bool down = pipe_hangs(g->type);
			float way = down ? 24.0f : -24.0f, foot = y - (down ? g->hh : -g->hh), len = g->gone_by / 16;
			int k = 0;
			for (float e = len - 0.5f; e > 0.5f && k < 17; e -= 1, k++) {
				body[k][0] = x;
				body[k][1] = foot + e * way;
			}
			body[k][0] = x;                  // the last one ends at its foot
			body[k++][1] = foot + 0.5f * way;
			float mouth[1][2] = { { x, foot + len * way } };
			static const char *const B[4] = { "obj_dokan_B", "obj_dokan_B#1", "obj_dokan_B#2", "obj_dokan_B#3" };
			static const char *const A[4] = { "obj_dokan_A", "obj_dokan_A#1", "obj_dokan_A#2", "obj_dokan_A#3" };
			ok = copies("obj_dokan", B[g->look], NULL, body, k, down ? 3.14159265f : 0, 0) &&
			     copies("obj_dokan", A[g->look], NULL, mouth, 1, down ? 3.14159265f : 0, 0);
			break;
		}
		case G_TRAMP:
			if (g_load_only)
				copies("lift_trampoline", g->look ? "lift_trampoline_long" : "lift_trampoline", NULL, at, 0, 0, 0);
			else
				act3d_actor("lift_trampoline", g->look ? "lift_trampoline_long" : "lift_trampoline",
				            g->timer ? g->look ? "ridden_long" : "ridden" : NULL, x, y, 1, 0, 0, (float)(150 - g->timer), true);
			break;
		case G_LAVA_JET: case G_SAND_JET: {
			const char *m = g->type == G_LAVA_JET ? "firepillar" : "sandpillar";
			if (g_load_only) {
				copies(m, m, NULL, at, 0, 0, 0);
			} else if (g->gone_by > 0) {
				bool ends = g->type == G_SAND_JET && g->state == JET_SINK;
				act3d_stretch(g->gone_by);
				act3d_actor(m, m, ends ? "sandpillar_end" : g->type == G_LAVA_JET ? "firepillar_loop" : NULL,
				            g->ox - cam_x, g->oy - cam_y, 1, 0, 0, ends ? (float)g->timer : (float)frame, ends);
			}
			break;
		}
		case G_HIDDEN:
			if (g->state)
				draw_tile(s->lv, s->lv->used_block_cell, g, x, y, frame);
			break;
		case G_TILT_LIFT: ok = copies("remo_lift_line", "remo_lift_line", NULL, at, 1, 0, 0); break;
		case G_PIECE: ok = copies(PIECE[g->look][0], PIECE[g->look][1], NULL, at, 1, 0, 0); break;
		case G_ICE_BLOCK:
			if (g_load_only)
				copies("ice", "ice_A1", NULL, at, 0, 0, 0);
			else
				act3d_actor("ice", "ice_A1", NULL, x, y + g->hh, g->hw / 15.0f, 0, 0, 0, false);
			break;
		case G_LINE_CUBE: ok = copies("cube_kinoko", "cube_kinoko_M", NULL, at, 1, g->ang, 0); break;
		case G_COLOUR:
			ok = draw_pieces(g, "lift_zen_color_pori", "lift_zen_color_pori_", (int)(g->hw / 12 + 0.5f),
			                 (int)(g->hh / 12 + 0.5f), true, x, y);
			break;
		case G_FALL:
		case G_SINK_WOOD: {
			bool wood = g->type == G_SINK_WOOD || g->look == 0;
			ok = draw_pieces(g, wood ? "lift_han_wood" : "lift_han_stone", wood ? "lift_han_wood_" : "lift_han_stone_",
			                 (int)(g->hw / 12 + 0.5f), 1, false, x, y);
			break;
		}
		case G_NET: {
			static const char *const net[4] = { "kanaami2_4X4", "kanaami2_8X4", "kanaami2_14X4", "kanaami2_4X12" };
			ok = copies("kanaami2", net[g->look], NULL, at, 1, 0, 0);
			break;
		}
		case G_CRATE: {
			static const char *const box[2][4] = { { "box_wood_2X2", "box_wood_4X2", "box_wood_2X4", "box_wood_4X4" },
			                                       { "box_iron_2X2", "box_iron_4X2", "box_iron_2X4", "box_iron_4X4" } };
			int iron = nyb(g->set, 10) != 0;
			ok = copies(iron ? "box_iron" : "box_wood", box[iron][g->look], NULL, at, 1, 0, 0);
			break;
		}
		case G_BOLT:
			at[0][1] = y + g->hh;
			act3d_copies_yaw(g->phase);
			ok = copies("bolt", "bolt", NULL, at, 1, 0, 0);
			break;
		case G_CUBES:
			ok = draw_pieces(g, "lift_zen_spin_cube", "lift_zen_spin_cube_", (int)(g->hw / 12 + 0.5f), (int)(g->hh / 12 + 0.5f), true, x, y);
			break;
		case G_BOLT_LIFT:
			ok = draw_pieces(g, "lift_han_spin", "lift_han_spin_", (int)(g->hw / 12 + 0.5f), 1, false, x, y);
			break;
		case G_BOLT_WIRE:
			ok = copies("lift_turi_ashiba_wire", "lift_turi_ashiba_wire", NULL, at, 1, 0, 0);
			break;
		case G_SINK:      ok = copies("lift_zen_yogan_down", sink[g->look], NULL, at, 1, 0, 0); break;
		case G_LAVA_LIFT: ok = copies("lift_zen_shiro_yogan", "lift_zen_shiro_yogan", NULL, at, 1, 0, 0); break;
		case G_ICE:                          // the model stands on its bottom edge
			at[0][1] = y + g->hh;
			ok = copies("lift_icebox", "lift_icebox", NULL, at, 1, 0, 0);
			break;
		case G_MUSHROOM: {
			int n = (int)(g->hw / 12 + 0.5f), parts = (int)(g->w / 24) + 1;
			float c = cosf(g->ang), sn = sinf(g->ang), stem[12][2];
			for (int k = 0; k < parts && k < 12; k++) {
				float d = fminf(24.0f * (float)(k + 1), g->w - 12);
				stem[k][0] = x - d * sn;
				stem[k][1] = y + d * c;
			}
			copies("lift_kinoko_yoko", "lift_kinoko_yoko_kuki_U", NULL, stem + 1, parts > 12 ? 11 : parts - 1, g->ang, 0);
			copies("lift_kinoko_yoko", "lift_kinoko_yoko_kuki_T", NULL, stem, 1, g->ang, 0);
			ok = draw_pieces(g, "lift_kinoko_yoko", "lift_kinoko_yoko_", n, 1, false, x, y + nod_dip(&g->nod, false));
			break;
		}
		case G_RAFT: {
			char name[24] = "lift_number_ship#0";
			name[17] = (char)('0' + g->look);
			ok = copies("lift_number_ship", name, NULL, at, 1, 0, 0);
			break;
		}
		case G_GATE:      ok = copies("lift_zen_kaihei", "lift_zen_kaihei", NULL, at, 1, 0, 0); break;
		case G_SPIKES:    ok = copies("lift_zen_toge", spikes[g->look], NULL, at, 1, 0, 0); break;
		case G_HAMMER:    ok = copies("lift_zen_hammer", "lift_zen_hammer", NULL, at, 1, g->ang, 0); break;
		case G_WHEEL:     ok = copies("lift_zen_suisya", "lift_zen_suisya", NULL, at, 1, g->ang, 0); break;
		case G_FENCE:
			ok = copies("lift_zen_kaiten_kanaami", "lift_zen_kaiten_kanaami", NULL, at, 1, g->ang, 0);
			break;
		case G_POT:                          // a flower pot on a long candy stick
			for (int k = 0; k < 2; k++) {
				at[k][0] = x;
				at[k][1] = y - g->hh + (16 + 30 + 176 + 352 * (float)k) * U;
			}
			copies("lift_dokan", "lift_dokan_B", NULL, at, 2, 0, 0);
			at[0][1] = y - g->hh + 17 * U;
			ok = copies("lift_dokan", "lift_dokan_A", NULL, at, 1, 0, 0);
			break;
		case G_SWITCH:
		case G_BIG_SWITCH: {
			const char *m = g->look ? "switch_bikkuri" : "switch_hatena";
			at[0][1] = y + (g->ang != 0 ? -12.0f : 12.0f);
			copies("switch", m, g->state ? (g->look ? "down_switch_bikkuri" : "down_switch_hatena") : NULL,
			             at, 1, g->ang, g->timer);
			break;
		}
		default: break;
		}
		if (!ok && g->hw > 0 && !g_load_only)                // no model: still something to stand on
			C2D_DrawRectSolid(x - g->hw, y - g->hh, 0, g->hw * 2, g->hh * 2, C2D_Color32(0x80, 0x80, 0x88, 0xFF));
	}
	static const char *const part[3] = { "box_wood_partsA", "box_wood_partsB", "box_wood_partsC" };
	for (int i = 0; i < 24 && !g_load_only; i++)
		if (s->bits[i].t > 0) {
			float at[1][2] = { { s->bits[i].x - cam_x, s->bits[i].y - cam_y } };
			copies("box_wood", part[s->bits[i].part], NULL, at, 1, s->bits[i].ang, 0);
		}
}

void gimmick_draw(const Gimmicks *s, float cam_x, float cam_y, u32 frame)
{
	draw_all(s, cam_x, cam_y, frame);
}

// The balls of water, over everything that swims in them.
void gimmick_draw_front(const Gimmicks *s, float cam_x, float cam_y)
{
	static const char *const ball[3] = { "obj_waterfloat01", "obj_waterfloat02", "obj_waterfloat03" };
	for (int i = 0; i < s->n; i++) {
		const Gim *g = &s->g[i];
		if (g->type != G_WATER)
			continue;
		float at[1][2] = { { g->x - cam_x, g->y - cam_y } }, r = 130;
		if (g_load_only || (at[0][0] > -r && at[0][0] < view_w() + r && at[0][1] > -r && at[0][1] < view_h() + r))
			copies("obj_waterfloat", ball[g->look], NULL, at, 1, 0, 0);
	}
}

void gimmick_preload(const Gimmicks *s)
{
	g_load_only = true;
	draw_all(s, 0, 0, 0);
	gimmick_draw_front(s, 0, 0);
	lift_draw_back(s, 0, 0, 0);
	g_load_only = false;
}
