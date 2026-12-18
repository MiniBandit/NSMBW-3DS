// Menu screens. See menus.h.
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menus.h"
#include "layout.h"
#include "save.h"
#include "spr.h"
#include "audio.h"
#include "wm3d.h"
#include "msgtext.h"
#include "ui2.h"

#define TOP_W 400
#define TOP_H 240
#define BOT_W 320
#define MAX_ARCS 160

#define COL(r, g, b, a) C2D_Color32(r, g, b, a)
static u32 col_white(void) { return COL(255, 255, 255, 255); }
static u32 col_gold(void) { return COL(255, 224, 48, 255); }
static u32 col_soft(void) { return COL(176, 192, 232, 255); }
static u32 col_shadow(void) { return COL(0, 0, 0, 160); }

static C2D_TextBuf g_tb[2];
static MenuId g_id;
static int g_t;                 // frames since the screen opened
static int g_sel;               // generic cursor
static int g_confirm;           // erase confirmation (file select)
static int g_course_sel;        // selected course index (course select / debug)
static int g_clear_shown;       // time bonus counted so far (clear)
static Layout *g_title;
enum { EB_CLEAR, EB_OVER, EB_TIMEUP, EB_COUNT };   // end-of-course banners
static Layout *g_eb[EB_COUNT];
static Layout *g_pause;                 // the pause menu layout (loaded on first use)
static int g_pause_sel_t[2];            // menu tick at which each button last changed state
static int g_pause_last_sel = -1;
static Layout *g_fsb, *g_df[3], *g_seqbg;            // file select layouts (see file_screen)
static int g_fs_last_sel = -1, g_fs_last_confirm = -1;
static char g_title_msg[96];

// layout inspector
static char g_arcs[MAX_ARCS][160];
static int g_narcs;
static Layout *g_insp;
static int g_insp_anim, g_insp_nanim;
static float g_insp_frame;
static char g_insp_info[96];

// ------------------------------------------------------------ helpers

static void txt(int bufi, const char *s, float x, float y, float sc, u32 col, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, g_tb[bufi], s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x + 1.5f, y + 1.5f, 0, sc, sc, col_shadow());
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, sc, sc, col);
}

// A window-style box: dark body, light border, soft top highlight.
static void box(float x, float y, float w, float h, u32 body, u32 edge)
{
	C2D_DrawRectSolid(x - 2, y - 2, 0, w + 4, h + 4, edge);
	C2D_DrawRectSolid(x, y, 0, w, h, body);
	C2D_DrawRectangle(x, y, 0, w, h * 0.45f, COL(255, 255, 255, 46), COL(255, 255, 255, 46),
	                  COL(255, 255, 255, 0), COL(255, 255, 255, 0));
}

static void sky(float w, float h)
{
	C2D_DrawRectangle(0, 0, 0, w, h, COL(0x58, 0xA8, 0xF0, 255), COL(0x58, 0xA8, 0xF0, 255),
	                  COL(0xC8, 0xE8, 0xFF, 255), COL(0xC8, 0xE8, 0xFF, 255));
	// drifting clouds
	for (int i = 0; i < 5; i++) {
		float x = fmodf(i * 97.0f + g_t * (0.2f + i * 0.05f), w + 120) - 60;
		float y = 20 + i * 38;
		C2D_DrawCircleSolid(x, y, 0, 18, COL(255, 255, 255, 200));
		C2D_DrawCircleSolid(x + 20, y + 4, 0, 14, COL(255, 255, 255, 200));
		C2D_DrawCircleSolid(x - 20, y + 5, 0, 12, COL(255, 255, 255, 200));
	}
}

static void stars_row(float cx, float y, int bits, float gap)
{
	for (int k = 0; k < 3; k++) {
		float x = cx + (k - 1) * gap;
		if (bits & (1 << k))
			spr_draw(SPR_STAR_COIN, x, y + 16, false);
		else
			C2D_DrawCircleSolid(x, y, 0, 9, COL(0x30, 0x40, 0x70, 255));
	}
}

static int world_of(const char *c) { return atoi(c); }

void course_label(const char *c, char *out, size_t n)
{
	int world = atoi(c), num = atoi(c + 3);
	const char *kind = NULL;
	if (num <= 19) { snprintf(out, n, "World %d-%d", world, num); return; }
	if (num <= 21) kind = "Ghost House";
	else if (num <= 23) kind = "Tower";
	else if (num <= 25) kind = "Castle";
	else if (num <= 29) kind = "Toad House";
	else if (num >= 33 && num <= 35) kind = "Enemy Course";
	else if (num <= 37 && num >= 36) kind = "Cannon";
	else if (num <= 39 && num >= 38) kind = "Airship";
	if (kind)
		snprintf(out, n, "World %d %s (%d)", world, kind, num);
	else
		snprintf(out, n, "Course %s", c);
}

// ------------------------------------------------------------ layout discovery

static void scan_arcs(const char *dir, int depth)
{
	DIR *d = opendir(dir);
	if (!d)
		return;
	struct dirent *e;
	while ((e = readdir(d)) && g_narcs < MAX_ARCS) {
		if (e->d_name[0] == '.')
			continue;
		char path[160];
		if (snprintf(path, sizeof path, "%s/%s", dir, e->d_name) >= (int)sizeof path)
			continue;
		size_t n = strlen(e->d_name);
		if (e->d_type == DT_DIR && depth > 0) {
			scan_arcs(path, depth - 1);
		} else if (n > 4 && strcasecmp(e->d_name + n - 4, ".arc") == 0 &&
		           (strstr(path, "ayout") || strstr(path, "AYOUT"))) {
			snprintf(g_arcs[g_narcs++], sizeof g_arcs[0], "%s", path);
		}
	}
	closedir(d);
}

