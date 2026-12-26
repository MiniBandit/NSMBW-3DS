#include "stereo.h"
#include "bosses.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "act3d.h"
#include "audio.h"
#include "bits.h"
#include "demo.h"
#include "enemies.h"

#define U 1.5f                     // pixels to one of the game's units
#define DEG(a) ((a) * 360.0f / 65536.0f)
#define FACE 45.0f

enum { BO_LARRY, BO_WENDY, BO_IGGY, BO_LEMMY, BO_MORTON, BO_ROY, BO_LUDWIG, BO_KAMEK, BO_JR };

// How long the animations are.
typedef struct { u8 jump_st, jump_ed, shell_in, shell_out, throw_st, throw_wait, throw_ed, throw_end, roar_st, roar, esc3; } Lens;

typedef struct {
	const char *name, *shell;
	float gravity;
	float jump[4][2];              // forward and up: when angry an ordinary and the big one, then when not
	int shot;                      // the frame it leaves the wand
	float wide, flat;              // squashed
	int hold;
	float spin;                    // each frame of being squashed, 65536 to the turn
	int fire;
	int voice;                     // the first of SHOT, OUT, HURT, LOSE
	int notice, wake, leave;
	Lens len;
} Koopaling;

static const Koopaling KO[7] = {
	[BO_LARRY] = { "larry", "larry_shell", .1875f, { { 1, 5.5f }, { .8f, 6.5f }, { 1, 6.5f }, { .8f, 7.5f } }, 10, 1.4f, .7f, 30, 10240,
	               FIRE_LARRY, SFX_LARRY_SHOT, SFX_LARRY_NOTICE, SFX_LARRY_WAKE, SFX_LARRY_ESC, { 15, 16, 16, 48, 26, 20, 24, 60, 63, 107, 126 } },
	[BO_WENDY] = { "wendy", "wendy_shell", .1875f, { { 1.2f, 5 }, { 1, 6 }, { 1.5f, 6 }, { 1, 7 } }, 33, 1.4f, .7f, 30, 12288,
	               -1, SFX_WENDY_SHOT, SFX_WENDY_NOTICE, SFX_WENDY_WAKE, SFX_WENDY_ESC, { 15, 15, 16, 61, 38, 26, 75, 26, 60, 130, 141 } },
	[BO_IGGY] = { "iggy", "iggy_shell", .1875f, { { 1.2f, 5.5f }, { 1, 6.5f }, { 1.5f, 5.5f }, { 1.2f, 6.5f } }, 26, 1.3f, .7f, 20, 10240,
	              FIRE_IGGY, SFX_IGGY_SHOT, SFX_IGGY_NOTICE, SFX_IGGY_WAKE, SFX_IGGY_ESC, { 20, 15, 20, 42, 25, 19, 35, 40, 55, 100, 149 } },
	[BO_LEMMY] = { "lemmy", "lemmy_shell", .1875f, { { 1, 5.5f }, { .8f, 6.5f }, { 1, 5.5f }, { .8f, 6.5f } }, 8, 1.6f, .8f, 30, 10650,
	               -1, SFX_LEMMY_SHOT, SFX_LEMMY_NOTICE, SFX_LEMMY_WAKE, SFX_LEMMY_ESC, { 15, 16, 16, 75, 25, 20, 25, 40, 50, 90, 130 } },
	[BO_MORTON] = { "morton", "morton_shell", .3f, { { 1, 4.5f }, { .8f, 9 }, { 1.2f, 5.5f }, { 1, 9 } }, 11, 1.4f, .7f, 30, 8190,
	                FIRE_MORTON, SFX_MORTON_SHOT, SFX_MORTON_NOTICE, SFX_MORTON_WAKE, SFX_MORTON_ESC, { 10, 20, 16, 55, 30, 19, 27, 64, 50, 110, 113 } },
	[BO_ROY] = { "roy", "roy_shell", .3f, { { 1, 5 }, { .9f, 9 }, { 1.2f, 6 }, { 1, 9 } }, 21, 1.25f, .8f, 30, 8190,
	             FIRE_ROY, SFX_ROY_SHOT, SFX_ROY_NOTICE, SFX_ROY_WAKE, SFX_ROY_ESC, { 10, 20, 20, 70, 30, 29, 25, 40, 25, 85, 123 } },
	[BO_LUDWIG] = { "ludwig", "ludwig_shell", .1875f, { { 1.2f, 7 }, { 1.2f, 7 }, { 1.2f, 7 }, { 1.2f, 7 } }, 15, 1.4f, .9f, 30, 8192,
	                FIRE_LUDWIG, SFX_LUDWIG_SHOT, SFX_LUDWIG_NOTICE, SFX_LUDWIG_WAKE, SFX_LUDWIG_ESC, { 15, 21, 20, 44, 22, 25, 28, 33, 60, 135, 126 } },
};
enum { V_SHOT, V_OUT, V_HURT, V_LOSE };

enum {
	S_SLEEP, S_WALK_IN, S_KAMEK_RIDES, S_KAMEK_FLIES, S_ROAR_ST, S_ROAR,         // before
	S_READY, S_SEARCH, S_ATTACK, S_ATTACK_END, S_JUMP_ST, S_JUMP, S_LAND,         // what they all do
	S_SPIN, S_HANG, S_DROP, S_QUAKE,                                             // Roy and Morton come down
	S_HIT, S_SHELL_ST, S_SHELL, S_SHELL_ED, S_SHELL_OUT,
	S_FLAP, S_FALL, S_STOMP,                                                      // Ludwig treads the air
	S_CHASE,                                                                      // Lemmy on his ball
	S_PIPE_IN, S_HIDE, S_PEEK, S_PIPE_OUT, S_CEILING,                            // Roy and the pipes
	S_DRIVE,                                                                      // Iggy's sled
	S_DOWN, S_FELL, S_GET_UP, S_RUN, S_KEY, S_OVER,                               // beaten
	K_AWAY, K_APPEAR, K_AIM, K_SHOOT, K_REST, K_LEAVE, K_HIT,                     // Kamek
	J_FLY, J_FIRE, J_THRUST, J_BOMB, J_HIT,                                      // the clown car
};

enum { SH_MAGIC, SH_RING, SH_BALL, SH_HOMING, SH_BREATH, SH_BOMB };

static int rnd(int n)
{
	static u32 seed = 0x2F6E2B1;
	seed = seed * 1103515245u + 12345u;
	return (int)((seed >> 16) % (u32)n);
}

static float toward(float a, float to, float by) { return fabsf(to - a) <= by ? to : a + (to > a ? by : -by); }

static void set(Bosses *b, const char *anim, bool loop)
{
	b->anim = anim;
	b->frame = 0;
	b->rate = 1;
	b->loop = loop;
}

static void say(const Bosses *b, int sfx) { shout(sfx, -1, 0, b->x, b->y); }

// ---------------------------------------------------------------- start

static int koopaling_of(int type, bool *castle)
{
	static const u16 ID[7][2] = { { 189, 192 }, { 336, 375 }, { 337, 372 }, { 340, 381 }, { 344, 349 }, { 347, 364 }, { 348, 365 } };
	for (int i = 0; i < 7; i++)
		for (int k = 0; k < 2; k++)
			if (ID[i][k] == type) {
				*castle = k;
				return i;
			}
	*castle = false;
	return type == 383 ? BO_KAMEK : type == 211 || type == 405 || type == 406 ? BO_JR : -1;
}

bool bosses_handles(int type)
{
	bool c;
	return koopaling_of(type, &c) >= 0 || type == 363 || type == 407 || type == 409 || type == 427;
}

static void piece(Bosses *b, float x, float y, float hw, int delay)
{
	if (b->nblock < MAX_BOSS_BLOCKS)
		b->block[b->nblock++] = (BossBlock){ .x = x, .y = y, .hw = hw, .delay = delay };
}

