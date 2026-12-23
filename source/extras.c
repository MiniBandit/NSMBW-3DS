#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <citro2d.h>
#include "extras.h"
#include "stereo.h"
#include "act3d.h"
#include "enemies.h"
#include "audio.h"
#include "bits.h"

#define CFG_PATH  "sdmc:/3ds/nsmbw-3ds/sprites.cfg"
#define LOG_PATH  "sdmc:/3ds/nsmbw-3ds/unhandled.txt"
#define MAX_CFG 24

// Numbers from the game's own object table (EN_BOSS_KAMECK and so on).
#define KAMEK_BOSS 383
static const ExCfg BUILTIN[] = {
	{ KAMEK_BOSS, EX_KAMEK, "kameck", "kameck.brres", "kameck", "wait", true },
	{ 211, EX_BOWSERJR, "koopaJr", "koopaJr.brres", "koopaJr", "wait", true },
	{ 405, EX_BOWSERJR, "koopaJr", "koopaJr.brres", "koopaJr", "wait", true },
	{ 406, EX_BOWSERJR, "koopaJr", "koopaJr.brres", "koopaJr", "wait", true },
	{ 419, EX_BOWSER, "koopa", "koopa.brres", "koopa", "kp_wait", true },
};
static ExCfg g_cfg[MAX_CFG];
static int g_ncfg;
static bool g_cfg_loaded, g_log_started;

void extras_config_load(void)
{
	if (g_cfg_loaded)
		return;
	g_cfg_loaded = true;
	// the card's lines first, so they win over the built-in ones
	FILE *f = fopen(CFG_PATH, "r");
	if (f) {
		char line[200];
		while (fgets(line, sizeof line, f) && g_ncfg < MAX_CFG - (int)(sizeof BUILTIN / sizeof *BUILTIN)) {
			ExCfg c;
			if (extras_parse_line(line, &c))
				g_cfg[g_ncfg++] = c;
		}
		fclose(f);
	}
	for (unsigned i = 0; i < sizeof BUILTIN / sizeof *BUILTIN; i++)
		g_cfg[g_ncfg++] = BUILTIN[i];
}

static int cfg_of(int type)
{
	for (int i = 0; i < g_ncfg; i++)
		if (g_cfg[i].id == type)
			return i;
	return -1;
}

bool extras_handles(int type) { return cfg_of(type) >= 0; }

void extras_init(Extras *x, const Level *lv)
{
	memset(x, 0, sizeof *x);
	for (int i = 0; i < lv->nspr && x->count < MAX_EXTRAS; i++) {
		const LvSprite *sp = &lv->spr[i];
		int c = cfg_of(sp->type);
		if (c < 0)
			continue;
		Extra *e = &x->e[x->count++];
		e->alive = true;
		e->kind = (u8)g_cfg[c].kind;
		e->cfg = c;
		e->x = e->ox = sp->x + 12.0f;
		e->y = e->oy = sp->y + 24.0f;
		e->left = true;
		e->boss = e->kind == EX_BOWSERJR || e->kind == EX_BOWSER || sp->type == KAMEK_BOSS;
		switch (e->kind) {
		case EX_KAMEK:    audio_need(SFX_BOSS_JUMP, SFX_BOSS_MAGIC); audio_need(SFX_KAMEK_APP, SFX_KAMEK_HURT); e->hp = e->boss ? 3 : 1; e->timer = 90; break;
		case EX_BOWSERJR: audio_need(SFX_BOSS_JUMP, SFX_BOSS_MAGIC); audio_need(SFX_JR_JUMP, SFX_JR_LOSE); e->hp = 3; e->timer = 120; break;
		case EX_BOWSER:   audio_need(SFX_BOSS_JUMP, SFX_BOSS_MAGIC); audio_need(SFX_BOWSER_JUMP, SFX_BOWSER_LOSE); e->hp = 5; e->timer = 150; break;
		default:          e->r = 32.0f; break;
		}
	}
}

// ---------------------------------------------------------------- update

static float half_w(const Extra *e) { return e->kind == EX_BOWSER ? 28.0f : e->kind == EX_BOWSERJR ? 14.0f : 11.0f; }
static float height(const Extra *e) { return e->kind == EX_BOWSER ? 56.0f : e->kind == EX_BOWSERJR ? 32.0f : 28.0f; }

static void shoot(Extras *x, float sx, float sy, float vx, float vy, bool fire, int shot_sfx)
{
	for (int i = 0; i < MAX_EXTRA_SHOTS; i++)
		if (x->shot[i].life <= 0) {
			x->shot[i] = (ExShot){ sx, sy, vx, vy, 300, fire };
			if (shot_sfx != SFX_KAMEK_MAGIC && shot_sfx != SFX_BOWSER_FIRE)   // these last as long as the shot
				shout(shot_sfx, -1, 0, sx, sy);
			return;
		}
}