static void inspector_load(int i)
{
	layout_free(g_insp);
	g_insp = NULL;
	g_insp_anim = -1;
	g_insp_nanim = 0;
	g_insp_frame = 0;
	if (i < 0 || i >= g_narcs)
		return;
	g_insp = layout_load(g_arcs[i], NULL);
	if (!g_insp) {
		snprintf(g_insp_info, sizeof g_insp_info, "%s", layout_error());
		return;
	}
	layout_info(g_insp, g_insp_info, sizeof g_insp_info);
	g_insp_anim = layout_anim(g_insp, "");   // the first animation, if any
	if (g_insp_anim >= 0)
		g_insp_nanim = 1;
}

// ------------------------------------------------------------ lifecycle

void menus_init(void)
{
	g_tb[0] = C2D_TextBufNew(2048);
	g_tb[1] = C2D_TextBufNew(2048);
	g_title = layout_load("sdmc:/nsmbw/files/US/Layout/openingTitle/openingTitle.arc", NULL);
	if (!g_title)
		snprintf(g_title_msg, sizeof g_title_msg, "%s", layout_error());
	else {
		layout_info(g_title, g_title_msg, sizeof g_title_msg);
		// T_E3verCheck holds a build date from the E3 demo ("Apr 13 2009 ..."); the
		// retail title does not show it.
		layout_set_visible(g_title, "T_E3verCheck", false);
	}
	g_id = MN_TITLE;
}

void menus_exit(void)
{
	layout_free(g_title);
	layout_free(g_pause);
	g_pause = NULL;
	layout_free(g_fsb);
	g_fsb = NULL;
	layout_free(g_seqbg);
	g_seqbg = NULL;
	for (int i = 0; i < 3; i++) {
		layout_free(g_df[i]);
		g_df[i] = NULL;
	}
	for (int i = 0; i < EB_COUNT; i++) {
		layout_free(g_eb[i]);
		g_eb[i] = NULL;
	}
	layout_free(g_insp);
	g_title = g_insp = NULL;
	layout_shutdown();
	C2D_TextBufDelete(g_tb[0]);
	C2D_TextBufDelete(g_tb[1]);
}

MenuId menu_current(void) { return g_id; }
void menu_close(void) { g_id = MN_NONE; }
int menu_selected_course(void) { return g_course_sel; }

static int world_start(const MenuData *d, int i);
static int world_end(const MenuData *d, int i);

// Save slot summaries, read when the file screen opens or a slot is erased (not
// every frame: each read is a file access on the SD card).
static struct { bool exists; int cleared, stars, world; } g_slot[SAVE_FILES];
static void refresh_slots(void)
{
	for (int i = 0; i < SAVE_FILES; i++) {
		g_slot[i].exists = save_exists(i);
		g_slot[i].cleared = g_slot[i].stars = 0;
		g_slot[i].world = 1;
		if (g_slot[i].exists)
			save_summary(i, &g_slot[i].cleared, &g_slot[i].stars, &g_slot[i].world);
	}
}

// Open the map of the world that holds course `course` and stand on it.
static void open_world(const MenuData *d, int course)
{
	int w = world_of(d->courses[course]);
	if (!wm3d_ready() || wm3d_world() != w)
		wm3d_open(w, d->courses, d->ncourses);
	if (wm3d_ready() && !wm3d_goto_course(course)) {
		// no stop runs this course (the debug list can start any file): take the map as it is
	}
	g_course_sel = course;
}


void menu_open(MenuId id, const MenuData *d)
{
	g_id = id;
	g_t = 0;
	g_confirm = 0;
	g_clear_shown = 0;
	g_pause_last_sel = -1;
	g_fs_last_sel = g_fs_last_confirm = -1;
	switch (id) {
	case MN_TITLE:
		break;
	case MN_FILE:
		g_sel = save_current();
		refresh_slots();
		break;
	case MN_COURSE:
	case MN_DEBUG:
		if (g_course_sel >= d->ncourses)
			g_course_sel = 0;
		if (id == MN_COURSE && d->ncourses > 0)
			open_world(d, g_course_sel);
		break;
	case MN_INSPECT:
		g_narcs = 0;
		scan_arcs("sdmc:/nsmbw/files", 4);
		g_sel = 0;
		inspector_load(0);
		break;
	case MN_PAUSE:
	case MN_GAMEOVER:
		g_sel = 0;
		break;
	default:
		break;
	}
}

static MenuResult R(MenuAction a, int arg) { return (MenuResult){ a, arg }; }

static int world_start(const MenuData *d, int i)
{
	int w = world_of(d->courses[i]);
	while (i > 0 && world_of(d->courses[i - 1]) == w)
		i--;
	return i;
}

static int world_end(const MenuData *d, int i)   // one past the last course of i's world
{
	int w = world_of(d->courses[i]);
	while (i < d->ncourses && world_of(d->courses[i]) == w)
		i++;
	return i;
}


// ------------------------------------------------------------ touch buttons

