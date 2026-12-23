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
static inline float view_w(void) { return 400.0f / stereo_zoomed(); }   // how much is seen, in pixels of the course
static inline float view_h(void) { return 240.0f / stereo_zoomed(); }
float stereo_side(void);             // -slider (left eye), +slider (right eye), 0 when off
