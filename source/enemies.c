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
#include "stereo.h"
#include "spr.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"

#define E_HALF_W   9.0f
#define E_HEIGHT  18.0f
#define K_HEIGHT  26.0f
#define S_HEIGHT  16.0f
// speeds are the game's, 1.5 of our pixels to its unit: walk 0.5, shell 2.5,
// gravity 0.1875, falling 4
#define E_SPEED    0.75f
#define SHELL_SPEED 3.75f
#define E_GRAVITY  0.28125f
#define E_FALL_MAX 6.0f
#define WAKE_DIST  (view_w() + 48.0f)

static int nyb(const u8 *set, int n)
{
	u8 b = set[(n - 1) / 2];
	return (n & 1) ? (b >> 4) : (b & 15);
}

// A Goomba stands still while it turns round: 90 degrees, 512 of 65536 a frame.
#define GOOMBA_TURN 32

static float height_of(const Enemy *e)
{
	return (e->kind == EK_SHELL || e->kind == EK_BUZZY_SHELL) ? S_HEIGHT :
	       e->kind == EK_KOOPA ? K_HEIGHT : E_HEIGHT;
}

static bool is_shell(const Enemy *e)
{
	return e->kind == EK_SHELL || e->kind == EK_BUZZY_SHELL;
}

Shout g_shout[MAX_SHOUTS];
int g_nshout;

void shout(int sfx, int fx, int score, float x, float y)
{
	if (g_nshout < MAX_SHOUTS)
		g_shout[g_nshout++] = (Shout){ sfx, fx, score, x, y };
}

void shout_nth(int first, int n, int fx, float x, float y)
{
	static const int SCORE[8] = { 100, 200, 400, 800, 1000, 2000, 4000, 8000 };
	shout(first + (n < 6 ? n : 6), fx, n < 8 ? SCORE[n] : -1, x, y);
}

void fall_start(Fall *f, float dir, bool facing_left)
{
	// turning over the way it is hit, and slowly round
	float way = (dir < 0) == facing_left ? 1.0f : -1.0f;
	*f = (Fall){ true, dir * 1.5f * 1.5f, -3.9f * 1.5f, 0, 0 };
	f->pitch = way * 0.001f;
}

bool fall_step(Fall *f, float *x, float *y, float bottom)
{
	float way = f->pitch < 0 ? -1.0f : 1.0f;
	f->vy = fminf(f->vy + 0.24375f * 1.5f, 6.0f);
	f->pitch += way * 0.294524f;                       // 3072 and 256 of 65536 a frame
	f->yaw += f->vx * way > 0 ? -1.40625f : 1.40625f;
	*x += f->vx;
	*y += f->vy;
	return f->on = *y < bottom;
}

void enemy_knock(Enemy *e, float dir)
{
	e->alive = false;
	e->squash = 0;
	fall_start(&e->fall, dir, e->vx < 0);
}

void sprites_init(Sprites *s, const unsigned short *raw, int n, int stride)
{
	s->count = 0;
	s->ngoal = 0;
	s->stomps = s->knocks = 0;
	g_nshout = 0;
	for (int i = 0; i < n; i++) {
		const unsigned short *r = raw + i * stride;
		int type = r[0], x = r[1], y = r[2];
		const u8 *set = (const u8 *)(r + 3);
		if (type == TYPE_GOAL) {
			if (s->ngoal < MAX_GOALS) {
				s->goal[s->ngoal].x = (float)x + 12.0f;
				s->goal[s->ngoal].y = (float)y;
				s->goal[s->ngoal++].secret = (set[2] >> 4) != 0;
			}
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
		e->anim = (x * 7 + i * 53) % 180;      // not all in step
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
			e->vx = -0.6875f * 1.5f;
		}
	}
}

#define SHELL_SLEEP 511          // 0x8003ae40

static void kick(Enemy *e, const Player *p)
{
	e->sleep = e->row = 0;
	shout(SFX_SHELL_KICK, FX_HIT, 0, e->x, e->y - 8);
	e->vx = p->x < e->x ? SHELL_SPEED : -SHELL_SPEED;
	e->grace = 12;
}

// In his hands: goes where they go, and flies off on the throw's fifth frame, faster
// if he runs that way (0x8003b200, 0x8003a240). Ducking he only puts it down.
static void carried(Enemy *e, Player *p)
{
	player_hands(p, &e->x, &e->y);
	e->vx = e->vy = 0;
	e->grace = 12;
	if (p->dead || p->in_water || p->climb) {
		e->held = p->carry = false;
	} else if (p->throw_t >= THROW_LEAVES) {
		float dir = p->facing_left ? -1.0f : 1.0f;
		e->held = p->carry = false;
		e->sleep = 0;
		e->vx = dir * SHELL_SPEED + (p->vx * dir > 0 ? 0.35f * p->vx : 0);
	}
}