void bosses_init(Bosses *b, const Level *lv)
{
	memset(b, 0, sizeof *b);
	b->pool = -1;
	const LvSprite *at = NULL;
	for (int i = 0; i < lv->nspr && !at; i++) {
		bool castle;
		int who = koopaling_of(lv->spr[i].type, &castle);
		if (who < 0)
			continue;
		at = &lv->spr[i];
		b->who = (u8)who;
		b->castle = castle;
		b->variant = at->type == 405 ? 1 : at->type == 406 ? 2 : 0;
	}
	if (!at)
		return;
	b->on = true;
	b->world = atoi(lv->name);
	b->x = b->ox = at->x + 12.0f;
	b->y = b->oy = at->y + 24.0f;
	b->left = true;
	b->turn = -FACE;
	b->squash = 1;
	b->alpha = 1;
	b->cx = b->who == BO_JR && b->variant < 2 ? b->x - 180.0f : b->who == BO_KAMEK ? b->x + 372.0f : b->x;
	// the middle of the room has its own sprite
	float near = 600;
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *s = &lv->spr[i];
		if (s->type == 436 && fabsf(s->x - b->x) < near && b->who <= BO_LUDWIG && fabsf(s->y - b->y) < 900) {
			near = fabsf(s->x - b->x);
			b->cx = s->x;
		}
	}
	b->left_wall = b->cx - 176.0f * U;
	b->right_wall = b->cx + 176.0f * U;
	b->floor = b->y;
	if (b->castle) {
		// they are listed at the room's top; the floor is found on the way in
		CollMap cm = { lv->coll, lv->heights, lv->w, lv->h, NULL, 0 };
		float g = coll_ground(&cm, b->cx - 200.0f * U, at->y + 190.0f, at->y + 420.0f);
		b->floor = g > 0 ? g : at->y + 288.0f;
		b->x = b->cx + 96.0f * U;
		b->y = b->floor;
	}
	if (b->who <= BO_LUDWIG && !(b->castle && b->who != BO_LUDWIG && b->who != BO_WENDY)) {
		// the platform he fights on ends before the walls do
		CollMap cm = { lv->coll, lv->heights, lv->w, lv->h, NULL, 0 };
		for (int side = -1; side <= 1; side += 2) {
			float x = b->cx;
			while (fabsf(x + (float)side * 6 - b->cx) < 176.0f * U && fabsf(coll_ground(&cm, x + (float)side * 6, b->floor - 6, b->floor + 6) - b->floor) < 7)
				x += (float)side * 6;
			if (fabsf(x - b->cx) > 60)
				*(side < 0 ? &b->left_wall : &b->right_wall) = x;
		}
	}
	if (b->castle) {
		switch (b->who) {
		case BO_LARRY: {           // five blocks, every other one going the other way (0x809fcb74)
			static const float X[5] = { -144, -72, 0, 72, 144 }, W[5] = { 32, 40, 32, 40, 32 };
			for (int i = 0; i < 5; i++)
				piece(b, b->cx + X[i] * U, b->floor + 16.0f * U, W[i] * U, 0);
			break;
		}
		case BO_ROY: {             // five pipes out of the ceiling (0x80a383a4)
			static const float Y[5] = { 96, 64, 80, 48, 96 };
			static const int D[5] = { 45, 16, 75, 60, 30 };
			for (int i = 0; i < 5; i++)
				piece(b, b->cx + (-128.0f + 64.0f * (float)i) * U, at->y + (Y[i] - 32.0f) * U, 32 * U, D[i]);
			break;
		}
		case BO_MORTON:            // six piles (0x80d7e4c0)
			for (int i = 0; i < 6; i++)
				piece(b, b->cx + (-153.33f + 61.333f * (float)i) * U, b->floor, 30.667f * U, 0);
			break;
		case BO_LEMMY:
			piece(b, b->cx, b->floor, 184 * U, 0);
			break;
		case BO_LUDWIG:            // three lifts (0x80d7a6f0)
			for (int i = 0; i < 3; i++) {
				piece(b, b->cx + 112.0f * (float)(i - 1) * U, b->floor - 48.0f * U, 34 * U, 0);
				b->block[i].phase = i == 1 ? 120.0f : 0;
			}
			break;
		}
	}
	audio_need(SFX_BOSS_JUMP, SFX_BOSS_MAGIC);
	audio_need(SFX_BOSS_BIG_JUMP, SFX_BOSS_MAGIC_GONE);
	if (b->who <= BO_LUDWIG) {
		audio_need(KO[b->who].voice, KO[b->who].voice + V_LOSE);
		audio_need(KO[b->who].notice, KO[b->who].leave);
	}
	switch (b->who) {
	case BO_LEMMY:  audio_need(SFX_LEMMY_BOUND, SFX_LEMMY_RUSH); break;
	case BO_WENDY:  audio_need(SFX_WENDY_BOUND, SFX_WENDY_WATER_DOWN); break;
	case BO_IGGY:   audio_need(SFX_IGGY_BARK, SFX_IGGY_SLED); break;
	case BO_ROY:    audio_need(SFX_ROY_PIPE, SFX_ROY_PIPE); break;
	case BO_MORTON: audio_need(SFX_MORTON_SHAKE, SFX_MORTON_SHAKE); break;
	case BO_LUDWIG: audio_need(SFX_LUDWIG_FLAP, SFX_LUDWIG_FLAP); break;
	case BO_KAMEK:  audio_need(SFX_KAMEK_APP, SFX_KAMEK_HURT); break;
	case BO_JR:     audio_need(SFX_JR_JUMP, SFX_JR_LOSE); audio_need(SFX_CAR_RISE, SFX_CAR_BOMB_BURST); break;
	}
	if (b->castle)
		audio_need(SFX_KAMEK_APP, SFX_KAMEK_HURT), audio_need(SFX_KAMEK_FLY, SFX_BOSS_KEY);
	set(b, b->who == BO_KAMEK ? "wait" : b->who == BO_JR ? "clown_wait" : "wait", true);
}

// ---------------------------------------------------------------- the room

static bool room_moves(const Bosses *b) { return b->st >= S_READY; }

static void room_step(Bosses *b)
{
	for (int i = 0; i < b->nblock; i++) {
		BossBlock *k = &b->block[i];
		float old = k->y;
		switch (b->who) {
		case BO_LARRY:
			if (room_moves(b) && b->st < S_DOWN)
				k->phase += i & 1 ? -2.0f : 2.0f;
			k->y = toward(k->y, b->floor + (b->magic && b->st < S_DOWN ? 16.0f - 32.0f * sinf(k->phase * 0.0174533f) : 0) * U, 2.0f * U);
			break;
		case BO_MORTON:
			k->y = toward(k->y, b->floor + b->dent[i] * U, (b->dent[i] != 0 ? 4.0f : 1.2f) * U);
			break;
		case BO_LUDWIG:
			if (room_moves(b)) {
				k->phase += 1.0f;
				k->y = b->floor - (72.0f + 24.0f * sinf(k->phase * 0.0174533f)) * U;
			}
			break;
		}
		k->dy = k->y - old;
	}
	if (b->who == BO_WENDY && b->castle && room_moves(b) && b->st < S_DOWN) {
		// (0x8094d4a0 and on) the pipes pour, the room fills, stays full and drains again
		static const int LONG[4] = { 300, 75, 800, 100 };
		b->water_t++;
		float low = b->floor + 24.0f * U, high = b->floor - 96.0f * U;
		switch (b->water_st) {
		case 0:
			b->water = 0;
			break;
		case 1:
			if (b->water_t == 1) {
				b->water = low;
				shout(SFX_WENDY_WATER_UP, -1, 0, b->cx, b->floor);
			}
			b->water = fmaxf(b->water - 2.0f * U, high);
			break;
		case 3:
			if (b->water_t == 1)
				shout(SFX_WENDY_WATER_DOWN, -1, 0, b->cx, b->floor);
			b->water = fminf(b->water + 1.4f * U, low);
			break;
		}
		if (b->water_t >= LONG[b->water_st])
			b->water_t = 0, b->water_st = (b->water_st + 1) & 3;
	}
	if (b->st >= S_DOWN && b->water > 0 && (b->water += 2.0f * U) > b->floor + 40.0f)
		b->water = 0;
	if (b->shake > 0)
		b->shake--;
}

int bosses_movers(Bosses *b, Mover *mv, int n, int max)
{
	if (!b->on)
		return n;
	room_step(b);
	if (b->castle && (b->who == BO_ROY || (b->who == BO_LUDWIG && !b->magic)))
		return n;                      // the pipes hang out of reach
	for (int i = 0; i < b->nblock && n < max; i++) {
		const BossBlock *k = &b->block[i];
		float deep = b->who == BO_LUDWIG ? 20.0f * U : 240.0f;
		mv[n++] = (Mover){ .solid = true, .x0 = k->x - k->hw, .x1 = k->x + k->hw, .top = k->y, .bottom = k->y + deep, .dy = k->dy };
	}
	return n;
}

// ---------------------------------------------------------------- shots

static BossShot *shoot(Bosses *b, int kind, float x, float y, float vx, float vy)
{
	for (int i = 0; i < MAX_BOSS_SHOTS; i++)
		if (!b->shot[i].on) {
			b->shot[i] = (BossShot){ true, (u8)kind, x, y, vx, vy, 0, 0 };
			return &b->shot[i];
		}
	return NULL;
}

