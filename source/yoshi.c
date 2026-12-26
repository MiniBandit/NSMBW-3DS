#include <math.h>
#include <string.h>
#include "stereo.h"
#include "yoshi.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"

#define U 1.5f
#define T_FRUIT 357
#define T_BUSH  387

#define GET_ON      15           // frames of ride_on
#define OUT_T       55           // YB_set, and YB_set_to_wait after it
#define STAND_T     30
#define RUN_SPEED   2.0f         // 0x8014c240
#define MOUNT_W     9            // not confirmed: how far off his middle one may land
#define TONGUE_RATE 3.0f         // frames of the animation a frame

bool yoshi_handles(int type) { return type == T_FRUIT || type == T_BUSH; }

void yoshi_init(Yoshi *s, const Level *lv, Sprites *spr, Critters *crit, Objects *objs, Items *items, bool ridden)
{
	int fruit = ridden ? s->fruit : 0;
	memset(s, 0, sizeof *s);
	s->spr = spr;
	s->crit = crit;
	s->objs = objs;
	s->items = items;
	s->fruit = fruit;
	s->state = ridden ? YOSHI_RIDDEN : YOSHI_NONE;
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *sp = &lv->spr[i];
		if (sp->type == T_FRUIT && s->nfood < MAX_FRUIT)
			s->food[s->nfood].x = (float)sp->x + 12, s->food[s->nfood++].y = (float)sp->y + 12;
		else if (sp->type == T_BUSH && s->nbush < MAX_BUSH)
			s->bush[s->nbush].x = (float)sp->x, s->bush[s->nbush].y = (float)sp->y,   // no offset, unlike most (0x8030a340)
			 s->bush[s->nbush++].size = sp->settings[5] & 3;
	}
}

void yoshi_preload(const Yoshi *s, bool eggs)
{
	static const float none[1][2] = { { -900, -900 } };
	if (!eggs && !s->state) {
		audio_drop(SFX_YOSHI_VOICE, SFX_YOSHI_STOMP_7);
	} else {
		audio_need(SFX_YOSHI_VOICE, SFX_YOSHI_STOMP_7);
		act3d_actor("I_yoshi_egg", "I_yoshi_egg", "wait", -900, -900, 1, 0, 0, 0, false);
		act3d_yoshi("YB_Rwait", -900, -900, false, 0, false);
	}
	if (s->nfood)
		act3d_copies("fruit", "fruit", "wait", none, 1, 0, 0);
}

// How far the tip of his tongue is out, in units in front of his feet and above them, by the
// frame of YB_Reat, YB_RSeat, _success and _fail.
static float along(const float *v, int n, float f)
{
	f = fmaxf(0, fminf(f / 2.0f, (float)(n - 1)));
	int i = (int)f;
	return i >= n - 1 ? v[n - 1] : v[i] + (v[i + 1] - v[i]) * (f - (float)i);
}

static void tip(const Player *p, float *x, float *y)
{
	static const float OUT[11] = { 9, 10, 11, 12, 12, 13, 17, 36, 63, 82, 85 };
	static const float GOT[6] = { 85, 78, 60, 43, 26, 11 }, MISS[6] = { 85, 81, 68, 49, 26, 13 };
	float d = p->eat == EAT_OUT ? along(OUT, 11, p->eat_f) : p->eat == EAT_MISS ? along(MISS, 6, p->eat_f) :
	          p->eat == EAT_SPIT ? 13.0f : along(GOT, 6, p->eat_f);
	*x = p->x + (p->facing_left ? -d : d) * U;
	*y = p->y - (p->crouch ? 11.0f : 18.0f) * U;
}