#define B(x, y, w, h, l, k, s) { x, y, w, h, l, k, s }
static const UiBtn BT_TITLE[] = {
	B(60, 96, 200, 44, "Start", KEY_A, -1),
	B(100, 156, 120, 30, "Debug list", KEY_X, 99),
};
// The file screen has no drawn buttons of its own: these are touch areas over the
// game's layout, which is drawn on both screens (a 4:3 picture on the 320x240 bottom).
static const UiBtn BT_FILE[] = {
	B(10, 44, 100, 90, "", KEY_A, 0), B(110, 44, 100, 90, "", KEY_A, 1),
	B(210, 44, 100, 90, "", KEY_A, 2),
	B(6, 138, 112, 32, "", KEY_X, -1), B(226, 198, 94, 38, "", KEY_B, -1),
};
static const UiBtn BT_ERASE[] = {
	B(24, 150, 120, 50, "", KEY_A, -1), B(176, 150, 120, 50, "", KEY_B, -1),
};
static const UiBtn BT_COURSE[] = {
	B(66, 100, 44, 36, "^", KEY_UP, -1), B(18, 140, 44, 36, "<", KEY_LEFT, -1),
	B(114, 140, 44, 36, ">", KEY_RIGHT, -1), B(66, 180, 44, 36, "v", KEY_DOWN, -1),
	B(180, 100, 124, 44, "Play", KEY_A, -1), B(180, 152, 124, 34, "Back", KEY_B, -1),
	B(180, 194, 60, 30, "< World", KEY_L, -1), B(244, 194, 60, 30, "World >", KEY_R, -1),
};
static const UiBtn BT_DEBUG[] = {
	B(20, 70, 60, 44, "Up", KEY_UP, -1), B(20, 124, 60, 44, "Down", KEY_DOWN, -1),
	B(100, 70, 200, 44, "Play", KEY_A, -1), B(100, 124, 200, 44, "Layouts", KEY_X, -1),
	B(100, 178, 200, 40, "Back", KEY_B, -1),
};
static const UiBtn BT_INSPECT[] = {
	B(20, 150, 90, 40, "Prev", KEY_LEFT, -1), B(210, 150, 90, 40, "Next", KEY_RIGHT, -1),
	B(115, 196, 90, 36, "Back", KEY_B, -1),
};
static const UiBtn BT_PAUSE[] = {
	B(50, 110, 220, 44, "Continue", KEY_A, 0), B(50, 168, 220, 44, "Exit course", KEY_A, 1),
};
static const UiBtn BT_CLEAR[] = { B(80, 196, 160, 36, "Continue", KEY_A, -1) };
static const UiBtn BT_OVER[] = {
	B(50, 120, 220, 40, "Continue", KEY_A, 0), B(50, 172, 220, 40, "Quit to map", KEY_A, 1),
};
static const UiBtn BT_TIMEUP[] = { B(80, 196, 160, 36, "Continue", KEY_A, -1) };
#undef B

static int cur_btns(const UiBtn **out)
{
#define T(a) do { *out = a; return (int)(sizeof a / sizeof *a); } while (0)
	switch (g_id) {
	case MN_TITLE:   T(BT_TITLE);
	case MN_FILE:    if (g_confirm) T(BT_ERASE); T(BT_FILE);
	case MN_COURSE:  T(BT_COURSE);
	case MN_DEBUG:   T(BT_DEBUG);
	case MN_INSPECT: T(BT_INSPECT);
	case MN_PAUSE:   T(BT_PAUSE);
	case MN_CLEAR:   T(BT_CLEAR);
	case MN_GAMEOVER: T(BT_OVER);
	case MN_TIMEUP:  T(BT_TIMEUP);
	case MN_NONE:    break;
	}
#undef T
	*out = NULL;
	return 0;
}

// A tap on the bottom screen acts as the key of the button under it.
static u32 touch_keys(const MenuData *d)
{
	touchPosition t;
	hidTouchRead(&t);
	const UiBtn *b;
	int n = cur_btns(&b);
	int i = ui_hit(b, n, t.px, t.py);
	if (i < 0)
		return 0;
	if (b[i].sel == 99) {   // title: the debug list (SELECT+START on buttons)
		menu_open(MN_DEBUG, d);
		return 0;
	}
	if (b[i].sel >= 0)
		g_sel = b[i].sel;
	if (g_id == MN_FILE && !g_confirm && b[i].sel >= 0 && b[i].sel < SAVE_FILES)
		g_sel = b[i].sel;
	return b[i].key;
}

static void draw_btns(void)
{
	const UiBtn *b;
	int n = cur_btns(&b);
	for (int i = 0; i < n; i++) {
		bool hot = b[i].sel >= 0 && b[i].sel == g_sel && g_id != MN_TITLE;
		ui2_button(g_tb[1], &b[i], hot);
	}
}