// At him, no steeper than the game allows: 67 degrees up, 45 down. add: degrees to the side.
static void aim(Bosses *b, const Player *p, int kind, float from_y, float speed, float add)
{
	float sx = b->x + (b->left ? -14.0f : 14.0f) * U, sy = b->y - from_y * U;
	float dx = fabsf(p->x - sx), dy = sy - (p->y - p->height * 0.5f);
	float a = atan2f(dy, fmaxf(dx, 1.0f)) * 57.29578f;
	a = fmaxf(-45.0f, fminf(67.0f, a)) + add;
	a *= 0.0174533f;
	shoot(b, kind, sx, sy, cosf(a) * speed * (b->left ? -1.0f : 1.0f), sinf(a) * speed);
}

static bool touches(const Player *p, float l, float t, float r, float d)
{
	const float hw = PLAYER_HALF_W - 3.0f;
	return p->x + hw > l && p->x - hw < r && p->y - 2.0f > t && p->y - p->height + 4.0f < d;
}

static void shots_step(Bosses *b, const Player *p, const CollMap *cm, BossEvents *ev)
{
	bool hum = false;
	for (int i = 0; i < MAX_BOSS_SHOTS; i++) {
		BossShot *s = &b->shot[i];
		if (!s->on)
			continue;
		s->t++;
		float r = s->kind == SH_RING ? 10 : s->kind == SH_BALL ? 12 : s->kind == SH_BREATH ? 9 : s->kind == SH_BOMB ? 26 : 6;
		bool wall = s->x < b->left_wall + r || s->x > b->right_wall - r;
		float g = coll_ground(cm, s->x, s->y - 8.0f, s->y + (r - fminf(s->vy, 0)) * U);
		switch (s->kind) {
		case SH_HOMING: {                  // Ludwig's: turns after him, 210 of 65536 a frame
			if (s->t > 16 && s->t < 600) {
				float a = atan2f(s->vy, s->vx), to = atan2f(s->y - (p->y - p->height / 2), p->x - s->x);
				float d = remainderf(to - a, 6.2831853f), m = 210.0f * 9.58738e-5f, v = hypotf(s->vx, s->vy);
				a += d > m ? m : d < -m ? -m : d;
				s->vx = cosf(a) * v;
				s->vy = sinf(a) * v;
			}
		}   // fall through
		case SH_MAGIC:
		case SH_BREATH:
			if (s->t > 16 && ((wall && b->who != BO_JR) || (g >= 0 && s->vy <= 0) || s->t > 400)) {
				s->on = false;
				shout(SFX_BOSS_MAGIC_GONE, FX_FIREBALL_HIT, 0, s->x, s->y);
			}
			hum = true;
			break;
		case SH_RING:                      // comes back from every wall
			if (wall && (s->x < b->cx) == (s->vx < 0)) {
				s->vx = -s->vx;
				shout(SFX_WENDY_BOUND, -1, 0, s->x, s->y);
			}
			if ((g >= 0 && s->vy < 0) || (s->y < b->floor - 176.0f * U && s->vy > 0)) {
				s->vy = -s->vy;
				shout(SFX_WENDY_BOUND, -1, 0, s->x, s->y);
			}
			s->spin += 4.0f;
			if (s->t > 480)
				s->on = false;
			break;
		case SH_BALL:                      // Lemmy's: hops along the floor
			s->vy = fmaxf(s->vy - .15f, -4.0f);
			if (g >= 0 && s->vy < 0) {
				s->y = g - r * U;
				s->vy = fmaxf(-s->vy * .8f, 1.5f);
				shout(SFX_LEMMY_BOUND, -1, 0, s->x, s->y);
			}
			s->spin += s->vx * 5.0f;
			if ((wall && (s->x < b->cx) == (s->vx < 0)) || s->t > 600)
				s->on = false;
			break;
		case SH_BOMB:
			s->vy = fmaxf(s->vy - .1875f, -4.0f);
			if (g >= 0 && s->vy < 0) {
				s->y = g - r * U;
				s->vy = -s->vy * .5f;
				s->vx *= .5f;
			}
			if (s->t > 150) {
				s->on = false;
				shout(SFX_CAR_BOMB_BURST, FX_BURST, 0, s->x, s->y);
				if (hypotf(p->x - s->x, p->y - p->height / 2 - s->y) < 48.0f * U)
					ev->hurt = true;
			}
			break;
		}
		if (!s->on)
			continue;
		s->x += s->vx * U;
		s->y -= s->vy * U;
		if (s->y > b->floor + 400 || fabsf(s->x - b->cx) > 420)
			s->on = false;
		if (!p->dead && !b->scene && p->invuln == 0 && p->star == 0 && touches(p, s->x - r * U, s->y - r * U, s->x + r * U, s->y + r * U)) {
			ev->hurt = true;
			if (s->kind != SH_RING && s->kind != SH_BALL && s->kind != SH_BOMB)
				s->on = false;
		}
	}
	audio_sfx_while(b->who == BO_KAMEK ? SFX_KAMEK_MAGIC : SFX_BOSS_MAGIC, hum && b->who != BO_JR);
}

// ---------------------------------------------------------------- states

static void face(Bosses *b, float x) { b->left = x < b->x; }
static bool angry(const Bosses *b) { return b->hits >= 2; }

static void go(Bosses *b, int st)
{
	const Koopaling *k = b->who <= BO_LUDWIG ? &KO[b->who] : NULL;
	b->st = st;
	b->t = b->step = 0;
	b->rate = 1;
	switch (st) {
	case S_ROAR_ST:
		set(b, "demo_battleA_st", false);
		say(b, k->wake);
		break;
	case S_ROAR:
		set(b, "demo_battleA", false);
		say(b, k->notice);
		break;
	case S_READY:
		set(b, "wait", true);
		b->vx = 0;
		b->shots = angry(b) ? 1 : 2;
		b->shelled = false;
		break;
	case S_SEARCH:
		set(b, "throw_st", false);
		break;
	case S_ATTACK:
		set(b, "throw_ed", false);
		break;
	case S_ATTACK_END:
		set(b, "throw_ed_wait", true);
		b->jumps = rnd(3) + 1;
		break;
	case S_JUMP_ST:
		set(b, "jump_st", false);
		break;
	case S_JUMP: {
		bool big = b->jumps <= 1;
		const float *v = k->jump[(angry(b) ? 0 : 2) + big];
		bool heavy = big && (b->who == BO_ROY || b->who == BO_MORTON);
		set(b, b->who == BO_LUDWIG ? "jump_HB1" : heavy ? "jump_quake1" :
		       big && (b->who == BO_LARRY || b->who == BO_WENDY || b->who == BO_IGGY) ? "jumpB" : "jumpA", false);
		b->vx = b->left ? -v[0] : v[0];
		b->vy = v[1];
		b->jumps--;
		b->pick = big;
		say(b, big ? SFX_BOSS_BIG_JUMP : SFX_BOSS_JUMP);
		break;
	}
	case S_LAND:
		set(b, "jump_ed", false);
		b->vx = 0;
		shout(b->who == BO_ROY || b->who == BO_MORTON ? SFX_BOSS_FAT_LAND : SFX_BOSS_LAND, FX_LAND, 0, b->x, b->y);
		break;
	case S_SPIN:
		b->vx = b->vy = 0;
		break;
	case S_DROP:
		set(b, "jump_quake2", true);
		b->roll = 0;
		break;
	case S_QUAKE:
		set(b, "jump_quake_ed", false);
		b->shake = 20;
		shout(SFX_BOSS_QUAKE, FX_POUND, 0, b->x, b->y);
		if (b->who == BO_MORTON && b->castle) {
			// the pile under him goes in, the two next to it come up
			for (int i = 0; i < b->nblock; i++)
				if (fabsf(b->block[i].x - b->x) <= b->block[i].hw) {
					b->dent[i] = 22;
					if (i > 0) b->dent[i - 1] = -22;
					if (i + 1 < b->nblock) b->dent[i + 1] = -22;
				}
			shout(SFX_MORTON_SHAKE, -1, 0, b->x, b->y);
		}
		break;
	case S_HIT:
		memset(b->dent, 0, sizeof b->dent);
		set(b, "damage_s", false);
		b->vx = b->vy = 0;
		b->roll = 0;
		say(b, k->voice + V_HURT);
		break;
	case S_SHELL_ST:
		set(b, "shell_in", false);
		b->spin = b->spin_v = 0;
		b->vy = 6.25f;
		b->shelled = false;
		say(b, SFX_BOSS_SHELL);
		break;
	case S_SHELL:
		b->shelled = true;
		b->vx = 0;
		b->wait = 200 + (b->castle && b->who == BO_ROY ? 100 : 0);
		break;
	case S_SHELL_OUT:
		b->shelled = false;
		b->spin = 0;
		b->vx = 0;
		set(b, "shell_out", false);
		say(b, k->voice + V_OUT);
		say(b, SFX_BOSS_SHELL_OUT);
		break;
	case S_FLAP:
		set(b, "jump_HB2", true);
		say(b, SFX_LUDWIG_FLAP);
		break;
	case S_FALL:
		set(b, "jump_HB3", false);
		break;
	case S_CHASE:
		set(b, "chase", true);
		say(b, SFX_LEMMY_RUSH);
		b->wait = 240;
		break;
	case S_PIPE_IN:
		set(b, "pipe_in_st", false);
		say(b, SFX_ROY_PIPE);
		break;
	case S_HIDE:
		b->wait = 36 + rnd(37);
		break;
	case S_PEEK:
		set(b, "pipe_out", false);
		b->wait = 45 + 15 * rnd(4);
		break;
	case S_PIPE_OUT:
		set(b, "pipe_quake2", false);
		b->vy = 0;
		break;
	case S_DRIVE:
		set(b, "sled_wait", true);
		b->wait = 180;
		b->vx = b->left ? -1 : 1;
		b->shelled = false;
		break;
	case S_DOWN:
		memset(b->dent, 0, sizeof b->dent);
		set(b, "damage", true);
		b->vx = b->x < b->cx ? .8f : -.8f;
		b->vy = 6;
		b->shelled = false;
		b->roll = 0;
		say(b, SFX_BOSS_LAST);
		if (k)
			say(b, k->voice + V_LOSE);
		break;
	case S_FELL:
		set(b, "demo_escapeA1", false);
		break;
	case S_GET_UP:
		set(b, "demo_escapeA2", false);
		break;
	case S_RUN:
		set(b, "demo_escapeA3", false);
		break;
	case S_KEY:
		b->key = true;
		b->key_x = b->cx;
		b->key_y = b->floor - 200.0f * U;
		b->key_v = 0;
		shout(SFX_BOSS_KEY, -1, 0, b->key_x, b->key_y);
		break;

	case K_AWAY:
		b->alpha = 0;
		b->wait = 90;
		break;
	case K_APPEAR:
		set(b, "appear", false);
		say(b, SFX_KAMEK_APP);
		break;
	case K_AIM:
		set(b, "throw_st_wait", true);
		b->wait = angry(b) ? 45 : 60;
		break;
	case K_SHOOT:
		set(b, "throw_ed", false);
		break;
	case K_REST:
		set(b, "throw_ed_wait", true);
		b->wait = angry(b) ? 30 : 60;
		break;
	case K_LEAVE:
		set(b, "disappear", false);
		say(b, SFX_KAMEK_GONE);
		break;
	case K_HIT:
		set(b, "damage_s", false);
		say(b, SFX_KAMEK_HURT);
		break;

	case J_FLY:
		set(b, "clown_wait", true);
		b->wait = 180 - 30 * b->hits;
		break;
	case J_FIRE:
		set(b, "clown_fire", false);
		b->vx = 0;
		break;
	case J_THRUST:
		set(b, "clown_squat", true);
		b->vx = 0;
		say(b, SFX_CAR_ACC);
		break;
	case J_BOMB:
		set(b, "clown_fire", false);
		b->vx = 0;
		break;
	case J_HIT:
		set(b, "clown_damage_s", false);
		b->vx = 0;
		b->vy = 0;
		say(b, SFX_JR_HURT);
		break;
	}
}

