// See demo.h.
#ifdef DEMO
#include <malloc.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro3d.h>
#include "demo.h"
#include "lockscreen.h"
#include "stereo.h"

#define DIR "sdmc:/3ds/nsmbw-3ds/demo/"

static FILE *g_script, *g_log;
static u32 g_keys, g_prev;
static int g_left;               // frames of the current command still to run
static char g_shot[40];
int demo_flag;
float demo_tilt;                 // degrees to the right
extern int demo_steps;
float demo_slider;               // stands in for the 3D slider

void demo_log(const char *fmt, ...)
{
	if (!g_log)
		return;
	va_list v;
	va_start(v, fmt);
	vfprintf(g_log, fmt, v);
	va_end(v);
	fputc('\n', g_log);
	fflush(g_log);
}

void demo_mem(const char *when)
{
	struct mallinfo a = mallinfo();
	demo_log("mem %s: used %lu K, most %lu K of %lu K, linear free %lu K", when, (unsigned long)(a.uordblks >> 10),
	         (unsigned long)(a.arena >> 10), (unsigned long)(envGetHeapSize() >> 10), (unsigned long)(linearSpaceFree() >> 10));
}

void demo_init(void)
{
	g_script = fopen(DIR "script.txt", "r");
	g_log = fopen(DIR "log.txt", "w");
	gfxSetDoubleBuffering(GFX_TOP, false);   // so the shown frame is the one we read
	demo_log("start");
}

static u32 keys_of(char *s)
{
	static const struct { const char *n; u32 k; } K[] = {
		{ "a", KEY_A }, { "b", KEY_B }, { "x", KEY_X }, { "y", KEY_Y }, { "l", KEY_L }, { "r", KEY_R },
		{ "start", KEY_START }, { "select", KEY_SELECT }, { "left", KEY_DLEFT }, { "right", KEY_DRIGHT },
		{ "up", KEY_DUP }, { "down", KEY_DDOWN },
	};
	u32 k = 0;
	for (char *t = strtok(s, "+"); t; t = strtok(NULL, "+"))
		for (unsigned i = 0; i < sizeof K / sizeof *K; i++)
			if (!strcmp(K[i].n, t))
				k |= K[i].k;
	return k;
}

DemoAct demo_step(u32 *down, u32 *held, char *arg, int n)
{
	DemoAct act = DEMO_NONE;
	while (g_script && g_left <= 0) {
		char line[80], cmd[16] = "", a[40] = "";
		int num = 1;
		g_keys = 0;
		if (!fgets(line, sizeof line, g_script)) {
			fclose(g_script);
			g_script = NULL;
			break;
		}
		sscanf(line, "%15s %39s %d", cmd, a, &num);
		if (!strcmp(cmd, "wait")) g_left = atoi(a);
		else if (!strcmp(cmd, "hold")) g_keys = keys_of(a), g_left = num;
		else if (!strcmp(cmd, "flag")) demo_flag = atoi(a);
		else if (!strcmp(cmd, "tilt")) demo_tilt = strtof(a, NULL);
		else if (!strcmp(cmd, "slider")) demo_slider = strtof(a, NULL);
		else if (!strcmp(cmd, "steps")) demo_steps = atoi(a);
		else if (!strcmp(cmd, "press")) g_keys = keys_of(a), g_left = 2;
		else if (!strcmp(cmd, "shot")) snprintf(g_shot, sizeof g_shot, "%s", a), g_left = 1;
		else {
			act = !strcmp(cmd, "course") ? DEMO_COURSE : !strcmp(cmd, "world") ? DEMO_WORLD :
			      !strcmp(cmd, "warp") ? DEMO_WARP : !strcmp(cmd, "area") ? DEMO_AREA :
			      !strcmp(cmd, "arrive") ? DEMO_ARRIVE : !strcmp(cmd, "state") ? DEMO_STATE : !strcmp(cmd, "clear") ? DEMO_CLEAR : !strcmp(cmd, "shell") ? DEMO_SHELL :
			      !strcmp(cmd, "movie") ? DEMO_MOVIE : !strcmp(cmd, "staff") ? DEMO_STAFF : !strcmp(cmd, "roof") ? DEMO_ROOF : !strcmp(cmd, "seek") ? DEMO_SEEK : !strcmp(cmd, "quit") ? DEMO_QUIT : DEMO_NONE;
			if (act == DEMO_NONE)
				continue;
			demo_log("%s %s", cmd, a);
			snprintf(arg, (size_t)n, "%s", a);
			g_left = 1;
		}
		g_prev = 0;
	}
	g_left--;
	*down = g_keys & ~g_prev;
	*held = g_keys;
	g_prev = g_keys;
	return act;
}

