// NSMBW-3DS - items that come out of ? blocks (the grow power-up).
//
// A power-up rises out of its block, then slides along the ground, turning at
// walls and falling off ledges, until the player touches it.

#include <math.h>
#include <3ds.h>
#include <citro2d.h>
#include "items.h"
#include "spr.h"
#include "act3d.h"

#define I_HALF_W  9.0f
#define I_HEIGHT 18.0f
#define I_SPEED   1.5f      // the game's: 1 unit a frame, gravity 0.1875, falling 8
#define I_GRAVITY 0.28125f
#define I_FALL_MAX 12.0f
#define RISE_FRAMES 30
#define HANG_FRAMES 40        // out of the reserve; estimated, the Wii game has none
#define EGG_WAIT 40           // not confirmed: how long it lies there,
#define EGG_OUT  20           // and cracks
#define PROP_UP_SPEED 1.8f    // the propeller mushroom (0x80c6e420), units a frame
#define PROP_SIDE     1.8f

int items_form(int kind)
{
	switch (kind) {
	case ITEM_MUSHROOM: return FORM_BIG;
	case ITEM_FIRE: return FORM_FIRE;
	case ITEM_PROPELLER: return FORM_PROPELLER;
	case ITEM_ICE: return FORM_ICE;
	case ITEM_PENGUIN: return FORM_PENGUIN;
	case ITEM_MINI: return FORM_MINI;
	default: return -1;
	}
}

int form_item(int form)
{
	for (int k = 0; k <= ITEM_MINI; k++)
		if (items_form(k) == form)
			return k;
	return -1;
}

// The settings of the block sprites and the numbers the tiles have (Pa0_jyotyu).
int block_item(int code, const Player *p)
{
	static const s8 SPRITE[16] = { ITEM_COIN, ITEM_COIN, ITEM_FIRE, ITEM_FIRE, ITEM_PROPELLER, ITEM_PENGUIN, ITEM_MINI,
	                               ITEM_STAR, -1, ITEM_EGG, ITEM_COINS, ITEM_1UP, ITEM_VINE, ITEM_SPRING, -2, ITEM_ICE };
	static const s8 TILE[48] = {
		ITEM_COIN, ITEM_FIRE, ITEM_STAR, ITEM_COIN, ITEM_VINE, ITEM_1UP, ITEM_MINI, ITEM_PROPELLER, ITEM_PENGUIN, ITEM_ICE,
		[16] = ITEM_COIN, ITEM_FIRE, ITEM_STAR, -1, ITEM_VINE, ITEM_SPRING, ITEM_MINI, ITEM_PROPELLER, ITEM_PENGUIN, ITEM_EGG, ITEM_ICE,
		[33] = ITEM_COIN, ITEM_COINS, ITEM_FIRE, ITEM_STAR, ITEM_1UP, ITEM_VINE, ITEM_MINI, ITEM_PROPELLER, ITEM_PENGUIN, ITEM_EGG, ITEM_ICE,
	};
	int k = code == BLOCK_1UP ? ITEM_1UP : code == BLOCK_STAR ? ITEM_STAR : code == BLOCK_POWERUP ? ITEM_FIRE :
	        code > BLOCK_COINS && code < BLOCK_PSWITCH ? ITEM_COINS :
	        code >= BLOCK_SPRITE ? SPRITE[code & 15] : code < 44 && (code < 10 || TILE[code]) ? TILE[code] : ITEM_COIN;
	if (k == -1)                             // another star while the first one lasts
		k = p->star > 0 ? ITEM_STAR : ITEM_COIN;
	if (k == -2)
		k = p->big ? ITEM_COIN : ITEM_MUSHROOM;
	if (!p->big && (k == ITEM_FIRE || k == ITEM_PROPELLER || k == ITEM_PENGUIN || k == ITEM_ICE))
		k = ITEM_MUSHROOM;
	return k;
}

void items_init(Items *s)
{
	for (int i = 0; i < MAX_ITEMS; i++)
		s->it[i].alive = false;
	s->hatched = false;
}

void items_drop(Items *s, float x, float y, int kind)
{
	for (int i = 0; i < MAX_ITEMS; i++)
		if (!s->it[i].alive) {
			bool stays = kind == ITEM_FIRE || kind == ITEM_ICE;
			s->it[i] = (Item){ .x = x, .y = y - 2, .vx = stays ? 0 : I_SPEED, .vy = -4.5f, .right = true, .alive = true, .kind = kind };
			return;
		}
}

// As in New Super Mario Bros. on the DS: it hangs at the top of the picture, over him, for
// a moment, and then comes down through whatever is in between.
bool items_fall(Items *s, int kind)
{
	for (int i = 0; i < MAX_ITEMS; i++)
		if (!s->it[i].alive) {
			s->it[i] = (Item){ .y = s->top, .right = true, .alive = true, .hangs = HANG_FRAMES, .kind = kind };
			return true;
		}
	return false;
}

u32 items_take(Items *s, int kind)
{
	if (kind != ITEM_1UP && kind != ITEM_STAR)
		s->got = kind;
	return kind == ITEM_1UP ? PLAYER_EV_1UP : kind == ITEM_STAR ? PLAYER_EV_STAR : PLAYER_EV_POWERUP;
}

