#include "bowser.h"
#include <math.h>
#include <string.h>
#include "act3d.h"
#include "audio.h"
#include "bits.h"
#include "demo.h"
#include "enemies.h"
#include "stereo.h"

#define U 1.5f
// where things are in the castle: from its zone's corner, in the game's units
#define ZX(x) ((1040.0f + (float)(x)) * U)
#define ZY(y) ((480.0f + (float)(y)) * U)
#define BRIDGE_X 2512
#define FLOOR ZY(240)
#define SWITCH_X ZX(2912)
#define MIDDLE ZX(2736)
#define END_X ZX(7784)
#define END_Y ZY(352)
#define LAVA ZY(448)
#define GIANT 7.5f              // how much bigger Kamek makes him
#define FAR_AHEAD 640           // from there on he jumps after him,
#define BEHIND 400              // to this far behind

enum { B_SLEEP, B_WAIT, B_WALK, B_FIRE, B_JUMP_ST, B_JUMP, B_JUMP_ED, B_ROAR, B_STRUGGLE, B_FALL,
       B_GONE, B_GROW, B_CHASE, B_SWING, B_LEAP_ST, B_LEAP, B_LEAP_ED, B_DIE, B_OVER };
enum { LADY_CRIES, LADY_LOOKS, LADY_STARES, LADY_LAUGHS, LADY_IS_KAMEK, LADY_FLIES, LADY_GONE };
enum { PEACH_WAITS, PEACH_CALLS, PEACH_OPEN, PEACH_FALLS, PEACH_LANDS, PEACH_HAPPY };

static int rnd(int n)
{
	static u32 seed = 0x51ED270;
	seed = seed * 1103515245u + 12345u;
	return (int)((seed >> 16) % (u32)n);
}

static float toward(float a, float to, float by) { return fabsf(to - a) <= by ? to : a + (to > a ? by : -by); }

static void go(Bowser *b, int st, const char *anim, bool loop)
{
	b->st = st;
	b->t = 0;
	if (anim) {
		b->anim = anim;
		b->frame = 0;
		b->loop = loop;
	}
}

bool bowser_handles(int t)
{
	return t == 419 || t == 431 || t == 439 || t == 445 || t == 449 || t == 456 || t == 478 || t == 479;
}

void bowser_init(Bowser *b, const Level *lv)
{
	memset(b, 0, sizeof *b);
	for (int i = 0; i < lv->nspr; i++)
		b->on |= lv->spr[i].type == 419;
	if (!b->on)
		return;
	b->x = ZX(2792);
	b->y = FLOOR;
	b->left = true;
	b->turn = -60;
	b->scale = 1;
	b->side_t = 90;
	b->lady_x = ZX(2912);
	b->lady_y = ZY(128);
	b->cage_y = ZY(256);
	go(b, B_SLEEP, "kp_wait", true);
	audio_need(SFX_BOWSER_JUMP, SFX_BOWSER_LOSE);
	audio_need(SFX_BOWSER_FOOT, SFX_PEACH_HELP);
	audio_need(SFX_KAMEK_APP, SFX_KAMEK_HURT);
	audio_need(SFX_KAMEK_FLY, SFX_KAMEK_FLY_MAGIC);
}

int bowser_movers(Bowser *b, Mover *mv, int n, int max)
{
	if (!b->on)
		return n;
	for (int i = 0; i < BRIDGE_PIECES && n < max; i++)
		if (b->drop[i] == 0 && b->fall[i] == 0) {
			float x = ZX(BRIDGE_X + 32 * i);
			mv[n++] = (Mover){ .solid = true, .x0 = x, .x1 = x + 32 * U, .top = FLOOR, .bottom = FLOOR + 14 * U };
		}
	if (n < max) {
		float high = (b->pressed ? 12.0f : 36.0f) * U;
		mv[n++] = (Mover){ .solid = true, .x0 = SWITCH_X - 20 * U, .x1 = SWITCH_X + 20 * U, .top = FLOOR - high, .bottom = FLOOR };
	}
	if (n < max) {
		float high = (b->big_pressed ? 12.0f : 36.0f) * U;
		mv[n++] = (Mover){ .solid = true, .x0 = END_X - 20 * U, .x1 = END_X + 20 * U, .top = END_Y - high, .bottom = END_Y };
	}
	return n;
}