// A winged Goomba on the ground: three small hops, a high one, then it walks for
// 80 frames (0x80c1f620 in the game).
static float goomba_hop(Enemy *e)
{
	if (e->hop_wait > 0) {
		e->hop_wait--;
		return 0;
	}
	e->hop = (e->hop + 1) & 3;
	if (e->hop == 0)
		e->hop_wait = 80;
	return (e->hop ? -1.25f : -3.0f) * 1.5f;
}

u32 sprites_update(Sprites *s, CollMap *m, Player *p, float cam_x)
{
	u32 ev = 0;
	if (p->on_ground)
		s->stomps = 0;
	if (p->star <= 0 && p->slide != SLIDE_GO)
		s->knocks = 0;
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive) {
			if (e->fall.on)
				fall_step(&e->fall, &e->x, &e->y, (float)(m->h * TILE_PX + 80));
			if (e->squash > 0)
				e->squash--;
			continue;
		}
		if (e->frozen)
			continue;
		if (!e->active) {
			if (e->x < cam_x + WAKE_DIST && e->x > cam_x - 48.0f)
				e->active = true;
			else
				continue;
		}
		if (e->sleep > 0 && --e->sleep == 0) {      // wakes up and walks on
			e->kind = e->kind == EK_SHELL ? EK_KOOPA : EK_BUZZY;
			e->vx = p->x < e->x ? -E_SPEED : E_SPEED;
			if (e->held)
				e->held = p->carry = false;
		}
		if (e->held) {
			carried(e, p);
			if (e->held || !e->vx)
				continue;
		}
		if (e->grace > 0)
			e->grace--;
		if (e->down > 0) {   // dry bones in a heap: stays put, then gets up
			if (e->down == 60)
				shout(SFX_BONES_BACK, -1, 0, e->x, e->y);
			if (--e->down == 0)
				e->vx = p->x < e->x ? -E_SPEED : E_SPEED;
			else
				continue;
		}
		float H = height_of(e);
		if (e->vy >= 0 && e->vy <= 1.0f)
			coll_carry(m, &e->x, &e->y, E_HALF_W, H);

		// walk, turn at walls
		if (e->turn > 0) {
			e->turn--;
		} else {
			float vx = coll_walk(m, &e->x, e->y, e->vx, E_HALF_W, H);
			if (vx * e->vx < 0 && e->kind == EK_GOOMBA)
				e->turn = GOOMBA_TURN;
			e->vx = vx;
		}

		// fall / land (paratroopas hop)
		e->vy += !e->hops ? E_GRAVITY : e->kind == EK_GOOMBA ? 0.1875f : 0.2109375f;
		if (e->vy > E_FALL_MAX) e->vy = E_FALL_MAX;
		float ny = e->y + e->vy;
		float g = e->vy < 0 ? -1.0f : coll_ground(m, e->x, e->y, ny + (e->hops ? 0.0f : 4.0f));
		if (g >= 0) {
			e->y = g;
			e->vy = e->hops && e->kind == EK_KOOPA ? -3.5625f * 1.5f : e->hops ? goomba_hop(e) : 0;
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
					enemy_knock(o, e->vx < 0 ? -1.0f : 1.0f);
					shout_nth(SFX_SHELL_1, e->row++, FX_HIT, o->x, o->y - 10);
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
		if (p->star > 0 || (p->slide == SLIDE_GO && e->kind != EK_DRYBONES)) {   // invincible: anything touched is knocked out
			enemy_knock(e, p->x < e->x ? 1.0f : -1.0f);
			shout_nth(SFX_DOWN_1, s->knocks++, FX_HIT, e->x, e->y - 10);
			continue;
		}
		bool stomp = p->vy > 0.5f && p->y < e->y - H * 0.4f;
		if (stomp && player_mini(p) && p->pound != POUND_FALL && e->kind != EK_SPINY) {   // too light: he only bounces off
			player_bounce(p);
			p->on_ground = false;
			shout(SFX_STOMP_MINI, -1, 0, e->x, e->y);
			continue;
		}
		if (stomp) {
			if (p->pound != POUND_FALL)       // a ground pound goes straight on down
				player_bounce(p);
			p->on_ground = false;
			ev |= PLAYER_EV_STOMP;
			if (e->kind == EK_SPINY) {        // spikes: stomping hurts
				if (p->invuln == 0)
					ev |= PLAYER_EV_HURT;
				ev &= ~PLAYER_EV_STOMP;
				continue;
			}
			bool still = is_shell(e) && fabsf(e->vx) <= 1.0f;
			if (!still) {
				bool shelled = e->kind == EK_KOOPA || e->kind == EK_BUZZY || is_shell(e);
				shout(p->pound ? SFX_POUNDED : e->kind == EK_DRYBONES ? SFX_BONES : shelled ? SFX_SHELL_STOMP : SFX_STOMP, -1, 0, e->x, e->y);
				shout_nth(p->ride ? SFX_YOSHI_STOMP_1 : SFX_STOMP_1, s->stomps++, FX_HIT, p->x, p->y);
			}
			if (e->kind == EK_BUZZY) {
				e->kind = EK_BUZZY_SHELL;
				e->vx = 0;
				e->sleep = SHELL_SLEEP;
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
					e->vx = e->vx < 0 ? -E_SPEED : E_SPEED;
				} else {
					e->kind = EK_SHELL;       // leaves its shell
					e->vx = 0;
					e->sleep = SHELL_SLEEP;
				}
			} else if (is_shell(e)) {         // shell: stop or kick
				if (fabsf(e->vx) > 1.0f)
					e->vx = 0, e->sleep = SHELL_SLEEP;
				else
					kick(e, p);
			}
		} else if (is_shell(e) && fabsf(e->vx) <= 1.0f) {
			if (p->dash && !p->carry && !p->throw_t && !p->in_water && !p->climb && !p->pound && e->grace == 0)
				e->held = p->carry = true;    // running: picks it up
			else if (!p->carry && e->grace == 0)
				kick(e, p);                   // walk into a still shell
		} else if (p->invuln == 0 && e->grace == 0) {
			ev |= PLAYER_EV_HURT;
		}
	}
	return ev;
}