// Where the thing he caught is, and whether it can be seen.
static void carry_catch(Yoshi *s, float x, float y, bool inside)
{
	if (s->what == CATCH_ENEMY) {
		Enemy *e = &s->spr->e[s->idx];
		e->x = x, e->y = y + 10, e->frozen = true, e->inside = inside;
	} else if (s->what == CATCH_CRITTER) {
		Critter *c = &s->crit->c[s->idx];
		c->x = x, c->y = y, c->frozen = true, c->inside = inside;
	} else if (s->what == CATCH_OBJECT || s->what == CATCH_FIRE) {
		Obj *o = &s->objs->o[s->idx];
		o->x = x - 12, o->y = y - 12, o->frozen = true;
		if (inside)
			o->alive = false;
	} else if (s->what == CATCH_ITEM) {
		Item *it = &s->items->it[s->idx];
		it->x = x, it->y = y + 9, it->held = true;
	} else if (s->what == CATCH_FRUIT) {
		s->food[s->idx].x = x, s->food[s->idx].y = y;
	}
}

static void drop_catch(Yoshi *s)       // it is free again
{
	if (s->what == CATCH_ENEMY) {
		Enemy *e = &s->spr->e[s->idx];
		e->frozen = e->inside = false;
		e->vy = 0, e->grace = 20;
	} else if (s->what == CATCH_CRITTER) {
		Critter *c = &s->crit->c[s->idx];
		c->frozen = c->inside = false;
		c->vy = 0, c->grace = 20;
	} else if (s->what == CATCH_OBJECT) {
		s->objs->o[s->idx].frozen = false;
	} else if (s->what == CATCH_ITEM) {
		s->items->it[s->idx].held = false;
	}
	s->what = CATCH_NONE;
	s->keeps = false;
}

static u32 swallow(Yoshi *s, Player *p)
{
	u32 ev = 0;
	if (s->what == CATCH_ENEMY || s->what == CATCH_CRITTER || s->what == CATCH_OBJECT) {
		if (s->what == CATCH_ENEMY)
			s->spr->e[s->idx].alive = false, s->spr->e[s->idx].squash = 0;
		else if (s->what == CATCH_CRITTER)
			s->crit->c[s->idx].alive = false;
		else
			s->objs->o[s->idx].alive = false;
		shout(SFX_YOSHI_GULP, -1, 200, p->x, p->y - 40);
	} else if (s->what == CATCH_ITEM) {
		Item *it = &s->items->it[s->idx];
		it->alive = it->held = false;
		ev = items_take(s->items, it->kind);
		shout(SFX_YOSHI_GULP, -1, 0, p->x, p->y - 40);
	} else if (s->what == CATCH_FRUIT) {
		s->food[s->idx].gone = true;
		s->fruit++;
		shout(SFX_YOSHI_FRUIT_1 + (s->fruit - 1) % 5, -1, 200, p->x, p->y - 40);
		if (s->fruit >= 5)
			s->egg = true;
	}
	s->what = CATCH_NONE;
	return ev;
}

// What the tongue touches at (x, y).
static bool catches(Yoshi *s, float x, float y)
{
	const float r = 6.0f;
	FrozenBox box;
	for (int i = 0; i < s->nfood; i++)
		if (!s->food[i].gone && fabsf(x - s->food[i].x) < 14 + r && fabsf(y - s->food[i].y) < 14 + r) {
			s->what = CATCH_FRUIT, s->idx = (short)i;
			return true;
		}
	for (int i = 0; i < MAX_ITEMS; i++) {
		Item *it = &s->items->it[i];
		if (it->alive && !it->held && it->rise == 0 && it->kind != ITEM_EGG && fabsf(x - it->x) < 12 + r && y > it->y - 24 - r && y < it->y + r) {
			s->what = CATCH_ITEM, s->idx = (short)i;
			return true;
		}
	}
	int i = objects_ball(s->objs, x, y, r);
	if (i >= 0) {
		s->what = CATCH_FIRE, s->idx = (short)i, s->keeps = true;
		return true;
	}
	i = sprites_freeze(s->spr, x, y, r, &box);
	if (i >= 0) {
		Enemy *e = &s->spr->e[i];
		if (e->kind == EK_DRYBONES) {
			shout(SFX_YOSHI_TONGUE_HIT, -1, 0, x, y);
			return false;
		}
		s->what = CATCH_ENEMY, s->idx = (short)i;
		s->keeps = e->kind == EK_KOOPA || e->kind == EK_SHELL || e->kind == EK_BUZZY || e->kind == EK_BUZZY_SHELL;
		return true;
	}
	i = critters_freeze(s->crit, x, y, r, &box);
	if (i >= 0) {
		s->what = CATCH_CRITTER, s->idx = (short)i, s->keeps = critters_bomb(&s->crit->c[i]);
		return true;
	}
	if (i == FREEZE_MISS && (i = objects_freeze(s->objs, x, y, r, &box)) >= 0) {
		s->what = CATCH_OBJECT, s->idx = (short)i;
		return true;
	}
	if (i == FREEZE_NOTHING)
		shout(SFX_YOSHI_TONGUE_HIT, -1, 0, x, y);
	return false;
}

