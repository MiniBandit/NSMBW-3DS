// NSMBW-3DS - course sprites: walking enemies and the goal.
//
// Walking enemies (NSMBW sprite 20) walk left, turn at walls, fall off ledges,
// can be stomped, and hurt the player from the side. They wake up when they
// get near the screen, like the original.

#include <math.h>
#include <3ds.h>
#include <citro2d.h>
#include "enemies.h"

#define E_HALF_W   9.0f
#define E_HEIGHT  18.0f
#define E_SPEED    0.6f
#define E_GRAVITY  0.45f
#define E_FALL_MAX 6.0f
#define WAKE_DIST  (400.0f + 48.0f)

void sprites_init(Sprites *s, const unsigned short *raw, int n)
{
	s->count = 0;
	s->goal_x = -1.0f;
	for (int i = 0; i < n; i++) {
		int type = raw[i * 3], x = raw[i * 3 + 1], y = raw[i * 3 + 2];
		if (type == SPR_GOAL) {
			s->goal_x = (float)x;
		} else if (type == SPR_GOOMBA && s->count < MAX_ENEMIES) {
			Enemy *e = &s->e[s->count++];
			*e = (Enemy){0};
			// sprite position is the top-left of its 24 px tile
			e->x = (float)x + 12.0f;
			e->y = (float)y + 24.0f;
			e->vx = -E_SPEED;
			e->alive = true;
		}
	}
}

u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x)
{
	u32 ev = 0;
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive) {
			if (e->squash > 0)
				e->squash--;
			continue;
		}
		if (!e->active) {
			if (e->x < cam_x + WAKE_DIST && e->x > cam_x - 48.0f)
				e->active = true;
			else
				continue;
		}

		// walk, turn at walls
		float nx = e->x + e->vx;
		if (coll_box_wall(m, nx, e->y, E_HALF_W, E_HEIGHT)) {
			e->vx = -e->vx;
			nx = e->x;
		}
		e->x = nx;

		// fall / land
		e->vy += E_GRAVITY;
		if (e->vy > E_FALL_MAX) e->vy = E_FALL_MAX;
		float ny = e->y + e->vy;
		float g = coll_ground(m, e->x, e->y, ny + 4.0f);
		if (g >= 0) {
			e->y = g;
			e->vy = 0;
		} else {
			e->y = ny;
		}
		if (e->y > (float)(m->h * TILE_PX + 48)) {
			e->alive = false;
			continue;
		}
		e->anim++;

		// player contact
		if (p->dead)
			continue;
		bool overlap_x = fabsf(p->x - e->x) < PLAYER_HALF_W + E_HALF_W - 2.0f;
		bool overlap_y = p->y > e->y - E_HEIGHT && p->y - p->height < e->y;
		if (overlap_x && overlap_y) {
			if (p->vy > 0.5f && p->y < e->y - E_HEIGHT * 0.4f) {
				e->alive = false;
				e->squash = 30;
				p->vy = (p->jump_held ? -6.8f : -4.2f);  // bounce
				p->on_ground = false;
				ev |= PLAYER_EV_STOMP;
			} else if (p->invuln == 0) {
				ev |= PLAYER_EV_HURT;
			}
		}
	}
	return ev;
}

// Placeholder enemy: a rounded dark-red body with eyes and two feet.
void sprites_draw(const Sprites *s, float cam_x, float cam_y)
{
	u32 body = C2D_Color32(0x90, 0x30, 0x60, 0xFF);
	u32 dark = C2D_Color32(0x40, 0x10, 0x28, 0xFF);
	u32 white = C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF);
	u32 black = C2D_Color32(0x10, 0x10, 0x10, 0xFF);

	for (int i = 0; i < s->count; i++) {
		const Enemy *e = &s->e[i];
		if (!e->alive && e->squash <= 0)
			continue;
		float x = e->x - cam_x, y = e->y - cam_y;
		if (x < -32 || x > 432 || y < -32 || y > 272)
			continue;
		float l = x - E_HALF_W, w = E_HALF_W * 2;
		if (!e->alive) {   // flattened
			C2D_DrawRectSolid(l, y - 5, 0, w, 5, body);
			continue;
		}
		float top = y - E_HEIGHT;
		C2D_DrawRectSolid(l + 2, top, 0, w - 4, 2, body);
		C2D_DrawRectSolid(l, top + 2, 0, w, E_HEIGHT - 6, body);
		C2D_DrawRectSolid(l + 4, top + 5, 0, 4, 5, white);
		C2D_DrawRectSolid(l + w - 8, top + 5, 0, 4, 5, white);
		C2D_DrawRectSolid(l + 5, top + 7, 0, 2, 3, black);
		C2D_DrawRectSolid(l + w - 7, top + 7, 0, 2, 3, black);
		int st = (e->anim / 10) & 1;
		C2D_DrawRectSolid(l + 1 + st, y - 4, 0, 6, 4, dark);
		C2D_DrawRectSolid(l + w - 7 - st, y - 4, 0, 6, 4, dark);
	}

}