u64 demo_prof_t[DEMO_PROFS];
const char *demo_prof_n[DEMO_PROFS];
void demo_prof_log(const char *when)
{
	char line[300];
	int n = snprintf(line, sizeof line, "time %s:", when);
	for (int i = 0; i < DEMO_PROFS; i++) {
		if (demo_prof_t[i] && n < (int)sizeof line - 40)
			n += snprintf(line + n, sizeof line - (size_t)n, " %s %d", demo_prof_n[i], (int)(demo_prof_t[i] / 268111));
		demo_prof_t[i] = 0;
	}
	demo_log("%s", line);
}

void demo_frame_end(void)
{
	if (!g_shot[0])
		return;
	C3D_FrameSync();
	for (int i = 0; i < 3; i++)
		gspWaitForVBlank();
	for (int eye = 0; eye < (stereo_on() ? 2 : 1); eye++) {
	u16 h, w;                      // the screen is mounted sideways: 240 x 400
	const u8 *fb = gfxGetFramebuffer(GFX_TOP, eye ? GFX_RIGHT : GFX_LEFT, &h, &w);
	GSPGPU_InvalidateDataCache(fb, (u32)w * h * 3);
	char path[96];
	snprintf(path, sizeof path, DIR "%s%s.ppm", g_shot, eye ? "_r" : "");
	FILE *f = fopen(path, "wb");
	u8 *out = malloc((size_t)w * h * 3);
	if (f && out) {
		for (int y = 0; y < h; y++)
			for (int x = 0; x < w; x++) {
				const u8 *p = &fb[(x * h + (h - 1 - y)) * 3];
				u8 *q = &out[(y * w + x) * 3];
				q[0] = p[2]; q[1] = p[1]; q[2] = p[0];
			}
		fprintf(f, "P6 %d %d 255\n", w, h);
		fwrite(out, 1, (size_t)w * h * 3, f);
	}
	if (f)
		fclose(f);
	free(out);
	}
	if (lock_showing()) {              // this one says something on the bottom screen too
		u16 h, w;
		const u8 *fb = gfxGetFramebuffer(GFX_BOTTOM, GFX_LEFT, &h, &w);
		char path[96];
		GSPGPU_InvalidateDataCache(fb, (u32)w * h * 3);
		snprintf(path, sizeof path, DIR "%s_bottom.ppm", g_shot);
		FILE *f = fopen(path, "wb");
		if (f) {
			fprintf(f, "P6 %d %d 255\n", w, h);
			for (int i = 0; i < w * h; i++) {
				const u8 *p = &fb[((i % w) * h + (h - 1 - i / w)) * 3];
				fputc(p[2], f), fputc(p[1], f), fputc(p[0], f);
			}
			fclose(f);
		}
	}
	demo_log("shot %s cpu %.1f ms gpu %.1f ms linear free %lu K", g_shot, C3D_GetProcessingTime(),
	         C3D_GetDrawingTime(), (unsigned long)(linearSpaceFree() >> 10));
	demo_mem(g_shot);
	g_shot[0] = 0;
}
#endif
