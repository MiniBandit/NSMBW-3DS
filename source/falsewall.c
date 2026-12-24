// NSMBW-3DS - false walls (falsewall.h). Sizes, speeds and what sets it off are the game's.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "falsewall.h"
#include "player.h"

#define U 1.5f                  // pixels per game unit

// What the courses' zones say about their front layer (a bit per zone). The level
// files don't hold it, and those who update don't build theirs again.
static const struct { char name[8]; u8 opens, behind; } ZONES[] = {
	{ "01-01-1", 0x1, 0x0 }, { "01-02-1", 0x1, 0x0 }, { "01-03-1", 0x1, 0x0 },
	{ "01-06-1", 0x1, 0x0 }, { "01-22-1", 0x1, 0x0 }, { "02-02-3", 0x3, 0x0 },
	{ "02-20-1", 0x1, 0x0 }, { "02-22-1", 0x1, 0x0 }, { "02-22-3", 0x1, 0x0 },
	{ "02-22-4", 0x4, 0x0 }, { "03-03-2", 0x1, 0x0 }, { "03-03-3", 0x1, 0x0 },
	{ "03-04-1", 0x1, 0x0 }, { "03-21-1", 0x7, 0x0 }, { "03-21-2", 0x1, 0x0 },
	{ "03-21-3", 0x1, 0x0 }, { "03-22-1", 0x1, 0x0 }, { "04-01-1", 0x1, 0x0 },
	{ "04-04-2", 0x1, 0x0 }, { "04-05-1", 0x0, 0x1 }, { "04-21-1", 0x1, 0x0 },
	{ "04-21-2", 0x1, 0x0 }, { "04-21-3", 0x1, 0x0 }, { "04-22-1", 0xE, 0x0 },
	{ "04-24-1", 0x1, 0x0 }, { "04-24-3", 0x3, 0x0 }, { "05-01-1", 0x3, 0x0 },
	{ "05-02-1", 0x1, 0x0 }, { "05-05-1", 0x1, 0x0 }, { "05-21-3", 0x1, 0x0 },
	{ "05-24-1", 0x1, 0x0 }, { "06-02-1", 0x1, 0x0 }, { "06-02-4", 0x1, 0x0 },
	{ "06-04-1", 0x1, 0x0 }, { "06-04-2", 0x1, 0x0 }, { "06-22-1", 0x1, 0x0 },
	{ "07-01-1", 0x3, 0x0 }, { "07-05-1", 0x1, 0x0 }, { "07-21-1", 0x1, 0x0 },
	{ "07-21-2", 0x1, 0x0 }, { "07-22-1", 0x0, 0x1 }, { "07-24-1", 0x1, 0x0 },
	{ "08-02-1", 0x2, 0x0 }, { "08-02-2", 0x1, 0x0 }, { "08-03-1", 0x1, 0x0 },
	{ "08-06-1", 0x0, 0x3 }, { "08-07-2", 0x1, 0x0 }, { "08-22-1", 0x1, 0x0 },
	{ "08-38-1", 0x0, 0xC }, { "09-02-1", 0x1, 0x0 }, { "09-06-1", 0x1, 0x0 },
};

// Pieces of front layer that are no wall, where the main layer has no such tile to
// tell it by: signs, bushes, posts (tiles: x, y, w, h).
static const struct { char name[8]; u16 x, y, w, h; } NOWALL[] = {
	{ "01-01-1", 340, 33, 1, 3 }, { "01-02-1", 52, 24, 1, 5 }, { "01-03-1", 327, 30, 1, 3 },
	{ "01-06-1", 235, 32, 1, 3 }, { "04-01-1", 317, 22, 1, 3 }, { "04-21-2", 21, 29, 7, 1 },
	{ "04-21-3", 28, 23, 1, 1 }, { "04-24-1", 196, 19, 6, 8 }, { "04-24-1", 177, 20, 1, 4 },
	{ "04-24-1", 182, 20, 1, 4 }, { "04-24-1", 45, 22, 1, 4 }, { "04-24-1", 50, 22, 1, 4 },
	{ "04-24-1", 112, 22, 1, 4 }, { "04-24-1", 117, 22, 1, 4 }, { "04-24-1", 130, 22, 1, 4 },
	{ "04-24-1", 132, 22, 4, 4 }, { "04-24-1", 215, 23, 1, 4 }, { "04-24-1", 220, 23, 1, 4 },
	{ "05-01-1", 397, 19, 1, 3 }, { "05-01-1", 115, 27, 4, 1 }, { "05-02-1", 76, 21, 1, 3 },
	{ "06-02-1", 61, 26, 1, 3 }, { "06-02-4", 264, 35, 1, 1 }, { "06-02-4", 267, 35, 1, 1 },
	{ "06-02-4", 197, 37, 1, 1 }, { "06-02-4", 200, 37, 1, 1 }, { "06-02-4", 264, 38, 1, 1 },
	{ "06-02-4", 267, 38, 1, 1 }, { "06-02-4", 197, 40, 1, 1 }, { "06-02-4", 200, 40, 1, 1 },
	{ "06-04-1", 488, 26, 1, 3 }, { "06-04-1", 457, 27, 1, 3 }, { "07-01-1", 104, 20, 1, 5 },
	{ "07-01-1", 106, 20, 1, 5 }, { "07-01-1", 114, 22, 1, 5 }, { "07-01-1", 116, 22, 1, 5 },
	{ "07-01-1", 126, 24, 1, 6 }, { "07-01-1", 128, 24, 1, 6 }, { "07-01-1", 43, 26, 1, 4 },
	{ "07-01-1", 48, 26, 1, 4 }, { "07-05-1", 322, 38, 1, 2 }, { "07-21-1", 49, 103, 1, 1 },
	{ "07-21-2", 32, 30, 1, 1 }, { "09-02-1", 309, 32, 1, 3 }, { "09-02-1", 327, 32, 1, 3 },
	{ "09-06-1", 123, 42, 1, 3 },
};

