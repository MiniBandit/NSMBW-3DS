// See demo.h.
#ifdef DEMO
#include <malloc.h>
#include <stdarg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro3d.h>
#include "demo.h"
#include "lockscreen.h"
#include "stereo.h"

#define DIR "sdmc:/3ds/nsmbw-3ds/demo/"

static FILE *g_script, *g_log;
static u32 g_keys, g_prev, g_keep;
static int g_left;               // frames of the current command still to run
static int g_film;             // film N: every Nth frame of both screens is kept, 0 stops
static char g_shot[40];
int demo_flag;
float demo_tilt;                 // degrees to the right
extern int demo_steps;
float demo_slider;               // stands in for the 3D slider
int demo_touch[2];               // where "tap x,y" touches the lower screen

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

// The deepest the stack has been: what demo_init painted and nobody has written over.
extern u32 __stacksize__;
static u8 *g_low, *g_deep;
static u64 g_t0;
static struct { float step, draw, gpu, cmd; int frames, slow; } g_worst;

static void __attribute__((noinline)) paint(void)
{
	u8 here;
	g_deep = &here - 256;
	g_low = &here - __stacksize__ + 2048;
	for (volatile u8 *p = g_low; p < g_deep; p++)
		*p = 0xA5;
}

static int stack_used(void)
{
	u8 *p = g_low;
	while (p < g_deep && *p == 0xA5)
		p++;
	return (int)(g_low + __stacksize__ - 2048 - p);
}

void demo_work(void)
{
	float t = (float)(svcGetSystemTick() - g_t0) / 268111.0f;
	g_worst.step = fmaxf(g_worst.step, t);
	g_worst.draw = fmaxf(g_worst.draw, C3D_GetProcessingTime());
	g_worst.gpu = fmaxf(g_worst.gpu, C3D_GetDrawingTime());
	g_worst.cmd = fmaxf(g_worst.cmd, C3D_GetCmdBufUsage());
	g_worst.slow += t + C3D_GetProcessingTime() > 16.0f;
	g_worst.frames++;
}

// For seeing what the game does when there is no memory (-Wl,--wrap in the Makefile).
static int g_fail, g_failed;
static u32 g_dice;
void *__real_malloc(size_t n);
void *__real_calloc(size_t n, size_t s);
void *__real_realloc(void *p, size_t n);
void *__real_linearAlloc(size_t n);
static bool fails(void)
{
	if (!g_fail)
		return false;
	g_dice = g_dice * 1103515245u + 12345u;
	bool no = (g_dice >> 16) % (u32)g_fail == 0;
	g_failed += no;
	return no;
}
void *__wrap_malloc(size_t n) { return fails() ? NULL : __real_malloc(n); }
void *__wrap_calloc(size_t n, size_t s) { return fails() ? NULL : __real_calloc(n, s); }
void *__wrap_realloc(void *p, size_t n) { return fails() ? NULL : __real_realloc(p, n); }
void *__wrap_linearAlloc(size_t n) { return fails() ? NULL : __real_linearAlloc(n); }

static void eat(int leave, bool linear)
{
	static void *held[2][4096];
	static int n[2];
	void **h = held[linear];
	while (n[linear])
		linear ? linearFree(h[--n[linear]]) : free(h[--n[linear]]);
	if (leave <= 0)
		return;
	void *keep = linear ? linearAlloc((size_t)leave << 10) : malloc((size_t)leave << 10);
	for (size_t size = 1 << 20; size >= 4096; size /= 2)
		while (n[linear] < 4096 && (h[n[linear]] = linear ? linearAlloc(size) : malloc(size)))
			n[linear]++;
	linear ? linearFree(keep) : free(keep);
}

