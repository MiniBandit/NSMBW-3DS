// See carry.h. The numbers are the game's own (the POW block's from 0x80954b30 on, the barrel's
// from 0x8088532c, the spring's from 0x80bd7530).
#include <math.h>
#include "carry.h"
#include "audio.h"
#include "bits.h"

#define U 1.5f
#define THROW_VX   (2.5f * U)    // and three quarters of his own speed
#define THROW_VY   (1.5f * U)    // downwards
#define DROP_VX    (1.25f * U)   // ducking he only puts it down
#define DROP_VY    (0.5f * U)
#define POW_OFF_T  20            // a guess: how long the flattened block stays

typedef struct { float hw, h, gravity, fall; } Kind;

static const Kind *kind_of(int type)
{
	static const Kind POW = { 8 * U, 16 * U, 0.1875f * U, 4.5f * U }, BARREL = { 12 * U, 24 * U, 0.1875f * U, 6.0f * U },
	                  SPRING = { 8 * U, 16 * U, 0.125f * U, 4.0f * U };
	return type == O_POW ? &POW : type == O_BARREL ? &BARREL : type == O_SPRING ? &SPRING : 0;
}

bool carry_kind(int type) { return kind_of(type) != 0; }

bool carry_takes(const Player *p, float x, float foot, float hw, float h, bool grab, bool press)
{
	if (!grab || p->carry || p->throw_t || p->in_water || p->climb || p->pound || p->belly || p->prop || p->ride || p->crouch ||
	    p->dead || !p->on_ground || player_mini(p))
		return false;
	float dx = x - p->x;
	bool beside = fabsf(dx) < hw + 12.0f + 3.0f && p->y > foot - h + 2.0f && p->y - p->height < foot && (dx < 0) == p->facing_left;
	bool on_top = fabsf(p->y - (foot - h)) < 2.0f && fabsf(dx) < hw;
	return beside || (on_top && press);
}

bool carry_mover(const Obj *o, int i, Mover *mv)
{
	const Kind *k = kind_of(o->type);
	if (!k || !o->alive || o->type == O_SPRING || o->hold == HOLD_HANDS || o->hold == HOLD_THROWN || o->hold == HOLD_OFF)
		return false;
	float x = o->x + 12, foot = o->y + 24;
	*mv = (Mover){ .solid = true, .x0 = x - k->hw, .x1 = x + k->hw, .top = foot - k->h, .bottom = foot, .dy = o->vy, .id = CARRY_ID + i };
	return true;
}

static void pow_off(Obj *o, ObjEvents *ev)
{
	ev->pow = true;
	o->hold = HOLD_OFF;
	o->timer = 0;
	o->vx = o->vy = 0;
}

bool carry_step(Obj *o, int i, Player *p, const CollMap *m, bool press, ObjEvents *ev)
{
	const Kind *k = kind_of(o->type);
	float x = o->x + 12, foot = o->y + 24;
	if (o->hold == HOLD_OFF) {
		if (++o->timer >= POW_OFF_T)
			o->alive = false;
		return true;
	}
	if (o->hold == HOLD_HANDS) {
		player_hands(p, &x, &foot);
		foot += 6.0f + (k->h - 24.0f) * 0.5f;
		o->vx = o->vy = 0;
		float dir = p->facing_left ? -1.0f : 1.0f;
		if (p->dead || p->in_water || p->climb) {
			p->carry = false;
			o->hold = HOLD_DROPPED;
		} else if (p->throw_t >= THROW_LEAVES) {
			p->carry = false;
			o->hold = p->crouch ? HOLD_DROPPED : HOLD_THROWN;
			o->vx = p->crouch ? dir * DROP_VX : dir * THROW_VX + 0.75f * p->vx;
			o->vy = p->crouch ? DROP_VY : THROW_VY;
			o->hp = 0;
			// out of a wall he stands against
			for (int n = 0; n < 8 && coll_box_wall(m, x, foot - 2.0f, k->hw, k->h - 4.0f); n++)
				x -= dir * 4.0f;
		}
		o->x = x - 12;
		o->y = foot - 24;
		return true;
	}
	if (o->type == O_POW && p->bumped_mover == CARRY_ID + i) {
		pow_off(o, ev);
		return true;
	}
	if (o->hold == HOLD_NONE && o->timer == 0 && carry_takes(p, x, foot, k->hw, k->h, p->dash, press && o->type != O_SPRING)) {
		o->hold = HOLD_HANDS;
		p->carry = true;
		return true;
	}

	bool flies = o->hold == HOLD_THROWN;
	o->vy = fminf(o->vy + k->gravity, k->fall);
	float g = o->vy >= 0 ? coll_ground(m, x, foot, foot + o->vy + 1.0f) : -1.0f;
	bool wall = o->vx != 0 && coll_box_wall(m, x + o->vx, foot - 4.0f, k->hw, k->h - 8.0f);
	if (wall && !flies)
		o->vx = 0;
	foot = g >= 0 ? g : foot + o->vy;
	if (g >= 0)
		o->vy = 0;
	if (flies && o->type == O_POW && (g >= 0 || wall)) {
		pow_off(o, ev);
	} else if (flies && o->type == O_BARREL && wall) {      // rolls until something is in the way
		shout(SFX_BREAK, FX_BURST, 0, x, foot - k->h / 2);
		o->alive = false;
	} else if (o->type == O_SPRING && o->hold != HOLD_NONE) {
		if (wall)
			o->vx = 0;
		if (g >= 0 && flies && o->hp == 0) {                // hops once
			o->hp = 1;
			o->vx *= 0.5f;
			o->vy = -2.0f * U;
		} else if (g >= 0) {
			o->vx = 0;
			o->hold = HOLD_NONE;
		}
	} else if (o->hold == HOLD_DROPPED && g >= 0) {
		o->vx = 0;
		o->hold = HOLD_NONE;
	}
	x += o->vx;
	if (o->type == O_BARREL && flies) {
		o->ang += o->vx / k->hw;
		ev->thrown = true;
		ev->thrown_x = x;
		ev->thrown_y = foot - k->h / 2;
		ev->thrown_r = k->hw * 0.7f;
	}
	if (foot > (float)(m->h * TILE_PX + 80))
		o->alive = false;
	o->x = x - 12;
	o->y = foot - 24;
	return o->hold != HOLD_NONE;
}
