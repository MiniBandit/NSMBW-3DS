// The rarer enemies (source/critters.c) and the snake block, on a made-up map.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "critters.h"
#include "gimmick.h"
#include "act3d.h"
#include "spr.h"
#include "bits.h"
#include "audio.h"

// nothing is drawn here
bool act3d_goomba(float x, float y, bool l, int a, bool s) { (void)x; (void)y; (void)l; (void)a; (void)s; return true; }
bool act3d_enemy(int k, float x, float y, bool l, int a) { (void)k; (void)x; (void)y; (void)l; (void)a; return true; }
bool act3d_prop(int k, float x, float y, bool l, int a) { (void)k; (void)x; (void)y; (void)l; (void)a; return true; }
void act3d_enemy_preload(int k) { (void)k; }
void act3d_prop_preload(int k) { (void)k; }
void act3d_tumble(float p, float m, float y) { (void)p; (void)m; (void)y; }
void audio_sfx_while(int id, bool on) { (void)id; (void)on; }
int g_vw = 400, g_vh = 240;
void spr_draw(int id, float x, float y, bool f) { (void)id; (void)x; (void)y; (void)f; }
void act3d_stretch(float k) { (void)k; }
bool act3d_actor(const char *a, const char *m, const char *n, float x, float y, float s, float yaw, float r, float f, bool o)
{ (void)a; (void)n; (void)yaw; (void)o; assert(m && isfinite(x + y + s + r + f)); return true; }
bool act3d_copies(const char *a, const char *m, const char *n, const float (*at)[2], int k, float r, int t)
{ (void)a; (void)m; (void)n; (void)at; (void)k; (void)r; (void)t; return true; }
void act3d_copies_yaw(float d) { (void)d; }
void audio_need(int a, int b) { assert(a <= b); }
void bits_fx(BitFx f, float x, float y) { (void)f; assert(isfinite(x + y)); }
void bits_break(int x, int y) { (void)x; (void)y; }
void level_cut(Level *lv, int c) { (void)lv; (void)c; }

#define W 120
#define H 40
static u16 cells[H * W];
static LvNode nodes[4] = { { .x = 960, .y = 480 }, { .x = 1200, .y = 480 }, { .x = 1200, .y = 408 }, { .x = 1440, .y = 408 } };
static LvSprite spr[1];
static Level L = { .w = W, .h = H, .coll = cells, .spr = spr, .nspr = 1, .npath = 1,
                   .path = { { .id = 1, .count = 4, .node = nodes } } };
static CollMap M = { .cells = cells, .w = W, .h = H };
static Critters C;
static Sprites S;
static Gimmicks G;
static Player p;

const LvPath *level_path(const Level *lv, int id)
{
	for (int i = 0; i < lv->npath; i++)
		if (lv->path[i].id == id)
			return &lv->path[i];
	return NULL;
}
u16 level_anim_cell(const Level *lv, u16 c, u32 f) { (void)lv; (void)f; return c; }
const LvLoc *level_loc(const Level *lv, int id) { (void)lv; (void)id; return NULL; }
int level_view(const Level *lv, int zone) { (void)lv; (void)zone; return 336; }

static void put(int type, int x, int y, u8 a, u8 b, u8 c, u8 d)
{
	spr[0] = (LvSprite){ .type = (u16)type, .x = (u16)x, .y = (u16)y, .settings = { 0, 0, a, b, c, d } };
	critters_init(&C, &L);
	S.count = 0;
	player_init(&p, 400, 30 * TILE_PX);
}

static u32 run(int n)
{
	u32 ev = 0;
	for (int i = 0; i < n; i++) {
		ev |= critters_update(&C, &S, &M, &p, 100);
		critters_draw_back(&C, 100, 400);
		critters_draw(&C, 100, 400);
	}
	return ev;
}