MenuResult menu_update(u32 down, u32 held, const MenuData *d)
{
	g_t++;
	if (down & KEY_TOUCH)
		down |= touch_keys(d);
	(void)held;
	switch (g_id) {
	case MN_TITLE:
		if ((held & KEY_SELECT) && (down & KEY_START)) {
			menu_open(MN_DEBUG, d);
			return R(MA_NONE, 0);
		}
		if (down & (KEY_START | KEY_A)) {
			menu_open(MN_FILE, d);
			audio_sfx(SFX_COIN);
		}
		if ((down & KEY_B) && !(held & KEY_SELECT))
			return R(MA_QUIT, 0);
		break;

	case MN_FILE:
		if (g_confirm) {
			if (down & KEY_A) {
				save_erase(g_sel);
				refresh_slots();
				g_confirm = 0;
			} else if (down & KEY_B) {
				g_confirm = 0;
			}
			break;
		}
		if ((down & (KEY_RIGHT | KEY_DOWN | KEY_CPAD_RIGHT | KEY_CPAD_DOWN)) && g_sel < SAVE_FILES - 1) g_sel++;
		if ((down & (KEY_LEFT | KEY_UP | KEY_CPAD_LEFT | KEY_CPAD_UP)) && g_sel > 0) g_sel--;
		if (down & KEY_A) {
			save_load(g_sel);
			menu_open(MN_COURSE, d);
			audio_sfx(SFX_COIN);
		}
		if ((down & KEY_X) && g_slot[g_sel].exists)
			g_confirm = 1;
		if (down & KEY_B)
			menu_open(MN_TITLE, d);
		break;

	case MN_COURSE: {
		if (d->ncourses == 0)
			break;
		int dx = 0, dy = 0;
		if (down & (KEY_LEFT | KEY_CPAD_LEFT)) dx = -1;
		if (down & (KEY_RIGHT | KEY_CPAD_RIGHT)) dx = 1;
		if (down & (KEY_UP | KEY_CPAD_UP)) dy = -1;
		if (down & (KEY_DOWN | KEY_CPAD_DOWN)) dy = 1;
		wm3d_update(dx, dy, d->progress);
		if (wm3d_arrived())
			audio_sfx(SFX_COIN);
		if (wm3d_idle()) {
			int c = wm3d_course();
			if (c >= 0)
				g_course_sel = c;
			int a = world_start(d, g_course_sel), b = world_end(d, g_course_sel);
			if ((down & KEY_R) && b < d->ncourses)
				open_world(d, b);
			if ((down & KEY_L) && a > 0)
				open_world(d, world_start(d, a - 1));
			if ((down & KEY_A) && c >= 0)
				return R(MA_PLAY, c);
			if (down & KEY_B)
				menu_open(MN_FILE, d);
		}
		break;
	}

	case MN_DEBUG:
		if ((down & (KEY_DOWN | KEY_CPAD_DOWN)) && g_course_sel < d->ncourses - 1) g_course_sel++;
		if ((down & (KEY_UP | KEY_CPAD_UP)) && g_course_sel > 0) g_course_sel--;
		if (down & KEY_RIGHT) g_course_sel = g_course_sel + 8 < d->ncourses ? g_course_sel + 8 : d->ncourses - 1;
		if (down & KEY_LEFT) g_course_sel = g_course_sel - 8 > 0 ? g_course_sel - 8 : 0;
		if ((down & KEY_A) && d->ncourses > 0) {
			save_load(save_current());
			return R(MA_PLAY, g_course_sel);
		}
		if (down & KEY_X)
			menu_open(MN_INSPECT, d);
		if (down & (KEY_B | KEY_START))
			menu_open(MN_TITLE, d);
		break;

	case MN_INSPECT:
		if ((down & KEY_RIGHT) && g_sel < g_narcs - 1) inspector_load(++g_sel);
		if ((down & KEY_LEFT) && g_sel > 0) inspector_load(--g_sel);
		if (g_insp) {
			g_insp_frame += 1.0f;
			int fr = layout_anim_frames(g_insp, g_insp_anim);
			if (fr > 0 && g_insp_frame >= fr)
				g_insp_frame = 0;
			if (g_insp_anim >= 0)
				layout_pose1(g_insp, g_insp_anim, g_insp_frame);
		}
		if (down & KEY_B)
			menu_open(MN_DEBUG, d);
		break;

	case MN_PAUSE:
		if ((down & (KEY_DOWN | KEY_CPAD_DOWN)) && g_sel < 1) g_sel++;
		if ((down & (KEY_UP | KEY_CPAD_UP)) && g_sel > 0) g_sel--;
		if (down & (KEY_START | KEY_B))
			return R(MA_RESUME, 0);
		if (down & KEY_A)
			return R(g_sel == 0 ? MA_RESUME : MA_EXIT, 0);
		break;

	case MN_CLEAR:
		// the time bonus counts into the score; A skips the count, then continues
		if (g_clear_shown < d->time_bonus) {
			g_clear_shown += 100;
			if (g_clear_shown > d->time_bonus)
				g_clear_shown = d->time_bonus;
			if ((g_t & 3) == 0)
				audio_sfx(SFX_COIN);
			if (down & KEY_A)
				g_clear_shown = d->time_bonus;
		} else if (g_t > 20 && (down & (KEY_A | KEY_START))) {
			return R(MA_CONTINUE, 0);
		}
		break;

	case MN_GAMEOVER:
		if ((down & (KEY_DOWN | KEY_UP | KEY_CPAD_DOWN | KEY_CPAD_UP)) && g_t > 30)
			g_sel ^= 1;
		if ((down & KEY_A) && g_t > 30)
			return R(g_sel == 0 ? MA_RETRY : MA_EXIT, 0);
		break;

	case MN_NONE:
		break;

	case MN_TIMEUP:
		if (g_t > 150 || ((down & KEY_A) && g_t > 40))
			return R(MA_RETRY, 0);
		break;
	}
	return R(MA_NONE, 0);
}

// ------------------------------------------------------------ drawing: top screen

static float bounce(void) { return sinf(g_t * 0.15f) * 3.0f; }

static void top_title(const MenuData *d)
{
	(void)d;
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(0x18, 0x30, 0x70, 255));
	if (!g_title)
		return;
	// The layout's own animations: inTitle (logo), then inPress (the "Press" text
	// pops in), then loopPress repeats.
	int a_title = layout_anim(g_title, "inTitle");
	int a_in = layout_anim(g_title, "inPress");
	int a_loop = layout_anim(g_title, "loopPress");
	int n_title = a_title >= 0 ? layout_anim_frames(g_title, a_title) : 0;
	int n_in = a_in >= 0 ? layout_anim_frames(g_title, a_in) : 0;
	int n_loop = a_loop >= 0 ? layout_anim_frames(g_title, a_loop) : 0;
	int anims[2], n = 0;
	float frames[2];
	if (a_title >= 0) {
		anims[n] = a_title;
		frames[n++] = (float)(g_t < n_title ? g_t : n_title);
	}
	if (g_t >= n_title) {
		int u = g_t - n_title;
		if (u < n_in && a_in >= 0) {
			anims[n] = a_in;
			frames[n++] = (float)u;
		} else if (a_loop >= 0 && n_loop > 0) {
			anims[n] = a_loop;
			frames[n++] = (float)((u - n_in) % n_loop);
		}
	}
	layout_pose(g_title, n, anims, frames);
	layout_draw(g_title, 200, 120, 400, 240);
}

// ---- file select: Layout/fileSelectBase (frame, title) with one Layout/dateFile
// per save slot, laid out as the game does (4:3, shrunk onto the 3DS screens).
static int g_fs_sel_t[SAVE_FILES], g_fs_confirm_t;
// The game's shared menu backdrop (Layout/sequenceBG): layered hills and clouds that scroll.
static void seq_background(float cx, float cy, float w, float h)
{
	if (!g_seqbg)
		g_seqbg = layout_load("sdmc:/nsmbw/files/Layout/sequenceBG/sequenceBG.arc", NULL);
	if (!g_seqbg)
		return;
	static const char *const names[] = { "BG00", "BG10", "BG20", "BG30", "BG40", "BG50", "cloud" };
	int anims[8], n = 0;
	float frames[8];
	for (int i = 0; i < 7; i++) {
		int a = layout_anim(g_seqbg, names[i]);
		int nf = a >= 0 ? layout_anim_frames(g_seqbg, a) : 0;
		if (nf > 0) {
			anims[n] = a;
			frames[n++] = (float)(g_t % nf);
		}
	}
	layout_pose(g_seqbg, n, anims, frames);
	layout_draw(g_seqbg, cx, cy, w, h);
}