// Moves him; true: he stands (or comes down) on something.
static bool move(Bosses *b, const CollMap *cm, float gravity, float most)
{
	float edge = (b->who == BO_JR ? 24.0f : 14.0f) * U;
	b->vy = fmaxf(b->vy - gravity, -most);
	b->x = fmaxf(b->left_wall + edge, fminf(b->right_wall - edge, b->x + b->vx * U));
	float ny = b->y - b->vy * U, g = -1;
	if (b->vy <= 0)
		g = coll_ground(cm, b->x, b->y - 14.0f, ny + 3.0f);
	b->ground = g >= 0;
	b->y = b->ground ? g : ny;
	if (b->ground)
		b->vy = 0;
	else if (b->y > b->floor + 120.0f && b->st < S_DOWN) {      // into the lava: out he comes
		b->x = b->cx;
		b->y = b->floor - 8;
		b->vy = 6;
	}
	return b->ground;
}

static bool ended(const Bosses *b, int len) { return b->frame >= (float)len; }

static void release(Bosses *b, const Player *p)
{
	const Koopaling *k = &KO[b->who];
	say(b, k->voice + V_SHOT);
	float v = b->castle || angry(b) ? 2.0f : 1.3333f;
	switch (b->who) {
	case BO_WENDY:
		for (int i = 0; i < (b->castle ? 3 : 1); i++)
			aim(b, p, SH_RING, 24, 1.2f, b->castle ? 30.0f * (float)i - 10.0f : 25.0f);
		break;
	case BO_LEMMY: {
		int n = b->castle ? 3 : 1;
		for (int i = 0; i < n; i++)
			shoot(b, SH_BALL, b->x + (b->left ? -20.0f : 20.0f), b->y - 46.0f * U,
			      (b->left ? -1.1f : 1.1f) * (1.0f - .35f * (float)i), 2.0f);
		break;
	}
	case BO_LUDWIG:
		if (b->castle)
			for (int i = -1; i <= 1; i++)
				aim(b, p, SH_MAGIC, 24, 2.0f, 22.5f * (float)i);
		else
			aim(b, p, SH_HOMING, 24, 1.6f, 0);
		break;
	default:
		aim(b, p, SH_MAGIC, 24, v, 0);
		break;
	}
}

static void next_jump(Bosses *b, const Player *p)
{
	if (b->jumps > 0) {
		face(b, p->x);
		if (b->who == BO_LEMMY)
			go(b, S_CHASE);
		else
			go(b, S_JUMP_ST);
	} else {
		go(b, b->castle && b->who == BO_IGGY ? S_DRIVE : S_READY);
	}
}

