// NSMBW-3DS - walking enemies (Goomba, Koopa Troopa / Paratroopa, shells)
// and the goal.
//
// Enemies walk, turn at walls, fall off ledges, can be stomped, and hurt the
// player from the side. They wake up when they get near the screen, like the
// original. A stomped Koopa leaves its shell: touch or stomp it to kick it;
// a moving shell knocks out other enemies and bounces off walls.

#include <math.h>
#include <3ds.h>
#include <citro2d.h>
#include "enemies.h"
#include "spr.h"
#include "act3d.h"

#define E_HALF_W   9.0f
#define E_HEIGHT  18.0f
#define K_HEIGHT  26.0f
#define S_HEIGHT  16.0f
#define E_SPEED    0.6f
#define SHELL_SPEED 5.0f
#define E_GRAVITY  0.45f
#define E_FALL_MAX 6.0f
#define WAKE_DIST  (400.0f + 48.0f)

static int nyb(const u8 *set, int n)
{
	u8 b = set[(n - 1) / 2];
	return (n & 1) ? (b >> 4) : (b & 15);
}

static float height_of(const Enemy *e)
{
	return (e->kind == EK_SHELL || e->kind == EK_BUZZY_SHELL) ? S_HEIGHT :
	       e->kind == EK_KOOPA ? K_HEIGHT : E_HEIGHT;
}

static bool is_shell(const Enemy *e)
{
	return e->kind == EK_SHELL || e->kind == EK_BUZZY_SHELL;
}

void sprites_init(Sprites *s, const unsigned short *raw, int n, int stride)
{
	s->count = 0;
	s->goal_x = -1.0f;
	for (int i = 0; i < n; i++) {
		const unsigned short *r = raw + i * stride;
		int type = r[0], x = r[1], y = r[2];
		const u8 *set = (const u8 *)(r + 3);
		if (type == TYPE_GOAL) {
			s->goal_x = (float)x;
			continue;
		}
		if ((type != TYPE_GOOMBA && type != TYPE_KOOPA && type != TYPE_PARATROOPA &&
		     type != TYPE_DRYBONES && type != TYPE_PARAGOOMBA && type != TYPE_BUZZY &&
		     type != TYPE_SPINY)
		    || s->count >= MAX_ENEMIES)
			continue;
		Enemy *e = &s->e[s->count++];
		*e = (Enemy){0};
		// sprite position is the top-left of its 24 px tile
		e->x = (float)x + 12.0f;
		e->y = (float)y + 24.0f;
		e->vx = -E_SPEED;
		e->alive = true;
		e->kind = EK_GOOMBA;
		if (type == TYPE_KOOPA) {
			e->kind = (nyb(set, 5) == 1 || nyb(set, 11)) ? EK_SHELL : EK_KOOPA;
			if (e->kind == EK_SHELL)
				e->vx = 0;
		} else if (type == TYPE_PARAGOOMBA) {
			e->hops = true;
		} else if (type == TYPE_SPINY) {
			e->kind = EK_SPINY;
		} else if (type == TYPE_BUZZY) {
			e->kind = (nyb(set, 12) & 2) ? EK_BUZZY_SHELL : EK_BUZZY;
			if (e->kind == EK_BUZZY_SHELL)
				e->vx = 0;
		} else if (type == TYPE_DRYBONES) {
			e->kind = EK_DRYBONES;
		} else if (type == TYPE_PARATROOPA) {
			e->kind = EK_KOOPA;
			e->hops = true;
		}
	}
}

