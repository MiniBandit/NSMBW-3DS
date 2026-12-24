// Menu screens. See menus.h.
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "screen.h"
#include "menus.h"
#include "lockscreen.h"
#include "r3d.h"
#include "layout.h"
#include "save.h"
#include "spr.h"
#include "audio.h"
#include "wm3d.h"
#include "msgtext.h"
#include "ui2.h"
#include "house.h"
#include "screens.h"
#include "gamefiles.h"
#include "config.h"
#include "wmgraph.h"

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
static bool g_about;                 // the settings' About window is up
static int g_set_sel_t;
static Layout *g_fsb, *g_df[3], *g_seqbg;            // file select layouts (see file_screen)
static int g_fs_last_sel = -1, g_fs_last_confirm = -1;
static char g_title_msg[96];
// on the map: what is open over it
static bool g_entering;       // Mario is off into the course
enum { MAP_WALK, MAP_MENU, MAP_COINS, MAP_ASK, MAP_SAVED, MAP_CONTINUE, MAP_ITEMS };
static int g_map_hit;         // when an item was chosen, 0 not yet
static int g_map, g_map_t, g_map_sel_t, g_map_world, g_map_open_t;
static int g_ask, g_ask_t, g_ask_sel, g_ask_sel_t;     // pause: "exit the course?"
static int g_continues;
// file select: picking a file, or copying / erasing one step by step
enum { FS_PICK, FS_COPY_FROM, FS_COPY_TO, FS_COPY_ASK, FS_ERASE_WHICH, FS_ERASE_ASK, FS_DONE };
static int g_fs, g_fs_from, g_fs_msg, g_fs_btn;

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