static void koopaling(Bosses *b, Player *p, const CollMap *cm)
{
	const Koopaling *k = &KO[b->who];
	const Lens *n = &k->len;
	const float edge = (b->who == BO_LEMMY ? 136.0f : 104.0f) * U;
	b->turn = toward(b->turn, b->left ? -FACE : FACE, DEG(b->st == S_JUMP ? 1024.0f : b->who == BO_LEMMY ? 4096.0f : 2048.0f));
	switch (b->st) {
	case S_READY:
		move(b, cm, .1875f, 4);
		face(b, p->x);
		if (b->ground && fabsf(b->turn - (b->left ? -FACE : FACE)) < 1.0f && b->t > 10)
			go(b, S_SEARCH);
		break;
	case S_SEARCH:
		move(b, cm, .1875f, 4);
		face(b, p->x);
		if (b->step == 0 && ended(b, n->throw_st)) {
			set(b, "throw_st_wait", true);
			b->step = 1;
			b->wait = b->who == BO_LARRY || b->who == BO_MORTON || b->who == BO_LEMMY ? 60 : b->who == BO_LUDWIG ? 15 : 0;
			b->wait = b->wait > n->throw_wait ? b->wait : n->throw_wait;
			if (angry(b))
				b->wait /= 2;
		} else if (b->step == 1 && --b->wait <= 0)
			go(b, S_ATTACK);
		break;
	case S_ATTACK:
		move(b, cm, .1875f, 4);
		if ((int)b->frame == k->shot && b->step == 0) {
			b->step = 1;
			release(b, p);
		}
		if (ended(b, n->throw_ed)) {
			if (--b->shots > 0)
				b->st = S_READY, b->t = 11, b->step = 0;      // and the same again
			else
				go(b, S_ATTACK_END);
		}
		break;
	case S_ATTACK_END:
		move(b, cm, .1875f, 4);
		if (b->t >= (b->who == BO_LUDWIG ? 16 : 40))
			next_jump(b, p);
		break;
	case S_JUMP_ST:
		move(b, cm, .1875f, 4);
		if (ended(b, n->jump_st)) {
			if (b->who == BO_ROY && b->castle && b->jumps <= 1) {
				// up into the nearest pipe
				b->pick = 0;
				for (int i = 1; i < b->nblock; i++)
					if (fabsf(b->block[i].x - b->x) < fabsf(b->block[b->pick].x - b->x))
						b->pick = i;
				b->jumps = 0;
				b->vy = 9;
				b->vx = (b->block[b->pick].x - b->x) / U / 24.0f;
				go(b, S_PIPE_IN);
				break;
			}
			go(b, S_JUMP);
			if (b->castle && (b->who == BO_LARRY || b->who == BO_MORTON)) {      // from the middle of one to another's
				int at = 0;
				for (int i = 1; i < b->nblock; i++)
					if (fabsf(b->block[i].x - b->x) < fabsf(b->block[at].x - b->x))
						at = i;
				int to = b->left ? at - 1 : at + 1;
				to = to < 0 ? 1 : to >= b->nblock ? b->nblock - 2 : to;
				float air = 2.0f * b->vy / k->gravity;
				b->vx = (b->block[to].x - b->x) / U / fmaxf(air, 20.0f);
			}
		}
		break;
	case S_JUMP:
		if (b->who == BO_LUDWIG) {
			move(b, cm, .1875f, 4);
			if (b->vy < 0 && b->y > b->floor - 120.0f * U)
				b->jumps = rnd(3) + 3, go(b, S_FLAP);
			break;
		}
		move(b, cm, k->gravity, 6);
		if (b->pick && b->vy <= 0 && !b->ground && (b->who == BO_ROY || b->who == BO_MORTON))
			go(b, S_SPIN);
		else if (b->ground)
			go(b, S_LAND);
		break;
	case S_LAND:
		move(b, cm, .1875f, 4);
		if (ended(b, n->jump_ed))
			next_jump(b, p);
		break;
	case S_SPIN:
		b->roll += DEG(6544.0f) * (b->left ? -1.0f : 1.0f);
		if (b->t >= 10)
			go(b, S_HANG);
		break;
	case S_HANG:
		if (b->t >= 5)
			go(b, S_DROP);
		break;
	case S_DROP:
		if (move(b, cm, .3f, 6)) {
			go(b, S_QUAKE);
			if (p->on_ground && !p->dead)
				b->stun = 60;
		}
		break;
	case S_QUAKE:
		move(b, cm, .1875f, 4);
		if (b->t >= (b->castle && b->who == BO_MORTON ? 210 : 60)) {
			memset(b->dent, 0, sizeof b->dent);
			go(b, S_READY);
		}
		break;

	case S_HIT: {                      // flat as a pancake, then back
		if (b->t < 6)
			b->squash = toward(b->squash, k->flat, .1f);
		else if (b->t >= k->hold - 4)
			b->squash = toward(b->squash, 1, .1f);
		b->turn += DEG(k->spin) * (b->t < k->hold ? 1.0f : 0);
		move(b, cm, .1875f, 4);
		if (b->t >= k->hold + 4) {
			b->squash = 1;
			b->turn = remainderf(b->turn, 360.0f);
			go(b, S_SHELL_ST);
		}
		break;
	}
	case S_SHELL_ST:
		if (ended(b, n->shell_in))
			b->shelled = true;
		b->spin_v = fminf(b->spin_v + 512, 6144);
		b->spin += DEG(b->spin_v);
		if (move(b, cm, .275f, 4) && b->shelled)
			go(b, S_SHELL);
		break;
	case S_SHELL: {
		// back and forth between two lines, turning round where it has slowed down
		float top = b->castle && b->who == BO_LARRY ? 1.6f : b->castle && b->who == BO_ROY ? 2.0f : 2.5f;
		if (b->t == 1)
			b->left = p->x < b->x;
		if (b->left ? b->x < b->cx - edge : b->x > b->cx + edge) {
			b->vx = toward(b->vx, 0, .3f);
			if (b->vx == 0)
				b->left = !b->left;
		} else {
			b->vx = toward(b->vx, b->left ? -top : top, .1f);
		}
		b->spin += DEG(b->spin_v);
		b->roll = toward(b->roll, b->vx * -3.0f, 1.0f);
		move(b, cm, .275f, 4);
		if (b->t >= b->wait)
			go(b, S_SHELL_ED);
		break;
	}
	case S_SHELL_ED:
		b->spin_v = fmaxf(b->spin_v - 96, 1024);
		b->vx = toward(b->vx, 0, .05f);
		b->spin += DEG(b->spin_v);
		b->roll = toward(b->roll, 0, 1.0f);
		move(b, cm, .275f, 4);
		if (b->t > 40 && fabsf(b->vx) < .2f && b->ground)
			go(b, S_SHELL_OUT);
		break;
	case S_SHELL_OUT:
		face(b, p->x);
		move(b, cm, .1875f, 4);
		if (ended(b, n->shell_out))
			go(b, b->castle && b->who == BO_IGGY ? S_DRIVE : S_READY);
		break;

	case S_FLAP:                       // Ludwig: up and towards him
		face(b, p->x);
		b->vx = toward(b->vx, b->left ? -1.2f : 1.2f, .05f);
		b->x += b->vx * U;
		b->vy = toward(b->vy, 1.2f, .2f);
		b->y = fmaxf(b->y - b->vy * U, b->floor - 112.0f * U);
		b->x = fmaxf(b->left_wall + 30, fminf(b->right_wall - 30, b->x));
		if (b->t >= 30)
			go(b, S_FALL);
		break;
	case S_FALL:
		b->x += b->vx * U;
		b->vy = fmaxf(b->vy - .1f, -1.5f);
		b->y -= b->vy * U;
		b->x = fmaxf(b->left_wall + 30, fminf(b->right_wall - 30, b->x));
		if (fabsf(p->x - b->x) < 24.0f * U && p->y > b->y && b->jumps < 3) {
			b->vy = 3;
			go(b, S_STOMP);
		} else if (b->t >= 24) {
			if (--b->jumps > 0)
				go(b, S_FLAP);
			else
				go(b, S_STOMP);
		}
		break;
	case S_STOMP:
		b->vx = 0;
		b->jumps = 0;
		if (move(b, cm, .25f, 6))
			go(b, S_LAND);
		break;

	case S_CHASE: {                    // Lemmy rolls after him, brakes and turns
		float top = angry(b) ? 2.5f : 2.0f;
		if (b->t < b->wait) {
			if (b->left ? b->x < b->cx - edge : b->x > b->cx + edge)
				b->left = !b->left;
			b->vx = toward(b->vx, b->left ? -top : top, .1f);
		} else {
			b->vx = toward(b->vx, 0, .1f);
			if (b->vx == 0)
				b->jumps = 0, go(b, S_READY);
		}
		b->spin += b->vx * U / (24.0f * U) * 57.3f;
		if (b->castle && b->ground && b->t % 75 == 74 && b->t < b->wait) {
			b->vy = 5.5f;
			say(b, SFX_BOSS_JUMP);
		}
		move(b, cm, .1875f, 4);
		break;
	}

	case S_PIPE_IN: {
		b->x = toward(b->x, b->block[b->pick].x, 4);
		if (b->step == 0) {
			b->y -= b->vy * U;
			b->vy = fmaxf(b->vy - .2f, 3);
			if (b->y < b->block[b->pick].y - 20.0f)
				b->step = 1, b->t = 0;
		} else if (b->t > 20)
			go(b, S_HIDE);
		break;
	}
	case S_HIDE:
		if (b->t >= b->wait) {           // out of the pipe over his head, or any other
			b->pick = rnd(b->nblock);
			if (rnd(2))
				for (int i = 0; i < b->nblock; i++)
					if (fabsf(b->block[i].x - p->x) < fabsf(b->block[b->pick].x - p->x))
						b->pick = i;
			b->x = b->block[b->pick].x;
			b->y = b->block[b->pick].y;
			b->jumps = rnd(5);
			go(b, S_PEEK);
		}
		break;
	case S_PEEK:
		if (b->step == 0 && ended(b, 25))
			set(b, "pipe_wait", true), b->step = 1;
		if (b->t >= b->wait) {
			if (b->jumps > 0 && rnd(2)) {    // only teasing
				b->jumps--;
				go(b, S_HIDE);
			} else
				go(b, S_PIPE_OUT);
		}
		break;
	case S_PIPE_OUT:
		if (b->t > 15) {
			if (move(b, cm, 2.0f, 10)) {
				b->shake = 20;
				b->stun = p->on_ground ? 60 : 0;
				shout(SFX_BOSS_QUAKE, FX_POUND, 0, b->x, b->y);
				go(b, S_CEILING);
				set(b, "pipe_quake3", false);
			}
		}
		break;
	case S_CEILING:
		if (ended(b, 46))
			go(b, S_READY);
		break;

	case S_DRIVE: {                    // Iggy: out at one side, back in above or below, behind his Chain Chomp
		float top = angry(b) ? 3.2f : 2.0f;
		b->ground = true;
		if (b->left ? b->x < b->cx - 216.0f * U : b->x > b->cx + 216.0f * U) {
			b->left = !b->left;
			b->vx = 0;
			b->step = p->y < b->floor - 70.0f * U ? 1 : rnd(2);
			b->turn = b->left ? -FACE : FACE;
			say(b, SFX_IGGY_BARK);
		}
		b->vx = toward(b->vx, b->left ? -top : top, .1f);
		b->x += b->vx * U;
		b->y = b->floor - (b->step ? 96.0f * U : 0);
		if (b->t % b->wait == b->wait - 35)
			set(b, "sled_throw_ed", false);
		if (b->t % b->wait == b->wait - 9 && fabsf(b->x - b->cx) < 170.0f * U)
			release(b, p);
		if (b->t % b->wait == 0)
			set(b, "sled_wait", true);
		break;
	}

	case S_DOWN:                       // thrown up, down again, picks himself up and runs
		b->vy = fmaxf(b->vy - .1875f, -2.5f);
		b->y -= b->vy * U;
		b->x += b->vx * U;
		b->turn += 24.0f;
		if (b->vy < 0 && b->y >= b->floor) {
			b->y = b->floor;
			b->turn = 0;
			b->vx = 0;
			shout(SFX_BOSS_FAT_LAND, FX_LAND, 0, b->x, b->y);
			go(b, S_FELL);
		}
		break;
	case S_FELL:
		b->turn = toward(b->turn, 0, 8);
		if (ended(b, 35))
			go(b, S_GET_UP);
		break;
	case S_GET_UP:
		b->turn = 0;
		if (ended(b, b->who == BO_IGGY || b->who == BO_WENDY ? 71 : 61))
			go(b, S_RUN);
		break;
	case S_RUN:
		b->turn = 0;
		if (b->t == n->esc3 - 8)
			say(b, k->leave);
		if (ended(b, n->esc3))
			go(b, b->castle ? S_KEY : S_OVER);
		break;
	case S_KEY:                        // the key floats down to him
		b->key_v = fminf(b->key_v + .03f, .9f);
		b->key_y += b->key_v * U;
		b->key_x = toward(b->key_x, p->x, 1.2f);
		if (b->key_y > p->y - p->height - 6)
			go(b, S_OVER);
		break;
	}
}

