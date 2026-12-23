// The smoke, fireworks and streamers of the story scenes, as tools/mkfx.py wrote them.
#pragma once
#include <stdbool.h>

bool filmfx_open(void);
void filmfx_close(void);
// Start a new picture; then every effect that is playing, `age` frames old, at its place
// (scale: 1 is as made); then draw them, once for each eye.
void filmfx_begin(void);
void filmfx_add(int effect, float age, float x, float y, float z, float scale);
void filmfx_draw(void);