static void spit(Yoshi *s, Player *p)
{
	float d = p->facing_left ? -1.0f : 1.0f, x = p->x + d * 20.0f, y = p->y - (p->crouch ? 6.0f : 14.0f);
	int what = s->what, idx = s->idx;
	drop_catch(s);
	audio_sfx(SFX_YOSHI_SPIT);
	if (what == CATCH_ENEMY) {
		Enemy *e = &s->spr->e[idx];
		e->x = x, e->y = y;
		e->kind = e->kind == EK_BUZZY || e->kind == EK_BUZZY_SHELL ? EK_BUZZY_SHELL : EK_SHELL;
		e->hops = false;
		e->sleep = e->row = e->turn = 0;
		e->vx = d * 4.5f + (p->vx * d > 0 ? 0.35f * p->vx : 0);
	} else if (what == CATCH_CRITTER) {
		Critter *c = &s->crit->c[idx];
		c->x = x, c->y = y - 12;
		c->left = d < 0;
		c->vx = d * 3.0f * U;
		if (!c->state)
			c->state = 1, c->t = 0;
	} else if (what == CATCH_FIRE) {
		s->fire = true;
	}
}

static u32 tongue(Yoshi *s, Player *p)
{
	u32 ev = 0;
	float x, y;
	float was = p->eat_f;
	p->eat_f += p->eat == EAT_OUT ? TONGUE_RATE : 1.0f;
	tip(p, &x, &y);
	switch (p->eat) {
	case EAT_OUT:
	case EAT_MISS:
		if (p->eat == EAT_OUT ? p->eat_f >= 12 : p->eat_f < 8) {
			// all of it, not only its tip
			float d = p->facing_left ? -1.0f : 1.0f, from = p->x + d * 12 * U;
			bool got = false;
			for (float at = from; !got && (x - at) * d >= 0; at += d * 12)
				got = catches(s, at, y);
			if (got || catches(s, x, y)) {
				if (p->eat == EAT_OUT)
					p->eat_f = 0;
				p->eat = s->keeps ? EAT_KEEP : EAT_GULP;
				audio_sfx(SFX_YOSHI_EAT);
				carry_catch(s, x, y, false);
				break;
			}
		}
		if (p->eat == EAT_OUT && p->eat_f >= 20)
			p->eat = EAT_MISS, p->eat_f = 0;
		else if (p->eat == EAT_MISS && p->eat_f >= 15)
			p->eat = EAT_NONE;
		break;
	case EAT_KEEP:
	case EAT_GULP:
		if (p->eat_f < 10)
			carry_catch(s, x, y, false);
		else if (s->what)
			carry_catch(s, x, y, p->eat == EAT_KEEP || s->what == CATCH_ENEMY || s->what == CATCH_CRITTER);
		if (p->eat == EAT_KEEP) {
			if (p->eat_f >= 19)
				p->eat = EAT_NONE;
			break;
		}
		{
			float down = s->what == CATCH_FRUIT || s->egg ? 44.0f : 27.0f;
			if (s->what && was < down && p->eat_f >= down)
				ev = swallow(s, p);
			if (!s->what && s->egg && p->eat_f >= 59) {     // the fifth: an egg, with something to wear
				float d = p->facing_left ? 1.0f : -1.0f;
				s->egg = false;
				s->fruit = 0;
				shout(SFX_YOSHI_LAY, FX_EGG, 0, p->x + d * 15, p->y - 12);
				items_drop(s->items, p->x + d * 24, p->y, block_item(BLOCK_POWERUP, p));
				p->eat = EAT_NONE;
			} else if (!s->what && !s->egg && p->eat_f >= 28) {
				p->eat = EAT_NONE;
			}
		}
		break;
	case EAT_SPIT:
		if (was < 8 && p->eat_f >= 8 && s->what)
			spit(s, p);
		if (p->eat_f >= 24)
			p->eat = EAT_NONE;
		break;
	}
	return ev;
}

