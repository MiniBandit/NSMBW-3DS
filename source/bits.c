#include "bits.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "act3d.h"
#include "filmfx.h"
#include "r3d.h"

#define U 1.5f                   // pixels per game unit
#define MAX_BUMPS 6
#define MAX_COINS 8
#define MAX_PIECES 32
#define MAX_FX 24
#define COIN_LIFE 28
#define FX_LIFE 100              // the longest effect, in frames

typedef struct { int tx, ty, dir; float up, v, size; bool on; } Bump;
typedef struct { float x, y, v; int t; } Coin;
typedef struct { float x, y, vx, vy; int t, look; } Piece;
typedef struct { float x, y; int t, fx; } Fx;
#define MAX_FIRE 96
#define MAX_TAILS 24
#define TAIL_LIFE 15

static Bump g_bump[MAX_BUMPS];
static Coin g_coin[MAX_COINS];
static Piece g_piece[MAX_PIECES];
static Fx g_fx[MAX_FX];
static struct { float x, y, size; int fx; } g_fire[MAX_FIRE];
static Fx g_tail[MAX_TAILS];
static int g_next_piece, g_next_fx, g_next_tail, g_nfire;
static u32 g_tick, g_tail_tick;
static bool g_open, g_scene_only;   // the second: only the story scenes' effects are there

void bits_open(void)
{
	if (g_open)
		return;
	g_scene_only = false;
	g_open = filmfx_open("course");
	if (!g_open)                 // data of an older version: what the scenes have will do
		g_open = g_scene_only = filmfx_open("demo");
}

void bits_close(void)
{
	if (g_open)
		filmfx_close();
	g_open = false;
	bits_clear();
}

void bits_clear(void)
{
	memset(g_bump, 0, sizeof g_bump);
	memset(g_coin, 0, sizeof g_coin);
	memset(g_piece, 0, sizeof g_piece);
	memset(g_fx, 0, sizeof g_fx);
	memset(g_tail, 0, sizeof g_tail);
	g_nfire = 0;
}

void bits_fx(BitFx fx, float x, float y)
{
	g_fx[g_next_fx] = (Fx){ x, y, FX_LIFE, fx };
	g_next_fx = (g_next_fx + 1) % MAX_FX;
}

// 2 units a frame up, 0.281 slower with each: back after 14 frames. It swells while it
// rises, to 1.28 times its size, and shrinks as it falls.
void bits_bump(int tx, int ty, bool down)
{
	int k = 0;
	for (int i = 0; i < MAX_BUMPS; i++) {
		if (g_bump[i].on && g_bump[i].tx == tx && g_bump[i].ty == ty) {
			k = i;
			break;
		}
		if (!g_bump[i].on)
			k = i;
	}
	g_bump[k] = (Bump){ tx, ty, down ? -1 : 1, 0, 2.0f, 1.0f, true };
}

void bits_coin(int tx, int ty)
{
	int k = 0;
	for (int i = 1; i < MAX_COINS; i++)
		if (g_coin[i].t < g_coin[k].t)
			k = i;
	g_coin[k] = (Coin){ (float)tx * LV_TILE + 12, (float)ty * LV_TILE - 12, 3.0f, COIN_LIFE };
}

static float chance(float most) { return most * (float)(rand() & 1023) / 1024.0f; }

void bits_break(int tx, int ty)
{
	// where each of the four starts and flies, up being positive: the game has two sets
	static const float SET[2][4][4] = {
		{ { -4, 0, -1, 2.5f }, { 4, 0, 1, 2.5f }, { -4, 0, -1.5f, 3 }, { 4, 6.75f, 0.5f, 1.5f } },
		{ { 0, 0, -1, 2.5f }, { -4, 3.375f, 1, 2.5f }, { 4, 3.75f, -1.5f, 3 }, { 0, 6.75f, 0.5f, 1.5f } },
	};
	int set = rand() >> 4 & 1;
	for (int i = 0; i < 4; i++) {
		const float *s = SET[set][i];
		float vx = s[2] + (rand() >> 4 & 1 ? chance(0.5f) : -chance(0.5f));
		g_piece[g_next_piece] = (Piece){ (float)tx * LV_TILE + 12 + s[0] * U, (float)ty * LV_TILE + 12 - s[1] * U,
		                                 vx, s[3] + chance(1.0f), 128, i % 3 };
		g_next_piece = (g_next_piece + 1) % MAX_PIECES;
	}
}

bool bits_fire(FireKind kind, float x, float y) { return bits_fire_sized(kind, x, y, 1); }

bool bits_fire_sized(FireKind kind, float x, float y, float size)
{
	static const u8 BALL[] = { FX_FIREBALL, FX_FIREBAR, FX_FOE_FIRE, FX_MAGIC_IGGY, FX_MAGIC_LARRY, FX_MAGIC_LUDWIG,
	                           FX_MAGIC_MORTON, FX_MAGIC_ROY, FX_MAGIC_KAMEK, FX_FLAME, FX_FLAME_JR, FX_ICEBALL };
	int tail = kind == FIRE_MARIO ? FX_FIREBALL_TAIL : kind == FIRE_FOE ? FX_FOE_FIRE_TAIL : kind == FIRE_ICE ? FX_ICEBALL_TAIL : 0;
	if (!g_open || g_scene_only || filmfx_count() <= BALL[kind])
		return false;
	if (g_nfire < MAX_FIRE) {
		g_fire[g_nfire].x = x;
		g_fire[g_nfire].y = y;
		g_fire[g_nfire].size = size;
		g_fire[g_nfire++].fx = BALL[kind];
	}
	if (tail && g_tick % 4 == 0 && g_tick != g_tail_tick) {
		g_tail[g_next_tail] = (Fx){ x, y, TAIL_LIFE, tail };
		g_next_tail = (g_next_tail + 1) % MAX_TAILS;
	}
	return true;
}