static void kamek(Bosses *b, const Player *p, const CollMap *cm)
{
	// tiles from the room's corner: on top of its blocks (gimmick.c)
	static const s8 SPOT[8][2] = { { 3, 5 }, { 8, 8 }, { 12, 5 }, { 14, 10 }, { 23, 8 }, { 20, 11 }, { 27, 5 }, { 28, 10 } };
	b->turn = p->x < b->x ? -FACE : FACE;
	b->left = p->x < b->x;
	switch (b->st) {
	case K_AWAY:
		if (b->t >= b->wait) {
			for (int k = 0; k < 12; k++) {
				b->pick = rnd(8);
				b->x = b->ox - 12.0f + (float)SPOT[b->pick][0] * 24.0f + 12.0f;
				b->y = b->oy - 24.0f + (float)SPOT[b->pick][1] * 24.0f;
				if (fabsf(b->x - p->x) > 72.0f && fabsf(b->x - p->x) < 340.0f)
					break;
			}
			go(b, K_APPEAR);
		}
		break;
	case K_APPEAR:
		b->alpha = fminf(1, b->alpha + 5.0f / 255.0f * 2.0f);
		if (ended(b, 40))
			b->alpha = 1, go(b, K_AIM);
		break;
	case K_AIM:
		if (b->t >= b->wait)
			go(b, K_SHOOT);
		break;
	case K_SHOOT:
		if ((int)b->frame == 21 && !b->step) {
			b->step = 1;
			aim(b, p, SH_MAGIC, 24, angry(b) ? 2.0f : 1.3333f, 0);
		}
		if (ended(b, 30))
			go(b, K_REST);
		break;
	case K_REST:
		if (b->t >= b->wait)
			go(b, K_LEAVE);
		break;
	case K_LEAVE:
		b->alpha = fmaxf(0, b->alpha - 7.0f / 255.0f);
		if (b->t >= 41)
			go(b, K_AWAY);
		break;
	case K_HIT:
		b->squash = b->t < 8 ? toward(b->squash, .7f, .1f) : b->t > 50 ? toward(b->squash, 1, .1f) : b->squash;
		if (b->t >= 60)
			b->squash = 1, go(b, K_LEAVE);
		break;
	case S_DOWN:
		b->vy = fmaxf(b->vy - .1875f, -2.5f);
		b->y -= b->vy * U;
		b->turn += (float)b->t * 24.0f;
		if (b->vy < 0) {
			float g = coll_ground(cm, b->x, b->y - 12, b->y + 6);
			if (g >= 0 || b->t > 200) {
				if (g >= 0)
					b->y = g;
				go(b, S_FELL);
			}
		}
		break;
	case S_FELL:
		if (ended(b, 121))
			go(b, S_GET_UP);
		break;
	case S_GET_UP:                     // and off on his broom
		if (b->t > 45)
			b->y -= 2.0f * U, b->x += 1.5f * U;
		if (b->t > 110)
			go(b, S_OVER);
		break;
	}
}

static void clown_car(Bosses *b, const Player *p, const CollMap *cm)
{
	float high = b->oy - 64.0f * U;    // where it hovers
	b->turn = toward(b->turn, b->left ? -FACE : FACE, DEG(1024.0f));
	switch (b->st) {
	case J_FLY: {
		if (b->left ? b->x < b->cx - 112.0f * U : b->x > b->cx + 112.0f * U)
			b->left = !b->left;
		float top = 1.25f + .25f * (float)b->hits;
		b->vx = toward(b->vx, b->left ? -top : top, .05f);
		b->x += b->vx * U;
		if (b->y > high && b->vy < .1f)
			b->vy = fminf(b->vy + .12f + .05f, .8f);
		else
			b->vy -= .03f;
		b->vy = fmaxf(-1.0f, b->vy);
		b->y -= b->vy * U;
		b->roll = toward(b->roll, b->vx * -6.0f, .7f);
		if (b->t >= b->wait) {
			face(b, p->x);
			go(b, b->variant == 0 || (b->pick++ & 1) == 0 ? J_FIRE : b->variant == 1 ? J_THRUST : J_BOMB);
		}
		break;
	}
	case J_FIRE:
	case J_BOMB:
		face(b, p->x);
		b->roll = toward(b->roll, 0, 2);
		b->y = toward(b->y, high - (b->st == J_FIRE ? -24.0f : 4.0f) * U, 1.0f * U);
		if (b->t == 84) {
			if (b->st == J_FIRE) {
				aim(b, p, SH_BREATH, 12, 2.0f, 0);
				say(b, SFX_JR_FIRE);
			} else {
				shoot(b, SH_BOMB, b->x, b->y, b->left ? -1.0f : 1.0f, 2.0f);
				say(b, SFX_CAR_SHOT);
			}
		}
		if (ended(b, 111) && b->t > 140)
			go(b, J_FLY);
		break;
	case J_THRUST:                     // down on him, and up again
		if (b->step == 0) {
			b->x = toward(b->x, p->x, 1.5f);
			b->y = toward(b->y, high - 24.0f * U, 1.5f);
			if (b->t > 40)
				b->step = 1, b->vy = 0;
		} else if (b->step == 1) {
			b->vy = fmaxf(b->vy - .3f, -6);
			b->y -= b->vy * U;
			float g = coll_ground(cm, b->x, b->y - 24, b->y + 18.0f * U);
			if (g >= 0 || b->y > b->oy) {
				b->y = (g >= 0 ? g : b->oy) - 16.0f * U;
				b->step = 2;
				b->t = 0;
				b->shake = 15;
				shout(SFX_CAR_LAND, FX_POUND, 0, b->x, b->y + 24);
			}
		} else if (b->t > 45)
			b->vy = .8f, go(b, J_FLY);
		break;
	case J_HIT:                        // held, then thrown away turning over, then back up
		if (b->t < 40)
			break;
		if (b->t == 40)
			set(b, "clown_damage_up", false);
		b->roll += DEG(2048.0f) * (b->left ? 1.0f : -1.0f) * (b->t < 104 ? 1.0f : 0);
		b->x += (b->left ? 1.2f : -1.2f) * (b->t < 104 ? 1.0f : 0);
		b->x = fmaxf(b->cx - 150.0f * U, fminf(b->cx + 150.0f * U, b->x));
		b->y = toward(b->y, b->t < 90 ? b->oy - 24.0f * U : high, .8f * U);
		if (b->t >= 104)
			b->roll = toward(remainderf(b->roll, 360), 0, 4);
		if (b->t >= 150)
			b->roll = 0, go(b, J_FLY);
		break;
	case S_DOWN:                       // out of the sky
		b->vy = fmaxf(b->vy - .1875f, -4);
		b->y -= b->vy * U;
		b->x += b->vx * U;
		b->roll += 8;
		if (b->t % 16 == 0)
			bits_fx(FX_BURST_SMALL, b->x + (float)(rnd(40) - 20), b->y + (float)(rnd(30) - 15));
		if (b->t > 150)
			go(b, S_OVER);
		break;
	}
}

// ---------------------------------------------------------------- scenes

