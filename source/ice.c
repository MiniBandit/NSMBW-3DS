#include <math.h>
#include <string.h>
#include "ice.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"

#define U 1.5f
#define ICE_TIME    480          // not confirmed: how long it lasts,
#define ICE_SHAKE   60           // and shakes before it thaws
#define ICE_GRAVITY (0.1875f * U)
#define ICE_FALL    (4.0f * U)
#define ICE_THROW   (3.0f * U)   // and three quarters of his own speed (0x80121990)
#define ICE_LIFT    30.0f        // wider ones are too big to pick up

void ice_init(Ice *s, Sprites *spr, Critters *crit, Objects *objs)
{
	memset(s, 0, sizeof *s);
	s->spr = spr;
	s->crit = crit;
	s->objs = objs;
}

static void place_owner(Ice *s, const IceBlock *b)
{
	float x = b->x + b->ox, y = b->y + b->oy;
	if (b->owner == ICE_OF_ENEMY)
		s->spr->e[b->idx].x = x, s->spr->e[b->idx].y = y;
	else if (b->owner == ICE_OF_CRITTER)
		s->crit->c[b->idx].x = x, s->crit->c[b->idx].y = y;
	else
		s->objs->o[b->idx].x = x, s->objs->o[b->idx].y = y;
}

static bool owner_there(const Ice *s, const IceBlock *b)
{
	return b->owner == ICE_OF_ENEMY ? s->spr->e[b->idx].alive : b->owner == ICE_OF_CRITTER ? s->crit->c[b->idx].alive
	                                                          : s->objs->o[b->idx].alive && !s->objs->o[b->idx].fall.on;
}

static void owner_free(Ice *s, const IceBlock *b, bool gone)
{
	if (b->owner == ICE_OF_ENEMY) {
		Enemy *e = &s->spr->e[b->idx];
		e->frozen = false;
		e->vy = 0;
		if (gone)
			e->alive = false, e->squash = 0;
	} else if (b->owner == ICE_OF_CRITTER) {
		Critter *c = &s->crit->c[b->idx];
		c->frozen = false;
		c->vy = 0;
		if (gone)
			c->alive = false;
	} else {
		Obj *o = &s->objs->o[b->idx];
		o->frozen = false;
		if (gone)
			o->alive = false;
	}
}

static void shatter(Ice *s, IceBlock *b)
{
	owner_free(s, b, true);
	shout(SFX_ICE_BREAK, FX_ICE_BREAK, 200, b->x, b->y - b->h / 2);
	for (int i = 0; i < 6; i++) {
		float side = (float)(i % 3 - 1), up = (float)(i / 3);
		s->piece[s->next_piece].x = b->x + side * b->hw * 0.6f;
		s->piece[s->next_piece].y = b->y - b->h * (0.3f + 0.4f * up);
		s->piece[s->next_piece].vx = side * 1.5f * U + b->vx * 0.2f;
		s->piece[s->next_piece].vy = -(1.5f + up * 1.2f) * U;
		s->piece[s->next_piece].ang = 0;
		s->piece[s->next_piece].kind = i % 3;
		s->piece[s->next_piece].t = 60;
		s->next_piece = (s->next_piece + 1) % 24;
	}
	b->state = ICE_NONE;
}

bool ice_ball(Ice *s, float x, float y, float r)
{
	FrozenBox box = { 0 };
	int owner = ICE_OF_ENEMY, i = sprites_freeze(s->spr, x, y, r, &box);
	if (i == FREEZE_MISS)
		owner = ICE_OF_CRITTER, i = critters_freeze(s->crit, x, y, r, &box);
	if (i == FREEZE_MISS)
		owner = ICE_OF_OBJECT, i = objects_freeze(s->objs, x, y, r, &box);
	if (i == FREEZE_MISS) {
		for (int k = 0; k < MAX_ICE; k++) {        // on a block: it just goes out
			const IceBlock *b = &s->b[k];
			if (b->state && fabsf(x - b->x) < b->hw + r && y > b->y - b->h - r && y < b->y + r)
				return true;
		}
		return false;
	}
	if (i < 0)
		return true;
	IceBlock *b = NULL;
	for (int k = 0; k < MAX_ICE; k++)
		if (!s->b[k].state)
			b = &s->b[k];
	if (!b)                                        // the one with the least time left makes room
		for (int k = 0; k < MAX_ICE; k++)
			if (s->b[k].state == ICE_STILL && (!b || s->b[k].t < b->t))
				b = &s->b[k];
	if (!b)
		return true;
	if (b->state)
		owner_free(s, b, false);
	*b = (IceBlock){ .state = ICE_STILL, .owner = (u8)owner, .idx = (short)i, .fixed = box.fixed, .x = box.x, .y = box.foot,
	                 .ox = box.own_x - box.x, .oy = box.own_y - box.foot, .hw = box.hw, .h = box.h, .t = ICE_TIME };
	if (b->owner == ICE_OF_ENEMY)
		s->spr->e[i].frozen = true;
	else if (b->owner == ICE_OF_CRITTER)
		s->crit->c[i].frozen = true;
	else
		s->objs->o[i].frozen = true;
	shout(SFX_ICE_FREEZE, FX_ICE_HIT, 0, b->x, b->y - b->h / 2);
	return true;
}