void bits_step(void)
{
	g_tick++;
	for (int i = 0; i < MAX_TAILS; i++)
		if (g_tail[i].t > 0)
			g_tail[i].t--;
	for (int i = 0; i < MAX_BUMPS; i++) {
		Bump *b = &g_bump[i];
		if (!b->on)
			continue;
		b->v = fmaxf(b->v - 0.281f, -2.0f);
		b->up += b->v;
		b->size = b->v > 0 ? fminf(b->size + 0.0546875f, 1.28125f) : fmaxf(b->size - 0.0546875f, 1.0f);
		if (b->v < 0 && b->up <= 0)
			b->on = false;
	}
	for (int i = 0; i < MAX_COINS; i++) {
		Coin *c = &g_coin[i];
		if (c->t <= 0)
			continue;
		c->v -= 0.1875f;
		c->y -= c->v * U;
		if (--c->t == 0)
			bits_fx(FX_COIN, c->x, c->y);
	}
	for (int i = 0; i < MAX_PIECES; i++) {
		Piece *p = &g_piece[i];
		if (p->t <= 0)
			continue;
		p->t--;
		p->vy = fmaxf(p->vy - 0.1875f, -4.0f);
		p->x += p->vx * U;
		p->y -= p->vy * U;
	}
	for (int i = 0; i < MAX_FX; i++)
		if (g_fx[i].t > 0)
			g_fx[i].t--;
}

bool bits_bumped(int tx, int ty, float *up, float *size)
{
	for (int i = 0; i < MAX_BUMPS; i++)
		if (g_bump[i].on && g_bump[i].tx == tx && g_bump[i].ty == ty) {
			*up = g_bump[i].up * (float)g_bump[i].dir * U;
			*size = g_bump[i].size;
			return true;
		}
	return false;
}

bool bits_bump_at(int i, int *tx, int *ty)
{
	for (int k = 0; k < MAX_BUMPS; k++)
		if (g_bump[k].on && i-- == 0) {
			*tx = g_bump[k].tx;
			*ty = g_bump[k].ty;
			return true;
		}
	return false;
}

void bits_draw_things(const Level *lv, float cam_x, float cam_y)
{
	for (int i = 0; i < MAX_PIECES; i++) {
		const Piece *p = &g_piece[i];
		int cell = lv->chunk_cell[p->look];
		bool whole = cell < lv->ntiles;
		if (p->t <= 0 || (!whole && lv->brick_cell < 0))
			continue;
		Tex3DS_SubTexture part = lv->subs[whole ? cell : lv->brick_cell];
		if (!whole) {            // a corner of the brick
			part.width = part.height = LV_TILE / 2;
			part.right = (part.left + part.right) / 2;
			part.bottom = (part.top + part.bottom) / 2;
		}
		float turn = (float)(128 - p->t) * 0.19635f;       // a 32nd of a turn each frame
		C2D_DrawImageAtRotated((C2D_Image){ lv->img.tex, &part }, p->x - cam_x, p->y - cam_y, 0, turn, NULL, 1, 1);
	}
	for (int i = 0; i < MAX_COINS; i++) {
		const Coin *c = &g_coin[i];
		if (c->t <= 0)
			continue;
		const float at[1][2] = { { c->x - cam_x, c->y - cam_y } };
		act3d_copies_yaw((float)(COIN_LIFE - c->t) * 22.5f);
		act3d_copies("obj_coin", "obj_coin", NULL, at, 1, 0, 0);
	}
}

void bits_draw_fx(float cam_x, float cam_y, float view_w, float view_h)
{
	if (!g_open || !act3d_ok())
		return;
	filmfx_begin();
	for (int i = 0; i < MAX_FX; i++) {
		const Fx *f = &g_fx[i];
		if (f->t <= 0)
			continue;
		int fx = f->fx;
		float size = 1.0f;
		if (g_scene_only) {      // numbers from SCENE in tools/mkfx.py
			if (fx >= FX_FIREWORK_Y && fx <= FX_FIREWORK_STAR)
				fx = 5;
			else if (fx == FX_LAND || fx == FX_LAND_SMALL || fx == FX_POUND)
				fx = 4;
			else
				continue;
		}
		filmfx_add(fx, (float)(FX_LIFE - f->t), f->x / U, -f->y / U, 2000.0f, size);
	}
	for (int i = 0; i < MAX_TAILS; i++)
		if (g_tail[i].t > 0)
			filmfx_add(g_tail[i].fx, (float)(TAIL_LIFE - g_tail[i].t), g_tail[i].x / U, -g_tail[i].y / U, 2000.0f, 1);
	for (int i = 0; i < g_nfire; i++)
		filmfx_add(g_fire[i].fx, (float)(g_fire[i].fx == FX_FIREBAR ? g_tick % 16 : g_fire[i].fx >= FX_MAGIC_IGGY ? g_tick % 44 : 0), g_fire[i].x / U, -g_fire[i].y / U, 2000.0f, g_fire[i].size);
	g_nfire = 0;
	g_tail_tick = g_tick;
	r3d_begin_film(400, 240, (cam_x + view_w / 2) / U, -(cam_y + view_h / 2) / U, view_h / U);
	filmfx_draw();
	r3d_end();
}
