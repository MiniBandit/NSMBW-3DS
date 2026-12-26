// Background layers: tied to the zone, each part at its own rate, rows of models.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../source/backdrop.h"

static bool near(float a, float b) { return fabsf(a - b) < 0.01f; }

int main(void)
{
	LvBg bg[2] = { { { 0xA, 0x102, 0xA }, 250, 750, 0, 0, 1000 }, { { 0xA, 0x102, 0xA }, 125, 500, 0, 0, 1000 } };
	Backdrop b;
	// at the bottom of the zone: 128 units up, whatever the rates
	backdrop_place(bg, 0, 7, 0, 0, 100, 160, &b);
	assert(near(b.scale, 1.5f) && near(b.x[0], 200) && near(b.y[0], 240 - 192) && near(b.y[2], b.y[0]));
	assert(near(b.step_x, 1080) && near(b.step_y, -1152));
	// the parts go from the layer's own rate towards the other's
	backdrop_place(bg, 0, 7, 100, 0, 0, 160, &b);
	assert(near(b.x[0], 200 - 37.5f) && near(b.x[1], 200 - 1.5f * 100 * (0.25f - 0.125f / 3)) && b.x[2] > b.x[1]);
	backdrop_place(bg, 1, 1, 100, 40, 0, 160, &b);
	assert(near(b.x[0], 200 - 18.75f) && near(b.y[0], 48 + 1.5f * 0.5f * 40));
	// offsets, and a layer that follows half of a zoom
	bg[1].xoff = 10; bg[1].yoff = 32; bg[1].zoom = 500;
	backdrop_place(bg, 1, 1, 0, 0, 0, 160, &b);
	assert(near(b.scale, 1.5f * (1 + 160.0f / 224) / 2) && near(b.x[0], 200 + b.scale * 10) && near(b.y[0], 240 - b.scale * 160));
	// one row only, repeated, a different bottom row, a different top row
	assert(backdrop_model(&bg[0], 0) == 1 && backdrop_model(&bg[0], 1) == -1 && backdrop_model(&bg[0], -1) == -1);
	LvBg all = { { 0x202, 0x202, 0x202 }, 0, 0, 0, 0, 1000 };
	assert(backdrop_model(&all, 0) == 1 && backdrop_model(&all, 5) == 1 && backdrop_model(&all, -1) == 1);
	LvBg low = { { 0xF01, 0xF01, 0xF02 }, 0, 0, 0, 0, 1000 };
	assert(backdrop_model(&low, 0) == 2 && backdrop_model(&low, 1) == 1);
	LvBg high[2] = { { { 0x3102, 0xA, 0xA }, 875, 1000, 0, 0, 1000 }, { { 0xA, 0xA, 0xA }, 0, 0, 0, 0, 1000 } };
	assert(backdrop_model(high, 0) == 0 && backdrop_model(high, 1) == -1);
	backdrop_place(high, 0, 1, 0, 50, 0, 160, &b);
	assert(near(b.y[0], 192) && b.step_y > 0);
	puts("backdrop ok");
	return 0;
}
