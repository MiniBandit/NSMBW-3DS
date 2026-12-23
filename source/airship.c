#include "airship.h"
#include <math.h>
#include <string.h>
#include "act3d.h"
#include "audio.h"
#include "bits.h"
#include "demo.h"
#include "enemies.h"

#define U 1.5f
#define FACE 45.0f
#define DECK (a->cy + 56 * U)
enum { A_FIND, A_MEET, A_FAR, A_NEAR, A_AWAY, A_RUN, A_PICK, A_TAKE, A_WAIT };

static const LvSprite *spot(const Level *lv, bool deck)
{
	for (int i = 0; i < lv->nspr; i++)
		if (lv->spr[i].type == 409 && ((lv->spr[i].settings[5] & 15) == 3) == deck)
			return &lv->spr[i];
	return NULL;
}

bool airship_here(const Level *lv) { return spot(lv, true) != NULL; }

static void go(Airship *a, int st)
{
	a->st = st;
	a->t = 0;
	demo_log("airship state %d", st);
}

static void place(Airship *a, const LvSprite *s, float w, float h)
{
	memset(a, 0, sizeof *a);
	a->on = true;
	a->cx = (float)s->x + w * 8 * U;
	a->cy = (float)s->y + h * 8 * U;
	audio_need(SFX_KAMEK_FLY, SFX_KAMEK_FLY_MAGIC);
	audio_need(SFX_PEACH_HELP, SFX_JR_GO);
}

void airship_start(Airship *a, const Level *lv, Player *p)
{
	const LvSprite *s = spot(lv, true);
	(void)p;
	if (!s)
		return;
	place(a, s, 22, 10);
	a->deck = true;
	a->px = a->cx + 40 * U;
	go(a, A_FIND);
}

bool airship_pick_up(Airship *a, const Level *lv)
{
	const LvSprite *s = spot(lv, false);
	if (!s || (s->settings[5] & 15) > 1)
		return false;
	place(a, s, 28, 16);
	go(a, A_PICK);
	return true;
}

int airship_movers(const Airship *a, Mover *mv, int n, int max)
{
	if (a->on && a->deck && n < max)
		mv[n++] = (Mover){ .solid = true, .x0 = a->cx - 400 * U, .x1 = a->cx + 400 * U, .top = DECK, .bottom = DECK + 40 };
	return n;
}

// His way down and up again: 64 above, then `low`, then 64 once more (0x808d9f20, 0x808da010).
static float swoop(float t, float mid, float end, float low)
{
	float h = t < mid ? mid : end - mid, k = (t < mid ? t : t - mid) / h, k2 = k * k, k3 = k2 * k;
	if (t < mid)
		return 64 * (2 * k3 - 3 * k2 + 1) - (k3 - 2 * k2 + k) * h + low * (3 * k2 - 2 * k3);
	return low * (2 * k3 - 3 * k2 + 1) + 64 * (3 * k2 - 2 * k3) + (k3 - k2) * h;
}

