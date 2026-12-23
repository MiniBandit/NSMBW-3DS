// Picking up, carrying and throwing a shell (source/enemies.c with source/player.c).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "enemies.h"
#include "act3d.h"
#include "spr.h"

// nothing is drawn here
bool act3d_goomba(float x, float y, bool l, int a, bool s) { (void)x; (void)y; (void)l; (void)a; (void)s; return true; }
bool act3d_enemy(int k, float x, float y, bool l, int a) { (void)k; (void)x; (void)y; (void)l; (void)a; return true; }
bool act3d_prop(int k, float x, float y, bool l, int a) { (void)k; (void)x; (void)y; (void)l; (void)a; return true; }
void act3d_enemy_preload(int k) { (void)k; }
void act3d_prop_preload(int k) { (void)k; }
void act3d_tumble(float p, float m, float y) { (void)p; (void)m; (void)y; }
float stereo_zoomed(void) { return 1; }
void spr_draw(int id, float x, float y, bool f) { (void)id; (void)x; (void)y; (void)f; }

#define W 200
static u16 cells[40 * W];
static CollMap M = { .cells = cells, .w = W, .h = 40 };
static Sprites S;
static Player p;

static u32 step(u32 held, u32 down)
{
	u32 ev = player_update(&p, &M, held, down);
	return ev | sprites_update(&S, &M, &p, 0);
}

static void start(void)
{
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID;
	memset(&S, 0, sizeof S);
	S.count = 1;
	S.e[0] = (Enemy){ .x = 400, .y = 30 * TILE_PX, .alive = true, .active = true, .kind = EK_SHELL, .sleep = 511 };
	player_init(&p, 340, 30 * TILE_PX);
}

int main(void)
{
	const Enemy *e = &S.e[0];
	// running into it picks it up, and it stays between his hands
	start();
	for (int i = 0; i < 60; i++)
		assert(!(step(KEY_RIGHT | KEY_B, i ? 0 : KEY_RIGHT | KEY_B) & PLAYER_EV_HURT));
	assert(p.carry && e->held);
	float x, y;
	player_hands(&p, &x, &y);
	assert(e->x == x && e->y == y && x > p.x && y < p.y);
	// letting go throws it: on the fifth frame, faster than a kick since he runs
	int t = 0;
	while (e->held && t < 60)
		step(KEY_RIGHT, 0), t++;
	printf("thrown after %d frames at %.2f units\n", t, e->vx / 1.5f);
	assert(t == THROW_LEAVES && !p.carry && e->vx > 3.75f);
	for (int i = 0; i < 60; i++)
		assert(!(step(0, 0) & PLAYER_EV_HURT));
	assert(e->alive && e->x > p.x + 60);
	// walking into it kicks it instead
	start();
	for (int i = 0; i < 60; i++)
		step(KEY_RIGHT, 0);
	assert(!p.carry && e->vx == 3.75f);
	// kept too long, the Koopa comes out and he has nothing in his hands any more
	start();
	for (int i = 0; i < 520; i++)
		step(i < 60 ? KEY_RIGHT | KEY_B : KEY_B, 0);
	assert(!p.carry && !e->held && e->kind == EK_KOOPA);
	puts("carry ok");
	return 0;
}