static void hurt_sound(const Extra *e)
{
	bool out = e->hp <= 0;
	shout(e->kind == EX_KAMEK ? SFX_KAMEK_HURT : e->kind == EX_BOWSER ? (out ? SFX_BOWSER_LOSE : SFX_BOWSER_HURT) :
	      out ? SFX_JR_LOSE : SFX_JR_HURT, -1, 0, e->x, e->y);
}

static void walk_physics(Extra *e, CollMap *cm, float speed)
{
	if (e->ground)
		coll_carry(cm, &e->x, &e->y, half_w(e), height(e));
	e->vy += 0.4f;
	if (e->vy > 8.0f) e->vy = 8.0f;
	float ny = e->y + e->vy;
	float g = coll_ground(cm, e->x, e->y - 8.0f, ny + 4.0f);
	e->ground = false;
	// no floor in the map under it (it stood on an object): keep to its own height
	if (g < 0 && ny >= e->oy && coll_ground(cm, e->x, e->oy - 8.0f, (float)(cm->h * 24)) < 0)
		g = e->oy;
	if (g >= 0 && e->vy >= 0 && ny >= g) {
		if (e->kind == EX_BOWSER && e->vy > 3)
			shout(SFX_BOWSER_LAND, FX_POUND, 0, e->x, g);
		e->y = g;
		e->vy = 0;
		e->ground = true;
	} else {
		e->y = ny;
	}
	float vx = e->left ? -speed : speed;
	if (vx != 0)
		e->left = coll_walk(cm, &e->x, e->y, vx, half_w(e), height(e)) < 0;
}

