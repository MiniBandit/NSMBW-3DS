// NSMBW-3DS - what a console the build wasn't made for gets to see (vault.h): the first
// course as usual, until Mario's head goes missing on the way to the fort.
#pragma once
#include <stdbool.h>
#include <citro2d.h>

// Works out this console's code and reads the build's lock. After romfsInit.
void lock_start(void);
bool lock_locked(void);
void lock_open(void);                          // the screen itself, from now on
bool lock_showing(void);
void lock_step(void);                          // once per frame
void lock_draw_top(C3D_RenderTarget *t);       // once per eye
void lock_draw_bottom(C3D_RenderTarget *t);