static void kick(Enemy *e, const Player *p)
{
	e->vx = p->x < e->x ? SHELL_SPEED : -SHELL_SPEED;
	e->grace = 12;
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
		if (e->grace > 0)
			e->grace--;
		if (e->down > 0) {   // dry bones in a heap: stays put, then gets up
			if (--e->down == 0)
				e->vx = p->x < e->x ? -E_SPEED : E_SPEED;
			else
				continue;
		}
		float H = height_of(e);

		// walk, turn at walls
		float nx = e->x + e->vx;
		if (coll_box_wall(m, nx, e->y, E_HALF_W, H)) {
			e->vx = -e->vx;
			nx = e->x;
		}
		e->x = nx;

		// fall / land (paratroopas hop)
		e->vy += E_GRAVITY;
		if (e->vy > E_FALL_MAX) e->vy = E_FALL_MAX;
		float ny = e->y + e->vy;
		float g = coll_ground(m, e->x, e->y, ny + 4.0f);
		if (g >= 0) {
			e->y = g;
			e->vy = e->hops ? -6.0f : 0;
		} else {
			e->y = ny;
		}
		if (e->y > (float)(m->h * TILE_PX + 48)) {
			e->alive = false;
			continue;
		}
		e->anim++;

		// a moving shell knocks out other enemies
		if (is_shell(e) && fabsf(e->vx) > 1.0f) {
			for (int j = 0; j < s->count; j++) {
				Enemy *o = &s->e[j];
				if (j == i || !o->alive || !o->active)
					continue;
				if (fabsf(o->x - e->x) < E_HALF_W * 2 && fabsf(o->y - e->y) < 20) {
					o->alive = false;
					o->squash = 0;
					ev |= PLAYER_EV_STOMP;
				}
			}
		}

		// player contact
		if (p->dead)
			continue;
		// forgiving contact box, like the original: a few pixels of slack
		bool overlap_x = fabsf(p->x - e->x) < PLAYER_HALF_W + E_HALF_W - 6.0f;
		bool overlap_y = p->y > e->y - H + 2.0f && p->y - p->height + 4.0f < e->y;
		if (!(overlap_x && overlap_y))
			continue;
		if (p->star > 0) {   // invincible: anything touched is knocked out
			e->alive = false;
			e->squash = 0;
			ev |= PLAYER_EV_STOMP;
			continue;
		}
		bool stomp = p->vy > 0.5f && p->y < e->y - H * 0.4f;
		if (stomp) {
			p->vy = (p->jump_held ? -6.8f : -4.2f);  // bounce
			p->on_ground = false;
			ev |= PLAYER_EV_STOMP;
			if (e->kind == EK_SPINY) {        // spikes: stomping hurts
				if (p->invuln == 0)
					ev |= PLAYER_EV_HURT;
				ev &= ~PLAYER_EV_STOMP;
			} else if (e->kind == EK_BUZZY) {
				e->kind = EK_BUZZY_SHELL;
				e->vx = 0;
			} else if (e->kind == EK_GOOMBA && e->hops) {
				e->hops = false;              // paragoomba loses its wings
			} else if (e->kind == EK_GOOMBA) {
				e->alive = false;
				e->squash = 30;
			} else if (e->kind == EK_DRYBONES) {
				e->down = 240;
				e->vx = 0;
			} else if (e->kind == EK_KOOPA) {
				if (e->hops) {
					e->hops = false;          // loses its wings
				} else {
					e->kind = EK_SHELL;       // leaves its shell
					e->vx = 0;
				}
			} else if (is_shell(e)) {         // shell: stop or kick
				if (fabsf(e->vx) > 1.0f)
					e->vx = 0;
				else
					kick(e, p);
			}
		} else if (is_shell(e) && fabsf(e->vx) <= 1.0f) {
			kick(e, p);                       // walk into a still shell
		} else if (p->invuln == 0 && e->grace == 0) {
			ev |= PLAYER_EV_HURT;
		}
	}
	return ev;
}

