#include <math.h>
#include "stereo.h"
#include <citro2d.h>

static float g_slider, g_depth;
static float g_zoom = 1.0f;
static bool g_right;

void stereo_frame(float slider)
{
	g_slider = slider < 0.02f ? 0.0f : slider > 1.0f ? 1.0f : slider;
	g_right = false;
	g_depth = 0;
}

bool stereo_on(void) { return g_slider > 0.0f; }
void stereo_eye(bool right) { g_right = right; }
bool stereo_second(void) { return g_right; }
float stereo_side(void) { return g_right ? g_slider : -g_slider; }
// whole pixels, or lines show between the tiles
float stereo_shift(void)
{
	return roundf(stereo_side() * g_depth);
}

void stereo_zoom(float k) { g_zoom = k; }
float stereo_zoomed(void) { return g_zoom; }

void stereo_depth(float px)
{
	g_depth = px;
	C2D_ViewReset();
	if (stereo_shift() != 0.0f)
		C2D_ViewTranslate(stereo_shift(), 0.0f);
	if (g_zoom != 1.0f)
		C2D_ViewScale(g_zoom, g_zoom);
}
