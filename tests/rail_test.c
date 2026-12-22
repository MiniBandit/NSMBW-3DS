// Rails (source/rail.c): a loop, end stops, an open end, on a made-up map.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/rail.h"
#include "../source/player.h"

#define W 40
#define H 40
static u16 coll[W * H];
static Level L = { .w = W, .h = H, .coll = coll };
static void put(int x, int y, int k) { coll[y * W + x] = (u16)(C_RAIL | k << 8); }

int main(void)
{
	RailRider r;
	// a rounded loop: 2x2 corners, 3 long, 2 high
	put(5, 5, 18); put(6, 4, 5); put(7, 4, 5); put(8, 4, 5); put(9, 5, 17);
	put(4, 6, 6); put(4, 7, 6); put(9, 6, 6); put(9, 7, 6);
	put(5, 8, 20); put(6, 8, 5); put(7, 8, 5); put(8, 8, 5); put(9, 8, 19);
	rail_start(&r, &L, 7.5f * 24, 5 * 24, 1.5f, false);
	assert(r.state == RAIL_ON && r.dir == 1 && r.y == 120);
	float x = r.x, y = r.y, most_x = 0, most_y = 0, length = 2 * 3 * 24 + 2 * 2 * 24 + 6.2831853f * 24;
	int n = (int)(length / 1.5f + 0.5f);
	for (int i = 0; i < n * 5; i++) {
		float ox = r.x, oy = r.y;
		rail_step(&r, &L);
		float d = hypotf(r.x - ox, r.y - oy);
		assert(r.state == RAIL_ON && d > 1.2f && d < 1.51f);
		most_x = fmaxf(most_x, r.x);
		most_y = fmaxf(most_y, r.y);
	}
	assert(fabsf(r.x - x) < 5 && fabsf(r.y - y) < 1 && fabsf(most_x - 240) < 1 && fabsf(most_y - 216) < 1);

	// up from a stop, round a corner, a slope of each kind, back at the other stop
	memset(coll, 0, sizeof coll);
	put(10, 30, 34); put(11, 30, 34);
	for (int i = 26; i < 30; i++) put(10, i, 6);
	put(11, 25, 18); put(12, 24, 5); put(13, 24, 1); put(14, 23, 9); put(15, 23, 8);
	put(16, 22, 13); put(16, 21, 12); put(17, 21, 2); put(18, 22, 11); put(19, 22, 10); put(20, 22, 5); put(21, 22, 34);
	rail_start(&r, &L, 11 * 24, 29 * 24, 2, false);
	int turns = 0, last = 0;
	float right = 0, low = 0;
	for (int i = 0; i < 3000; i++) {
		float ox = r.x;
		rail_step(&r, &L);
		assert(r.state == RAIL_ON);
		int way = r.x > ox + 0.1f ? 1 : r.x < ox - 0.1f ? -1 : 0;
		if (way && last && way != last) turns++;
		if (way) last = way;
		right = fmaxf(right, r.x);
		low = fmaxf(low, r.y);
	}
	assert(turns >= 3 && fabsf(right - 21 * 24) < 2 && fabsf(low - 30 * 24) < 2);

	// one that stays; an open end: it falls, and lands on the rail below
	rail_start(&r, &L, 11 * 24, 26 * 24, 2, true);
	r.stays = true;
	for (int i = 0; i < 200; i++) rail_step(&r, &L);
	assert(r.state == RAIL_STOPPED && r.y == 720);
	memset(coll, 0, sizeof coll);
	for (int i = 5; i < 9; i++) put(i, 5, 5);
	for (int i = 5; i < 25; i++) put(i, 20, 5);
	rail_start(&r, &L, 6 * 24, 6 * 24, 1.5f, false);
	bool fell = false;
	for (int i = 0; i < 400 && r.state != RAIL_NONE; i++) {
		rail_step(&r, &L);
		fell |= r.state == RAIL_FALL;
		if (fell && r.state == RAIL_ON) break;
	}
	assert(fell && r.state == RAIL_ON && r.y == 21 * 24 && r.dir == 1);

	// the big circle, all twelve pieces
	memset(coll, 0, sizeof coll);
	static const int ring[4][4] = { { 21, 22, 23, 24 }, { 25, 0, 0, 26 }, { 27, 0, 0, 28 }, { 29, 30, 31, 32 } };
	for (int j = 0; j < 4; j++) for (int i = 0; i < 4; i++) if (ring[j][i]) put(10 + i, 10 + j, ring[j][i]);
	rail_start(&r, &L, 12 * 24, 10 * 24, 1.5f, false);
	float round = 0;
	for (int i = 0; i < 1000; i++) {
		float ox = r.x, oy = r.y;
		rail_step(&r, &L);
		assert(r.state == RAIL_ON && fabsf(hypotf(r.x - 288, r.y - 288) - 48) < 0.05f);
		round += hypotf(r.x - ox, r.y - oy);
	}
	assert(round > 1490);
	printf("rails ok\n");
	return 0;
}