static void probe(const char *name)
{
	struct mallinfo a = mallinfo();
	demo_log("probe %s step %.1f draw %.1f gpu %.1f slow %d/%d cmd %.0f%% stack %d heap %lu K of %lu linear free %lu K", name,
	         g_worst.step, g_worst.draw, g_worst.gpu, g_worst.slow, g_worst.frames, g_worst.cmd * 100, stack_used(),
	         (unsigned long)(a.uordblks >> 10), (unsigned long)(envGetHeapSize() >> 10), (unsigned long)(linearSpaceFree() >> 10));
	memset(&g_worst, 0, sizeof g_worst);
}

void demo_init(void)
{
	paint();
	g_script = fopen(DIR "script.txt", "r");
	g_log = fopen(DIR "log.txt", "w");
	gfxSetDoubleBuffering(GFX_BOTTOM, false);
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
		else if (!strcmp(cmd, "probe")) probe(a);
		else if (!strcmp(cmd, "fail")) demo_log("fail %s %d (%d so far)", a, num, g_failed), g_fail = atoi(a), g_dice = (u32)num;
		else if (!strcmp(cmd, "eat")) eat(atoi(a), false), demo_log("eat %s", a);
		else if (!strcmp(cmd, "eatl")) eat(atoi(a), true), demo_log("eatl %s", a);
		else if (!strcmp(cmd, "flag")) demo_flag = atoi(a);
		else if (!strcmp(cmd, "tilt")) demo_tilt = strtof(a, NULL);
		else if (!strcmp(cmd, "slider")) demo_slider = strtof(a, NULL);
		else if (!strcmp(cmd, "film")) g_film = atoi(a);
		else if (!strcmp(cmd, "steps")) demo_steps = atoi(a);
		else if (!strcmp(cmd, "keep")) g_keep = keys_of(a);
		else if (!strcmp(cmd, "tap") && sscanf(a, "%d,%d", &demo_touch[0], &demo_touch[1]) == 2) g_keys = KEY_TOUCH, g_left = 2;
		else if (!strcmp(cmd, "press")) g_keys = keys_of(a), g_left = 2;
		else if (!strcmp(cmd, "shot")) snprintf(g_shot, sizeof g_shot, "%s", a), g_left = 1;
		else {
			act = !strcmp(cmd, "course") ? DEMO_COURSE : !strcmp(cmd, "world") ? DEMO_WORLD :
			      !strcmp(cmd, "under") ? DEMO_UNDER : !strcmp(cmd, "match") ? DEMO_MATCH : !strcmp(cmd, "items") ? DEMO_ITEMS : !strcmp(cmd, "size") ? DEMO_SIZE : !strcmp(cmd, "time") ? DEMO_TIME : !strcmp(cmd, "warp") ? DEMO_WARP : !strcmp(cmd, "area") ? DEMO_AREA :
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
	g_keys |= g_keep;
	*down = g_keys & ~g_prev;
	*held = g_keys;
	g_prev = g_keys;
	g_t0 = svcGetSystemTick();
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

// Both screens as they are in memory, one after the other, every g_film-th frame.
static void film(void)
{
	static FILE *f;
	static int n;
	if (n++ % g_film)
		return;
	if (!f && !(f = fopen(DIR "film.raw", "wb")))
		return;
	C3D_FrameSync();
	for (int i = 0; i < 3; i++)
		gspWaitForVBlank();
	for (int s = 0; s < 2; s++) {
		u16 h, w;
		const u8 *fb = gfxGetFramebuffer(s ? GFX_BOTTOM : GFX_TOP, GFX_LEFT, &h, &w);
		GSPGPU_InvalidateDataCache(fb, (u32)w * h * 3);
		static u8 row[240 * 3];              // not straight from the picture: it may be in the GPU's own memory
		for (int x = 0; x < w; x++) {
			for (int i = 0; i < (int)sizeof row; i++)
				row[i] = fb[x * (int)sizeof row + i];
			fwrite(row, 1, sizeof row, f);
		}
	}
	fflush(f);
}

void demo_frame_end(void)
{
	if (g_film > 0)
		film();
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
	if (lock_showing() || g_shot[0] == 'b') {   // the bottom screen too, for the lock and shots named b...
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