bool ice_fire(Ice *s, float x, float y, float r)
{
	for (int k = 0; k < MAX_ICE; k++) {
		IceBlock *b = &s->b[k];
		if (b->state != ICE_STILL || fabsf(x - b->x) >= b->hw + r || y < b->y - b->h - r || y > b->y + r)
			continue;
		b->t = 1;
		return true;
	}
	return false;
}

int ice_movers(const Ice *s, Mover *mv, int n, int max)
{
	for (int k = 0; k < MAX_ICE && n < max; k++) {
		const IceBlock *b = &s->b[k];
		if (b->state == ICE_STILL)
			mv[n++] = (Mover){ .solid = true, .x0 = b->x - b->hw, .x1 = b->x + b->hw, .top = b->y - b->h, .bottom = b->y,
			                   .dy = b->fixed ? 0 : b->vy, .id = ICE_ID + k };
	}
	return n;
}

// He takes hold of the one in front of him, or the one he stands on.
static bool takes(const IceBlock *b, const Player *p, u32 held, u32 down)
{
	const u32 GRAB = KEY_B | KEY_Y;
	if (b->fixed || b->hw > ICE_LIFT || p->carry || p->throw_t || p->in_water || p->climb || p->pound || p->belly || p->prop ||
	    p->dead || player_mini(p) || !(held & GRAB))
		return false;
	float dx = b->x - p->x;
	bool beside = fabsf(dx) < b->hw + 12.0f + 3.0f && p->y > b->y - b->h + 2.0f && p->y - p->height < b->y && (dx < 0) == p->facing_left;
	bool on_top = p->on_ground && fabsf(p->y - (b->y - b->h)) < 2.0f && fabsf(dx) < b->hw;
	return (beside && p->on_ground) || (on_top && (down & GRAB));
}

