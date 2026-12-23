// NSMBW-3DS - character sprites rendered from the game's own models
// (tools/mksprites.py). Each cell is SPR_CELL square, feet at the bottom
// centre, facing right.
#pragma once

#include <stdbool.h>
#include <citro2d.h>
#include "spr_meta.h"

C2D_SpriteSheet sheet_open(const char *path);      // a sheet the build made (gamefiles.h)
bool spr_init(void);
void spr_exit(void);
// Draw cell so its feet land at (x, y) screen pixels.
void spr_draw(int cell, float x, float y, bool flip);
// As spr_draw, blended towards color by blend (0..1).
void spr_draw_tint(int cell, float x, float y, bool flip, u32 color, float blend);
// Draw cell centred on (cx, cy), turned by angle (radians, clockwise).
void spr_draw_rot(int cell, float cx, float cy, float angle);