void extras_update(Extras *x, Player *p, CollMap *cm, float cam_x, ExtraEvents *ev)
{
	memset(ev, 0, sizeof *ev);
	for (int i = 0; i < x->count; i++) {
		Extra *e = &x->e[i];
		if (!e->alive)
			continue;
		if (!e->active) {
			// Kamek is placed at the corner of his room (32 by 17 tiles): he starts with it
			bool kamek = e->boss && e->kind == EX_KAMEK;
			if (kamek ? p->x > e->ox - 12.0f && p->x < e->ox + 756.0f && p->y > e->oy - 24.0f && p->y < e->oy + 408.0f
			          : e->x > cam_x - 40 && e->x < cam_x + 440)
				e->active = true;
			else
				continue;
		}
		e->anim++;
		if (e->hurt_t > 0)
			e->hurt_t--;
		if (e->dying) {                    // knocked out: spin up and away
			e->y -= 2.0f;
			if (++e->dying > 70) {
				e->alive = false;
				if (e->boss)
					ev->boss_clear = true;
			}
			continue;
		}
		bool toward_left = p->x < e->x;
		switch (e->kind) {
		case EX_KAMEK:
			e->left = toward_left;
			if (e->boss) {
				// on one of the room's blocks (gimmick.c), then away and on to another
				static const s8 SPOT[8][2] = { { 3, 5 }, { 8, 8 }, { 12, 5 }, { 14, 10 }, { 23, 8 }, { 20, 11 }, { 27, 5 }, { 28, 10 } };
				if (e->hurt_t == 59 && e->timer > 20)
					e->timer = 20;
				if (--e->timer <= 0 || (e->x == e->ox && e->timer == 89)) {
					int k = (e->anim / 7 + e->hp * 3) & 7;
					e->x = e->ox - 12.0f + (float)SPOT[k][0] * 24.0f + 12.0f;
					e->y = e->oy - 24.0f + (float)SPOT[k][1] * 24.0f;
					e->timer = 200;
				}
				if (e->timer == 180 || e->timer == 19)
					shout(e->timer == 180 ? SFX_KAMEK_APP : SFX_KAMEK_GONE, -1, 0, e->x, e->y);
				e->hidden = e->timer > 180 || e->timer < 20;
				if (e->timer != 110)
					break;
			} else {
				e->x += (p->x - e->x) * 0.004f + (e->ox - e->x) * 0.004f;
				e->y = e->oy - 40.0f + sinf((float)e->anim * 0.05f) * 10.0f;
				if (--e->timer > 0)
					break;
				e->timer = 150;
			}
			{
				float dx = p->x - e->x, dy = (p->y - 12.0f) - (e->y - 14.0f);
				float d = fmaxf(1.0f, sqrtf(dx * dx + dy * dy));
				shoot(x, e->x, e->y - 14.0f, dx / d * 1.8f, dy / d * 1.8f, false, SFX_KAMEK_MAGIC);
			}
			break;
		case EX_BOWSERJR:
		case EX_BOWSER: {
			e->left = toward_left;
			walk_physics(e, cm, e->kind == EX_BOWSER ? 0.25f : 0.5f);
			if (--e->timer <= 0) {
				e->timer = e->kind == EX_BOWSER ? 170 : 130;
				if ((e->anim / 60) & 1)
					shoot(x, e->x + (e->left ? -half_w(e) : half_w(e)), e->y - height(e) * 0.6f,
					      e->left ? -2.2f : 2.2f, 0, true, e->kind == EX_BOWSER ? SFX_BOWSER_FIRE : SFX_JR_FIRE);
				else if (e->ground) {
					shout(e->kind == EX_BOWSER ? SFX_BOWSER_JUMP : SFX_JR_JUMP, -1, 0, e->x, e->y);
					e->vy = e->kind == EX_BOWSER ? -6.5f : -8.0f;
				}
			}
			break;
		}
		case EX_GEAR:
			e->spin += 0.03f;
			break;
		}
		if (p->dead || e->hidden)
			continue;
		// contact
		bool hit;
		if (e->kind == EX_GEAR)
			hit = hypotf(p->x - e->x, (p->y - p->height * 0.5f) - e->y) < e->r + 6.0f;
		else
			hit = fabsf(p->x - e->x) < PLAYER_HALF_W + half_w(e) - 4.0f &&
			      p->y > e->y - height(e) + 2.0f && p->y - p->height + 4.0f < e->y;
		if (!hit)
			continue;
		if (p->star > 0 && e->kind != EX_GEAR) {
			e->dying = 1;
			ev->score += 1000;
			continue;
		}
		bool stomp = e->kind != EX_GEAR && p->vy > 0.5f && p->y < e->y - height(e) * 0.5f;
		if (stomp && e->hurt_t == 0) {
			player_bounce(p);
			p->on_ground = false;
			e->hurt_t = 60;
			--e->hp;
			hurt_sound(e);
			shout(e->hp <= 0 ? SFX_BOSS_LAST : SFX_BOSS_HIT, FX_HIT, 0, p->x, p->y);
			if (e->hp <= 0) {
				e->dying = 1;
				ev->score += e->kind == EX_KAMEK ? 1000 : 5000;
			}
		} else if (!stomp && e->hurt_t == 0 && p->invuln == 0) {
			ev->hurt = true;
		}
	}
	// shots
	bool magic = false, fire = false, bowser = false;
	for (int i = 0; i < x->count; i++)
		bowser |= x->e[i].kind == EX_BOWSER && x->e[i].alive;
	for (int i = 0; i < MAX_EXTRA_SHOTS; i++) {
		ExShot *s = &x->shot[i];
		if (s->life <= 0)
			continue;
		s->life--;
		s->x += s->vx;
		s->y += s->vy;
		if (s->x < cam_x - 60 || s->x > cam_x + view_w() + 60)
			s->life = 0;
		if (!p->dead && p->invuln == 0 && p->star == 0 &&
		    fabsf(p->x - s->x) < PLAYER_HALF_W + 6 && s->y > p->y - p->height && s->y < p->y + 4) {
			ev->hurt = true;
			s->life = 0;
		}
		magic |= s->life > 0 && !s->fire;
		fire |= s->life > 0 && s->fire;
	}
	audio_sfx_while(SFX_KAMEK_MAGIC, magic);
	audio_sfx_while(SFX_BOWSER_FIRE, fire && bowser);
}