static u16 *g_kind;             // per tile: the collision it has in the main layer, 0xFFFF unknown
static int g_nkind;
static int g_zones = -1;        // the area's entry in ZONES
static float g_x, g_y, g_size;  // middle and width of the hole

void falsewall_enter(const Level *lv)
{
	free(g_kind);
	g_kind = NULL;
	g_nkind = 0;
	g_zones = -1;
	g_size = 0;
	if (!lv)
		return;
	for (int i = 0; i < (int)(sizeof ZONES / sizeof *ZONES); i++)
		if (!strcmp(ZONES[i].name, lv->name))
			g_zones = i;
	if (g_zones < 0 || !ZONES[g_zones].opens || lv->ntiles <= 0 ||
	    !(g_kind = malloc((size_t)lv->ntiles * sizeof *g_kind)))
		return;
	g_nkind = lv->ntiles;
	memset(g_kind, 0xFF, (size_t)g_nkind * sizeof *g_kind);
	for (int i = 0; i < lv->w * lv->h; i++) {
		int t = lv->map_src[i];
		if (t >= g_nkind)
			continue;
		int was = g_kind[t] & 15, now = lv->coll_src[i] & 15;
		if (g_kind[t] == 0xFFFF || ((was == C_EMPTY || was == C_COIN) && now != C_EMPTY))
			g_kind[t] = lv->coll_src[i];
	}
}

int falsewall_kind(const Level *lv, int zone)
{
	if (!lv || g_zones < 0 || zone < 0 || zone > 7)
		return FW_HIDES;
	return ZONES[g_zones].opens >> zone & 1 ? FW_OPENS : ZONES[g_zones].behind >> zone & 1 ? FW_BEHIND : FW_HIDES;
}

bool falsewall_at(const Level *lv, float x, float y)
{
	int tx = (int)floorf(x / LV_TILE), ty = (int)floorf(y / LV_TILE);
	if (tx < 0 || tx >= lv->w || ty < 0 || ty >= lv->h)
		return false;
	int t = lv->map_l0[ty * lv->w + tx];
	if (t == LV_EMPTY)
		return false;
	int c = t < g_nkind ? g_kind[t] : 0xFFFF;
	if (c == 0xFFFF) {
		for (int i = 0; i < (int)(sizeof NOWALL / sizeof *NOWALL); i++)
			if (tx >= NOWALL[i].x && tx < NOWALL[i].x + NOWALL[i].w && ty >= NOWALL[i].y &&
			    ty < NOWALL[i].y + NOWALL[i].h && !strcmp(NOWALL[i].name, lv->name))
				return false;
		return true;
	}
	switch (c & 15) {
	case C_SOLID: case C_QBLOCK: case C_BRICK: case C_HARD:
		return true;
	case C_SLOPE:
		if ((c >> 8) >= lv->nheights)
			return false;
		return y - (float)(ty * LV_TILE) >= (float)lv->heights[(c >> 8) * LV_TILE + ((int)floorf(x) - tx * LV_TILE)];
	}
	return false;
}

void falsewall_update(const Level *lv, int zone, float x, float y, float height, bool mini, bool small)
{
	float target = 0;
	g_x = x;
	g_y = y - fminf(height, 31 * U) / 2;
	if (falsewall_kind(lv, zone) == FW_OPENS) {
		float side = (mini ? 1 : 6) * U, down = (mini ? 3 : small ? 7 : 15) * U;
		if (falsewall_at(lv, g_x, g_y) || falsewall_at(lv, g_x + side, g_y) ||
		    falsewall_at(lv, g_x - side, g_y) || falsewall_at(lv, g_x, g_y + down))
			target = 150 * U;
	}
	float d = target - g_size, step = fabsf(d) * 0.15f;
	step = fminf(fmaxf(step, 1 * U), 20 * U);
	g_size = fabsf(d) <= step ? target : g_size + (d > 0 ? step : -step);
}

bool falsewall_hole(float *x, float *y, float *r)
{
	*x = g_x;
	*y = g_y;
	*r = g_size / 2;
	return g_size > 0;
}

// The game's mask is a white disc of 128 pixels: nothing for the outer 2.5, all from 12.5 in.
float falsewall_alpha(float dist, float r)
{
	if (dist >= r)
		return 1;
	float t = ((1 - dist / r) * 64 - 2.5f) / 10;
	t = t < 0 ? 0 : t > 1 ? 1 : t;
	return 1 - t * t * (3 - 2 * t);
}