void sprites_preload(const Sprites *s)
{
	for (int i = 0; i < s->ngoal; i++) {
		bool sec = s->goal[i].secret;
		act3d_prop_preload(sec ? A3_GOAL_SECRET : A3_GOAL_FLAG);
		act3d_prop_preload(sec ? A3_GOAL_SECRET_DOWN : A3_GOAL_DOWN);
		act3d_prop_preload(sec ? A3_GOAL_BASE_SECRET : A3_GOAL_BASE);
		act3d_prop_preload(sec ? A3_GOAL_FORT_SECRET : A3_GOAL_FORT);
	}
	for (int i = 0; i < s->count; i++)
		switch (s->e[i].kind) {
		case EK_KOOPA: act3d_enemy_preload(EN_KOOPA); act3d_prop_preload(A3_SHELL); break;
		case EK_SHELL: act3d_prop_preload(A3_SHELL); break;
		case EK_BUZZY: act3d_enemy_preload(EN_BUZZY); act3d_prop_preload(A3_BUZZY_SHELL); break;
		case EK_BUZZY_SHELL: act3d_prop_preload(A3_BUZZY_SHELL); break;
		case EK_SPINY: act3d_enemy_preload(EN_SPINY); break;
		case EK_DRYBONES: act3d_enemy_preload(EN_DRYBONES); act3d_prop_preload(A3_DRYBONES_DOWN); break;
		default: break;
		}
}