// Enemies are rendered offline from the game's own models.
void sprites_draw(const Sprites *s, float cam_x, float cam_y)
{
	for (int i = 0; i < s->count; i++) {
		const Enemy *e = &s->e[i];
		if (!e->alive && e->squash <= 0)
			continue;
		float x = e->x - cam_x, y = e->y - cam_y;
		if (x < -40 || x > 440 || y < -8 || y > 300)
			continue;
		if (!e->alive) {
			if (!(e->kind == EK_GOOMBA && act3d_goomba(x, y, e->vx < 0, e->anim, true)))
				spr_draw(SPR_E_SQUASH, x, y, false);
		} else if (e->kind == EK_DRYBONES) {
			if (e->down > 0)
				spr_draw(SPR_DRYBONES_DOWN, x, y, false);
			else if (!act3d_enemy(EN_DRYBONES, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_DRYBONES + (e->anim / 8) % SPR_DRYBONES_N, x, y, e->vx < 0);
		} else if (e->kind == EK_SPINY) {
			if (!act3d_enemy(EN_SPINY, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_SPINY + (e->anim / 8) % SPR_SPINY_N, x, y, e->vx < 0);
		} else if (e->kind == EK_BUZZY) {
			if (!act3d_enemy(EN_BUZZY, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_BUZZY + (e->anim / 8) % SPR_BUZZY_N, x, y, e->vx < 0);
		} else if (e->kind == EK_BUZZY_SHELL) {
			int f = fabsf(e->vx) > 1.0f ? (e->anim / 3) % SPR_BUZZY_SHELL_N : 0;
			spr_draw(SPR_BUZZY_SHELL + f, x, y, false);
		} else if (e->kind == EK_GOOMBA) {
			if (!act3d_goomba(x, y, e->vx < 0, e->anim, false))
				spr_draw(SPR_E_WALK + (e->anim / 8) % SPR_E_WALK_N, x, y, e->vx < 0);
		} else if (e->kind == EK_KOOPA) {
			if (!act3d_enemy(EN_KOOPA, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_KOOPA_WALK + (e->anim / 8) % SPR_KOOPA_WALK_N, x, y, e->vx < 0);
		} else {
			int f = fabsf(e->vx) > 1.0f ? (e->anim / 3) % SPR_SHELL_N : 0;
			spr_draw(SPR_SHELL + f, x, y, false);
		}
	}
}

int sprites_pow(Sprites *s, float cam_x)
{
	int n = 0;
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive || !e->active || e->x < cam_x - 24 || e->x > cam_x + 424)
			continue;
		e->alive = false;
		e->squash = 0;
		n++;
	}
	return n;
}

bool sprites_hit(Sprites *s, float x, float y, float r)
{
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive || !e->active)
			continue;
		float h = height_of(e);
		if (fabsf(e->x - x) < E_HALF_W + r && y > e->y - h - r && y < e->y + r) {
			if (e->kind == EK_BUZZY || e->kind == EK_BUZZY_SHELL)
				return true;               // fireproof: the fireball just goes out
			if (e->kind == EK_DRYBONES) {   // fire only knocks dry bones down
				e->down = 240;
				e->vx = 0;
			} else {
				e->alive = false;
				e->squash = 0;
			}
			return true;
		}
	}
	return false;
}

void sprites_spawn_goomba(Sprites *s, float x, float y, float vx)
{
	Enemy *e = NULL;
	int alive = 0;
	for (int i = 0; i < s->count; i++)
		alive += s->e[i].alive;
	if (alive > 40)
		return;
	for (int i = 0; i < s->count && !e; i++)
		if (!s->e[i].alive && s->e[i].squash <= 0)
			e = &s->e[i];
	if (!e && s->count < MAX_ENEMIES)
		e = &s->e[s->count++];
	if (!e)
		return;
	*e = (Enemy){0};
	e->x = x;
	e->y = y;
	e->vx = vx;
	e->alive = true;
	e->active = true;
	e->kind = EK_GOOMBA;
}

bool sprites_handles(int t)
{
	return t == TYPE_GOAL || t == TYPE_GOOMBA || t == TYPE_KOOPA || t == TYPE_PARATROOPA ||
	       t == TYPE_DRYBONES || t == TYPE_PARAGOOMBA || t == TYPE_BUZZY || t == TYPE_SPINY;
}