void ice_update(Ice *s, const CollMap *m, Player *p, u32 held, u32 down, float cam_x)
{
	for (int i = 0; i < 24; i++)
		if (s->piece[i].t > 0) {
			s->piece[i].t--;
			s->piece[i].vy += ICE_GRAVITY;
			s->piece[i].x += s->piece[i].vx;
			s->piece[i].y += s->piece[i].vy;
			s->piece[i].ang += s->piece[i].vx * 0.08f;
		}
	for (int k = 0; k < MAX_ICE; k++) {
		IceBlock *b = &s->b[k];
		if (!b->state)
			continue;
		bool mine = b->state == ICE_HELD;
		if (!owner_there(s, b)) {                  // a shell or the like got to it
			if (mine)
				p->carry = false;
			shatter(s, b);
			continue;
		}
		if (b->grace > 0)
			b->grace--;
		if (--b->t <= 0) {
			if (mine)
				p->carry = false;
			shout(SFX_ICE_THAW, FX_ICE_THAW, 0, b->x, b->y - b->h / 2);
			owner_free(s, b, false);
			b->state = ICE_NONE;
			continue;
		}
		if (p->pounded_mover == ICE_ID + k && !player_mini(p)) {
			shatter(s, b);
			continue;
		}
		if (mine) {
			player_hands(p, &b->x, &b->y);
			b->y += 6.0f;
			b->vx = b->vy = 0;
			if (p->dead || p->in_water || p->climb) {
				p->carry = false;
				b->state = ICE_STILL;
			} else if (p->throw_t >= THROW_LEAVES) {
				p->carry = false;
				b->state = ICE_THROWN;
				b->vx = (p->facing_left ? -ICE_THROW : ICE_THROW) + 0.75f * p->vx;
				b->vy = 0;
				b->grace = 20;
			}
			place_owner(s, b);
			continue;
		}
		if (b->fixed)
			continue;
		if (b->state == ICE_STILL && takes(b, p, held, down)) {
			b->state = ICE_HELD;
			p->carry = true;
			continue;
		}
		// down it goes; on water it floats
		float water = s->objs->water_y;
		if (water >= 0 && b->y - b->h * 0.6f > water)
			b->vy = fmaxf(b->vy - 0.2f * U, -1.0f * U);
		else if (water >= 0 && b->y > water + 2.0f)
			b->vy *= 0.8f;
		else
			b->vy = fminf(b->vy + ICE_GRAVITY, ICE_FALL);
		float g = b->vy >= 0 ? coll_ground(m, b->x, b->y, b->y + b->vy + 1.0f) : -1.0f;
		if (g >= 0) {
			if (b->vy > 1.5f * U)
				shout(SFX_ICE_LAND, -1, 0, b->x, b->y);
			b->y = g;
			b->vy = 0;
		} else {
			b->y += b->vy;
		}
		if (b->state == ICE_THROWN) {
			float dir = b->vx < 0 ? -1.0f : 1.0f;
			if (coll_box_wall(m, b->x + b->vx + dir * b->hw * 0.5f, b->y - 2.0f, b->hw * 0.5f, b->h * 0.7f)) {
				shatter(s, b);
				continue;
			}
			b->x += b->vx;
			// what is in its way goes flying
			float cy = b->y - b->h / 2, r = b->hw + 2.0f;
			sprites_hit(s->spr, b->x + dir * 4.0f, cy, r * 0.6f);
			critters_hit(s->crit, b->x + dir * 4.0f, cy, r * 0.6f);
			objects_hit(s->objs, b->x + dir * 4.0f, cy, r * 0.6f);
			if (b->x < cam_x - 120 || b->x > cam_x + 520) {
				owner_free(s, b, true);
				b->state = ICE_NONE;
				continue;
			}
		}
		if (b->y > (float)(m->h * TILE_PX + 80)) {
			owner_free(s, b, true);
			b->state = ICE_NONE;
			continue;
		}
		place_owner(s, b);
	}
}

void ice_draw(const Ice *s, float cam_x, float cam_y, bool back)
{
	static const struct { const char *name; float w, h; } CUBE[6] = {
		{ "ice_A1", 20, 20 }, { "ice_B1", 24, 36 }, { "ice_C1", 36, 24 }, { "ice_A2", 64, 64 }, { "ice_B2", 64, 96 }, { "ice_C2", 96, 64 },
	};
	static const char *const PIECE[3] = { "icepiece_s01", "icepiece_s02", "icepiece_s03" };
	for (int k = 0; k < MAX_ICE; k++) {
		const IceBlock *b = &s->b[k];
		if (!b->state)
			continue;
		float w = b->hw * 2 / U, h = b->h / U, best = 1e9f;
		int c = 0;
		for (int i = 0; i < 6; i++) {
			float off = fabsf(CUBE[i].w - w) + fabsf(CUBE[i].h - h);
			if (off < best)
				best = off, c = i;
		}
		float x = b->x - cam_x, y = b->y - cam_y;
		if (b->t < ICE_SHAKE)
			x += b->t & 2 ? 1.0f : -1.0f;
		act3d_hide("ice", CUBE[c].name, "mat_ice_outside", !back);
		act3d_hide("ice", CUBE[c].name, "mat_ice_inside", back);
		act3d_stretch(h / CUBE[c].h / (w / CUBE[c].w));
		act3d_actor("ice", CUBE[c].name, NULL, x, y, w / CUBE[c].w, 0, 0, 0, false);
	}
	for (int i = 0; i < 24 && !back; i++)
		if (s->piece[i].t > 0)
			act3d_actor("ice_piece", PIECE[s->piece[i].kind], NULL, s->piece[i].x - cam_x, s->piece[i].y - cam_y, 1, 0, s->piece[i].ang, 0, false);
}

// The block round him once an Ice Bro has hit him.
void ice_draw_player(const Player *p, float cam_x, float cam_y, bool back)
{
	if (!p->iced || p->stun <= 0 || p->dead)
		return;
	const char *m = p->big ? "ice_B1" : "ice_A1";
	float x = p->x - cam_x + (p->stun < 60 ? (p->stun & 2 ? 1.0f : -1.0f) : 0);
	act3d_hide("ice", m, "mat_ice_outside", !back);
	act3d_hide("ice", m, "mat_ice_inside", back);
	act3d_actor("ice", m, NULL, x, p->y - cam_y, 1.1f, 0, 0, 0, false);
}
