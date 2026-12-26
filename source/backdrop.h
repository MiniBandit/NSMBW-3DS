// NSMBW-3DS - where the background models of a course go.
// The game lays each layer out as a grid of 720 x 768 unit tiles that is tied to
// the bottom (or top) of the zone. A model is made of up to six parts, ScrollA to
// ScrollF, and every part follows the camera at its own rate: from the layer's
// rate towards the other layer's. No drawing here, so it can be tested.
#pragma once
#include "level.h"

#define BD_GROUPS 6

typedef struct {
	float x[BD_GROUPS], y[BD_GROUPS];   // screen position of a model's origin in tile 0, row 0
	float scale;                        // pixels per model unit
	float step_x, step_y;               // to the next tile, and the next row (negative: upwards)
} Backdrop;

// layer: 0 bgA, 1 bgB. groups: the parts the layer's models have (bit 0: ScrollA).
// In game units: dx, from the zone's left edge to the middle of the screen; below,
// above: how far the screen's bottom and top edge are from the zone's.
void backdrop_place(const LvBg bg[2], int layer, unsigned groups, float dx, float below, float above, float high, Backdrop *out);

// Which of the layer's three models is in this row; -1: none.
int backdrop_model(const LvBg *bg, int row);