bool airship_step(Airship *a, Player *p, u32 *held)
{
	*held = 0;
	a->t++;
	a->at++;
	if (a->deck)
		audio_sfx_while(SFX_SHIP_WIND, true);
	switch (a->st) {
	case A_FIND:                          // she sees him
		if (a->t == 56)
			shout(SFX_PEACH_NOTICE, -1, 0, a->px, DECK);
		if (a->t == 128)
			shout(SFX_PEACH_WAVE, -1, 0, a->px, DECK);
		if (a->t > 150) {
			if (p->x < a->cx - 40 * U)
				*held = KEY_DRIGHT;
			else if (a->t > 195 && p->vx == 0)
				go(a, A_MEET);
		}
		break;
	case A_MEET:
		if (a->t >= 60)
			a->scale = .7f, a->vx = -272.0f / 35.0f, a->kx = a->cx + 272 * U, a->ky = a->cy - 64 * U, go(a, A_FAR);
		break;
	case A_FAR:                           // far off from right to left, then through the picture
	case A_NEAR: {
		bool near = a->st == A_NEAR;
		int t = a->t - 25;
		if (t < 0)
			break;
		audio_sfx_while(SFX_KAMEK_FLY, true);
		float mid = near ? (a->px - (a->cx - 272 * U)) / (8 * U) : 35;
		a->kx += a->vx * U;
		a->ky = a->cy - swoop((float)t, mid, near ? 80 : 70, near ? -48 : 16) * U;
		if (near && !a->caught && hypotf(a->kx - a->px, a->ky - DECK) < 22.4f * U) {
			a->caught = true;
			a->at = 0;
			shout(SFX_PEACH_NOTICE2, -1, 0, a->px, DECK);
		}
		if (t >= (near ? 80 : 70)) {
			if (near)
				a->caught = true, go(a, A_AWAY);
			else
				a->scale = .9f, a->vx = 8, a->kx = a->cx - 272 * U, a->ky = a->cy - 64 * U, go(a, A_NEAR);
		}
		break;
	}
	case A_AWAY:                          // after her, two steps, and no more
		if (a->t < 20)
			break;
		if (p->x < a->cx - 8 * U)
			*held = KEY_DRIGHT;
		else if (p->vx == 0)
			go(a, A_RUN);
		break;
	case A_RUN:
		if (a->t == 60)
			audio_sfx(SFX_CHASE_SHIP);
		return a->t < 150;
	case A_PICK:                          // Kamek comes for the boy
		audio_sfx_while(SFX_KAMEK_FLY, true);
		if (a->t >= 136)
			go(a, A_TAKE);
		break;
	case A_TAKE:
		if (a->t == 46)
			shout(SFX_JR_ANGRY, -1, 0, a->cx, a->cy);
		if (a->t == 192)
			shout(SFX_JR_GO, -1, 0, a->cx, a->cy);
		if (a->t >= 238)
			go(a, A_WAIT);
		break;
	case A_WAIT:
		return a->t < 15;
	}
	return true;
}

static void kamek(const char *anim, const char *broom, float x, float y, float s, float yaw, float f, bool once)
{
	act3d_actor("kameck", "kameck", anim, x, y, s, yaw, 0, f, once);
	act3d_actor("kameck", "kameck_broom", broom, x, y, s, yaw, 0, f, once);
}

void airship_draw(Airship *a, float cam_x, float cam_y)
{
	if (!a->on)
		return;
	float f = (float)a->t;
	if (!a->deck) {
		float x = a->cx - 160 * U - cam_x, y = a->cy - 48 * U - cam_y;
		static const char *const N[3][2] = {
			{ "demo_airshipB1", "demo_airshipB1_broom" }, { "demo_airshipB2", "demo_airshipB2_broom" },
			{ "demo_airshipB2_wait", "demo_airshipB2_broom_wait" },
		};
		int k = a->st - A_PICK;
		kamek(N[k][0], N[k][1], x, y, .9f, FACE, f, k < 2);
		act3d_actor("koopaJr", "koopaJr", N[k][0], x, y, 1.25f, FACE, 0, f, k < 2);
		return;
	}
	float deck = DECK - cam_y, px = a->px - cam_x, kx = a->kx - cam_x, ky = a->ky - cam_y;
	bool there = a->st == A_FAR || a->st == A_NEAR;
	if (a->st == A_FAR && a->t >= 25)
		kamek("fly", "fly_broom", kx, ky, a->scale, -FACE, f, false);
	act3d_actor("KoopaShip_2D", "KoopaShip_2D", NULL, px, deck, 1, 0, 0, 0, false);
	if (!a->caught) {
		bool finds = a->st == A_FIND && a->at < 195;
		act3d_actor("peach", "peach", finds ? "ship_find" : "ship_find_wait", px, deck, 1, -FACE, 0, (float)(finds ? a->at : a->at - 195), finds);
	} else if (there) {
		act3d_actor("peach", "peach", "carryaway", kx, ky, 1, FACE, 0, (float)a->at, false);
	}
	if (a->st == A_NEAR && a->t >= 25)
		kamek("fly", "fly_broom", kx, ky, a->scale, FACE, f, false);
}