static bool fs_load(void)
{
	if (g_fsb)
		return true;
	g_fsb = layout_load("sdmc:/nsmbw/files/Layout/fileSelectBase/fileSelectBase.arc", NULL);
	if (!g_fsb)
		return false;
	msg_load_disc();
	static const char *const hide[] = { "N_Multi_00", "N_MultiCoin_00", "P_arrow_00", "P_copy_00", "T_copy_00",
	                                    "P_back_00", "N_back", NULL };
	for (int i = 0; hide[i]; i++)
		layout_set_visible(g_fsb, hide[i], false);
	layout_set_text(g_fsb, "T_title_00", msg_get(242));
	layout_set_text(g_fsb, "T_delete_01", msg_get(233));
	layout_set_text(g_fsb, "T_cansel_00", msg_get(232));
	layout_set_text(g_fsb, "T_cansel_01", msg_get(232));
	layout_set_text(g_fsb, "T_ok_00", msg_get(234));
	layout_set_text(g_fsb, "T_ok_01", msg_get(234));
	for (int i = 0; i < SAVE_FILES; i++) {
		g_df[i] = layout_load("sdmc:/nsmbw/files/Layout/dateFile/dateFile.arc", NULL);
		if (!g_df[i])
			continue;
		layout_set_text(g_df[i], "T_worldNumber_00", msg_get(245));
		layout_set_text(g_df[i], "T_NewdateFile_00", msg_get(247));
		layout_set_text(g_df[i], "T_NewdateFileS", msg_get(247));
		char num[4];
		snprintf(num, sizeof num, "%d", i + 1);
		layout_set_text(g_df[i], "T_fileNumber_00", num);
		layout_set_text(g_df[i], "T_fileNumber_01", num);
		layout_set_visible(g_df[i], "N_save", false);
		layout_set_visible(g_df[i], "N_starIcon_00", false);   // the game's per-world star icons: not tracked
		layout_set_visible(g_df[i], "P_mario_00", false);      // lives are not saved
	}
	return true;
}

// Play `in` once then hold its last frame (the window's loop animation is added by the caller).
static float hold_frame(Layout *L, int anim, int t)
{
	int n = anim >= 0 ? layout_anim_frames(L, anim) : 0;
	return n > 0 ? (float)(t < n ? t : n - 1) : 0;
}

#define FS_S (240.0f / 456.0f)

// Draws the whole file screen centred on (cx, cy) of the active target.
static void file_screen(float cx, float cy)
{
	if (!fs_load()) {
		txt(0, "fileSelectBase layout missing", 200, 110, 0.6f, col_white(), C2D_AlignCenter);
		return;
	}
	if (g_fs_last_sel != g_sel) {
		g_fs_sel_t[0] = g_fs_sel_t[1] = g_fs_sel_t[2] = g_t;
		g_fs_last_sel = g_sel;
	}
	if (g_fs_last_confirm != g_confirm) {
		g_fs_confirm_t = g_t;
		g_fs_last_confirm = g_confirm;
	}
	seq_background(cx, cy, 608 * FS_S, 456 * FS_S);
	Layout *B = g_fsb;
	bool ask = g_confirm != 0;
	layout_set_visible(B, "W_info_00", ask);
	layout_set_visible(B, "T_info_00", ask);
	layout_set_visible(B, "T_info_01", ask);
	layout_set_visible(B, "N_buttonPos_00", ask);
	if (ask) {
		layout_set_text(B, "T_info_00", msg_get(238));
		layout_set_text(B, "T_info_01", msg_get(238));
	}
	int a_in = layout_anim(B, "inWindow"), a_loop = layout_anim(B, "loopWindow"), a_files = layout_anim(B, "inFiles");
	int a_info = layout_anim(B, "inInfoWindow"), a_btn = layout_anim(B, "inButton");
	int anims[6], n = 0;
	float frames[6];
	int win_n = a_in >= 0 ? layout_anim_frames(B, a_in) : 0, loop_n = a_loop >= 0 ? layout_anim_frames(B, a_loop) : 0;
	if (g_t < win_n) {
		anims[n] = a_in; frames[n++] = (float)g_t;
	} else if (loop_n > 0) {
		anims[n] = a_loop; frames[n++] = (float)((g_t - win_n) % loop_n);
	}
	if (a_files >= 0) {
		anims[n] = a_files; frames[n++] = hold_frame(B, a_files, g_t);
	}
	if (ask) {
		if (a_info >= 0) { anims[n] = a_info; frames[n++] = hold_frame(B, a_info, g_t - g_fs_confirm_t); }
		if (a_btn >= 0) { anims[n] = a_btn; frames[n++] = hold_frame(B, a_btn, g_t - g_fs_confirm_t); }
	}
	layout_pose(B, n, anims, frames);
	layout_draw(B, cx, cy, 608 * FS_S, 456 * FS_S);
	// the three save slots at the game's slot positions
	for (int i = 0; i < SAVE_FILES; i++) {
		Layout *D = g_df[i];
		if (!D)
			continue;
		bool ex = g_slot[i].exists;
		layout_set_visible(D, "N_dateFile_01", ex);
		layout_set_visible(D, "N_NewFile_00", !ex);
		if (ex) {
			char num[4];
			snprintf(num, sizeof num, "%d", g_slot[i].world);
			layout_set_text(D, "T_worldNumber_01", num);
		}
		int ao = layout_anim(D, "onDateFile"), ai = layout_anim(D, "idleDateFile"), af = layout_anim(D, "offDateFile");
		int dt = g_t - g_fs_sel_t[i], an[1], k = 0;
		float fr[1];
		if (i == g_sel && !ask) {
			int non = ao >= 0 ? layout_anim_frames(D, ao) : 0, nid = ai >= 0 ? layout_anim_frames(D, ai) : 0;
			if (dt < non) { an[0] = ao; fr[0] = (float)dt; k = 1; }
			else if (nid > 0) { an[0] = ai; fr[0] = (float)((dt - non) % nid); k = 1; }
		} else if (af >= 0) {
			an[0] = af; fr[0] = hold_frame(D, af, dt); k = 1;
		}
		layout_pose(D, k, an, fr);
		float px = cx + (i - 1) * 190.0f * FS_S, py = cy - 52.0f * FS_S;
		layout_draw(D, px, py, 608 * FS_S, 456 * FS_S);
	}
}