// Off him, with Yoshi left where he is.
static void get_off(Yoshi *s, Player *p, int state)
{
	if (s->what)
		drop_catch(s);
	s->egg = false;
	s->state = (u8)state;
	s->x = p->x, s->y = p->y;
	s->vx = 0, s->vy = p->on_ground ? 0 : p->vy;
	s->left = p->facing_left;
	s->t = 0;
	s->grace = 10;
	player_ride(p, false);
}

void yoshi_buttons(Yoshi *s, Player *p, u32 *down)
{
	if (!p->ride || p->dead)
		return;
	if ((*down & KEY_R) && !p->mount_t && !p->pound) {        // 0x801397d0
		bool ground = p->on_ground;
		float vx = p->vx;
		get_off(s, p, YOSHI_WAIT);
		if (ground && fabsf(vx) < 1.5f * U)
			vx = p->facing_left ? 1.0f * U : -1.0f * U;
		p->vx = vx;
		p->vy = -(ground ? 3.428f : 3.728f) * U;
		p->on_ground = false;
		p->jumped = true;
		audio_sfx(SFX_YOSHI_OFF);
		*down &= ~(u32)KEY_R;
		return;
	}
	*down &= ~(u32)KEY_R;
	if ((*down & (KEY_B | KEY_Y)) && !p->mount_t && !p->pound && p->eat == EAT_NONE) {
		p->eat = s->what ? EAT_SPIT : EAT_OUT;
		p->eat_f = 0;
		if (!s->what)
			audio_sfx(SFX_YOSHI_TONGUE);
	}
	if (p->pound && p->eat && !s->what)
		p->eat = EAT_NONE;
}

void yoshi_lose(Yoshi *s, Player *p)
{
	get_off(s, p, YOSHI_RUN);
	float d = p->facing_left ? -1.0f : 1.0f;
	s->vx = d * RUN_SPEED * U;
	p->vx = -d * 1.0f * U;
	p->vy = -2.85f * U;                      // 0x80129a00
	p->on_ground = false;
	p->jumped = false;
	p->invuln = 120;
	audio_sfx(SFX_YOSHI_OFF);
	audio_sfx(SFX_YOSHI_HURT);
}

