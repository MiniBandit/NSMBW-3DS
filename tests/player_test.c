// The player's movement against the numbers in the game's program: speeds in
// units a frame (16 units to a tile, ours are 1.5 pixels each).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/player.h"

#define W 400
#define H 40
static u16 cells[W * H];
static u8 heights[2 * TILE_PX];
static CollMap M = { cells, heights, W, H, NULL, 0 };
#define NEAR(a, b) do { float a_ = (a), b_ = (b); \
	if (fabsf(a_ - b_) > 0.011f) { printf("line %d: %f, not %f\n", __LINE__, a_, b_); return 1; } } while (0)

static void run(Player *p, u32 held, int n)
{
	for (int i = 0; i < n; i++)
		player_update(p, &M, held, 0);
}

// How high a jump goes, in units, with the button held for `hold` frames.
static float jump(float speed, int hold)
{
	Player p;
	player_init(&p, 2000, 30 * TILE_PX);
	run(&p, 0, 2);
	p.vx = speed * 1.5f;
	float y0 = p.y, top = p.y;
	player_update(&p, &M, KEY_A | KEY_RIGHT | KEY_B, KEY_A);
	for (int i = 1; i < 200 && !p.on_ground; i++) {
		player_update(&p, &M, (i < hold ? KEY_A : 0) | KEY_RIGHT | KEY_B, 0);
		top = fminf(top, p.y);
	}
	assert(p.on_ground);
	return (y0 - top) / 1.5f;
}