bool bowser_hold(const Bowser *b, const Player *p, u32 *held, u32 *down)
{
	if (!b->on || !b->scene || p->dead)
		return false;
	*held = *down = 0;
	return true;
}

bool bowser_view(const Bowser *b, float *mid, float *top)
{
	*mid = b->st == B_DIE || b->st == B_OVER ? END_X - 100 * U : b->st >= B_CHASE ? -1 : MIDDLE;
	*top = b->st == B_GROW ? ZY(20) : b->st >= B_CHASE ? -1 : ZY(72);                  // she hangs over it
	return b->on && b->view > 0;
}

bool bowser_hit(Bowser *b, float x, float y, float r)
{
	if (!b->on || b->st == B_SLEEP || b->st >= B_STRUGGLE)
		return false;
	return fabsf(x - b->x) < 24 * U + r && y < b->y && y > b->y - 56 * U;       // they only go out on him
}

static void flame(Bowser *b, bool big, float x, float y, float vx, float vy, float to_y)
{
	for (int i = 0; i < MAX_FLAMES; i++)
		if (!b->flame[i].on) {
			b->flame[i] = (Flame){ true, big, x, y, vx, vy, to_y, 0 };
			shout(big ? SFX_BOWSER_BIG_FIRE : SFX_BOWSER_FIRE, -1, 0, x, y);
			return;
		}
}

static bool touches(const Player *p, float x, float y, float hw, float hh)
{
	return !p->dead && p->x + 5 > x - hw && p->x - 5 < x + hw && p->y - 2 > y - hh && p->y - p->height + 4 < y + hh;
}

// The castle's walls (not its floors) give way to a big flame.
static bool break_wall(Level *lv, float x, float y)
{
	int cx = (int)(x / LV_TILE), cy = (int)(y / LV_TILE);
	if (cx < 0 || cy < 0 || cx >= lv->w || cy >= lv->h || !lv->coll[cy * lv->w + cx])
		return false;
	int low = (int)(ZY(240) / LV_TILE);        // the way he goes stays whole
	bool any = false;
	for (int j = cy - 3; j <= cy + 3; j++)
		for (int i = cx - 2; i <= cx + 2; i++) {
			if (i < 0 || j < 0 || i >= lv->w || j >= lv->h || (i - cx) * (i - cx) + (j - cy) * (j - cy) > 10)
				continue;
			int c = j * lv->w + i;
			if (!lv->coll[c] || (x < ZX(4640) && j >= low) || (x >= ZX(4640) && j > cy + 1))
				continue;
			level_cut(lv, c);
			any = true;
			if ((i + j) % 2 == 0)
				bits_fx(FX_BURST_SMALL, ((float)i + .5f) * LV_TILE, ((float)j + .5f) * LV_TILE);
		}
	return any;
}

static void flames_step(Bowser *b, const Player *p, Level *lv, float cam_x, float view_w, BowserEvents *ev)
{
	for (int i = 0; i < MAX_FLAMES; i++) {
		Flame *f = &b->flame[i];
		if (!f->on)
			continue;
		f->t++;
		f->x += f->vx * U;
		f->y = f->big ? f->y - f->vy * U : toward(f->y, f->to_y, .6f * U);
		if (f->big && f->x < ZX(4640))               // along the floor, not through it
			f->y = fminf(f->y, FLOOR - 20 * U);
		if (f->big && f->t > 12 && break_wall(lv, f->x + (f->vx > 0 ? 16 : -16), f->y)) {
			f->on = false;
			b->shake = 12;
			shout(SFX_BOWSER_BREAK, FX_BURST, 0, f->x, f->y);
			continue;
		}
		if (f->x < cam_x - 80 || f->x > cam_x + view_w + 80 || f->t > 420)
			f->on = false;
		else if (!b->scene && p->invuln == 0 && p->star == 0 && touches(p, f->x, f->y, f->big ? 26 : 13, f->big ? 26 : 8))
			ev->hurt = true;
	}
}

