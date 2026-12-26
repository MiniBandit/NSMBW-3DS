#pragma once
#include <stdbool.h>
// Stereoscopic 3D. The top screen is drawn once per eye, following the slider.
// In a side view each layer is moved sideways by its depth; the world map uses a
// camera per eye (r3d_begin_world).

void stereo_frame(float slider);     // at the start of a frame, 0 (off) to 1
bool stereo_on(void);                // draw the right eye too?
void stereo_eye(bool right);         // the eye drawn from here on
bool stereo_second(void);            // drawing the right eye: nothing may move on
void stereo_depth(float px);         // depth of what follows: 0 = the screen, more = behind it
float stereo_shift(void);            // that depth in pixels sideways, for this eye
void stereo_zoom(float k);            // the side view, drawn at k times its size from the next stereo_depth on
float stereo_zoomed(void);
// Only what is on one side of a line is drawn from here on: above (0), below (1), left of (2)
// or right of (3) `at`, in the side view's pixels. False: nothing of it is on the screen.
bool stereo_cut(int side, float at);
void stereo_uncut(void);
extern int g_vw, g_vh;                // how much is seen, in pixels of the course; main.c sets it
static inline float view_w(void) { return (float)g_vw; }
static inline float view_h(void) { return (float)g_vh; }
float stereo_side(void);             // -slider (left eye), +slider (right eye), 0 when off
