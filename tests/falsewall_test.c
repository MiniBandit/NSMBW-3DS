// The hole in a false wall: where it opens, how wide, how fast (source/falsewall.c).
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "falsewall.h"
#include "player.h"

#define W 60
#define H 32
enum { WALL, BUSH, UNKNOWN, SLOPE, COIN, TILES };

static u16 front[W * H], mainl[W * H], coll[W * H];
static u8 heights[LV_TILE];
static Level lv = { .w = W, .h = H, .ntiles = TILES, .map_src = mainl, .map_l0 = front, .coll_src = coll,
                    .heights = heights, .nheights = 1 };

static void put(int x, int y, int t) { front[y * W + x] = (u16)t; }
static void step(int n, float x, float y)
{
	while (n--)
		falsewall_update(&lv, 0, x, y, 40, false, false);
}

int main(void)
{
	memset(front, 0xFF, sizeof front);
	memset(mainl, 0xFF, sizeof mainl);
	mainl[0] = WALL; coll[0] = C_SOLID;
	mainl[1] = BUSH; coll[1] = C_EMPTY;
	mainl[2] = SLOPE; coll[2] = C_SLOPE;
	mainl[3] = COIN; coll[3] = C_COIN;
	for (int i = 0; i < LV_TILE; i++)
		heights[i] = (u8)(LV_TILE - 1 - i);
	for (int y = 4; y < 12; y++)
		for (int x = 10; x < 20; x++)
			put(x, y, WALL);
	put(30, 10, BUSH); put(31, 10, SLOPE); put(32, 10, COIN); put(33, 10, UNKNOWN); put(52, 26, UNKNOWN);

	float x, y, r;
	strcpy(lv.name, "01-02-1");
	falsewall_enter(&lv);
	assert(falsewall_kind(&lv, 0) == FW_OPENS && falsewall_kind(&lv, -1) == FW_HIDES && falsewall_kind(&lv, 9) == FW_HIDES);
	assert(falsewall_at(&lv, 11 * 24, 5 * 24) && !falsewall_at(&lv, 9 * 24, 5 * 24));
	assert(!falsewall_at(&lv, 30 * 24 + 5, 10 * 24 + 20) && !falsewall_at(&lv, 32 * 24 + 5, 10 * 24 + 20));
	assert(falsewall_at(&lv, 33 * 24 + 5, 10 * 24 + 5));             // no such tile in the main layer: wall
	assert(!falsewall_at(&lv, 52 * 24 + 5, 26 * 24 + 5));            // but for the ones the table names
	assert(falsewall_at(&lv, 31 * 24 + 22, 10 * 24 + 5) && !falsewall_at(&lv, 31 * 24 + 2, 10 * 24 + 5));
	assert(!falsewall_at(&lv, -5, -5) && !falsewall_at(&lv, 1e5f, 1e5f));

	step(5, 100, 200);
	assert(!falsewall_hole(&x, &y, &r));
	step(1, 15 * 24, 200);
	assert(falsewall_hole(&x, &y, &r) && r > 5 && r < 20);           // opens by 20 units a frame at most
	step(60, 15 * 24, 200);
	assert(falsewall_hole(&x, &y, &r) && fabsf(r - 112.5f) < 0.01f && x == 15 * 24 && y == 180);
	assert(falsewall_alpha(0, r) == 0 && falsewall_alpha(r, r) == 1 && falsewall_alpha(r * 0.9f, r) > 0 && falsewall_alpha(r * 0.9f, r) < 1);
	step(60, 100, 200);
	assert(!falsewall_hole(&x, &y, &r));                             // and shuts behind him
	step(3, 15 * 24, 200);
	falsewall_enter(&lv);
	assert(!falsewall_hole(&x, &y, &r));

	strcpy(lv.name, "01-02-2");       // a course whose walls stay shut
	falsewall_enter(&lv);
	step(9, 15 * 24, 200);
	assert(falsewall_kind(&lv, 0) == FW_HIDES && !falsewall_hole(&x, &y, &r));
	strcpy(lv.name, "08-38-1");
	falsewall_enter(&lv);
	assert(falsewall_kind(&lv, 2) == FW_BEHIND && falsewall_kind(&lv, 0) == FW_HIDES);
	falsewall_enter(NULL);
	assert(falsewall_kind(NULL, 0) == FW_HIDES);
	printf("falsewall: ok\n");
	return 0;
}
