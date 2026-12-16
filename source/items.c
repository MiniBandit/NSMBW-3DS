// NSMBW-3DS - items that come out of ? blocks (the grow power-up).
//
// A power-up rises out of its block, then slides along the ground, turning at
// walls and falling off ledges, until the player touches it.

#include <math.h>
#include <3ds.h>
#include <citro2d.h>
#include "items.h"

#define I_HALF_W  9.0f
#define I_HEIGHT 18.0f
#define I_SPEED   1.3f
#define I_GRAVITY 0.45f
#define I_FALL_MAX 6.0f
#define RISE_FRAMES 30

void items_init(Items *s)
{
	for (int i = 0; i < MAX_ITEMS; i++)
		s->it[i].alive = false;
}

void items_spawn(Items *s, int tx, int ty, bool moving_right)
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
				it->vy = 0;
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
			ev |= PLAYER_EV_POWERUP;
		}
	}
	return ev;
}

// Placeholder power-up: a glowing green orb with a plus sign.
void items_draw(const Items *s, float cam_x, float cam_y)
{
	u32 orb = C2D_Color32(0x30, 0xC0, 0x60, 0xFF);
	u32 rim = C2D_Color32(0x18, 0x70, 0x38, 0xFF);
	u32 plus = C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF);
	for (int i = 0; i < MAX_ITEMS; i++) {
		const Item *it = &s->it[i];
		if (!it->alive)
			continue;
		float x = it->x - cam_x, y = it->y - cam_y;
		if (x < -32 || x > 432 || y < -32 || y > 272)
			continue;
		float cy = y - I_HEIGHT / 2;
		C2D_DrawCircleSolid(x, cy, 0, I_HALF_W, rim);
		C2D_DrawCircleSolid(x, cy, 0, I_HALF_W - 2, orb);
		C2D_DrawRectSolid(x - 5, cy - 1.5f, 0, 10, 3, plus);
		C2D_DrawRectSolid(x - 1.5f, cy - 5, 0, 3, 10, plus);
	}
}
