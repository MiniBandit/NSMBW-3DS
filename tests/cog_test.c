// The cogs of the castles: a round wheel with square teeth (source/player.c, source/lifts.c).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "player.h"

#define W 60
#define U 1.5f
#define PI 3.14159265f
#define CX 700.0f
#define CY 500.0f
static u16 cells[40 * W];
static Mover mv[9];
static CollMap M = { .cells = cells, .w = W, .h = 40, .mv = mv };
static Player p;

static void cog(float r, int teeth, float ang, float turn)
{
	M.nmv = 0;
	mv[M.nmv++] = (Mover){ .round = true, .solid = true, .cx = CX, .cy = CY, .r = r, .omega = turn,
	                       .x0 = CX - r, .x1 = CX + r, .top = CY - r, .bottom = CY + r };
	for (int k = 0; k < teeth; k++) {
		float a = ang + (float)k * 2 * PI / (float)teeth, d = r + 12 * U, was = a - turn;
		mv[M.nmv++] = mover_tilted(CX + sinf(a) * d, CY - cosf(a) * d, 24 * U, 20 * U, a,
		                           (sinf(a) - sinf(was)) * d, (cosf(was) - cosf(a)) * d, turn);
	}
}

static void step(u32 held, u32 down)
{
	coll_carry(&M, &p.x, &p.y, PLAYER_HALF_W, p.height);
	coll_push(&M, &p.x, &p.y, PLAYER_HALF_W, p.height);
	player_update(&p, &M, held, down);
}

static float middle(void) { return hypotf(p.x - CX, p.y - p.height / 2 - CY); }

int main(void)
{
	float r = 120 * U;
	// beside the wheel, past its round shoulder: nothing is there to hold or push him
	for (int side = -1; side <= 1; side += 2) {
		cog(r, 0, 0, 0);
		player_init(&p, CX + side * r * 0.85f, CY - r * 0.85f);
		float x = p.x;
		assert(!coll_box_wall(&M, p.x, p.y, PLAYER_HALF_W, p.height));
		assert(!coll_push(&M, &p.x, &p.y, PLAYER_HALF_W, p.height) && p.x == x);
	}
	// walking up to it at the height of its middle he stops at the rim
	for (int x = 0; x < W; x++)
		cells[22 * W + x] = C_SOLID;
	player_init(&p, CX - r - 80, 22 * TILE_PX);
	for (int i = 0; i < 120; i++)
		step(KEY_RIGHT, 0);
	printf("stops %.1f from the rim\n", CX - r - p.x);
	assert(p.x < CX - r + 1 && p.x > CX - r - 14);
	memset(cells, 0, sizeof cells);
	// jumping up below it, off to the side, his head meets the rim and no sooner
	player_init(&p, CX + r * 0.6f, CY + r + 60);
	p.vy = -9;
	float high = p.y;
	for (int i = 0; i < 40; i++) {
		step(KEY_A, 0);
		high = fminf(high, p.y);
	}
	printf("head at %.1f, rim at %.1f\n", high - p.height, CY + r * 0.8f);
	assert(fabsf(high - p.height - (CY + r * 0.8f)) < 12);
	// standing on it as it turns, both sizes and both ways: carried along, never
	// thrown about, never inside
	for (int n = 0; n < 4; n++) {
		bool big = n & 1;
		float turn = (n & 2 ? -1 : 1) * 32 / (big ? .75f : .45f) * 2 * PI / 65536, ang = 0.3f;
		r = (big ? 120 : 72) * U;
		cog(r, big ? 8 : 4, ang, turn);
		player_init(&p, CX, CY - r - 90);
		float jump = 0, deep = 1e9f;
		int stood = 0;
		for (int i = 0; i < 3000; i++) {
			float ox = p.x, oy = p.y;
			ang += turn;
			cog(r, big ? 8 : 4, ang, turn);
			step(0, 0);
			stood += p.on_ground;
			if (p.y > CY)
				player_init(&p, CX, CY - r - 90);       // fell off the side
			else if (i > 60) {
				float d = hypotf(p.x - ox, p.y - oy);
				jump = fmaxf(jump, d);
				deep = fminf(deep, middle());
			}
		}
		printf("size %d way %d: stood %d of 3000, biggest move %.1f, nearest the middle %.0f of %.0f\n", big, n >> 1, stood, jump, deep, r);
		assert(stood > 1200 && jump < 14 && deep > r - 4);
	}
	puts("cog ok");
	return 0;
}
