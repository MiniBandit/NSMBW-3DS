// See lockscreen.h. The face is Mario's own head from the disc's files, drawn by us.
#include "lockscreen.h"
#include <3ds.h>
#include <ctype.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "demo.h"
#include "gamefiles.h"
#include "r3d.h"
#include "screen.h"
#include "stereo.h"

static bool g_on;
static int g_t;
static R3DModel *g_face, *g_body;             // the body is there for the place of the head, and not drawn
static C2D_TextBuf g_text;

// ------------------------------------------------------------ which console this is

static bool folder_name(const char *s)          // 32 hex digits
{
	int n = 0;
	while (isxdigit((unsigned char)s[n]))
		n++;
	return n == 32 && (s[32] == 0 || s[32] == '/');
}

// The name of this console's own folder in "Nintendo 3DS". The system says which it is;
// where it doesn't, it is taken from the card if there is only one.
static bool console_folder(char out[33])
{
	u16 raw[256] = { 0 };
	char path[256] = "";
	Result r = FSUSER_GetSdmcCtrRootPath((u8 *)raw, sizeof raw);
	for (int i = 0; i < 255 && raw[i]; i++) {
		path[i] = raw[i] < 128 ? (char)raw[i] : '?';
		path[i + 1] = 0;
	}
	char *p = strstr(path, "Nintendo 3DS/");
	demo_log("console folder: result %08lX, %s", r, p ? "named by the system" : "not named");
	if (R_SUCCEEDED(r) && p && folder_name(p + 13)) {
		snprintf(out, 33, "%.32s", p + 13);
		return true;
	}
	int found = 0;
	DIR *d = opendir("sdmc:/Nintendo 3DS");
	struct dirent *e;
	while (d && (e = readdir(d)))
		if (folder_name(e->d_name) && ++found == 1)
			snprintf(out, 33, "%.32s", e->d_name);
	if (d)
		closedir(d);
	return found == 1;
}

void lock_start(void)
{
	char id[33] = "", code[VAULT_CODE] = "";
	if (console_folder(id))
		vault_code_of(id, code);
	// a full build goes by its own lock, whatever an older one left on the card; a quick
	// update has none and goes by the card's
	FILE *update = fopen("romfs:/update.txt", "r");
	const char *const place = update ? DATA_DIR "/lock.bin" : "romfs:/lock.bin";
	if (update)
		fclose(update);
	vault_unlock(&place, 1, code);
	vault_expect(update ? DATA_DIR "/lv/01-02-1.lvl" : "romfs:/lv/01-02-1.lvl");
	demo_log("lock: %s, code %s", vault_state() == VAULT_NONE ? "none" : vault_state() == VAULT_OPEN ? "open" : "locked", code);
}

bool lock_locked(void) { return vault_state() == VAULT_LOCKED; }
bool lock_showing(void) { return g_on; }
void lock_step(void) { g_t++; }

// ------------------------------------------------------------ the screen

void lock_open(void)
{
	g_on = true;
	g_t = 0;
	if (!g_text)
		g_text = C2D_TextBufNew(1024);
	if (!g_face)
		g_face = r3d_load("Mario", "model.brres", "MH_model");
	if (!g_body)
		g_body = r3d_load("Mario", "model.brres", "MB_model");
	for (int i = 0; i < r3d_material_count(g_body); i++)
		r3d_hide_material(g_body, i, true);
	r3d_hide_named(g_face, "mat_player_hair", true);
	r3d_black(g_face, "mat_player_eye");
}

static void line(const char *s, float x, float y, float size, u32 col, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, g_text, s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, size, size, col);
}

void lock_draw_top(C3D_RenderTarget *top)
{
	C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
	screen_begin(top);
	r3d_state_2d();
	C2D_TextBufClear(g_text);
	float in = fminf((float)g_t / 90.0f, 1.0f);              // comes up out of the dark
	stereo_depth(10.0f);
	for (int r = 0; r < 8; r++)
		for (int c = 0; c < 4; c++)
			line("piracy is a crime", (float)(c * 150 - 90 + (r & 1) * 75), (float)(r * 31 + 2), 0.55f,
			     C2D_Color32(110, 8, 10, (u8)(in * (float)(90 + 35 * ((r * 5 + c * 3) % 4)))), 0);
	for (int i = 12; i > 0; i--)
		C2D_DrawCircleSolid(200, 122, 0, 62.0f + (float)i * 7.0f, C2D_Color32(120, 0, 0, (u8)(in * 13)));
	float neck[3];
	if (g_face && r3d_bone_pos(g_body, "face_1", neck)) {
		float lo[2], hi[2];
		r3d_bounds(g_face, lo, hi);                         // its own up is -y
		float scale = 196.0f / (hi[1] - lo[1]);
		int beat = g_t % 210;                               // still, but for a jolt now and then
		float jolt = g_t > 120 && beat < 5 ? (float)(beat % 2 ? 5 : -4) : 0;
		R3DPlace p = { .x = 200.0f + jolt, .y = 122.0f + (neck[1] - (lo[1] + hi[1]) / 2) * scale,
		               .scale = scale, .yaw = 7.0f * sinf((float)g_t * 0.011f), .tint = { in, in * 0.86f, in * 0.84f, 1 }, .lit = true };
		stereo_depth(-3.0f);
		r3d_begin(400, 240);
		r3d_draw_attached(g_body, g_face, "face_1", NULL, 0, &p);
		r3d_end();
		r3d_state_2d();
	}
	stereo_depth(0);
}

void lock_draw_bottom(C3D_RenderTarget *bot)
{
	const u32 red = C2D_Color32(225, 30, 24, 255), white = C2D_Color32(228, 220, 212, 255), grey = C2D_Color32(150, 140, 136, 255);
	C2D_TargetClear(bot, C2D_Color32(0, 0, 0, 255));
	C2D_SceneBegin(bot);
	line("THIS COPY IS LOCKED", 160, 8, 0.8f, red, C2D_AlignCenter);
	C2D_DrawRectSolid(30, 36, 0, 260, 1, C2D_Color32(110, 10, 10, 255));
	line("The game is scrambled and\ncannot be run on this 3DS.", 160, 44, 0.55f, white, C2D_AlignCenter);
	line("I will not be responsible for piracy.", 160, 86, 0.55f, white, C2D_AlignCenter);
	line("The builder is free online:", 160, 112, 0.55f, white, C2D_AlignCenter);
	line("github.com/MiniBandit/NSMBW-3DS", 160, 130, 0.55f, C2D_Color32(255, 196, 70, 255), C2D_AlignCenter);
	C2D_DrawRectSolid(30, 156, 0, 260, 1, C2D_Color32(60, 8, 8, 255));
	line("Is it yours? Build it again with this 3DS's code:", 160, 162, 0.45f, grey, C2D_AlignCenter);
	line(vault_code()[0] ? vault_code() : "(this 3DS didn't give its code)", 160, 180, 0.7f, white, C2D_AlignCenter);
	line("START: close", 160, 214, 0.45f, grey, C2D_AlignCenter);
}
