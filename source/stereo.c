#include <math.h>
#include "stereo.h"
#include <citro2d.h>

static float g_slider, g_depth;
static float g_zoom = 1.0f;
int g_vw = 400, g_vh = 240;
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

// The screen lies on its side: its x is the scissor's y, and its top is at 240.
bool stereo_cut(int side, float at)
{
	int x0 = 0, x1 = 400, y0 = 0, y1 = 240;
	int px = (int)roundf(at * g_zoom + (side >= 2 ? stereo_shift() : 0.0f));
	if (side == 0) y1 = px < y1 ? px : y1;
	else if (side == 1) y0 = px > 0 ? px : 0;
	else if (side == 2) x1 = px < x1 ? px : x1;
	else x0 = px > 0 ? px : 0;
	if (x0 >= x1 || y0 >= y1)
		return false;
	C2D_Flush();
	C3D_SetScissor(GPU_SCISSOR_NORMAL, (u32)(240 - y1), (u32)x0, (u32)(240 - y0), (u32)x1);
	return true;
}

void stereo_uncut(void)
{
	C2D_Flush();
	C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
}