static void top_file(const MenuData *d)
{
	(void)d;
	file_screen(200, 120);
}

static void top_course(const MenuData *d)
{
	sky(TOP_W, TOP_H);
	if (d->ncourses == 0) {
		txt(0, "No courses found", 200, 110, 0.9f, col_white(), C2D_AlignCenter);
		return;
	}
	if (!wm3d_ready()) {
		txt(0, "The world map needs the game's WorldMap folder", 200, 90, 0.55f, col_white(), C2D_AlignCenter);
		txt(0, wm3d_error(), 200, 114, 0.45f, col_soft(), C2D_AlignCenter);
		txt(0, "copy it to sdmc:/nsmbw/files/WorldMap (press B)", 200, 134, 0.45f, col_soft(), C2D_AlignCenter);
		return;
	}
	wm3d_draw(d->progress);
	char line[64];
	snprintf(line, sizeof line, "WORLD %d", wm3d_world());
	txt(0, line, 200, 8, 0.8f, col_white(), C2D_AlignCenter);
	if (wm3d_idle() && wm3d_course() >= 0) {
		course_label(d->courses[wm3d_course()], line, sizeof line);
		txt(0, line, 200, 212, 0.65f, col_white(), C2D_AlignCenter);
	}
}

static void top_debug(const MenuData *d)
{
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(0x18, 0x30, 0x70, 255));
	txt(0, "DEBUG: all courses", 200, 14, 0.9f, col_gold(), C2D_AlignCenter);
	txt(0, "A: play   X: layout inspector   B: back", 200, 52, 0.5f, col_white(), C2D_AlignCenter);
	for (int k = -3; k <= 3; k++) {
		int i = g_course_sel + k;
		if (i < 0 || i >= d->ncourses)
			continue;
		char line[64];
		course_label(d->courses[i], line, sizeof line);
		float s = k == 0 ? 0.9f : 0.6f;
		u32 c = k == 0 ? col_white() : col_soft();
		txt(0, line, 200, 136 + k * 22 - (k == 0 ? 6 : 0), s, c, C2D_AlignCenter);
	}
}

static void top_inspect(const MenuData *d)
{
	(void)d;
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(0x30, 0x30, 0x38, 255));
	if (g_insp)
		layout_draw(g_insp, 200, 120, 400, 240);
}

static void dim(float a)
{
	C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(0, 0, 0, (u8)(a * 255)));
}

// The game's own pause menu (Layout/pauseMenu): two buttons, "Continue" and
// "Back". Each button is a group of panes that plays its own on / off / idle
// animation; the window pops in with inWindow and then loops.

static Layout *pause_layout(void)
{
	if (g_pause)
		return g_pause;
	g_pause = layout_load("sdmc:/nsmbw/files/Layout/pauseMenu/pauseMenu.arc", NULL);
	if (g_pause) {
		layout_set_visible(g_pause, "N_osusumeText_00", false);   // "recommended course" hint
		layout_set_visible(g_pause, "N_multiText_00", false);     // multiplayer text
		layout_set_visible(g_pause, "N_posMulti_UP", false);
		layout_set_visible(g_pause, "N_posMulti_Down", false);
	}
	return g_pause;
}

static void top_pause(const MenuData *d)
{
	dim(0.55f);
	Layout *L = pause_layout();
	if (!L) {
		txt(0, "pauseMenu layout missing", 200, 110, 0.6f, col_white(), C2D_AlignCenter);
		return;
	}
	bool first = g_pause_last_sel == -1;      // first frame since the menu opened
	if (g_pause_last_sel != g_sel) {
		g_pause_sel_t[0] = g_pause_sel_t[1] = g_t;
		g_pause_last_sel = g_sel;
	}
	if (first) {
		// the game's own words, and the course number in the header
		msg_load_disc();
		layout_set_text(L, "T_tuzukeru_00", msg_get(85));
		layout_set_text(L, "T_tuzukeru_01", msg_get(85));
		layout_set_text(L, "T_modoru_00", msg_get(86));
		layout_set_text(L, "T_modoru_01", msg_get(86));
		layout_set_text(L, "T_world_00", msg_get(147));
		char num[8];
		snprintf(num, sizeof num, "%d", d->course ? atoi(d->course) : 1);
		layout_set_text(L, "T_worldNum_00", num);
		snprintf(num, sizeof num, "%d", d->course ? atoi(d->course + 3) : 1);
		layout_set_text(L, "T_corseNum_00", num);
		layout_set_visible(L, "T_corsePic_00", false);
		layout_set_visible(L, "P_coin_00", false);
	}
	int a_in = layout_anim(L, "inWindow"), a_loop = layout_anim(L, "loopWindow");
	int a_on = layout_anim(L, "onButton"), a_off = layout_anim(L, "offButon");
	int a_idle = layout_anim(L, "idleButton");
	int g_win = layout_group(L, "A00_inWindow");
	int g_btn[2] = { layout_group(L, "B00_tuzukuButton"), layout_group(L, "B02_menuButton") };
	int anims[8], groups[8], n = 0;
	float frames[8];
	int n_in = layout_anim_frames(L, a_in), n_loop = layout_anim_frames(L, a_loop);
	if (g_t < n_in) {
		anims[n] = a_in; frames[n] = (float)g_t; groups[n++] = g_win;
	} else if (n_loop > 0) {
		anims[n] = a_loop; frames[n] = (float)((g_t - n_in) % n_loop); groups[n++] = g_win;
	}
	int n_on = layout_anim_frames(L, a_on), n_idle = layout_anim_frames(L, a_idle);
	for (int i = 0; i < 2; i++) {
		int dt = g_t - g_pause_sel_t[i];
		if (i == g_sel) {
			if (dt < n_on) {
				anims[n] = a_on; frames[n] = (float)dt;
			} else {
				anims[n] = a_idle; frames[n] = n_idle > 0 ? (float)((dt - n_on) % n_idle) : 0;
			}
		} else {
			anims[n] = a_off; frames[n] = (float)dt;
		}
		groups[n++] = g_btn[i];
	}
	layout_pose_groups(L, n, anims, frames, groups);
	layout_draw(L, 200, 120, 400, 240);
}