static bool on_switch(const Player *p, float x, float y)
{
	return !p->dead && p->on_ground && fabsf(p->x - x) < 20 * U + PLAYER_HALF_W && fabsf(p->y - (y - 36 * U)) < 5;
}

static void lady_step(Bowser *b)
{
	b->lady_t++;
	switch (b->lady) {
	case LADY_LOOKS:
		if (b->lady_t >= 60)
			b->lady = LADY_STARES, b->lady_t = 0;
		break;
	case LADY_STARES:
		if (b->lady_t >= 40)
			b->lady = LADY_LAUGHS, b->lady_t = 0, shout(SFX_KAMEK_UNMASK, -1, 0, b->lady_x, b->lady_y);
		break;
	case LADY_LAUGHS:
		if (b->lady_t >= 90) {
			b->lady = LADY_IS_KAMEK, b->lady_t = 0;
			shout(SFX_KAMEK_APP, FX_BURST, 0, b->lady_x, b->lady_y - 20 * U);
		}
		break;
	case LADY_IS_KAMEK:
		if (b->lady_t >= 60)
			b->lady = LADY_FLIES, b->lady_t = 0, shout(SFX_KAMEK_FLY_MAGIC, -1, 0, b->lady_x, b->lady_y);
		break;
	case LADY_FLIES:                       // over the lava he fell into, and away
		b->lady_x -= 3.2f * U;
		b->lady_y -= sinf((float)b->lady_t * .05f) * 1.2f * U;
		if (b->lady_t % 24 == 0)
			bits_fx(FX_MAGIC_KAMEK, b->lady_x, b->lady_y + (float)rnd(30));
		if (b->lady_t > 130)
			b->lady = LADY_GONE;
		break;
	}
}

