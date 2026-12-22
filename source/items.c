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
		if (kind == ITEM_FIRE)   // flowers stay where they come out
			it->vx = 0;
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
		} else {
			if (it->vy >= 0 && it->vy <= 1.0f)
				coll_carry(m, &it->x, &it->y, I_HALF_W, I_HEIGHT);
			float nx = it->x + it->vx;
			if (coll_box_wall(m, nx, it->y, I_HALF_W, I_HEIGHT)) {
				it->vx = -it->vx;
				nx = it->x;
			}
			it->x = nx;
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
			ev |= it->kind == ITEM_FIRE ? PLAYER_EV_FIRE :
			      it->kind == ITEM_1UP ? PLAYER_EV_1UP :
			      it->kind == ITEM_STAR ? PLAYER_EV_STAR : PLAYER_EV_POWERUP;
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
		int id = it->kind == ITEM_FIRE ? A3_FIRE : it->kind == ITEM_1UP ? A3_1UP :
		         it->kind == ITEM_STAR ? A3_STAR : A3_MUSHROOM;
		static int tick;
		if (act3d_prop(id, x, y, false, tick++))
			continue;
		spr_draw(it->kind == ITEM_FIRE ? SPR_ITEM_FIRE : it->kind == ITEM_1UP ? SPR_ITEM_1UP :
		         it->kind == ITEM_STAR ? SPR_ITEM_STAR : SPR_ITEM_GROW, x, y, false);
	}
}