// ---- course clear / game over / time up: the game's own banners ----
// Each banner is a layout whose words are one pane per letter ("T_tex_NN"); the
// game fills them from the message file and plays inText then loopText.

static Layout *end_banner(int which)
{
	static const char *const path[EB_COUNT] = {
		"sdmc:/nsmbw/files/US/EngUS/Layout/corseClear/corseClear.arc",
		"sdmc:/nsmbw/files/US/EngUS/Layout/gameOver/gameOver.arc",
		"sdmc:/nsmbw/files/Layout/timeUp/timeUp.arc",
	};
	if (g_eb[which])
		return g_eb[which];
	Layout *L = layout_load(path[which], NULL);
	g_eb[which] = L;
	if (!L)
		return NULL;
	msg_load_disc();
	if (which == EB_TIMEUP) {
		layout_set_text(L, "T_timeUP_00", msg_get(324));
		layout_set_visible(L, "T_thankyou_00", false);
		layout_set_visible(L, "T_infoS_00", false);
		layout_set_visible(L, "T_info_00", false);
		return L;
	}
	const char *word = msg_get(which == EB_CLEAR ? 323 : 325);
	int nl = 0;
	for (const char *c = word; *c; c++)
		nl += *c != ' ';
	int letter = 0;
	for (const char *c = word; *c; c++) {
		if (*c == ' ')
			continue;
		// the leftmost letter is the highest-numbered pane
		int k = nl - 1 - letter++;
		char ch[2] = { *c, 0 }, name[24];
		snprintf(name, sizeof name, "T_tex_%02d", k);
		layout_set_text(L, name, ch);
		if (which == EB_OVER) {              // game over carries a second copy per letter
			snprintf(name, sizeof name, "T_tex_%02d", 17 - k);
			layout_set_text(L, name, ch);
		}
	}
	return L;
}

static void draw_banner(int which, const char *in_name, const char *loop_name)
{
	Layout *L = end_banner(which);
	if (!L) {
		txt(0, "banner layout missing", 200, 110, 0.6f, col_white(), C2D_AlignCenter);
		return;
	}
	int ain = layout_anim(L, in_name), aloop = layout_anim(L, loop_name);
	int nin = ain >= 0 ? layout_anim_frames(L, ain) : 0, nloop = aloop >= 0 ? layout_anim_frames(L, aloop) : 0;
	int anims[1], n = 0;
	float frames[1];
	if (g_t < nin) {
		anims[0] = ain; frames[0] = (float)g_t; n = 1;
	} else if (nloop > 0) {
		anims[0] = aloop; frames[0] = (float)((g_t - nin) % nloop); n = 1;
	}
	layout_pose(L, n, anims, frames);
	layout_draw(L, 200, 120, 400, 240);
}

static void top_clear(const MenuData *d)
{
	(void)d;
	dim(0.25f);
	draw_banner(EB_CLEAR, "inText", "loopText");
}

static void top_gameover(const MenuData *d)
{
	(void)d;
	dim(g_t < 40 ? g_t / 40.0f * 0.8f : 0.8f);
	draw_banner(EB_OVER, "inText", "loopText");
	if (g_t > 30) {
		txt(0, "Continue", 200, 156, 0.8f, g_sel == 0 ? col_gold() : col_white(), C2D_AlignCenter);
		txt(0, "Quit course", 200, 184, 0.8f, g_sel == 1 ? col_gold() : col_white(), C2D_AlignCenter);
	}
}

static void top_timeup(const MenuData *d)
{
	(void)d;
	dim(g_t < 20 ? g_t / 20.0f * 0.6f : 0.6f);
	draw_banner(EB_TIMEUP, "inTimeUp", "weitTimeUp");
}

// ------------------------------------------------------------ drawing: bottom screen

// Bottom-screen text in the game's own font (the file-select layout's text font) with a
// soft shadow. `sc` is the old scale the call sites use: about 30 px of glyph height at 1.0.
static void gtxt(const char *s, float x, float y, float sc, u32 col, u32 flags)
{
	if (!fs_load() || !g_fsb) {
		txt(1, s, x, y, sc, col, flags);
		return;
	}
	int align = (flags & C2D_AlignCenter) ? 1 : (flags & C2D_AlignRight) ? 2 : 0;
	float size = sc * 30.0f;
	unsigned c = (unsigned)col;
	layout_text(g_fsb, "T_title_00", s, x + 1.5f, y + size * 0.55f + 1.5f, size, (unsigned)col_shadow(), align);
	layout_text(g_fsb, "T_title_00", s, x, y + size * 0.55f, size, c, align);
}