bool extras_hit(Extras *x, float cx, float cy, float r)
{
	for (int i = 0; i < x->count; i++) {
		Extra *e = &x->e[i];
		if (!e->alive || !e->active || e->dying || e->hidden || e->kind == EX_GEAR)
			continue;
		if (fabsf(e->x - cx) < half_w(e) + r && cy > e->y - height(e) - r && cy < e->y + r) {
			if (e->hurt_t == 0) {
				e->hurt_t = 30;
				if (--e->hp <= 0)
					e->dying = 1;
				hurt_sound(e);
			}
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- draw

static void draw_shape(const Extra *e, float x, float y)
{
	u32 body, face = C2D_Color32(0xF8, 0xD8, 0xB0, 255);
	switch (e->kind) {
	case EX_KAMEK:    body = C2D_Color32(0x40, 0x50, 0xC8, 255); break;
	case EX_BOWSERJR: body = C2D_Color32(0x40, 0xA8, 0x40, 255); break;
	default:          body = C2D_Color32(0xB8, 0x80, 0x20, 255); break;
	}
	float w = half_w(e) * 2, h = height(e);
	float dir = e->left ? -1.0f : 1.0f;
	C2D_DrawRectSolid(x - w / 2, y - h * 0.7f, 0, w, h * 0.7f, body);
	C2D_DrawCircleSolid(x + dir * w * 0.1f, y - h * 0.8f, 0, w * 0.4f, face);
	C2D_DrawCircleSolid(x + dir * w * 0.25f, y - h * 0.85f, 0, 2.0f, C2D_Color32(0, 0, 0, 255));
}

void extras_draw(const Extras *x, float cam_x, float cam_y)
{
	bool bowser = false;
	for (int i = 0; i < x->count; i++)
		bowser |= x->e[i].kind == EX_BOWSER;
	for (int i = 0; i < x->count; i++) {
		const Extra *e = &x->e[i];
		if (!e->alive || !e->active || (e->hidden && !e->dying))
			continue;
		float sx = e->x - cam_x, sy = e->y - cam_y;
		if (sx < -80 || sx > 480 || sy < -80 || sy > 320)
			continue;
		if (e->hurt_t > 0 && (e->hurt_t / 3) & 1)
			continue;      // flashing after a hit
		const ExCfg *c = &g_cfg[e->cfg];
		if (c->has_model && act3d_named(c->arc, c->brres, c->model, c->anim, sx, sy,
		                                1.5f, e->left, e->anim,
		                                e->kind == EX_GEAR ? e->spin * 57.29578f : 0.0f))
			continue;
		if (e->kind == EX_GEAR) {
			C2D_DrawCircleSolid(sx, sy, 0, e->r, C2D_Color32(0x70, 0x70, 0x78, 255));
			for (int k = 0; k < 8; k++) {
				float a = e->spin + k * 0.7854f;
				C2D_DrawLine(sx, sy, C2D_Color32(0x40, 0x40, 0x48, 255),
				             sx + cosf(a) * (e->r + 6), sy + sinf(a) * (e->r + 6),
				             C2D_Color32(0x40, 0x40, 0x48, 255), 6, 0);
			}
			C2D_DrawCircleSolid(sx, sy, 0, e->r * 0.35f, C2D_Color32(0x30, 0x30, 0x38, 255));
		} else {
			draw_shape(e, sx, sy);
		}
	}
	for (int i = 0; i < MAX_EXTRA_SHOTS; i++) {
		const ExShot *s = &x->shot[i];
		if (s->life <= 0)
			continue;
		if (bits_fire(s->fire ? bowser ? FIRE_BOWSER : FIRE_JR : FIRE_KAMEK, s->x, s->y))
			continue;
		if (s->fire) {
			C2D_DrawCircleSolid(s->x - cam_x, s->y - cam_y, 0, 7, C2D_Color32(0xFF, 0x80, 0x10, 255));
			C2D_DrawCircleSolid(s->x - cam_x, s->y - cam_y, 0, 4, C2D_Color32(0xFF, 0xE0, 0x40, 255));
		} else {
			C2D_DrawCircleSolid(s->x - cam_x, s->y - cam_y, 0, 6, C2D_Color32(0x90, 0x40, 0xE0, 255));
			C2D_DrawCircleSolid(s->x - cam_x, s->y - cam_y, 0, 3, C2D_Color32(0xE8, 0xC0, 0xFF, 255));
		}
	}
}

// ---------------------------------------------------------------- unhandled log

void extras_log_unhandled(const Level *lv, const char *area, bool (*known)(int type))
{
	int seen[64], n[64], fx[64], fy[64], ns = 0;
	for (int i = 0; i < lv->nspr; i++) {
		int t = lv->spr[i].type;
		if (known(t) || extras_handles(t))
			continue;
		int k = 0;
		while (k < ns && seen[k] != t)
			k++;
		if (k == ns) {
			if (ns >= 64)
				continue;
			seen[ns] = t; n[ns] = 0; fx[ns] = lv->spr[i].x; fy[ns] = lv->spr[i].y;
			ns++;
		}
		n[k]++;
	}
	if (!ns)
		return;
	mkdir("sdmc:/3ds", 0777);
	mkdir("sdmc:/3ds/nsmbw-3ds", 0777);
	FILE *f = fopen(LOG_PATH, g_log_started ? "a" : "w");
	g_log_started = true;
	if (!f)
		return;
	for (int k = 0; k < ns; k++)
		fprintf(f, "%s sprite %d x%d first at %d,%d\n", area, seen[k], n[k], fx[k], fy[k]);
	fclose(f);
}
