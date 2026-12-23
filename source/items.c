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

// The settings of the block sprites and the numbers the tiles have (Pa0_jyotyu).
int block_item(int code, const Player *p)
{
	static const s8 SPRITE[16] = { ITEM_COIN, ITEM_COIN, ITEM_FIRE, ITEM_FIRE, ITEM_PROPELLER, ITEM_PENGUIN, ITEM_MINI,
	                               ITEM_STAR, -1, ITEM_EGG, ITEM_COINS, ITEM_1UP, ITEM_VINE, ITEM_SPRING, -2, ITEM_ICE };
	static const s8 TILE[10] = { ITEM_COIN, ITEM_FIRE, ITEM_STAR, ITEM_COIN, ITEM_VINE, ITEM_1UP, ITEM_SPRING, ITEM_MINI, ITEM_PROPELLER, ITEM_ICE };
	int k = code == BLOCK_1UP ? ITEM_1UP : code == BLOCK_STAR ? ITEM_STAR : code == BLOCK_POWERUP ? ITEM_FIRE :
	        code > BLOCK_COINS && code < BLOCK_PSWITCH ? ITEM_COINS :
	        code >= BLOCK_SPRITE ? SPRITE[code & 15] : code < 10 ? TILE[code] : ITEM_COIN;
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
}

void items_spawn(Items *s, int tx, int ty, bool moving_right, int kind)
{
	for (int i = 0; i < MAX_ITEMS; i++) {
		Item *it = &s->it[i];
		if (it->alive)
			continue;
		it->alive = true;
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
		if (!it->alive)
			continue;
		if (it->rise > 0) {
			it->y -= (float)TILE_PX / RISE_FRAMES;
			it->rise--;
			if (it->rise == 0 && it->flutter)
				it->vy = -PROP_UP_SPEED * 1.5f, it->vx = it->right ? PROP_SIDE * 1.5f : -PROP_SIDE * 1.5f;
		} else if (it->flutter) {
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
		if (!p->dead &&
		    fabsf(p->x - it->x) < PLAYER_HALF_W + I_HALF_W &&
		    p->y > it->y - I_HEIGHT && p->y - p->height < it->y) {
			it->alive = false;
			if (it->kind != ITEM_1UP && it->kind != ITEM_STAR)
				s->got = it->kind;
			ev |= it->kind == ITEM_1UP ? PLAYER_EV_1UP : it->kind == ITEM_STAR ? PLAYER_EV_STAR : PLAYER_EV_POWERUP;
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
		int id = LOOKS[it->kind];
		static int tick;
		if (act3d_prop(id, x, y, false, tick++))
			continue;
		spr_draw(it->kind == ITEM_FIRE || it->kind == ITEM_ICE ? SPR_ITEM_FIRE : it->kind == ITEM_1UP ? SPR_ITEM_1UP :
		         it->kind == ITEM_STAR ? SPR_ITEM_STAR : SPR_ITEM_GROW, x, y, false);
	}
}