int main(void)
{
	for (int x = 0; x < W; x++)
		for (int y = 30; y < H; y++)
			cells[y * W + x] = C_SOLID;
	Player p;
	player_init(&p, 200, 30 * TILE_PX);
	run(&p, KEY_RIGHT, 200);
	NEAR(p.vx / 1.5f, 1.5f);                        // walking
	run(&p, KEY_RIGHT | KEY_B, 200);
	NEAR(p.vx / 1.5f, 3.0f);                        // dashing
	run(&p, 0, 1);
	NEAR(p.vx / 1.5f, 3.0f - 0.035f);               // letting go
	p.vx = 4.5f;
	run(&p, KEY_LEFT, 1);
	NEAR(p.vx / 1.5f, 3.0f - 0.12f);                // skidding
	assert(p.skid);

	player_init(&p, 200, 30 * TILE_PX);             // from standing: 0.1, then 0.03
	run(&p, 0, 2);
	run(&p, KEY_RIGHT, 5);
	NEAR(p.vx / 1.5f, 0.5f);
	run(&p, KEY_RIGHT, 1);
	NEAR(p.vx / 1.5f, 0.53f);

	// the air keeps his speed, and falling stops at 4
	player_init(&p, 200, 100);
	p.vx = 3.0f;
	run(&p, 0, 12);
	NEAR(p.vx / 1.5f, 2.0f);
	run(&p, 0, 10);
	NEAR(p.vy / 1.5f, 4.0f);

	float tap = jump(0, 1), full = jump(0, 60), dash = jump(3.0f, 60);
	printf("jumps: tapped %.1f, held %.1f, dashing %.1f units\n", tap, full, dash);
	assert(tap < full && full < dash);
	assert(full > 16 * 4 && full < 16 * 6);         // over four blocks, not six

	// three jumps in a row: the third is higher
	float vy[4];
	player_init(&p, 200, 30 * TILE_PX);
	run(&p, 0, 2);
	p.vx = 4.5f;
	for (int k = 0; k < 4; k++) {
		player_update(&p, &M, KEY_A | KEY_RIGHT | KEY_B, KEY_A);
		vy[k] = -p.vy;
		do player_update(&p, &M, KEY_A | KEY_RIGHT | KEY_B, 0); while (!p.on_ground);
	}
	NEAR(vy[0], vy[1]);
	assert(vy[2] > vy[1] + 0.2f);
	NEAR(vy[3], vy[0]);

	// a wall: he slides at 2, and kicks off at 2.25 across and 3.5 up
	for (int y = 0; y < 30; y++)
		cells[y * W + 20] = C_SOLID;
	player_init(&p, 20 * TILE_PX - 14, 200);
	run(&p, KEY_RIGHT, 40);
	assert(p.wall_dir == 1);
	NEAR(p.vy / 1.5f, 2.0f);
	NEAR(p.x, 20 * TILE_PX - 12);
	player_update(&p, &M, KEY_A | KEY_RIGHT, KEY_A);
	NEAR(p.vx / 1.5f, -2.25f);
	NEAR(-p.vy / 1.5f, 3.5f - 0.06f);
	run(&p, KEY_A | KEY_RIGHT, 5);
	NEAR(p.vx / 1.5f, -2.25f);                      // no steering yet

	// a gap one tile wide: he fits, and is not held by its sides
	memset(cells, 0, sizeof cells);
	for (int y = 10; y < H; y++)
		cells[y * W + 9] = cells[y * W + 11] = C_SOLID;
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID;
	player_init(&p, 10 * TILE_PX + 12, 9 * TILE_PX);
	run(&p, 0, 200);
	NEAR(p.y, 30 * TILE_PX);

	player_bounce(&p);
	NEAR(-p.vy / 1.5f, 3.628f);
	p.jump_btn = true;
	player_bounce(&p);
	NEAR(-p.vy / 1.5f, 4.128f);
	// ice: 0.004 when nearly still, 0.013 walking; and 0.02 a frame to start
	memset(cells, 0, sizeof cells);
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID | GROUND_ICE << 4;
	player_init(&p, 200, 30 * TILE_PX);
	run(&p, 0, 2);
	run(&p, KEY_RIGHT, 5);
	NEAR(p.vx / 1.5f, 0.1f);
	p.vx = 1.0f * 1.5f;
	run(&p, 0, 10);
	NEAR(p.vx / 1.5f, 1.0f - 10 * 0.015f);

	// belts carry him half a unit a frame, and his own speed stays 0
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID | GROUND_BELT_LEFT << 4;
	player_init(&p, 200, 30 * TILE_PX);
	run(&p, 0, 2);
	float x0 = p.x;
	run(&p, 0, 20);
	NEAR((p.x - x0) / 1.5f, -10.0f);
	NEAR(p.vx, 0);

	// spikes hurt from the side they point to, stone blocks and nets don't
	for (int k = 0; k < 4; k++) {
		static const u16 floor[4] = { C_SPIKE | 2 << 8, C_SPIKE | 0 << 8, C_HARD | 1 << 8, C_FENCE };
		for (int x = 0; x < W; x++) {
			cells[30 * W + x] = floor[k];
			cells[31 * W + x] = C_SOLID;
		}
		player_init(&p, 200, 30 * TILE_PX - 4);
		u32 ev = 0;
		for (int i = 0; i < 30; i++)
			ev |= player_update(&p, &M, 0, 0);
		assert(!!(ev & PLAYER_EV_SPIKED) == (k == 0));
		NEAR(p.y, (k == 3 ? 31 : 30) * TILE_PX);
	}

	// leaping on board: 30-odd frames up through solid tiles, then down
	player_init(&p, 200, 35 * TILE_PX);
	p.vx = 0.75f;
	p.vy = -7.5f;
	p.on_ground = false;
	int up = 0;
	while (player_leap_in(&p))
		up++;
	printf("leap in: %d frames, %.1f units\n", up, (35 * TILE_PX - p.y) / 1.5f);
	assert(p.y < 31 * TILE_PX);
	// a net: up to its top edge at half a unit a frame, across, and off with a jump
	memset(cells, 0, sizeof cells);
	for (int y = 10; y < 30; y++)
		for (int x = 5; x < 15; x++)
			cells[y * W + x] = C_FENCE;
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID;
	player_init(&p, 10 * TILE_PX, 30 * TILE_PX);
	run(&p, 0, 2);
	run(&p, KEY_UP, 20);
	assert(p.climb == CLIMB_NET && !p.on_ground);
	NEAR((30 * TILE_PX - p.y) / 1.5f, 10.0f);
	run(&p, KEY_UP, 2000);
	assert(p.climb && p.y - p.height > 10 * TILE_PX - 2 && p.y - p.height < 10 * TILE_PX + 2);
	run(&p, 0, 60);
	NEAR(p.vy, 0);
	x0 = p.x;
	run(&p, KEY_RIGHT | KEY_B, 16);
	NEAR((p.x - x0) / 1.5f, 10.0f);
	player_update(&p, &M, KEY_A, KEY_A);
	assert(!p.climb && p.vy < -4);
	run(&p, KEY_RIGHT, 200);
	assert(p.on_ground);
	// the ground pound: Down in the air, held; up a little, then down 6 units a frame
	memset(cells, 0, sizeof cells);
	for (int x = 0; x < W; x++)
		cells[30 * W + x] = C_SOLID;
	player_init(&p, 10 * TILE_PX, 10 * TILE_PX);
	p.on_ground = false;
	player_update(&p, &M, KEY_DOWN, KEY_DOWN);
	run(&p, KEY_DOWN, 4);
	assert(p.pound == POUND_UP && p.vx == 0);
	float py0 = p.y;
	run(&p, KEY_DOWN, 9);
	NEAR((py0 - p.y) / 1.5f, 9.0f);
	run(&p, KEY_DOWN, 10);
	assert(p.pound == POUND_FALL);
	NEAR(p.vy, 9.0f);
	u32 e = 0;
	for (int i = 0; i < 90; i++)
		e |= player_update(&p, &M, KEY_DOWN, 0);
	assert((e & PLAYER_EV_LAND) && p.on_ground && !p.pound && p.crouch && p.height == PLAYER_CROUCH);
	run(&p, 0, 2);
	assert(!p.crouch && p.height == PLAYER_HEIGHT);
	// Down held since the ground does not start one, nor does a push to the side
	player_update(&p, &M, KEY_DOWN, KEY_DOWN);
	player_update(&p, &M, KEY_DOWN | KEY_A, KEY_A);
	run(&p, KEY_DOWN | KEY_A, 20);
	assert(!p.pound && p.crouch && !p.on_ground);
	// a ? block gives in to it, and a brick when he is big: he goes on through
	cells[20 * W + 10] = C_BRICK;
	cells[25 * W + 10] = C_QBLOCK;
	player_init(&p, 10 * TILE_PX + 12, 10 * TILE_PX);
	player_set_big(&p, true);
	p.on_ground = false;
	player_update(&p, &M, KEY_DOWN, KEY_DOWN);
	int hits = 0;
	for (int i = 0; i < 90; i++)
		if (player_update(&p, &M, KEY_DOWN, 0) & PLAYER_EV_BUMP) {
			hits++;
			cells[p.bumped_ty * W + p.bumped_tx] = p.bumped_ty == 20 ? C_EMPTY : C_SOLID;
		}
	assert(hits == 2 && p.on_ground);
	NEAR(p.y, 25 * TILE_PX);
	// the spin jump, and the turn in mid-air that holds him up
	memset(cells, 0, 30 * W * sizeof *cells);
	player_init(&p, 10 * TILE_PX, 30 * TILE_PX);
	run(&p, 0, 2);
	assert(player_update(&p, &M, KEY_R, KEY_R) & PLAYER_EV_SPIN);
	assert(p.spin && p.vy < 0);
	run(&p, 0, 200);
	assert(p.on_ground && !p.spin);
	player_init(&p, 10 * TILE_PX, 5 * TILE_PX);
	p.on_ground = false;
	p.vy = 3;
	assert(player_update(&p, &M, KEY_R, KEY_R) & PLAYER_EV_TWIRL);
	run(&p, 0, 10);
	assert(p.vy < 1 && p.vy >= 0);
	assert(!(player_update(&p, &M, KEY_R, KEY_R) & PLAYER_EV_TWIRL));
	// a rolling hill with a slot in it (1-1): he falls in, lands on the pipe's mouth 48 units
	// down, stays between the walls while it turns, and can jump out again
	for (int slots = 1; slots <= 8; slots += 7) {
		Mover hill = { .round = true, .cx = 2000, .cy = 700, .r = 600, .omega = 0, .slots = slots, .ang = 0 };
		CollMap hm = { cells, heights, W, H, &hill, 1 };
		assert(coll_ground(&hm, 2100, 90, 200) > 0);            // the rim beside it
		assert(coll_ground(&hm, 2000, 90, 130) < 0);            // open
		player_init(&p, 2000, 60);
		for (int i = 0; i < 60; i++)
			player_update(&p, &hm, 0, 0);
		assert(p.on_ground);
		NEAR(p.y, 100 + 48 * 1.5f);
		for (int i = 0; i < 40; i++)                            // the walls hold him
			player_update(&p, &hm, KEY_RIGHT, 0);
		assert(p.on_ground && p.x > 2000 && p.x < 2024 && p.y > 150);
		hill.omega = 0.0008f;
		for (int i = 0; i < 300; i++) {
			hill.ang += hill.omega;
			player_update(&p, &hm, 0, 0);
			float dx = p.x - 2000 - 528 * sinf(hill.ang);
			if (fabsf(dx) > 30 || p.y > 700 - 528 * cosf(hill.ang) + 12) {
				printf("slot: frame %d, %f across, y %f\n", i, dx, p.y);
				return 1;
			}
		}
		player_update(&p, &hm, KEY_A, KEY_A);
		float up = p.y;
		for (int i = 0; i < 30; i++) {
			player_update(&p, &hm, KEY_A, 0);
			up = fminf(up, p.y);
		}
		assert(up < 700 - 600 * cosf(hill.ang));
		// walking across: he drops into it from the rim
		hill.ang = hill.omega = 0;
		player_init(&p, 1900, 700 - sqrtf(600 * 600 - 100 * 100));
		for (int i = 0; i < 120; i++)
			player_update(&p, &hm, KEY_RIGHT, 0);
		assert(p.y > 150 && p.x > 1970 && p.x < 2030);
	}
	{	// down a slope of 45 degrees on his behind, and out along the flat
		static u16 sc[W * H];
		for (int i = 0; i < TILE_PX; i++)
			heights[TILE_PX + i] = (u8)i;
		for (int x = 0; x < W; x++) {
			int top = x < 10 ? 10 : x < 28 ? x : 28;
			for (int y = top; y < H; y++)
				sc[y * W + x] = C_SOLID;
			if (x >= 10 && x < 28)
				sc[top * W + x] = C_SLOPE | 1 << 8;
		}
		CollMap sm = M;
		sm.cells = sc;
		player_init(&p, 12 * TILE_PX + 12, 12 * TILE_PX + 12);
		for (int i = 0; i < 4; i++)
			player_update(&p, &sm, 0, 0);
		player_update(&p, &sm, KEY_DOWN, KEY_DOWN);
		assert(p.slide == SLIDE_GO);
		float most = 0;
		int n = 0;
		while (p.x < 28 * TILE_PX && ++n < 400) {
			player_update(&p, &sm, 0, 0);
			most = fmaxf(most, p.vx);
			assert(p.slide == SLIDE_GO && p.on_ground);
		}
		assert(n < 400 && most > 2.0f * 1.5f && most <= 4.0f * 1.5f + 0.01f);
		for (int i = 0; i < 400 && p.slide; i++)
			player_update(&p, &sm, 0, 0);
		assert(!p.slide && p.x > 30 * TILE_PX && fabsf(p.vx) < 0.2f);
	}
	// walkers: turn at a wall once, stand still when shut in, walk out of what they stand in
	memset(cells, 0, 30 * W * sizeof *cells);
	for (int y = 25; y < 30; y++)
		cells[y * W + 20] = cells[y * W + 30] = C_SOLID;
	float gx = 25 * TILE_PX, gv = 0.75f;
	int turns = 0;
	for (int i = 0; i < 2000; i++) {
		float v = coll_walk(&M, &gx, 30 * TILE_PX, gv, 10, 22);
		turns += v != gv;
		gv = v;
	}
	assert(turns >= 5 && turns <= 8);
	for (int y = 25; y < 30; y++)
		cells[y * W + 21] = cells[y * W + 23] = C_SOLID;
	gx = 22 * TILE_PX + 12;
	gv = 6;
	for (int i = 0; i < 20; i++)
		assert(coll_walk(&M, &gx, 30 * TILE_PX, gv, 11, 22) == gv);
	gx = 24 * TILE_PX + 4;                                    // its back is in the wall
	gv = 0.75f;
	for (int i = 0; i < 20; i++)
		assert(coll_walk(&M, &gx, 30 * TILE_PX, gv, 10, 22) == gv);
	puts("player ok");
	return 0;
}