void bowser_update(Bowser *b, Player *p, Level *lv, CollMap *cm, float cam_x, float view_w, BowserEvents *ev)
{
	(void)cm;
	memset(ev, 0, sizeof *ev);
	if (!b->on || b->st == B_OVER)
		return;
#ifdef DEMO
	if (demo_flag & 64)
		p->invuln = 1;
	static int was = -1;
	if (b->st != was)
		demo_log("bowser state %d at %d,%d mario %d,%d lady %d", was = b->st, (int)b->x, (int)b->y, (int)p->x, (int)p->y, b->lady);
#endif
	b->t++;
	b->frame++;
	if (b->shake > 0)
		b->shake--;
	flames_step(b, p, lv, cam_x, view_w, ev);
	if (b->st > B_SLEEP && b->st < B_GROW) {
		b->view = fminf(1, b->view + 1.0f / 64);
		if (p->x < ZX(BRIDGE_X - 60))            // no way back any more
			p->x = ZX(BRIDGE_X - 60), p->vx = fmaxf(p->vx, 0);
	} else if (b->st >= B_GROW && b->st < B_DIE) {
		b->view = fminf(2.86f, b->view + 1.0f / 40);       // he needs a lot more room
	}
	bool fights = b->st > B_SLEEP && b->st < B_STRUGGLE;
	switch (b->st) {
	case B_SLEEP:
		// his flames come before he is seen
		if (p->x > ZX(1648) && p->x < ZX(2460) && !p->dead && --b->side_t <= 0) {
			b->side_t = 150 + rnd(60);
			float y = p->y - (float)(rnd(4) * 16) * U;
			flame(b, false, cam_x + view_w + 40, y, -1.6f, 0, y);
		}
		if (p->x > ZX(BRIDGE_X + 24) && p->on_ground) {
			go(b, B_ROAR, "kp_roar3", false);
			shout(SFX_BOWSER_SHOUT, -1, 0, b->x, b->y);
			b->scene = true;
		}
		break;
	case B_ROAR:
		if (b->t == 60 || b->t == 120)
			b->shake = 20;
		if (b->t >= 233) {
			b->scene = false;
			go(b, B_WAIT, "kp_wait", true);
		}
		break;
	case B_WAIT:
		if (b->left != (p->x < b->x)) {
			b->left = !b->left;
			b->t = 0;
			b->frame = 0;
		}
		if (b->t >= 188) {                      // one breath between two moves
			static const u8 ODDS[2][3] = { { 50, 90, 90 }, { 20, 50, 90 } };       // fire, walk, jump, or a roar
			bool back = b->left != (b->x > MIDDLE - (b->left ? 80 : -80) * U);      // he keeps to the middle
			int r = rnd(100);
			const u8 *o = ODDS[back];
			b->go_left = b->left != back;
			if (r < o[0])
				go(b, B_FIRE, "kp_fire1", false);
			else if (r < o[1])
				go(b, B_WALK, "kp_walk", true), b->steps = back ? 1 : 3, b->vx = b->go_left ? -.5f : .5f;
			else if (r < o[2])
				go(b, B_JUMP_ST, "kp_jump_st", false), b->vx = b->go_left ? -.8f : .8f;
			else
				go(b, B_ROAR, "kp_roar3", false), shout(SFX_BOWSER_SHOUT, -1, 0, b->x, b->y);
		}
		break;
	case B_WALK: {
		float to = b->x + b->vx * U;
		if (to > ZX(BRIDGE_X + 40) && to < ZX(2850))
			b->x = to;
		if (b->t % 41 == 20)
			shout(SFX_BOWSER_FOOT, -1, 0, b->x, b->y);
		if (b->t >= 82 * b->steps)
			go(b, B_WAIT, "kp_wait", true);
		break;
	}
	case B_FIRE:
		if (b->t == 49)
			flame(b, false, b->x + (b->left ? -34 : 34) * U, b->y - 40 * U, b->left ? -1.6f : 1.6f, 0, p->y - p->height * .5f);
		if (b->t >= 105)
			go(b, B_WAIT, "kp_wait", true);
		break;
	case B_JUMP_ST:
		if (b->t >= 60) {
			go(b, B_JUMP, "kp_jump", false);
			b->vy = 5.5f;
			shout(SFX_BOWSER_JUMP, -1, 0, b->x, b->y);
		}
		break;
	case B_JUMP: {
		b->vy = fmaxf(b->vy - .1875f, -10);
		b->y -= b->vy * U;
		float to = b->x + b->vx * U;
		if (to > ZX(BRIDGE_X + 40) && to < ZX(2850))
			b->x = to;
		if (b->y >= FLOOR) {
			b->y = FLOOR;
			b->shake = 16;
			shout(SFX_BOWSER_LAND, FX_POUND, 0, b->x, b->y);
			go(b, B_JUMP_ED, "kp_jump_ed", false);
		}
		break;
	}
	case B_JUMP_ED:
		if (b->t >= 35)
			go(b, B_WAIT, "kp_wait", true);
		break;
	case B_STRUGGLE: {
		if (b->y < FLOOR)
			b->y = fminf(b->y + 5, FLOOR);
		int gone = (b->t - 20) / 5;                // from the switch towards the other end
		for (int i = 0; i < BRIDGE_PIECES; i++)
			if (gone > BRIDGE_PIECES - 1 - i && b->fall[i] == 0)
				b->fall[i] = .1f;
		if (b->t % 28 == 1)
			shout(SFX_BOWSER_STRUGGLE, -1, 0, b->x, b->y);
		int under = (int)((b->x - ZX(BRIDGE_X)) / (32 * U));
		under = under < 0 ? 0 : under >= BRIDGE_PIECES ? BRIDGE_PIECES - 1 : under;
		if (b->fall[under] > 0 && b->t > 56) {
			go(b, B_FALL, "kp_death2", true);
			b->vy = 0;
			shout(SFX_BOWSER_FALL, -1, 0, b->x, b->y);
			shout(SFX_BOWSER_FALL_VOICE, -1, 0, b->x, b->y);
			ev->score = 5000;
		}
		break;
	}
	case B_FALL:
		b->vy = fmaxf(b->vy - .1875f, -6);
		b->y -= b->vy * U;
		if (b->y > ZY(470)) {
			shout(SFX_BOWSER_CRASH, -1, 0, b->x, ZY(400));
			b->shake = 30;
			go(b, B_GONE, NULL, false);
		}
		break;
	case B_GONE:
		if (b->t == 50)
			b->lady = LADY_LOOKS, b->lady_t = 0;
		if (b->lady == LADY_GONE) {
			go(b, B_GROW, "grow_big", false);
			b->big = true;
			b->x = ZX(2600);
			b->scale = GIANT;
			b->y = LAVA;
			b->left = false;
			b->turn = 0;
			b->shake = 90;
			shout(SFX_BOWSER_RISE, -1, 0, b->x, b->y);
		}
		break;
	case B_GROW:
		if (b->t == 180)
			shout(SFX_BOWSER_BIG_VOICE, -1, 0, b->x, b->y);
		if (b->t >= 346) {
			b->scene = false;
			b->shots = 3 + rnd(4);
			go(b, B_CHASE, "fire1", false);
		}
		break;
	case B_CHASE:                               // one flame after the other
		if (b->t == 49) {
			float x = b->x + 26 * GIANT * U, y = b->y - 38 * GIANT * U, dx = fmaxf(p->x - x, 40), dy = p->y - p->height * .5f - y, d = hypotf(dx, dy);
			flame(b, true, x, y, 3.0f * dx / d, -3.0f * dy / d, 0);
		}
		if (b->t >= 105) {
			if (p->x - b->x > FAR_AHEAD * U)
				go(b, B_LEAP_ST, "jump_st", false);
			else if (--b->shots > 0)
				go(b, B_CHASE, "fire1", false);
			else
				go(b, B_SWING, "break", false);
		}
		break;
	case B_SWING:                               // two blows, each a step on
		b->x = fminf(b->x + .12f * GIANT * U, fminf(p->x - 230 * U, END_X - 330 * U) > b->x ? 1e9f : b->x);
		if (b->t == 47 || b->t == 95)
			shout(SFX_BOWSER_SWING, -1, 0, b->x, b->y);
		if (b->t == 65 || b->t == 130) {
			b->shake = 14;
			shout(SFX_BOWSER_BIG_FOOT, -1, 0, b->x, b->y);
			for (float y = ZY(24); y < ZY(440); y += 48)
				for (float x = b->x; x < fminf(b->x + 40 * GIANT * U, p->x - 90); x += 72)
					if (break_wall(lv, x, y))
						shout(SFX_BOWSER_BREAK, -1, 0, x, y);
		}
		if (b->t >= 170) {
			b->shots = b->x < ZX(4640) ? 3 + rnd(4) : 1 + rnd(2);
			go(b, B_CHASE, "fire1", false);
		}
		break;
	case B_LEAP_ST:
		if (b->t >= 50) {
			go(b, B_LEAP, "jump", false);
			b->vy = 8;
			b->vx = (fminf(p->x - BEHIND * U, END_X - 330 * U) - b->x) / U / 86.0f;      // he is up for 86 frames
			shout(SFX_BOWSER_BIG_JUMP, -1, 0, b->x, b->y);
		}
		break;
	case B_LEAP:
		b->vy = fmaxf(b->vy - .1875f, -10);
		b->y -= b->vy * U;
		b->x += b->vx * U;
		if (b->y >= LAVA) {
			b->y = LAVA;
			b->shake = 30;
			shout(SFX_BOWSER_BIG_LAND, -1, 0, b->x, b->y);
			go(b, B_LEAP_ED, "jump_ed", false);
		}
		break;
	case B_LEAP_ED:
		if (b->t >= 40) {
			b->shots = b->x < ZX(4640) ? 3 + rnd(4) : 1 + rnd(2);
			go(b, B_CHASE, "fire1", false);
		}
		break;
	case B_DIE:                                 // back into the lava
		if (b->t == 90)
			shout(SFX_BOWSER_BIG_LOSE, -1, 0, b->x, b->y);
		if (b->t == 380)
			b->shake = 40, shout(SFX_BOWSER_SINK, -1, 0, b->x, b->y);
		if (b->t == 500) {
			b->peach = PEACH_OPEN, b->peach_t = 0;
			shout(SFX_CAGE_OPEN, -1, 0, END_X, b->cage_y);
		}
		if (b->t >= 880) {
			ev->clear = true;
			ev->score = 10000;
			go(b, B_OVER, NULL, false);
		}
		break;
	}
	for (int i = 0; i < BRIDGE_PIECES; i++)
		if (b->fall[i] > 0) {
			b->fall[i] = fminf(b->fall[i] + .28f, 9);
			b->drop[i] += b->fall[i];
		}
	b->turn = toward(b->turn, b->big ? 60 : b->left ? -60 : 60, 6);

	if (fights && !b->pressed && on_switch(p, SWITCH_X, FLOOR)) {
		b->pressed = true;
		b->scene = true;
		p->y = FLOOR - 12 * U;
		audio_sfx(SFX_SWITCH);
		go(b, B_STRUGGLE, "kp_death1", true);
	}
	b->switch_t += b->pressed;
	lady_step(b);

	if (b->st >= B_CHASE && b->st < B_DIE && on_switch(p, END_X, END_Y)) {
		b->big_pressed = true;
		b->scene = true;
		p->y = END_Y - 12 * U;
		audio_sfx(SFX_SWITCH);
		go(b, B_DIE, "die", false);
		b->x = fmaxf(b->x, END_X - 340 * U);        // he was right behind
		b->y = LAVA;
		for (int i = 0; i < MAX_FLAMES; i++)
			b->flame[i].on = false;
	}
	b->big_switch_t += b->big_pressed;
	b->peach_t++;
	if (b->peach == PEACH_WAITS && b->st >= B_CHASE && b->peach_t > 120 && fabsf(p->x - END_X) < 500)
		b->peach = PEACH_CALLS, b->peach_t = 0, shout(SFX_PEACH_HELP, -1, 0, END_X, b->cage_y);
	else if (b->peach == PEACH_CALLS && b->peach_t > 71)
		b->peach = PEACH_WAITS, b->peach_t = 0;
	else if (b->peach == PEACH_OPEN && b->peach_t > 61)
		b->peach = PEACH_FALLS, b->peach_t = 0, shout(SFX_PEACH_DOWN, -1, 0, END_X, b->cage_y);
	else if (b->peach == PEACH_FALLS) {
		b->peach_x = toward(b->peach_x, 34 * U, .8f);
		b->peach_y = fminf(b->peach_y + 1.4f, END_Y - b->cage_y);
		if (b->peach_y >= END_Y - b->cage_y)
			b->peach = PEACH_LANDS, b->peach_t = 0, shout(SFX_PEACH_LAND, FX_LAND_SMALL, 0, END_X + b->peach_x, END_Y);
	} else if (b->peach == PEACH_LANDS && b->peach_t > 60)
		b->peach = PEACH_HAPPY, b->peach_t = 0;

	if (p->dead || b->scene || b->st == B_SLEEP || b->st >= B_DIE || (b->st >= B_FALL && b->st < B_CHASE))
		return;
	bool in = b->big ? p->x < b->x + 24 * GIANT * U : touches(p, b->x, b->y - 28 * U, 24 * U, 28 * U);
	if (in && p->invuln == 0 && p->star == 0)
		ev->hurt = true;
}