bool bosses_hold(const Bosses *b, const Player *p, u32 *held, u32 *down)
{
	if (!b->on || p->dead)
		return false;
	if (b->stun > 0 && p->on_ground) {
		*held = *down = 0;
		return true;
	}
	if (!b->scene)
		return false;
	*held = *down = 0;
	float to = b->castle ? b->cx - 200.0f * U : p->x;
	if (b->st == S_WALK_IN && p->x < to - 4)
		*held = KEY_RIGHT;
	return true;
}

static void scene(Bosses *b, const Player *p, const CollMap *cm)
{
	static u16 seen;                   // once a boss, as long as the game runs
	u16 bit = (u16)(1 << (b->castle ? b->who : 8));
	switch (b->st) {
	case S_SLEEP: {
		bool in = fabsf(p->x - b->cx) < 215.0f * U && fabsf(p->y - (b->who == BO_KAMEK ? b->oy + 200 : b->floor)) < 330.0f && p->on_ground;
		if (b->who == BO_KAMEK)
			in = p->x > b->ox - 12.0f && p->x < b->ox + 756.0f && p->y > b->oy - 24.0f && p->y < b->oy + 408.0f;
		if (!in)
			return;
		b->awake = true;
		if (b->who == BO_KAMEK) {
			go(b, K_AWAY);
		} else if (b->who == BO_JR) {
			say(b, SFX_CAR_RISE);
			go(b, J_FLY);
		} else {
			b->scene = true;
			go(b, S_WALK_IN);
		}
		break;
	}
	case S_WALK_IN:
		if (b->t > 90 || (b->t > 10 && (!b->castle || p->x >= b->cx - 202.0f * U))) {
			if (b->castle && !(seen & bit)) {
				go(b, S_KAMEK_RIDES);
				b->kx = b->cx + 40.0f * U;
				b->ky = b->floor - 112.0f * U;
				b->kanim = "demo_castleA";
				b->kturn = -FACE;
				b->kframe = 0;
				shout(SFX_KAMEK_APP, -1, 0, b->kx, b->ky);
			} else {
				b->magic = true;
				go(b, S_ROAR_ST);
			}
			seen |= bit;
		}
		break;
	case S_KAMEK_RIDES:
		b->kframe++;
		if (b->t == 229)
			shout(SFX_KAMEK_FLY, -1, 0, b->kx, b->ky);
		if (b->t >= 283) {
			go(b, S_KAMEK_FLIES);
			b->kanim = "demo_castleB";
			shout(SFX_KAMEK_FLY_MAGIC, -1, 0, b->cx, b->ky);
		}
		break;
	case S_KAMEK_FLIES: {                // twice across the room; the magic falls out of his wand
		b->kframe++;
		int k = b->t % 95;
		bool back = b->t >= 95;
		b->kx = b->cx + (back ? 240.0f - (float)k * 5.05f : -240.0f + (float)k * 5.05f) * U;
		b->ky = b->floor - (130.0f - 24.0f * sinf((float)k * .033f)) * U;
		b->kturn = back ? -90 : 90;
		if (b->t % 9 == 0)
			bits_fx(FX_MAGIC_KAMEK, b->kx + (float)(rnd(20) - 10), b->ky + (float)rnd(40));
		if (b->t == 95)
			b->magic = true, b->shake = 60;
		if (b->t >= 190) {
			b->kanim = NULL;
			go(b, S_ROAR_ST);
		}
		break;
	}
	case S_ROAR_ST:
		move(b, cm, .1875f, 4);
		if (ended(b, KO[b->who].len.roar_st))
			go(b, S_ROAR);
		break;
	case S_ROAR:
		move(b, cm, .1875f, 4);
		if (ended(b, KO[b->who].len.roar)) {
			b->scene = false;
			go(b, b->castle && b->who == BO_IGGY ? S_DRIVE : S_READY);
		}
		break;
	}
}

// ---------------------------------------------------------------- hits

static bool open_to_hits(const Bosses *b)
{
	if (b->scene || b->safe > 0)
		return false;
	switch (b->st) {
	case S_SLEEP: case S_HIT: case S_SHELL_ST: case S_SHELL: case S_SHELL_ED: case S_SHELL_OUT:
	case S_PIPE_IN: case S_HIDE: case S_PEEK:
	case S_DOWN: case S_FELL: case S_GET_UP: case S_RUN: case S_KEY: case S_OVER:
	case K_AWAY: case K_HIT: case J_HIT:
		return false;
	}
	return b->alpha > .5f;
}

static void take_hit(Bosses *b, BossEvents *ev)
{
	b->heat = 0;
	ev->score += 1000;
	if (++b->hits >= 3) {
		ev->score += 9000;
		if (b->who == BO_KAMEK)
			say(b, SFX_KAMEK_HURT);
		if (b->who == BO_JR)
			say(b, SFX_JR_LOSE);
		b->scene = true;                  // nothing more can happen to him
		b->squash = 1;
		for (int i = 0; i < MAX_BOSS_SHOTS; i++)
			b->shot[i].on = false;
		go(b, S_DOWN);
		if (b->who == BO_KAMEK)
			set(b, "damage_s", false);
		if (b->who == BO_JR)
			set(b, "clown_damage_down", false), b->vy = 3;
		return;
	}
	go(b, b->who == BO_KAMEK ? K_HIT : b->who == BO_JR ? J_HIT : S_HIT);
}

static void box(const Bosses *b, float *hw, float *h)
{
	*hw = (b->who == BO_JR ? 16.0f : b->who == BO_KAMEK ? 10.0f : 12.0f) * U;
	*h = (b->shelled ? 16.0f : b->who == BO_JR ? 34.0f : b->who == BO_ROY || b->who == BO_MORTON ? 34.0f : 30.0f) * U;
	if (b->who == BO_LEMMY && !b->shelled)
		*h += 24.0f * U;
}

bool bosses_hit(Bosses *b, float x, float y, float r, bool ice)
{
	if (!b->on || !b->awake || b->alpha < .5f || (b->st >= S_DOWN && b->st <= S_OVER))
		return false;
	float hw, h, foot = b->who == BO_JR ? b->y + 24 : b->y;
	box(b, &hw, &h);
	if (fabsf(x - b->x) > hw + r || y < foot - h - r || y > foot + r)
		return false;
	if (!ice && open_to_hits(b)) {
		b->heat++;
		shout(SFX_BOSS_HIT, -1, 0, b->x, b->y);
	}
	return true;
}

bool bosses_view(const Bosses *b, float *mid)
{
	*mid = b->who == BO_KAMEK ? -1 : b->cx;        // his is too wide: there it follows the player
	return b->on && b->view > 0;
}

void bosses_update(Bosses *b, Player *p, CollMap *cm, BossEvents *ev)
{
	memset(ev, 0, sizeof *ev);
	if (!b->on)
		return;
#ifdef DEMO
	if (demo_flag & 64)                            // testing: nothing hurts him; a hit as soon as one counts
		p->invuln = 1;
	if ((demo_flag & 7) == 7 && open_to_hits(b))
		b->heat = 4, demo_flag &= 64;
	static int was = -1;
	if (b->st != was)
		demo_log("boss %d state %d at %d,%d hits %d floor %d middle %d", b->who, was = b->st, (int)b->x, (int)b->y, b->hits, (int)b->floor, (int)b->cx);
#endif
	b->t++;
	if (b->t > 1 || !b->loop)
		b->frame += b->rate;
	if (b->awake)
		b->view = fminf(1, b->view + 1.0f / 64.0f);
	if (b->safe > 0)
		b->safe--;
	if (b->stun > 0)
		b->stun--;
	if (b->st == S_OVER) {
		if (b->t == 1)
			ev->clear = true;
		return;
	}
	if (b->st <= S_ROAR)
		scene(b, p, cm);
	else if (b->who == BO_KAMEK)
		kamek(b, p, cm);
	else if (b->who == BO_JR)
		clown_car(b, p, cm);
	else
		koopaling(b, p, cm);
	shots_step(b, p, cm, ev);
	if (p->dead || b->st <= S_ROAR || b->scene)
		return;
	if (b->heat >= 4 && open_to_hits(b)) {       // four fireballs count as a jump on him
		take_hit(b, ev);
		return;
	}
	if (b->alpha < .5f || b->st == S_HIDE || b->st == S_PEEK || b->st == K_HIT || b->st == J_HIT || b->st == S_HIT)
		return;
	float hw, h, foot = b->who == BO_JR ? b->y + 24 : b->y;
	box(b, &hw, &h);
	if (!touches(p, b->x - hw, foot - h, b->x + hw, foot))
		return;
	if (p->vy > .5f && p->y < foot - h + 22.0f) {
		player_bounce(p);
		p->on_ground = false;
		if (open_to_hits(b)) {
			shout(SFX_BOSS_HIT, FX_HIT, 0, p->x, p->y);
			take_hit(b, ev);
		} else {
			shout(SFX_STOMP, FX_HIT, 0, p->x, p->y);
		}
	} else if (p->star == 0 && p->invuln == 0 && b->st != S_SHELL_OUT) {
		ev->hurt = true;
	}
}