static void bottom_summary(const MenuData *d, const char *title, bool stars)
{
	char line[64];
	box(20, 8, 280, 30, COL(0x18, 0x30, 0x60, 235), col_gold());
	gtxt(title, 160, 12, 0.8f, col_white(), C2D_AlignCenter);
	spr_draw(SPR_P_SMALL_WAIT, 50, 74, false);
	snprintf(line, sizeof line, "x %d", d->lives);
	gtxt(line, 72, 46, 0.8f, col_white(), 0);
	spr_draw(SPR_COIN, 190, 70, false);
	snprintf(line, sizeof line, "x %02d", d->coins);
	gtxt(line, 208, 46, 0.8f, col_white(), 0);
	snprintf(line, sizeof line, "Score %07d     Time %03d", d->score, d->time_left);
	gtxt(line, 160, 80, 0.55f, col_soft(), C2D_AlignCenter);
	if (stars)
		stars_row(160, 112, d->stars, 56);
}

static void bottom(const MenuData *d)
{
	char line[96];
	if (fs_load())
		seq_background(160, 120, BOT_W, 240);
	else
		C2D_DrawRectSolid(0, 0, 0, BOT_W, 240, COL(0x14, 0x24, 0x50, 255));
	switch (g_id) {
	case MN_TITLE:
		gtxt("NSMBW-3DS", 160, 40, 1.0f, col_gold(), C2D_AlignCenter);
		if (g_title_msg[0] && !g_title)
			gtxt(g_title_msg, 160, 204, 0.4f, COL(255, 128, 128, 255), C2D_AlignCenter);
		break;
	case MN_FILE:
		file_screen(160, 120);
		return;
	case MN_COURSE: {
		if (!d->ncourses)
			break;
		int c = 0, st = 0;
		for (int i = 0; i < d->ncourses; i++) {
			c += d->progress[i] & 1;
			st += ((d->progress[i] >> 1) & 1) + ((d->progress[i] >> 2) & 1) + ((d->progress[i] >> 3) & 1);
		}
		snprintf(line, sizeof line, "File %d    cleared %d / %d", save_current() + 1, c, d->ncourses);
		gtxt(line, 160, 10, 0.55f, col_soft(), C2D_AlignCenter);
		snprintf(line, sizeof line, "Star coins %d", st);
		gtxt(line, 160, 30, 0.55f, col_soft(), C2D_AlignCenter);
		course_label(d->courses[g_course_sel], line, sizeof line);
		gtxt(line, 160, 56, 0.8f, col_gold(), C2D_AlignCenter);
		stars_row(160, 104, d->progress[g_course_sel] >> 1, 36);
		break;
	}
	case MN_DEBUG:
		gtxt("Debug course list", 160, 16, 0.8f, col_gold(), C2D_AlignCenter);
		if (d->ncourses) {
			course_label(d->courses[g_course_sel], line, sizeof line);
			gtxt(line, 160, 44, 0.6f, col_white(), C2D_AlignCenter);
		}
		break;
	case MN_INSPECT: {
		snprintf(line, sizeof line, "%d / %d", g_sel + 1, g_narcs);
		gtxt("Layout inspector", 160, 8, 0.7f, col_gold(), C2D_AlignCenter);
		gtxt(line, 160, 34, 0.5f, col_white(), C2D_AlignCenter);
		if (g_narcs) {
			const char *nm = strstr(g_arcs[g_sel], "ayout");
			gtxt(nm ? nm : g_arcs[g_sel], 160, 56, 0.4f, col_soft(), C2D_AlignCenter);
		} else {
			gtxt("no .arc files under sdmc:/nsmbw/files", 160, 56, 0.4f, COL(255, 128, 128, 255), C2D_AlignCenter);
		}
		gtxt(g_insp_info, 160, 80, 0.4f, col_white(), C2D_AlignCenter);
		if (g_insp && g_insp_anim >= 0) {
			snprintf(line, sizeof line, "anim %s  %d/%d", layout_anim_name(g_insp, g_insp_anim),
			         (int)g_insp_frame, layout_anim_frames(g_insp, g_insp_anim));
			gtxt(line, 160, 100, 0.4f, col_soft(), C2D_AlignCenter);
		}
		break;
	}
	case MN_PAUSE:
		bottom_summary(d, "Paused", false);
		break;
	case MN_CLEAR:
		bottom_summary(d, "Course clear", true);
		break;
	case MN_GAMEOVER:
		bottom_summary(d, "Game over", false);
		break;
	case MN_TIMEUP:
		bottom_summary(d, "Time up", false);
		break;
	case MN_NONE:
		break;
	}
	draw_btns();
}

static bool overlay(MenuId id)
{
	return id == MN_PAUSE || id == MN_CLEAR || id == MN_GAMEOVER || id == MN_TIMEUP;
}

bool menu_is_overlay(void) { return overlay(g_id); }

void menu_draw(C3D_RenderTarget *top, C3D_RenderTarget *bot, const MenuData *d)
{
	C2D_TextBufClear(g_tb[0]);
	C2D_TextBufClear(g_tb[1]);
	if (!overlay(g_id))
		C2D_TargetClear(top, COL(0x18, 0x30, 0x70, 255));
	C2D_SceneBegin(top);
	switch (g_id) {
	case MN_TITLE:   top_title(d); break;
	case MN_FILE:    top_file(d); break;
	case MN_COURSE:  top_course(d); break;
	case MN_DEBUG:   top_debug(d); break;
	case MN_INSPECT: top_inspect(d); break;
	case MN_PAUSE:   top_pause(d); break;
	case MN_CLEAR:   top_clear(d); break;
	case MN_GAMEOVER: top_gameover(d); break;
	case MN_TIMEUP:  top_timeup(d); break;
	case MN_NONE:    break;
	}
	C2D_TargetClear(bot, COL(0x14, 0x24, 0x50, 255));
	C2D_SceneBegin(bot);
	bottom(d);
}