int main(void)
{
	static const int T[] = { 101, 232, 271, 200, 198, 199, 119, 100, 193, 194, 264, 26, 63, 98, 342, 74, 104, 137, 140, 141,
	                         142, 201, 265, 343, 303, 352, 60, 134, 170, 238, 195, 263, 425, 196, 105, 120, 130, 240,
	                         124, 54, 233, 258, 180, 109, 102, 158, 269, 270, 125, 126, 61 };
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID;
	for (int y = 20; y < 30; y++)
		cells[y * W + 4] = cells[y * W + 40] = C_SOLID;
	// each kind with many settings, with him in the way, above it, and with a star
	for (unsigned k = 0; k < sizeof T / sizeof *T; k++)
		for (int v = 0; v < 64; v++) {
			assert(critters_handles(T[k]));
			put(T[k], 300 + v, v & 1 ? 29 * 24 : 25 * 24, (u8)(v * 5), (u8)(v * 37), (u8)(v * 11), (u8)(v * 17));
			critters_preload(&C);
			for (int i = 0; i < 1500; i++) {
				if (i % 90 == 0) {
					p.x = 200 + (float)((i * 7 + v * 13) % 600);
					p.y = i & 2 ? 720 : 650;
					p.vy = i % 180 ? 2 : 0;
					p.star = i > 1200 ? 10 : 0;
				}
				run(1);
				if (i == 700)
					critters_hit(&C, C.c[0].x, C.c[0].y - 4, 6);
			}
			critters_pow(&C, 0);
		}

	// a Bob-omb: stomped it lies there, kicked it slides, then it goes off and is gone
	put(101, 480, 696, 0, 0, 0, 0);
	p.x = 200;
	run(20);
	assert(C.c[0].alive && fabsf(C.c[0].y - 720) < 1 && C.c[0].x < 485);
	p.x = C.c[0].x; p.y = 702; p.vy = 3; p.on_ground = false;
	assert(run(1) & PLAYER_EV_STOMP);
	assert(C.c[0].state == 1 && p.vy < 0);
	p.x = 200; p.y = 720; p.vy = 0;
	run(13);
	float x = C.c[0].x;
	p.x = x - 14;
	assert(!(run(1) & PLAYER_EV_HURT) && C.c[0].vx > 3);
	p.x = 100;
	run(60);
	assert(C.c[0].x > x + 20);
	run(200);
	assert(!C.c[0].alive);

	// running into one that lies there picks it up; letting go throws it
	for (int k = 0; k < 2; k++) {
		put(k ? 232 : 101, 480, 696, 0, 0, 0, 0);
		p.x = 200;
		run(20);
		C.c[0].state = 1;
		C.c[0].t = 0;
		p.x = C.c[0].x - 14; p.y = 720; p.dash = true;
		run(1);
		assert(C.c[0].held && p.carry);
		p.x += 30;
		run(1);
		float hx, hy;
		player_hands(&p, &hx, &hy);
		assert(C.c[0].held && fabsf(C.c[0].x - hx) < 1);
		p.throw_t = THROW_LEAVES;
		run(1);
		assert(!C.c[0].held && !p.carry && C.c[0].vx > 3);
		p.throw_t = 0;
		p.dash = false;
	}

	// going off beside a Buzzy Beetle, Dry Bones and another Bob-omb
	put(101, 480, 696, 0, 0, 0, 0);
	p.x = 100;
	run(1);
	C.c[0].state = 1;
	C.c[0].t = 239;
	C.c[1] = (Critter){ .kind = C.c[0].kind, .alive = true, .active = true, .x = 500, .y = 720 };
	C.n = 2;
	S.count = 2;
	S.e[0] = (Enemy){ .x = 470, .y = 720, .alive = true, .kind = EK_BUZZY };
	S.e[1] = (Enemy){ .x = 495, .y = 720, .alive = true, .kind = EK_DRYBONES };
	run(1);
	assert(!S.e[0].alive && !S.e[1].alive && C.c[1].state == 1);

	// the biggest Goomba becomes two smaller ones, they become four plain ones
	put(199, 480, 696, 0, 0, 0, 0);
	run(1);
	p.x = C.c[0].x; p.y = 660; p.vy = 3;
	run(1);
	assert(!C.c[0].alive && C.n == 3);
	p.x = 100; p.y = 720; p.vy = 0;
	run(80);
	p.x = C.c[1].x; p.y = 680; p.vy = 3;
	run(1);
	assert(S.count == 2);

	// a pillar comes out 224 units and goes back
	put(137, 480, 200, 0x00, 0x20, 8, 0x40);
	p.x = 100;
	float far = 0;
	for (int i = 0; i < 400; i++) {
		run(1);
		far = fmaxf(far, C.c[0].y - C.c[0].oy);
	}
	assert(fabsf(far - 336) < 0.1f);

	// the snake block goes its way with him on its head, then falls
	memset(cells, 0, sizeof cells);
	spr[0] = (LvSprite){ .type = 166, .x = 960, .y = 480, .settings = { 0, 0, 0x20, 0x10, 0x01, 0x13 } };
	assert(gimmick_handles(166));
	gimmick_init(&G, &L);
	assert(G.nsnake == 1 && G.snake[0].n == 5);
	static Mover mv[64];
	player_init(&p, 1092, 480);         // he walks along on its head: the rest stays put
	M.mv = mv;
	float top = 0;
	for (int i = 0; i < 400; i++) {
		M.nmv = gimmick_move(&G, &p, 700, 300, mv, 0, 64);
		player_update(&p, &M, 0, 0);
		p.x = G.snake[0].hx;
		if (G.snake[0].state == 1) {
			assert(p.on_ground);
			top = fmaxf(top, p.x);
		}
	}
	assert(G.snake[0].state >= 3 && fabsf(G.snake[0].hx - 1452) < 0.1f && top > 1190);
	for (int i = 0; i < 400; i++)
		gimmick_move(&G, &p, 700, 300, mv, 0, 64);
	assert(G.snake[0].state == 4 && G.snake[0].hy > 900 && G.snake[0].ty > 900);
	gimmick_draw(&G, 700, 300, 0);
	puts("critters ok");
	return 0;
}