void items_spawn(Items *s, int tx, int ty, bool moving_right, int kind)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		Item *it = &s->it[i];
		if (it->alive)
			continue;
		it->alive = true;
		it->held = false;
		it->hangs = 0;
		it->through = 0;
		it->x = (float)(tx * TILE_PX + TILE_PX / 2);
		it->y = (float)(ty * TILE_PX + TILE_PX);   // starts inside the block
		it->vx = moving_right ? I_SPEED : -I_SPEED;
		it->vy = 0;
		it->rise = RISE_FRAMES;
		it->kind = kind;
		it->right = moving_right;
		it->flutter = 0;
		if (kind == ITEM_FIRE || kind == ITEM_ICE || kind == ITEM_EGG)   // flowers stay where they come out
			it->vx = 0;
		if (kind == ITEM_PROPELLER)
			it->vx = 0, it->flutter = 1;
		return;
	}
}

u32 items_update(Items *s, CollMap *m, Player *p)
{
	u32 ev = 0;
	for (int i = 0; i < MAX_ITEMS; i++) {
		Item *it = &s->it[i];
		if (!it->alive || it->held)
			continue;
		if (it->kind == ITEM_EGG && it->rise == 0 && ++it->flutter >= EGG_WAIT + EGG_OUT) {
			it->alive = false;
			s->hatched = true;
			s->hatch_x = it->x, s->hatch_y = it->y;
			continue;
		}
		if (it->hangs > 0) {
			it->x = p->x;
			it->y = s->top + 28.0f;
			if (--it->hangs == 0)
				it->through = fmaxf(p->y - 2.0f, it->y);
			continue;
		}
		if (it->through > 0) {
			it->vy = fminf(it->vy + I_GRAVITY, I_FALL_MAX);
			it->y += it->vy;
			if (it->y >= it->through) {
				it->y = it->through;
				it->through = 0;
				it->vx = it->kind == ITEM_FIRE || it->kind == ITEM_ICE ? 0 : I_SPEED;
			}
		} else if (it->rise > 0) {
			it->y -= (float)TILE_PX / RISE_FRAMES;
			it->rise--;
			if (it->rise == 0 && it->flutter && it->kind != ITEM_EGG)
				it->vy = -PROP_UP_SPEED * 1.5f, it->vx = it->right ? PROP_SIDE * 1.5f : -PROP_SIDE * 1.5f;
		} else if (it->flutter && it->kind != ITEM_EGG) {
			// up in the air on its propeller, then slowly down
			it->flutter++;
			it->vx = coll_walk(m, &it->x, it->y, it->vx, I_HALF_W, I_HEIGHT);
			if (it->flutter > 32)
				it->vx -= fmaxf(-0.0625f, fminf(0.0625f, it->vx));
			it->vy = fminf(it->vy + 0.046875f * 1.5f, 0.5f * 1.5f);
			float g = it->vy > 0 ? coll_ground(m, it->x, it->y, it->y + it->vy + 2.0f) : -1.0f;
			if (g >= 0) {
				it->y = g;
				it->vy = 0;
			} else {
				it->y += it->vy;
			}
			if (it->y > (float)(m->h * TILE_PX + 48)) {
				it->alive = false;
				continue;
			}
		} else {
			if (it->vy >= 0 && it->vy <= 1.0f)
				coll_carry(m, &it->x, &it->y, I_HALF_W, I_HEIGHT);
			it->vx = coll_walk(m, &it->x, it->y, it->vx, I_HALF_W, I_HEIGHT);
			it->vy += I_GRAVITY;
			if (it->vy > I_FALL_MAX) it->vy = I_FALL_MAX;
			float ny = it->y + it->vy;
			float g = coll_ground(m, it->x, it->y, ny + 2.0f);
			if (g >= 0) {
				it->y = g;
				it->vy = it->kind == ITEM_STAR ? -4.0f * 1.5f : 0;   // stars bounce
			} else {
				it->y = ny;
			}
			if (it->y > (float)(m->h * TILE_PX + 48)) {
				it->alive = false;
				continue;
			}
		}
		if (!p->dead && it->kind != ITEM_EGG &&
		    fabsf(p->x - it->x) < PLAYER_HALF_W + I_HALF_W &&
		    p->y > it->y - I_HEIGHT && p->y - p->height < it->y) {
			it->alive = false;
			ev |= items_take(s, it->kind);
		}
	}
	return ev;
}

// Power-up, rendered offline from the game's own item model.
void items_draw(const Items *s, float cam_x, float cam_y)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		const Item *it = &s->it[i];
		if (!it->alive)
			continue;
		float x = it->x - cam_x, y = it->y - cam_y;
		if (x < -40 || x > 440 || y < -8 || y > 300)
			continue;
		static const u8 LOOKS[] = { A3_MUSHROOM, A3_FIRE, A3_1UP, A3_STAR, A3_PROPELLER, A3_ICE, A3_PENGUIN, A3_MINI, A3_EGG };
		if (it->kind == ITEM_EGG && it->flutter > 0 &&
		    act3d_actor("I_yoshi_egg", "I_yoshi_egg", it->flutter > EGG_WAIT ? "out" : "wait", x, y, 1, 0, 0,
		                (float)(it->flutter > EGG_WAIT ? it->flutter - EGG_WAIT : it->flutter), it->flutter > EGG_WAIT))
			continue;
		int id = LOOKS[it->kind];
		static int tick;
		if (act3d_prop(id, x, y, false, tick++))
			continue;
		spr_draw(it->kind == ITEM_FIRE || it->kind == ITEM_ICE ? SPR_ITEM_FIRE : it->kind == ITEM_1UP ? SPR_ITEM_1UP :
		         it->kind == ITEM_STAR ? SPR_ITEM_STAR : SPR_ITEM_GROW, x, y, false);
	}
}
