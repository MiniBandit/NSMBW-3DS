// NSMBW-3DS - the pictures the top screen is drawn into.
// Seen flat, it is drawn at twice the size both ways and shrunk on its way to the
// screen, which smooths the edges of models. With the 3D slider up, or when the GPU
// can't keep up, it is drawn at the screen's own size. Either way everything is
// placed in screen pixels, 400 x 240.
#pragma once
#include <stdbool.h>
#include <citro2d.h>

bool screen_init(void);
C3D_RenderTarget *screen_right(void);          // NULL: no memory for a second eye
// Right after C3D_FrameBegin: the picture to draw the left eye (or the flat view) into.
C3D_RenderTarget *screen_left(bool stereo);
void screen_begin(C3D_RenderTarget *t);        // as C2D_SceneBegin, for the top screen
void screen_late(bool late);                   // each picture: did it miss its turn?
void screen_retry(void);                       // a new scene: it may be fast enough again