u32 yoshi_update(Yoshi *s, const CollMap *m, Player *p, float cam_x)
{
	u32 ev = 0;
	for (int i = 0; i < s->nfood && !p->dead; i++)      // fruit is a coin to someone on foot
		if (!s->food[i].gone && !p->ride && fabsf(p->x - s->food[i].x) < 22 && p->y > s->food[i].y - 14 && p->y - p->height < s->food[i].y + 14) {
			s->food[i].gone = true;
			p->coins++;
			shout(SFX_COIN, FX_COIN, 0, s->food[i].x, s->food[i].y);
		}
	if (s->items->hatched) {
		s->items->hatched = false;
		float x = s->items->hatch_x, y = s->items->hatch_y;
		shout(SFX_YOSHI_HATCH, FX_EGG, 0, x, y - 14);
		bool seen = s->state && fabsf(s->x - cam_x - view_w() / 2) < view_w() / 2 + 60;
		if (seen) {                              // there is one already
			items_drop(s->items, x, y, block_item(BLOCK_POWERUP, p));
		} else {
			s->state = YOSHI_OUT;
			s->x = x, s->y = y;
			s->vx = s->vy = 0;
			s->t = s->fruit = s->grace = 0;
			s->left = false;
			audio_sfx(SFX_YOSHI_VOICE);
		}
	}
	if (!s->state)
		return ev;
	if (s->state == YOSHI_RIDDEN) {
		if (p->eat)
			ev |= tongue(s, p);
		else if (s->what)
			carry_catch(s, p->x + (p->facing_left ? -18.0f : 18.0f), p->y - 27, true);
		s->x = p->x, s->y = p->y;
		s->left = p->facing_left;
		return ev;
	}
	s->t++;
	if (s->grace > 0)
		s->grace--;
	if (s->state == YOSHI_OUT && s->t >= OUT_T)
		s->state = YOSHI_STAND, s->t = 0;
	else if (s->state == YOSHI_STAND && s->t >= STAND_T)
		s->state = YOSHI_WAIT, s->t = 0;
	if (s->vy >= 0 && s->vy <= 1.0f)
		coll_carry(m, &s->x, &s->y, 9, 24);
	if (s->vx) {
		s->vx = coll_walk(m, &s->x, s->y, s->vx, 11, 24);
		s->left = s->vx < 0;
	}
	s->vy = fminf(s->vy + 0.34f * U, 4.0f * U);
	float g = s->vy >= 0 ? coll_ground(m, s->x, s->y, s->y + s->vy + (s->air ? 0 : 6)) : -1.0f;
	s->air = g < 0;
	if (g >= 0)
		s->y = g, s->vy = 0;
	else
		s->y += s->vy;
	if (s->y > (float)(m->h * TILE_PX + 80)) {
		s->state = YOSHI_NONE;
		return ev;
	}
	// down on to him, 0x80139a10
	if (!p->dead && !p->ride && !p->on_ground && p->vy > 0 && !s->grace && s->state != YOSHI_OUT && !p->carry && !p->climb &&
	    fabsf(p->x - s->x) < MOUNT_W * U && p->y >= s->y - 16 * U - 4 && p->y < s->y - 2) {
		p->x = s->x;
		p->y = s->y;
		p->vx = p->vy = 0;
		p->facing_left = s->left;
		s->state = YOSHI_RIDDEN;
		player_ride(p, true);
		p->mount_t = GET_ON;
		audio_sfx(SFX_YOSHI_VOICE);
	}
	return ev;
}

void yoshi_draw_bushes(const Yoshi *s, float cam_x, float cam_y)
{
	static const char *const NAME[4] = { "fruits_kusa_S", "fruits_kusa_M", "fruits_kusa_L", "fruits_kusa_LL" };
	for (int k = 0; k < 4; k++) {
		float at[8][2];
		int n = 0;
		for (int i = 0; i < s->nbush && n < 8; i++) {
			float x = s->bush[i].x - cam_x;
			if (s->bush[i].size == k && x > -160 && x < 560)
				at[n][0] = x, at[n++][1] = s->bush[i].y - cam_y;
		}
		if (n)
			act3d_copies("fruits_kusa", NAME[k], NULL, at, n, 0, 0);
	}
}

void yoshi_draw(const Yoshi *s, float cam_x, float cam_y, u32 frame)
{
	for (int i = 0; i < s->nfood; i++) {
		float x = s->food[i].x - cam_x, y = s->food[i].y - cam_y;
		if (!s->food[i].gone && x > -30 && x < 430)
			act3d_actor("fruit", "fruit", "wait", x, y, 1, 0, 0, (float)frame, false);
	}
	if (!s->state || s->state == YOSHI_RIDDEN)
		return;
	const char *a = s->state == YOSHI_OUT ? "YB_set" : s->state == YOSHI_STAND ? "YB_set_to_wait" : s->state == YOSHI_RUN ? "YB_RFjump" :
	                s->air ? "YB_Rjump2" : "YB_Rwait";
	bool once = s->state == YOSHI_OUT || s->state == YOSHI_STAND || s->air;
	act3d_yoshi(a, s->x - cam_x, s->y - cam_y, s->left, (float)s->t * (s->state == YOSHI_RUN ? 2.75f : once ? 1.0f : 1.2f), once && s->state != YOSHI_RUN);
}