// ---------------------------------------------------------------- drawing

static bool one(const char *arc, const char *model, const char *anim, float x, float y, float scale, float yaw, float frame, bool once)
{
	return act3d_actor(arc, model, anim, x, y, scale, yaw, 0, frame, once);
}

void bowser_draw(Bowser *b, float cam_x, float cam_y)
{
	if (!b->on)
		return;
	if (!b->loaded) {
		b->loaded = true;
		one("koopa", "koopa", "kp_wait", -4000, 0, 1, 0, 0, false);
		one("kameck_princess", "kameck_princess", "cry", -4000, 0, 1, 0, 0, false);
	}
	// What is out of sight costs nothing. He and Kamek are by far the heaviest models of the
	// fight: each gets a new pose every other frame, in turns.
	const float vw = (float)view_w();
	static unsigned beat;
	static float held, lady_held;
	static const char *held_anim;
	static int held_lady;
	beat++;
	float left[1][2], right[1][2], mid[2 * BRIDGE_PIECES][2];
	int n = 0;
	for (int i = 0; i < BRIDGE_PIECES; i++) {
		if (b->drop[i] > 500)
			continue;
		for (int k = 0; k < 2; k++) {
			float x = ZX(BRIDGE_X + 32 * i + 16 * k + 8) - cam_x, y = FLOOR + 8 * U + b->drop[i] - cam_y;
			if (x < -30 || x > vw + 30)
				continue;
			if (i == 0 && k == 0)
				left[0][0] = x, left[0][1] = y, act3d_copies("boss_koopa_lift", "boss_koopa_lift_L", NULL, (const float (*)[2])left, 1, 0, 0);
			else if (i == BRIDGE_PIECES - 1 && k == 1)
				right[0][0] = x, right[0][1] = y, act3d_copies("boss_koopa_lift", "boss_koopa_lift_R", NULL, (const float (*)[2])right, 1, 0, 0);
			else
				mid[n][0] = x, mid[n++][1] = y;
		}
	}
	if (n)
		act3d_copies("boss_koopa_lift", "boss_koopa_lift_M", NULL, (const float (*)[2])mid, n, 0, 0);

	float x = SWITCH_X - cam_x;
	if (x > -80 && x < vw + 80)
		one("switch_koopa", "switch_koopa", "down", x, FLOOR - cam_y, 1, 0, (float)b->switch_t, true);
	x = END_X - cam_x;
	if (x > -120 && x < vw + 120) {
		one("switch_koopa", "switch_koopa", "down", x, END_Y - cam_y, 1, 0, (float)b->big_switch_t, true);
		static const char *const HOW[] = { "cage_wait", "cage_helpme", "cage_fall_st", "cage_fall_md", "cage_fall_ed", "happy" };
		one("peach", "peach", HOW[b->peach], x + b->peach_x, b->cage_y + b->peach_y - cam_y, 1, b->peach >= PEACH_LANDS ? -40 : 0, (float)b->peach_t, b->peach == PEACH_OPEN || b->peach == PEACH_LANDS);
		if (b->peach < PEACH_FALLS)
			one("cage_boss_koopa", "cage_boss_koopa", "open", x, b->cage_y - cam_y, 1, 0, b->peach == PEACH_OPEN ? (float)b->peach_t : 0, true);
	}

	x = b->lady_x - cam_x;
	float y = b->lady_y - cam_y;
	if (x > -100 && x < vw + 100 && b->lady != LADY_GONE) {
		if ((beat & 1) || b->lady != held_lady || (float)b->lady_t < lady_held)
			lady_held = (float)b->lady_t, held_lady = b->lady;
		static const char *const HOW[] = { "cry", "lookback_st", "lookback_st_wait", "lookback_ed" };
		if (b->lady < LADY_IS_KAMEK) {
			one("kameck_princess", "kameck_princess", HOW[b->lady], x, y, 1, b->lady == LADY_CRIES ? 30 : 0, lady_held, b->lady != LADY_CRIES);
		} else {
			float yaw = b->lady == LADY_FLIES ? -90 : 0;
			one("kameck", "kameck", "ride_wait", x, y, 1, yaw, lady_held, false);
			one("kameck", "kameck_broom", "ride_wait_broom", x, y, 1, yaw, lady_held, false);
		}
	}
	x = b->x - cam_x;
	y = b->y - cam_y;
	float reach = 60 + 90 * b->scale;
	if (b->st != B_GONE && b->st != B_OVER && x > -reach && x < vw + reach) {
		if (!(beat & 1) || b->anim != held_anim || b->frame < held)
			held = b->frame, held_anim = b->anim;
		one("koopa", "koopa", b->anim, x, y, b->scale, b->turn, held, !b->loop);
	}
	for (int i = 0; i < MAX_FLAMES; i++)
		if (b->flame[i].on)
			bits_fire_sized(FIRE_BOWSER, b->flame[i].x, b->flame[i].y, b->flame[i].big ? 3.0f : 1.0f);
}