static void sky(float w, float h)
{
	C2D_DrawRectangle(0, 0, 0, w, h, COL(0x58, 0xA8, 0xF0, 255), COL(0x58, 0xA8, 0xF0, 255),
	                  COL(0xC8, 0xE8, 0xFF, 255), COL(0xC8, 0xE8, 0xFF, 255));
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
	else if (num == 41) { snprintf(out, n, "Peach's Castle"); return; }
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

static bool g_no_files;   // the disc's files are neither on the card nor inside the app

void menus_init(void)
{
	struct stat st;
	g_no_files = stat(GAME_FILES "/Object", &st) != 0 && stat(GAME_FILES_INSIDE "/Object", &st) != 0 &&
	             stat(GAME_FILES_COPIED "/Object", &st) != 0;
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
	screens_init();
	g_id = MN_TITLE;
}

// The file screen and its backdrop take over 3 MB, which the map needs.
static void free_file_screen(void)
{
	if (!g_fsb && !g_seqbg)
		return;
	C3D_FrameSync();             // the last frame may still be drawn from them
	layout_free(g_fsb);
	g_fsb = NULL;
	layout_free(g_seqbg);
	g_seqbg = NULL;
	for (int i = 0; i < 3; i++) {
		layout_free(g_df[i]);
		g_df[i] = NULL;
	}
}

void menus_exit(void)
{
	layout_free(g_title);
	screens_exit();
	layout_free(g_pause);
	g_pause = NULL;
	free_file_screen();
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

int menu_bonus_shown(void) { return g_clear_shown; }
MenuId menu_current(void) { return g_id; }
void menu_close(void) { g_id = MN_NONE; }
int menu_selected_course(void) { return g_course_sel; }
void menu_select_course(int course) { g_course_sel = course; }

static int world_start(const MenuData *d, int i);
static int world_end(const MenuData *d, int i);

// Save slot summaries, read when the file screen opens or a slot is erased (not
// every frame: each read is a file access on the SD card).
static struct { bool exists; int cleared, stars, world, lives; } g_slot[SAVE_FILES];
static void refresh_slots(void)
{
	for (int i = 0; i < SAVE_FILES; i++) {
		g_slot[i].exists = save_exists(i);
		g_slot[i].cleared = g_slot[i].stars = 0;
		g_slot[i].world = 1;
		if (g_slot[i].exists)
			save_summary(i, &g_slot[i].cleared, &g_slot[i].stars, &g_slot[i].world), g_slot[i].lives = save_lives(i);
	}
}

// Open the map of the world that holds course `course` and stand on it.
void menu_open_world(const MenuData *d, int course)
{
	if (lock_locked())
		course = 0;           // the only map it can read (vault.h)
	int w = world_of(d->courses[course]);
	if (!wm3d_ready() || wm3d_world() != w)
		wm3d_open(w, d->courses, d->ncourses);
	if (wm3d_ready() && !wm3d_goto_course(course)) {
		// no stop runs this course (the debug list can start any file): take the map as it is
	}
	g_course_sel = course;
	g_map_open_t = g_t;
}


void menu_open(MenuId id, const MenuData *d)
{
	if (id != MN_FILE && id != MN_SETTINGS && id != MN_CREDIT)
		free_file_screen();
	g_id = id;
	g_t = 0;
	g_confirm = 0;
	g_fs = FS_PICK;
	g_ask = 0;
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
			menu_open_world(d, g_course_sel);
		g_map = d->continued ? MAP_CONTINUE : MAP_WALK;
		g_entering = false;
		g_map_t = g_map_open_t = 0;
		g_continues = d->continues;
		break;
	case MN_INSPECT:
		g_narcs = 0;
		scan_arcs(GAME_FILES, 4);
		if (!g_narcs)
			scan_arcs(GAME_FILES_INSIDE, 4);
		g_sel = 0;
		inspector_load(0);
		break;
	case MN_SETTINGS:
		g_about = false;
		g_set_sel_t = 0;
		g_sel = 0;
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


#define K_LEFT (KEY_LEFT | KEY_CPAD_LEFT)
#define K_RIGHT (KEY_RIGHT | KEY_CPAD_RIGHT)
#define K_UP (KEY_UP | KEY_CPAD_UP)
#define K_DOWN (KEY_DOWN | KEY_CPAD_DOWN)

static void fs_go(int state)
{
	g_fs = state;
	g_fs_btn = 0;
	g_confirm = state != FS_PICK;
}

static MenuResult step_file(u32 down, const MenuData *d)
{
	bool ask = g_fs == FS_COPY_ASK || g_fs == FS_ERASE_ASK;
	if (ask) {
		if (down & K_LEFT) g_fs_btn = 0;
		if (down & K_RIGHT) g_fs_btn = 1;
		if ((down & KEY_B) || ((down & KEY_A) && g_fs_btn == 0)) {
			fs_go(FS_PICK);
		} else if (down & KEY_A) {
			g_fs_msg = g_fs == FS_COPY_ASK ? 241 : 240;
			if (g_fs == FS_COPY_ASK)
				save_copy(g_fs_from, g_sel);
			else
				save_erase(g_sel);
			refresh_slots();
			fs_go(FS_DONE);
		}
		return R(MA_NONE, 0);
	}
	if (g_fs == FS_DONE) {
		if (down & (KEY_A | KEY_B))
			fs_go(FS_PICK);
		return R(MA_NONE, 0);
	}
	if ((down & (K_RIGHT | K_DOWN)) && g_sel < SAVE_FILES - 1) g_sel++;
	if ((down & (K_LEFT | K_UP)) && g_sel > 0) g_sel--;
	bool ex = g_slot[g_sel].exists;
	if (down & KEY_A) {
		switch (g_fs) {
		case FS_PICK:
			save_load(g_sel);
			return R(MA_FILE, g_sel);
		case FS_COPY_FROM:
			if (ex) { g_fs_from = g_sel; fs_go(FS_COPY_TO); }
			break;
		case FS_COPY_TO:
			if (g_sel != g_fs_from) fs_go(FS_COPY_ASK);
			break;
		case FS_ERASE_WHICH:
			if (ex) fs_go(FS_ERASE_ASK);
			break;
		}
	} else if (g_fs != FS_PICK) {
		if (down & KEY_B)
			fs_go(FS_PICK);
	} else if ((down & (KEY_X | KEY_Y)) && (g_slot[0].exists || g_slot[1].exists || g_slot[2].exists)) {
		fs_go((down & KEY_Y) ? FS_COPY_FROM : FS_ERASE_WHICH);
	} else if (down & KEY_START) {
		menu_open(MN_SETTINGS, d);
	} else if (down & KEY_B) {
		menu_open(MN_TITLE, d);
	}
	return R(MA_NONE, 0);
}

static void map_go(int state)
{
	g_map = state;
	g_map_t = g_map_sel_t = 0;
	g_sel = 0;
}

// An item from the stock, for the next course. False: there is none, or no use for it.
static int own_form(int i)
{
	return i == OWN_MUSHROOM ? FORM_BIG : i == OWN_FIRE ? FORM_FIRE : i == OWN_PROPELLER ? FORM_PROPELLER :
	       i == OWN_ICE ? FORM_ICE : i == OWN_PENGUIN ? FORM_PENGUIN : i == OWN_MINI ? FORM_MINI : -1;
}

static bool item_use(int i)
{
	SaveStats *st = save_stats();
	if (st->items[i] <= 0 || (i == OWN_STAR ? st->star : own_form(i) < 0 || own_form(i) == st->power) ||
	    (i == OWN_MUSHROOM && st->power != FORM_SMALL && st->power != FORM_MINI))
		return false;
	if (i == OWN_STAR)
		st->star = true;
	else
		st->power = own_form(i);
	st->items[i]--;
	return true;
}

static MenuResult step_map(u32 down, u32 held, const MenuData *d)
{
	if (d->ncourses == 0)
		return R(MA_NONE, 0);
	g_map_t++;
	int sel = g_sel;
	if (g_entering && g_map != MAP_WALK)
		g_entering = false;
	switch (g_map) {
	case MAP_CONTINUE:
		if (g_map_t >= CONTINUE_FRAMES)
			map_go(MAP_WALK);
		return R(MA_NONE, 0);
	case MAP_MENU:
		if ((down & K_DOWN) && g_sel < 3) g_sel++;
		if ((down & K_UP) && g_sel > 0) g_sel--;
		if (g_sel != sel)
			g_map_sel_t = g_map_t;
		if (down & (KEY_B | KEY_START)) {
			map_go(MAP_WALK);
		} else if (down & KEY_A) {
			if (g_sel == 0) {
				g_map_world = wm3d_world();
				map_go(MAP_COINS);
			} else if (g_sel == 1) {
				audio_sfx(SFX_BUMP);          // one player only
			} else if (g_sel == 2) {
				save_store();
				map_go(MAP_SAVED);
			} else {
				map_go(MAP_ASK);
			}
		}
		return R(MA_NONE, 0);
	case MAP_ITEMS:
		if (g_map_hit) {                  // the button's own little animation first
			if (g_map_t - g_map_hit > 24)
				map_go(MAP_WALK);
			return R(MA_NONE, 0);
		}
		if ((down & K_RIGHT) && g_sel < OWN_COUNT - 1) g_sel++;
		if ((down & K_LEFT) && g_sel > 0) g_sel--;
		if (g_sel != sel) {
			g_map_sel_t = g_map_t;
			audio_sfx(SFX_CURSOR);
		}
		if (down & (KEY_B | KEY_Y | KEY_START)) {
			map_go(MAP_WALK);
		} else if (down & KEY_A) {
			if (!item_use(g_sel)) {
				audio_sfx(SFX_BUMP);
			} else {
				audio_sfx(SFX_STOCK_USE);
				save_store();
				g_map_hit = g_map_t;
			}
		}
		return R(MA_NONE, 0);
	case MAP_COINS:
		if ((down & (K_LEFT | KEY_L)) && g_map_world > 1) { g_map_world--; audio_sfx(SFX_CURSOR); }
		if ((down & (K_RIGHT | KEY_R)) && g_map_world < 9) { g_map_world++; audio_sfx(SFX_CURSOR); }
		if (down & (KEY_B | KEY_START))
			map_go(MAP_MENU);
		return R(MA_NONE, 0);
	case MAP_SAVED:
		if ((down & (KEY_A | KEY_B)) && g_map_t > 30)
			map_go(MAP_WALK);
		return R(MA_NONE, 0);
	case MAP_ASK:
		if (down & K_LEFT) g_sel = 0;
		if (down & K_RIGHT) g_sel = 1;
		if (g_sel != sel)
			g_map_sel_t = g_map_t;
		if (g_map_t > 30) {
			if ((down & KEY_A) && g_sel == 1)
				return R(MA_TITLE, 0);
			if (down & (KEY_A | KEY_B))
				map_go(MAP_WALK);
		}
		return R(MA_NONE, 0);
	default:
		break;
	}
	int dx = 0, dy = 0;
	if (held & K_LEFT) dx = -1;     // held: keeps walking
	if (held & K_RIGHT) dx = 1;
	if (held & K_UP) dy = -1;
	if (held & K_DOWN) dy = 1;
	wm3d_update(dx, dy, d->progress);
	if (g_entering) {
		if (wm3d_entering())
			return R(MA_NONE, 0);
		g_entering = false;
		return R(MA_PLAY, g_course_sel);
	}
	if (wm3d_link())
		return R(MA_LINK, 0);
	if (wm3d_arrived())
		audio_sfx(SFX_MAP_STOP);
	if (!wm3d_idle())
		return R(MA_NONE, 0);
	int c = wm3d_course();
	if (c >= 0)
		g_course_sel = c;
	int a = world_start(d, g_course_sel), b = world_end(d, g_course_sel);
	if ((down & KEY_R) && b < d->ncourses &&
	    (g_config.all_open || wg_world_open(d->courses, d->ncourses, d->progress, world_of(d->courses[b]))))
		return R(MA_WORLD, b);
	if ((down & KEY_L) && a > 0)
		return R(MA_WORLD, world_start(d, a - 1));
	if ((down & KEY_A) && c >= 0) {
		audio_sfx(SFX_COURSE_IN);
		audio_sfx(SFX_LETS_GO);
		wm3d_enter();
		g_entering = true;
		return R(MA_NONE, 0);
	}
	if (down & KEY_START)
		map_go(MAP_MENU);
	if (down & KEY_Y) {
		map_go(MAP_ITEMS);
		g_map_hit = 0;
		audio_need(SFX_STOCK, SFX_STOCK_USE);
		audio_sfx(SFX_STOCK);
	}
	return R(MA_NONE, 0);
}

static MenuResult step(u32 down, u32 held, const MenuData *d)
{
	g_t++;
	(void)held;
	switch (g_id) {
	case MN_TITLE:
		if ((held & KEY_SELECT) && (down & KEY_START)) {
			menu_open(MN_DEBUG, d);
			return R(MA_NONE, 0);
		}
		if (down & (KEY_START | KEY_A)) {
			menu_open(MN_FILE, d);
		}
		if ((down & KEY_B) && !(held & KEY_SELECT))
			return R(MA_QUIT, 0);
		break;

	case MN_CREDIT:
		if (g_t > 30 && (down & (KEY_A | KEY_START | KEY_TOUCH))) {
			g_config.seen_credit = true;
			config_store();
			menu_open(MN_TITLE, d);
		}
		break;

	case MN_SETTINGS:
		if (g_about) {
			if (g_t > 20 && (down & (KEY_A | KEY_B | KEY_START)))
				g_about = false, g_t = 1000;
			break;
		}
		if (down & (K_UP | K_DOWN)) {
			g_sel = (g_sel + (down & K_UP ? 3 : 1)) % 4;
			g_set_sel_t = g_t;
		}
		if (g_sel == 0 && (down & (K_LEFT | K_RIGHT | KEY_A)))
			g_config.all_open = !g_config.all_open;
		if (g_sel == 1 || g_sel == 2) {
			int *v = g_sel == 1 ? &g_config.music : &g_config.sound;
			if ((down & (K_RIGHT | KEY_A)) && *v < 10) ++*v;
			if ((down & K_LEFT) && *v > 0) --*v;
			audio_volume(g_config.music, g_config.sound);
		}
		if (g_sel == 3 && (down & KEY_A))
			g_about = true, g_t = 0;
		if (g_sel != 3 && (down & (K_LEFT | K_RIGHT | KEY_A)))
			audio_sfx(SFX_CURSOR);
		if (down & (KEY_B | KEY_START)) {
			config_store();
			menu_open(MN_FILE, d);
		}
		break;

	case MN_FILE:
		return step_file(down, d);

	case MN_COURSE:
		return step_map(down, held, d);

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
		if (g_ask) {
			int was = g_ask_sel;
			g_ask_t++;
			if (down & K_LEFT) g_ask_sel = 0;
			if (down & K_RIGHT) g_ask_sel = 1;
			if (was != g_ask_sel) {
				g_ask_sel_t = g_ask_t;
				audio_sfx(SFX_CURSOR);
			}
			if (g_ask_t > 30 && (down & KEY_A) && g_ask_sel == 1)
				return R(MA_EXIT, 0);
			if (g_ask_t > 30 && (down & (KEY_A | KEY_B)))
				g_ask = 0;
			break;
		}
		if ((down & K_DOWN) && g_sel < 1) g_sel++;
		if ((down & K_UP) && g_sel > 0) g_sel--;
		if (down & (KEY_START | KEY_B))
			return R(MA_RESUME, 0);
		if (down & KEY_A) {
			if (g_sel == 0)
				return R(MA_RESUME, 0);
			g_ask = 63;
			g_ask_t = g_ask_sel = g_ask_sel_t = 0;
		}
		break;

	case MN_CLEAR:
		// the time bonus counts into the score; A skips the count, then continues
		if (g_clear_shown < d->time_bonus && g_t < 60)
			break;
		if (g_clear_shown < d->time_bonus) {
			if (g_clear_shown == 0)
				audio_sfx(SFX_COUNT_UP);
			g_clear_shown += 100;
			if (g_clear_shown > d->time_bonus)
				g_clear_shown = d->time_bonus;
			if (down & KEY_A)
				g_clear_shown = d->time_bonus;
			if (g_clear_shown == d->time_bonus)
				audio_sfx_stop(SFX_COUNT_UP);
			g_t = 100;
		} else if (g_t > 190 || (g_t > 110 && (down & (KEY_A | KEY_START)))) {
			return R(MA_CONTINUE, 0);       // by itself, as in the game
		}
		break;

	case MN_GAMEOVER:
		if (g_t > 300 || (g_t > 90 && (down & (KEY_A | KEY_START))))
			return R(MA_RETRY, 0);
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

MenuResult menu_update(u32 down, u32 held, const MenuData *d)
{
	MenuId id = g_id;
	int sel = g_sel, course = g_course_sel, confirm = g_fs, map = g_map, ask = g_ask;
	MenuResult r = step(down, held, d);
	if (r.act == MA_PLAY && id == MN_COURSE && wm3d_ready()) {
		;                             // heard already, when he set off
	} else if (r.act == MA_PLAY) {
		audio_sfx(SFX_COURSE_IN);
		audio_sfx(SFX_LETS_GO);
	} else if (g_id != id || r.act != MA_NONE || g_fs != confirm || g_map != map || g_ask != ask) {
		if (id == MN_TITLE && (down & (KEY_A | KEY_START)))
			audio_sfx(SFX_START);
		else if (down & KEY_B)
			audio_sfx(SFX_BACK);
		else if (down & (KEY_A | KEY_START | KEY_X | KEY_Y))
			audio_sfx(SFX_DECIDE);
	} else if (g_sel != sel || (g_course_sel != course && id != MN_COURSE)) {
		audio_sfx(SFX_CURSOR);
	}
	return r;
}

#define CREDIT "NSMBW 3DS\nMade by MiniBandit\ngithub.com/\nMiniBandit/NSMBW-3DS"

static void top_title(const MenuData *d)
{
	if (!d->scene)
		C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(0x18, 0x30, 0x70, 255));
	if (g_no_files) {
		// without the game's files every model, layout and map is missing, and
		// courses fall back to flat pictures: say so instead of looking broken
		txt(0, "Game files not found on the SD card", 200, 90, 0.6f, COL(255, 255, 255, 255), C2D_AlignCenter);
		txt(0, "Copy the disc's files to /nsmbw/files (make sd)", 200, 118, 0.45f, COL(255, 255, 255, 255), C2D_AlignCenter);
		return;
	}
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
	Layout *fresh = NULL;
	if (!g_seqbg)
		fresh = g_seqbg = layout_load("sdmc:/nsmbw/files/Layout/sequenceBG/sequenceBG.arc", NULL);
	if (!g_seqbg)
		return;
	if (fresh) {                // the hills and clouds come from an archive of their own
		static const char *const pic[7][2] = { { "P_BG0", "msk_BG00.tpl" }, { "P_BG1", "msk_BG10.tpl" }, { "P_BG2", "msk_BG20.tpl" },
			{ "P_BG3", "msk_BG30.tpl" }, { "P_BG4", "msk_BG40.tpl" }, { "P_BG5", "msk_BG50.tpl" }, { "P_cloud", "msk_cloud.tpl" } };
		for (int i = 0; i < 7; i++)
			layout_swap_texture(g_seqbg, pic[i][0], GAME_FILES "/Layout/textures/sequenceBGTexture.arc", pic[i][1]);
	}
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
	static const char *const hide[] = { "N_Multi_00", "N_MultiCoin_00", "P_arrow_00", NULL };
	for (int i = 0; hide[i]; i++)
		layout_set_visible(g_fsb, hide[i], false);
	layout_set_text(g_fsb, "T_title_00", msg_get(242));
	char b[48];
	snprintf(b, sizeof b, "X %s", msg_get(233));
	layout_set_text(g_fsb, "T_delete_01", b);
	snprintf(b, sizeof b, "Y  %s", msg_get(231));
	layout_set_text(g_fsb, "T_copy_00", b);
	snprintf(b, sizeof b, "B  %s", msg_get(107));
	layout_set_text(g_fsb, "T_back_00", b);
	layout_nudge(g_fsb, "N_titlePos_00", -SCREEN_SPREAD, 0);
	layout_nudge(g_fsb, "N_back", SCREEN_SPREAD, 0);
	layout_nudge(g_fsb, "P_copy_00", SCREEN_SPREAD, 0);
	layout_nudge(g_fsb, "P_delete_00", -SCREEN_SPREAD, 0);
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
		layout_set_text(g_df[i], "T_x_00", "x");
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
	if (g_fs_last_confirm != g_fs) {
		g_fs_confirm_t = g_t;
		g_fs_last_confirm = g_fs;
	}
	seq_background(cx, cy, 608 * FS_S, 456 * FS_S);
	Layout *B = g_fsb;
	static const int MSG[] = { 0, 235, 237, 239, 236, 238, 0 };
	int msg = g_fs == FS_DONE ? g_fs_msg : MSG[g_fs];
	bool info = g_fs != FS_PICK, ask = g_fs == FS_COPY_ASK || g_fs == FS_ERASE_ASK;
	layout_set_visible(B, "W_info_00", info);
	layout_set_visible(B, "N_buttonPos_00", ask);
	layout_set_visible(B, "P_copy_00", !info);
	layout_set_visible(B, "P_delete_00", !info);
	if (info) {
		layout_set_text(B, "T_info_00", msg_get(msg));
		layout_set_text(B, "T_info_01", msg_get(msg));
	}
	int a_in = layout_anim(B, "inWindow"), a_loop = layout_anim(B, "loopWindow"), a_files = layout_anim(B, "inFiles");
	int a_info = layout_anim(B, "inInfoWindow"), a_btn = layout_anim(B, "inButton");
	int anims[8], n = 0;
	float frames[8];
	int win_n = a_in >= 0 ? layout_anim_frames(B, a_in) : 0, loop_n = a_loop >= 0 ? layout_anim_frames(B, a_loop) : 0;
	if (g_t < win_n) {
		anims[n] = a_in; frames[n++] = (float)g_t;
	} else if (loop_n > 0) {
		anims[n] = a_loop; frames[n++] = (float)((g_t - win_n) % loop_n);
	}
	if (a_files >= 0) {
		anims[n] = a_files; frames[n++] = hold_frame(B, a_files, g_t);
	}
	int groups[8];
	for (int i = 0; i < n; i++)
		groups[i] = -1;
	int since = g_t - g_fs_confirm_t;
	if (info && a_info >= 0) { anims[n] = a_info; frames[n] = hold_frame(B, a_info, since); groups[n++] = -1; }
	if (ask && a_btn >= 0) {
		if (since < layout_anim_frames(B, a_btn)) {
			anims[n] = a_btn; frames[n] = (float)since; groups[n++] = -1;
		} else {
			int on = layout_anim(B, "onButton"), off = layout_anim(B, "offButon");
			int g0 = layout_group(B, "G00_noButton"), g1 = layout_group(B, "G01_yesButton");
			anims[n] = g_fs_btn == 0 ? on : off; frames[n] = hold_frame(B, anims[n], since); groups[n++] = g0;
			anims[n] = g_fs_btn == 1 ? on : off; frames[n] = hold_frame(B, anims[n], since); groups[n++] = g1;
		}
	}
	layout_pose_groups(B, n, anims, frames, groups);
	layout_draw(B, cx, cy, 608 * FS_S, 456 * FS_S);
	if (!info) {
		// the port's own settings: the Erase hint once more, level with Back
		static const char *const rest[] = { "N_titlePos_00", "P_base_00", "NfileSelect_00s", "P_copy_00", "N_back" };
		char b[48];
		for (int i = 0; i < 5; i++)
			layout_set_visible(B, rest[i], false);
		layout_set_text(B, "T_delete_01", "START  Settings");
		layout_draw(B, cx, cy + 121 * FS_S, 608 * FS_S, 456 * FS_S);
		snprintf(b, sizeof b, "X %s", msg_get(233));
		layout_set_text(B, "T_delete_01", b);
		for (int i = 0; i < 5; i++)
			layout_set_visible(B, rest[i], true);
	}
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
			snprintf(num, sizeof num, "%d", g_slot[i].lives);
			layout_set_text(D, "T_zanki_00", num);
		}
		int ao = layout_anim(D, "onDateFile"), ai = layout_anim(D, "idleDateFile"), af = layout_anim(D, "offDateFile");
		int dt = g_t - g_fs_sel_t[i], an[1], k = 0;
		float fr[1];
		if (i == g_sel && !ask && g_fs != FS_DONE) {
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

// What shows past the edge of a world's map: the colour of what is there.
static const u8 BEHIND[10][3] = {
	{ 0, 0, 0 }, { 0x66, 0xB8, 0xF8 }, { 0xE8, 0xBE, 0x62 }, { 0xF0, 0xF2, 0xFF },
	{ 0x08, 0x64, 0xA8 }, { 0x0C, 0x48, 0x28 }, { 255, 255, 255 }, { 0xA2, 0xF6, 0xFF },
	{ 0x82, 0, 0 }, { 0x18, 0x08, 0x20 },
};

static void top_course(const MenuData *d)
{
	sky(TOP_W, TOP_H);
	const u8 *far = BEHIND[wm3d_world() % 10];
	if (wm3d_ready())
		C2D_DrawRectSolid(0, 0, 0, TOP_W, TOP_H, COL(far[0], far[1], far[2], 255));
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
	int c = wm3d_idle() ? wm3d_course() : -1;
	const char *name = c >= 0 ? d->courses[c] : NULL;
	int since = g_t - g_map_open_t;
	if (g_map == MAP_COINS) {
		coins_draw(g_map_world, d->courses, d->ncourses, d->progress, g_map_t);
		return;
	}
	if (g_map == MAP_ITEMS) {
		stock_draw(save_stats()->items, g_sel, g_map_t, g_map_sel_t, g_map_hit, true);
		return;
	}
	mapui_draw(&(MapUi){ .lives = g_map == MAP_CONTINUE ? 0 : d->lives, .world = wm3d_world(), .course = name,
	                     .stars = c >= 0 ? d->progress[c] >> 1 : 0,
	                     .flag = name && d->flag_course && !strncmp(name, d->flag_course, 5), .t = since,
	                     .menu = g_map == MAP_MENU });
	if (g_map == MAP_MENU)
		mapmenu_draw(g_sel, g_map_t, g_map_sel_t, true);
	else if (g_map == MAP_ASK)
		ask_draw(61, true, g_sel, g_map_t, g_map_sel_t);
	else if (g_map == MAP_SAVED)
		ask_draw(52, false, 0, g_map_t, 0);
	else if (g_map == MAP_CONTINUE)
		continue_draw(g_continues, d->lives, g_map_t);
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

// The first start's window, and "About" in the settings.
static void top_credit(void)
{
	seq_background(200, 120, 608 * FS_S, 456 * FS_S);
	ask_text_draw(CREDIT, false, 0, g_t, 0);
}

// The settings: the file screen's title strip over its moving hills, and the
// map menu's window with its four buttons.
static void top_settings(void)
{
	seq_background(200, 120, 608 * FS_S, 456 * FS_S);
	char row[4][48];
	snprintf(row[0], sizeof row[0], g_config.all_open ? "Courses  All open" : "Courses  Story");
	snprintf(row[1], sizeof row[1], "Music  %d", g_config.music);
	snprintf(row[2], sizeof row[2], "Sounds  %d", g_config.sound);
	snprintf(row[3], sizeof row[3], "About");
	settings_draw((const char *const[4]){ row[0], row[1], row[2], row[3] }, g_sel, g_about ? 1000 : g_t, g_about ? 0 : g_set_sel_t);
	if (g_about)
		ask_text_draw(CREDIT, false, 0, g_t, 0);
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
	if (g_ask)
		ask_draw(g_ask, true, g_ask_sel, g_ask_t, g_ask_sel_t);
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
}

static void top_timeup(const MenuData *d)
{
	(void)d;
	dim(g_t < 20 ? g_t / 20.0f * 0.6f : 0.6f);
	draw_banner(EB_TIMEUP, "inTimeUp", "weitTimeUp");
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
	if (!overlay(g_id) && !(g_id == MN_TITLE && d->scene))
		C2D_TargetClear(top, COL(0x18, 0x30, 0x70, 255));
	screen_begin(top);
	r3d_state_2d();   // the sky behind the map must not write depth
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
	case MN_CREDIT:  top_credit(); break;
	case MN_SETTINGS: top_settings(); break;
	case MN_NONE:    break;
	}
	C2D_TargetClear(bot, COL(0, 0, 0, 255));   // it stays empty
	C2D_SceneBegin(bot);       // or the last picture stays on it
}