// The game's own models; the sprites (rendered offline from them) are the fallback.
void sprites_draw(const Sprites *s, float cam_x, float cam_y)
{
	for (int i = 0; i < s->count; i++) {
		const Enemy *e = &s->e[i];
		act3d_tumble(0, 0, 0);
		if (e->inside || (!e->alive && e->squash <= 0 && !e->fall.on))
			continue;
		float x = e->x - cam_x, y = e->y - cam_y;
		if (x < -40 || x > view_w() + 40 || y < -8 || y > view_h() + 60)
			continue;
		if (e->fall.on)
			act3d_tumble(e->fall.pitch, height_of(e) * 0.5f, e->fall.yaw);
		else if (e->turn > 0)            // from the way it came
			act3d_tumble(0, 0, (e->vx < 0 ? 90.0f : -90.0f) * (float)e->turn / GOOMBA_TURN);
		if (!e->alive && !e->fall.on) {
			if (!(e->kind == EK_GOOMBA && act3d_goomba(x, y, e->vx < 0, e->anim, true)))
				spr_draw(SPR_E_SQUASH, x, y, false);
		} else if (e->kind == EK_DRYBONES) {
			if (e->down > 0) {
				if (!act3d_prop(A3_DRYBONES_DOWN, x, y, e->vx < 0, 240 - e->down))
					spr_draw(SPR_DRYBONES_DOWN, x, y, false);
			} else if (!act3d_enemy(EN_DRYBONES, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_DRYBONES + (e->anim / 8) % SPR_DRYBONES_N, x, y, e->vx < 0);
		} else if (e->kind == EK_SPINY) {
			if (!act3d_enemy(EN_SPINY, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_SPINY + (e->anim / 8) % SPR_SPINY_N, x, y, e->vx < 0);
		} else if (e->kind == EK_BUZZY) {
			if (!act3d_enemy(EN_BUZZY, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_BUZZY + (e->anim / 8) % SPR_BUZZY_N, x, y, e->vx < 0);
		} else if (e->kind == EK_BUZZY_SHELL) {
			bool slide = fabsf(e->vx) > 1.0f;
			int f = slide ? (e->anim / 3) % SPR_BUZZY_SHELL_N : 0;
			if (!act3d_prop(A3_BUZZY_SHELL, x, y, false, slide ? e->anim : 0))
				spr_draw(SPR_BUZZY_SHELL + f, x, y, false);
		} else if (e->kind == EK_GOOMBA) {
			if (!act3d_goomba(x, y, e->vx < 0, e->anim, false))
				spr_draw(SPR_E_WALK + (e->anim / 8) % SPR_E_WALK_N, x, y, e->vx < 0);
		} else if (e->kind == EK_KOOPA) {
			if (!act3d_enemy(EN_KOOPA, x, y, e->vx < 0, e->anim))
				spr_draw(SPR_KOOPA_WALK + (e->anim / 8) % SPR_KOOPA_WALK_N, x, y, e->vx < 0);
		} else {
			bool slide = fabsf(e->vx) > 1.0f;
			int f = slide ? (e->anim / 3) % SPR_SHELL_N : 0;
			if (!act3d_prop(A3_SHELL, x, y, false, slide ? e->anim : 0))
				spr_draw(SPR_SHELL + f, x, y, false);
		}
	}
	act3d_tumble(0, 0, 0);
}

int sprites_pow(Sprites *s, float cam_x)
{
	int n = 0;
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive || !e->active || e->x < cam_x - 24 || e->x > cam_x + view_w() + 24)
			continue;
		enemy_knock(e, e->vx < 0 ? 1.0f : -1.0f);
		shout(SFX_DOWN, FX_HIT, 0, e->x, e->y - 10);
		n++;
	}
	return n;
}

bool sprites_hit(Sprites *s, float x, float y, float r)
{
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		if (!e->alive || !e->active || e->frozen)
			continue;
		float h = height_of(e);
		if (fabsf(e->x - x) < E_HALF_W + r && y > e->y - h - r && y < e->y + r) {
			if (e->kind == EK_BUZZY || e->kind == EK_BUZZY_SHELL)
				return true;               // fireproof: the fireball just goes out
			if (e->kind == EK_DRYBONES) {   // fire only knocks dry bones down
				e->down = 240;
				e->vx = 0;
				shout(SFX_BONES, -1, 0, e->x, e->y);
			} else {
				enemy_knock(e, x < e->x ? 1.0f : -1.0f);
				shout(SFX_DOWN, FX_HIT, 0, e->x, e->y - 10);
			}
			return true;
		}
	}
	return false;
}

static void spawn(Sprites *s, int kind, float x, float y, float vx)
{
	Enemy *e = NULL;
	int alive = 0;
	for (int i = 0; i < s->count; i++)
		alive += s->e[i].alive;
	if (alive > 40)
		return;
	for (int i = 0; i < s->count && !e; i++)
		if (!s->e[i].alive && s->e[i].squash <= 0 && !s->e[i].fall.on)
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
	e->kind = (u8)kind;
}

void sprites_spawn_goomba(Sprites *s, float x, float y, float vx) { spawn(s, EK_GOOMBA, x, y, vx); }
void sprites_spawn_spiny(Sprites *s, float x, float y, float vx) { spawn(s, EK_SPINY, x, y, vx); }

bool sprites_handles(int t)
{
	return t == TYPE_GOAL || t == TYPE_GOOMBA || t == TYPE_KOOPA || t == TYPE_PARATROOPA ||
	       t == TYPE_DRYBONES || t == TYPE_PARAGOOMBA || t == TYPE_BUZZY || t == TYPE_SPINY;
}

int sprites_freeze(Sprites *s, float x, float y, float r, FrozenBox *box)
{
	for (int i = 0; i < s->count; i++) {
		Enemy *e = &s->e[i];
		float h = height_of(e);
		if (!e->alive || !e->active || e->frozen || e->held || fabsf(e->x - x) >= E_HALF_W + r || y <= e->y - h - r || y >= e->y + r)
			continue;
		*box = (FrozenBox){ e->x, e->y, e->x, e->y, 15.0f, e->kind == EK_KOOPA || e->kind == EK_DRYBONES ? 45.0f : 30.0f, false };
		return i;
	}
	return FREEZE_MISS;
}