// ---------------------------------------------------------------- drawing

static bool one(const char *arc, const char *model, const char *anim, float x, float y, float yaw, float roll, float frame, bool once)
{
	return act3d_actor(arc, model, anim, x, y, 1.0f, yaw, roll * 0.0174533f, frame, once);
}

static void load_all(const Bosses *b)
{
	const float far = -4000;
	if (b->who <= BO_LUDWIG) {
		one(KO[b->who].name, KO[b->who].name, "wait", far, far, 0, 0, 0, false);
		one(KO[b->who].name, KO[b->who].shell, NULL, far, far, 0, 0, 0, false);
	}
	if (b->castle) {
		one("kameck", "kameck", "wait", far, far, 0, 0, 0, false);
		one("kameck", "kameck_broom", "ride_wait_broom", far, far, 0, 0, 0, false);
		one("key_boss_castle", "key_boss_castle", NULL, far, far, 0, 0, 0, false);
	}
}

static void draw_room(const Bosses *b, float cx, float cy)
{
	float at[MAX_BOSS_BLOCKS][2], at2[MAX_BOSS_BLOCKS][2];
	int n = 0, m = 0;
	for (int i = 0; i < b->nblock; i++) {
		float x = b->block[i].x - cx, y = b->block[i].y - cy;
		switch (b->who) {
		case BO_LARRY:
			if (i & 1) at2[m][0] = x, at2[m++][1] = y + 56.0f * U;
			else at[n][0] = x, at[n++][1] = y + 56.0f * U;
			break;
		case BO_MORTON: at[n][0] = x, at[n++][1] = y + 128.0f * U; break;
		case BO_LEMMY:  at[n][0] = x, at[n++][1] = y + 16.0f * U; at2[0][0] = x - 168 * U, at2[1][0] = x + 168 * U; at2[0][1] = at2[1][1] = y + 16.0f * U; m = 2; break;
		case BO_LUDWIG:
			if (b->magic)
				at[n][0] = x, at[n++][1] = y + 13.0f * U;
			break;
		case BO_ROY: {               // come out of the ceiling one after the other once Kamek has been
			float in = b->magic ? 0 : 140.0f * U;
			at[n][0] = x, at[n++][1] = y - in;
			break;
		}
		}
	}
	static const char *const ARC[7][2] = {
		[BO_LARRY] = { "boss_larry_block", "boss_larry_block_M" }, [BO_MORTON] = { "boss_morton_ashiba", "boss_morton_ashiba" },
		[BO_LEMMY] = { "boss_lemmy_ashiba", "boss_lemmy_ashiba_main" }, [BO_LUDWIG] = { "lift_boss_ludwig", "lift_boss_ludwig" },
		[BO_ROY] = { "boss_roy_dokan", "boss_roy_dokan" },
	};
	if (n)
		act3d_copies(ARC[b->who][0], ARC[b->who][1], NULL, (const float (*)[2])at, n, 0, 0);
	if (m)
		act3d_copies(ARC[b->who][0], b->who == BO_LARRY ? "boss_larry_block_L" : "boss_lemmy_ashiba", NULL, (const float (*)[2])at2, m, 0, 0);
}

void bosses_draw(Bosses *b, float cam_x, float cam_y)
{
	if (!b->on)
		return;
	if (!b->loaded) {                     // now, not when the fight begins
		b->loaded = true;
		load_all(b);
	}
	if (b->castle)
		draw_room(b, cam_x, cam_y);
	float x = b->x - cam_x, y = b->y - cam_y;
	bool shown = b->st != S_OVER && b->st != S_KEY && b->st != S_HIDE && b->alpha > .02f && x > -120 && x < view_w() + 120 && y > -160 && y < view_h() + 180;
	if (b->who == BO_KAMEK && b->alpha < 1 && ((int)(b->alpha * 8) & 1))      // fading
		shown = false;
	if (shown && b->who == BO_JR) {
		float s = sinf(b->roll * 0.0174533f), c = cosf(b->roll * 0.0174533f);
		one("koopaJr_clown", "koopaJr_clown", b->st == S_DOWN ? "broken" : b->st == J_HIT && b->t < 40 ? "hit" : NULL, x, y, b->turn, b->roll, b->frame, true);
		one("koopaJr", "koopaJr", b->anim, x + s * 4.0f, y - c * 4.0f, b->turn, b->roll, b->frame, !b->loop);
	} else if (shown && b->who == BO_KAMEK) {
		if (b->squash != 1)
			act3d_stretch(b->squash);
		const char *a = b->st == S_DOWN ? "damage_s" : b->st == S_FELL ? "demo_escapeA1" : b->st == S_GET_UP ? "demo_escapeA2" : b->anim;
		one("kameck", "kameck", a, x, y, b->turn, 0, b->frame, !b->loop);
		if (b->st == S_GET_UP)
			one("kameck", "kameck_broom", "demo_escapeA2_broom", x, y, b->turn, 0, b->frame, true);
	} else if (shown) {
		const Koopaling *k = &KO[b->who];
		bool in = b->shelled && b->st != S_SHELL_OUT;
		float lift = 0;
		if (b->who == BO_LEMMY && !b->shelled && b->st < S_DOWN) {
			float r = 12.0f * U;
			lift = r * 2;
						one("lemmy", b->castle ? "lemmy_ball_big" : "lemmy_ball", NULL, x, y - r, 0, b->spin, 0, false);
		}
		if (b->who == BO_IGGY && b->castle && b->st >= S_READY && b->st < S_DOWN) {
			float d = b->left ? -1 : 1;
			one("wanwan_boss_iggy", "wanwan_boss_iggy", "wait", x + d * 62.0f * U, y - 14.0f * U, d * 90, 0, (float)b->t, false);
			for (int i = 0; i < 4; i++)
				one("wanwan_boss_iggy", i & 1 ? "wanwan_chainB" : "wanwan_chainA", NULL, x + d * (26.0f + 6.0f * (float)i) * U, y - 14.0f * U, 90, 0, 0, false);
			one("sled_boss_iggy", "sled_boss_iggy", NULL, x, y - 9.0f * U, d < 0 ? 180 : 0, 0, 0, false);
			lift = 8.0f * U;
		}
		if (b->squash != 1)
			act3d_stretch(b->squash);
		if (in)
			one(k->name, k->shell, NULL, x, y - lift, b->spin, b->roll, 0, false);
		else
			one(k->name, k->name, b->anim, x, y - lift, b->turn + (b->st == S_SHELL_ST ? b->spin : 0), b->st == S_SPIN ? b->roll : 0, b->frame, !b->loop);
	}
	if (b->kanim) {
		char broom[40];
		snprintf(broom, sizeof broom, "%s_broom", b->kanim);
		one("kameck", "kameck", b->kanim, b->kx - cam_x, b->ky - cam_y, b->kturn, 0, b->kframe, b->st == S_KAMEK_RIDES);
		one("kameck", "kameck_broom", broom, b->kx - cam_x, b->ky - cam_y, b->kturn, 0, b->kframe, b->st == S_KAMEK_RIDES);
	}
	if (b->key && (b->st == S_KEY || (b->st == S_OVER && b->t < 230)))
		one("key_boss_castle", "key_boss_castle", NULL, b->key_x - cam_x, b->key_y - cam_y, (float)b->t * 4.0f, 0, 0, false);
	for (int i = 0; i < MAX_BOSS_SHOTS; i++) {
		const BossShot *s = &b->shot[i];
		if (!s->on)
			continue;
		const float at[1][2] = { { s->x - cam_x, s->y - cam_y } };
		switch (s->kind) {
		case SH_RING:
			one("wendy", "wendy_ring", NULL, at[0][0], at[0][1], s->spin, 0, 0, false);
			break;
		case SH_BALL:
			act3d_copies("lemmy", "lemmy_ball", NULL, at, 1, s->spin * 0.0174533f, 0);
			break;
		case SH_BOMB:
			act3d_copies("koopa_clown_bomb", "koopa_clown_bomb", NULL, at, 1, 0, s->t);
			break;
		default:
			bits_fire(s->kind == SH_BREATH ? FIRE_JR : b->who == BO_KAMEK ? FIRE_KAMEK : b->who <= BO_LUDWIG && KO[b->who].fire >= 0 ? (FireKind)KO[b->who].fire : FIRE_IGGY,
			          s->x, s->y);
		}
	}
}
