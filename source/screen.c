#include "screen.h"

#define OUT (GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8))
#define TOO_SLOW 13.0f       // ms of a 16.7 ms frame; bringing it to the screen comes on top
#define SLOW_FRAMES 8

static C3D_RenderTarget *g_smooth, *g_plain, *g_right, *g_shown;
static int g_slow, g_giveups;
static bool g_off, g_late;

bool screen_init(void)
{
	// 24-bit depth for the world map
	g_plain = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	g_right = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	g_smooth = C3D_RenderTargetCreate(480, 800, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
	if (g_right)
		C3D_RenderTargetSetOutput(g_right, GFX_TOP, GFX_RIGHT, OUT);
	if (!g_plain)
		return false;
	C3D_RenderTargetSetOutput(g_plain, GFX_TOP, GFX_LEFT, OUT);
	g_shown = g_plain;
	return true;
}

C3D_RenderTarget *screen_right(void) { return g_right; }

C3D_RenderTarget *screen_left(bool stereo)
{
	if (g_shown == g_smooth && g_smooth) {
		g_slow = g_late || C3D_GetDrawingTime() > TOO_SLOW ? g_slow + 1 : g_slow > 0 ? g_slow - 1 : 0;
		if (g_slow >= SLOW_FRAMES) {
			g_off = true;
			g_giveups++;
			g_slow = 0;
		}
	}
	C3D_RenderTarget *t = g_smooth && !stereo && !g_off ? g_smooth : g_plain;
	if (t != g_shown) {
		C3D_RenderTargetSetOutput(t, GFX_TOP, GFX_LEFT,
		                          t == g_smooth ? OUT | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_XY) : OUT);
		g_shown = t;
	}
	return t;
}

void screen_begin(C3D_RenderTarget *t)
{
	C2D_Flush();
	C3D_FrameDrawOn(t);
	C2D_SceneSize(240, 400, true);
}

void screen_late(bool late) { g_late = late; }

void screen_retry(void)
{
	if (g_giveups < 2)
		g_off = false;
}
