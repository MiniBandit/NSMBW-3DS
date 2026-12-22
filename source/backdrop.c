#include <math.h>
#include "backdrop.h"

#define UNIT 1.5f                 // pixels per game unit
#define TILE_W 720.0f
#define TILE_H 768.0f
#define EMPTY 0x000A              // the empty model

static bool some(u16 id) { return id != 0 && id != EMPTY && id != 0xFFFF; }

// The rows are tied to the top of the zone if only the first model differs.
static bool from_top(const LvBg *bg)
{
	return bg->id[1] && ((bg->id[1] == bg->id[2] && bg->id[0] && bg->id[0] != bg->id[1]) ||
	                     (!bg->id[2] && bg->id[0] && bg->id[0] != bg->id[1]));
}

int backdrop_model(const LvBg *bg, int row)
{
	const u16 id[3] = { bg->id[0], bg->id[1], bg->id[2] };
	int i;
	if (id[0] == id[1] && id[1] == id[2])
		i = 1;
	else if (from_top(bg))
		i = row <= 0 ? 0 : 1;
	else if (id[0] == id[2])          // every other row
		i = row & 1 ? 0 : 1;
	else
		i = row <= 0 ? 2 : 1;
	return some(id[i]) ? i : -1;
}

void backdrop_place(const LvBg bg[2], int layer, unsigned groups, float dx, float below, float above, Backdrop *out)
{
	const LvBg *me = &bg[layer], *other = &bg[!layer];
	float rx = me->xrate / 1000.0f, ry = me->yrate / 1000.0f, step_x = 0, step_y = 0;
	int n = 0;
	for (int g = 0; g < BD_GROUPS; g++)
		n += (int)(groups >> g & 1);
	if (n && other->id[1] != 0xFFFF && other->id[1]) {
		step_x = fabsf(rx - other->xrate / 1000.0f) / (float)n;
		step_y = fabsf(ry - other->yrate / 1000.0f) / (float)n;
		if (rx - step_x * (float)n <= 0 || ry - step_y * (float)n <= 0) {
			step_x = 0.5f * rx / (float)n;
			step_y = 0.5f * ry / (float)n;
		}
	}
	// The layers only follow part of a zoom. This screen shows 160 of the 224 units
	// the game does, which to the game is a camera that is zoomed in.
	const float view = 160.0f / 224.0f;
	float s = view + (1.0f - view) * me->zoom / 1000.0f;
	out->scale = UNIT * s;
	out->step_x = TILE_W * out->scale;
	bool top = from_top(me);
	out->step_y = (top ? TILE_H : -TILE_H) * out->scale;
	int k = 0;
	for (int g = 0; g < BD_GROUPS; g++) {
		bool has = groups >> g & 1;
		float x = has ? rx - step_x * (float)k : 0, y = has ? ry - step_y * (float)k : 0;
		k += has;
		out->x[g] = 200.0f + out->scale * (me->xoff - x * dx);
		out->y[g] = top ? out->scale * (128.0f - me->yoff - y * above)
		                : 240.0f - out->scale * (128.0f + me->yoff - y * below);
	}
}
