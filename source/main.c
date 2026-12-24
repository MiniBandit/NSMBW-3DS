// NSMBW-3DS - main loop: level select, course areas, player, HUD.
//
// Every course area of the disc is converted by tools/mklevels.py into a
// level package in romfs (tiles, collision, sprites, entrances, zones);
// this file loads them, runs the player and the course sprites, and moves
// between areas through pipes.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <sys/stat.h>
#include <3ds.h>
#include <citro2d.h>
#include "level.h"
#include "falsewall.h"
#include "player.h"
#include "enemies.h"
#include "critters.h"
#include "audio.h"
#include "bits.h"
#include "house.h"
#include "housedraw.h"
#include "ice.h"
#include "yoshi.h"
#include "items.h"
#include "spr.h"
#include "objects.h"
#include "lifts.h"
#include "layout.h"
#include "menus.h"
#include "movie.h"
#include "staff.h"
#include "lockscreen.h"
#include "homeart.h"
#include "gxtex.h"
#include "u8arc.h"
#include "config.h"
#include "wmgraph.h"
#include "save.h"
#include "hud.h"
#include "screens.h"
#include "screen.h"
#include "stereo.h"
#include "gamefiles.h"
#include "unpack.h"
#include "r3d.h"
#include "rooftop.h"
#include "act3d.h"
#include "extras.h"
#include "bosses.h"
#include "bowser.h"
#include "airship.h"
#include "ui2.h"
#include "lower.h"
#include "demo.h"
#include "wm3d.h"

#define SCREEN_W 400   // top screen
#define SCREEN_H 240
#define MAX_LEVELS 300
#define PIPE_FRAMES 30       // going into a pipe, before the wipe

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

static u32 rgba_to_c2d(u32 rgba)
{
	return C2D_Color32(rgba >> 24, (rgba >> 16) & 0xFF, (rgba >> 8) & 0xFF, rgba & 0xFF);
}

// Player sprite, rendered offline from the game's own player model.
static void draw_player(const Player *p, float camX, float camY)
{
	static float phase;
	float x = p->x - camX, y = p->y - camY;
	if (act3d_player(p, x, y))
		return;
	float speed = fabsf(p->vx);
	int cell;
	// frame sets: small, big, fire
	int set = p->fire ? 2 : p->big ? 1 : 0;
	static const int DEAD[3] = { SPR_P_SMALL_DEAD, SPR_P_BIG_DEAD, SPR_P_FIRE_DEAD };
	static const int JUMP[3] = { SPR_P_SMALL_JUMP, SPR_P_BIG_JUMP, SPR_P_FIRE_JUMP };
	static const int FALL[3] = { SPR_P_SMALL_FALL, SPR_P_BIG_FALL, SPR_P_FIRE_FALL };
	static const int RUN[3] = { SPR_P_SMALL_RUN, SPR_P_BIG_RUN, SPR_P_FIRE_RUN };
	static const int WALK[3] = { SPR_P_SMALL_WALK, SPR_P_BIG_WALK, SPR_P_FIRE_WALK };
	static const int WAIT[3] = { SPR_P_SMALL_WAIT, SPR_P_BIG_WAIT, SPR_P_FIRE_WAIT };
	if (p->dead) {
		cell = DEAD[set];
	} else if (!p->on_ground) {
		cell = p->vy < 0 ? JUMP[set] : FALL[set];
	} else if (speed > 0.1f) {
		bool run = speed > 2.9f;
		phase += speed * (run ? 0.085f : 0.11f);
		int n = run ? SPR_P_SMALL_RUN_N : SPR_P_SMALL_WALK_N;
		int base = run ? RUN[set] : WALK[set];
		cell = base + ((int)phase) % n;
	} else {
		phase = 0;
		cell = WAIT[set];
	}
	if (p->star > 0) {   // star: cycle through bright colours
		static const u32 cols[4] = { 0xFF3030FF, 0xFF30FFFF, 0xFFFF30FF, 0xFFFF8030 };
		u32 c = cols[(p->star / 4) & 3];
		spr_draw_tint(cell, x, y, p->facing_left && !p->dead,
		              C2D_Color32(c & 0xFF, (c >> 8) & 0xFF, (c >> 16) & 0xFF, 0xFF), 0.45f);
	} else {
		spr_draw(cell, x, y, p->facing_left && !p->dead);
	}
}

static void record_clear(bool secret);
static void house_done(void);
static char g_msg[64];      // shown on the bottom screen (load errors etc.)
static u32 g_anim_frame;   // advances once per frame, drives tile animations

#define MAX_FIREBALLS 2
typedef struct { float x, y, vx, vy; int life; bool alive, ice, bounced; } Fireball;
static Fireball g_fb[MAX_FIREBALLS];


static int g_vw = SCREEN_W, g_vh = SCREEN_H;    // what is seen of the course; more in the credits

// A tile at the rim of the hole in a false wall: in pieces, each corner as see-through
// as the hole makes it there. dx, dy: from the middle of the hole.
static void draw_tile_open(const Level *lv, const Tex3DS_SubTexture *s, float px, float py, float dx, float dy, float r, float full)
{
	enum { N = 4, P = LV_TILE / N };
	float a[N + 1][N + 1];
	for (int j = 0; j <= N; j++)
		for (int i = 0; i <= N; i++)
			a[j][i] = falsewall_alpha(hypotf(dx + (float)(i * P), dy + (float)(j * P)), r);
	for (int j = 0; j < N; j++)
		for (int i = 0; i < N; i++) {
			float c[4] = { a[j][i], a[j][i + 1], a[j + 1][i], a[j + 1][i + 1] };
			if (c[0] + c[1] + c[2] + c[3] < 0.02f)
				continue;
			float w = (s->right - s->left) / N, h = (s->bottom - s->top) / N;
			Tex3DS_SubTexture sub = { P, P, s->left + w * (float)i, s->top + h * (float)j,
			                          s->left + w * (float)(i + 1), s->top + h * (float)(j + 1) };
			C2D_ImageTint tint;
			for (int k = 0; k < 4; k++)
				tint.corners[k] = (C2D_Tint){ C2D_Color32f(1, 1, 1, c[k]), 0 };
			C2D_DrawImageAt((C2D_Image){ lv->img.tex, &sub }, px + (float)(i * P), py + (float)(j * P), 0.0f, &tint, full, full);
		}
}

// Draw the visible part of one tile layer. With a player, the block it last
// bumped is drawn raised for a few frames.
static void draw_layer(const Level *lv, const u16 *map, int coin, int icx, int icy, bool blocks)
{
	int tx0 = icx / LV_TILE - 1, ty0 = icy / LV_TILE;      // a tile more at each side for the 3D shift
	float hx, hy, hr;
	bool hole = map == lv->map_l0 && falsewall_hole(&hx, &hy, &hr);
	float full = stereo_zoomed() < 1.0f ? 1.0f + 0.8f / LV_TILE : 1.0f;   // seen from further off, no gaps between them
	for (int ty = ty0; ty <= ty0 + g_vh / LV_TILE + 1; ty++) {
		if (ty < 0 || ty >= lv->h)
			continue;
		for (int tx = tx0; tx <= tx0 + g_vw / LV_TILE + 3; tx++) {
			if (tx < 0 || tx >= lv->w)
				continue;
			u16 cell = map[ty * lv->w + tx];
			if (cell == LV_EMPTY || cell == coin)     // objects_draw_coins()
				continue;
			cell = level_anim_cell(lv, cell, g_anim_frame);
			if (cell >= lv->ntiles)
				continue;
			float px = (float)(tx * LV_TILE - icx);
			float py = (float)(ty * LV_TILE - icy);
			float up, size;
			if (blocks && bits_bumped(tx, ty, &up, &size))
				continue;               // over its neighbours, below
			if (hole) {
				float dx = (float)(tx * LV_TILE) - hx, dy = (float)(ty * LV_TILE) - hy;
				float nx = clampf(0, dx, dx + LV_TILE), ny = clampf(0, dy, dy + LV_TILE);
				float fx = fmaxf(fabsf(dx), fabsf(dx + LV_TILE)), fy = fmaxf(fabsf(dy), fabsf(dy + LV_TILE));
				if (falsewall_alpha(hypotf(fx, fy), hr) <= 0)
					continue;                       // all of it is open
				if (nx * nx + ny * ny < hr * hr) {
					draw_tile_open(lv, &lv->subs[cell], px, py, dx, dy, hr, full);
					continue;
				}
			}
			C2D_Image img = { lv->img.tex, &lv->subs[cell] };
			C2D_DrawImageAt(img, px, py, 0.0f, NULL, full, full);
		}
	}
	int tx, ty;
	for (int i = 0; blocks && bits_bump_at(i, &tx, &ty); i++) {
		u16 cell = tx >= 0 && tx < lv->w && ty >= 0 && ty < lv->h ? map[ty * lv->w + tx] : LV_EMPTY;
		float up, size;
		if (cell == LV_EMPTY || (cell = level_anim_cell(lv, cell, g_anim_frame)) >= lv->ntiles || !bits_bumped(tx, ty, &up, &size))
			continue;
		C2D_Image img = { lv->img.tex, &lv->subs[cell] };
		C2D_DrawImageAt(img, (float)(tx * LV_TILE - icx) + 12 - 12 * size, (float)(ty * LV_TILE - icy) + 12 - 12 * size - up, 0.0f, NULL, size, size);
	}
}

// ------------------------------------------------------------ game state

typedef struct {
	Level lv;
	bool loaded;
	char course[8];          // "01-01"
	int goal;                // the goal pole just reached, -1 none
	int next_course;         // 1 + where the map goes on after the end of a world, 0 stays
	int area;
	CollMap cm;
	Player pl;
	Sprites spr;
	Critters crit;
	Items its;
	Objects objs;
	Extras ext;
	Bosses boss;
	Bowser bowser;
	Airship ship;
	Ice ice;
	Yoshi yoshi;
	int stars;               // star coins this course (bit per coin)
	bool cp_set;             // midway flag taken: respawn there
	int cp_area;
	float cp_x, cp_y;
	float camX, camY;
	bool vine_grows;         // out of a block just now
	bool on_lift_vine;       // cm.vine_* are a ladder's or an ivy's, own_vine the real one's
	float own_vine[3];
	bool new_area;           // models to load before the next draw
	bool new_course;         // and the old course's to drop first
	int zone;                // current_zone(): last zone the player was in
	int lives, coins, score, time_left, time_tick;
	int dead_timer, clear_timer;
	int leave;               // >0 going through a pipe or door: frames so far
	int leave_wipe;          // the wipe it ends with
	float leave_dx, leave_dy;    // how the player moves into the pipe, per frame
	int come_t;              // >0 coming out of a pipe
	bool leap;               // or leaping on board
	float come_dx, come_dy;
	bool come_after;         // the area being entered was reached through a pipe
	int saved_stars;         // star coins safe behind the midway flag
	int pending_area, pending_ent;
	int fade_in;             // >0 the area is being uncovered
	int in_wipe;             // with this wipe
	bool in_wipe_set;
	int time_bonus;          // points the time bonus gave at the goal
	bool lock_out;           // the first course is over on a console the build isn't for
	int want_menu;           // MenuId + 1 to open after this frame, 0 for none
	bool timeup;             // the time-up screen is open (Mario dies after it)
} Game;

static Game G;

// ------------------------------------------------------------ between scenes
// Cover the screen with a wipe, change the scene, show the course's card if one
// starts, uncover again.
typedef enum { GO_NONE, GO_COURSE, GO_MAP, GO_CONTINUE, GO_WORLD, GO_LINK, GO_TITLE, GO_FILE, GO_MOVIE, GO_ROOF } Go;
static struct { Go go; int arg, t; enum { T_IDLE, T_COVER, T_CARD, T_UNCOVER } phase; Wipe out, in; } T;

static void go_to(Go go, int arg, Wipe out, Wipe in)
{
	if (T.phase == T_COVER || T.phase == T_CARD)
		return;
	T.go = go;
	T.arg = arg;
	T.out = out;
	T.in = in;
	T.phase = T_COVER;
	T.t = 0;
}

// Lives, coins and score belong to the file.
static void keep_stats(void)
{
	SaveStats *st = save_stats();
	st->lives = G.lives;
	st->coins = G.coins;
	st->score = G.score + (G.clear_timer > 0 ? G.time_bonus : 0);
}

// What he is stays with him from one course to the next.
static void keep_power(void)
{
	save_stats()->power = G.pl.dead ? FORM_SMALL : G.pl.form;
}

static void take_stats(void)
{
	const SaveStats *st = save_stats();
	G.lives = st->lives > 0 ? st->lives : 5;
	G.coins = st->coins;
	G.score = st->score;
}

static float ground_below(float x, float y)
{
	float g = coll_ground(&G.cm, x, y - 24.0f, y + 24.0f * 16);
	return g;
}

// Put the player at entrance e of the current area, as if arriving through it.
// How far the console is turned to the right like a steering wheel, radians. The game
// asks the same of the Wii Remote.
static float console_tilt(void)
{
#ifdef DEMO
	return demo_tilt * 0.0174533f;
#else
	accelVector a;
	hidAccelRead(&a);
	return atan2f((float)a.x, hypotf((float)a.y, (float)a.z));
#endif
}

static void place_at_entrance(const LvEntrance *e, bool keep_big)
{
	bool big = G.pl.big;
	int form = keep_big ? G.pl.form : FORM_SMALL;
	int star = keep_big ? G.pl.star : 0;
	float x = e ? e->x + 24.0f : 48.0f;
	float y = e ? e->y : 0.0f;
	if (e) {
		switch (e->type) {
		case ENT_PIPE_DOWN:   // ceiling pipe: drop out underneath and fall
			y = e->y + 24.0f + (keep_big && big ? PLAYER_HEIGHT_BIG : PLAYER_HEIGHT);
			break;
		case ENT_PIPE_LEFT:
			x = e->x - 12.0f; y = e->y + 48.0f;
			break;
		case ENT_PIPE_RIGHT:
			x = e->x + 60.0f; y = e->y + 48.0f;
			break;
		case ENT_DOOR:        // doors are two tiles wide
			break;
		case ENT_NORMAL: case ENT_NORMAL1: default:
			x = e->x + 12.0f; y = e->y;
			break;
		case ENT_PIPE_UP:
			break;
		}
	}
	// He stands on the ground just below, if there is any: it may be a lift or a rock
	// that isn't a part of the map, so never further down than that. The rest he falls.
	bool drops = e && e->type == ENT_PIPE_DOWN;
	bool pipe = e && e->type >= ENT_PIPE_UP && e->type <= ENT_PIPE_RIGHT;
	// Leaps and vines start at the top of the entrance's tile, the rest have their feet
	// at its foot (table at 0x802ef188; the leaps in boss rooms are among the rest).
	bool below = e && (e->type == ENT_LEAP || e->type == ENT_LEAP_LEFT || e->type == ENT_VINE);
	if (e && !pipe && !below && e->type != ENT_DOOR)
		y += 24.0f;
	float g = below ? -1.0f : e && !pipe && e->type != ENT_DOOR ? coll_ground(&G.cm, x, y, y + 12.0f) : ground_below(x, y);
	// some are inside the pipe he then stands on (9-3)
	for (int up = 1; e && !pipe && !below && up <= 3 && coll_box_wall(&G.cm, x, y - 2, 6, 8); up++)
		g = y = floorf(y / 24.0f) * 24.0f - (fmodf(y, 24.0f) == 0 ? 24.0f : 0);
	if (below)
		;                                // still under the floor, or off the screen
	else if (g >= 0 && !(pipe && g > (drops ? y : y + 36.0f)))
		y = g;
	else if (!e)
		coll_find_spawn(&G.cm, &x, &y);
	if (e && pipe)
		objects_arrive(&G.objs, e->id);
	player_init(&G.pl, x, y);
	act3d_player_reset();
	player_set_form(&G.pl, form);
	G.pl.star = star;
	// out of the pipe by itself: start inside it
	G.come_t = 0;
	G.leap = e && (e->type == ENT_LEAP || e->type == ENT_LEAP2 || e->type == ENT_LEAP_LEFT);
	if (G.leap) {                    // 30 frames, then up through the deck (0x8013ed10)
		G.come_t = 30;
		G.come_dx = G.come_dy = 0;
		G.pl.facing_left = e->type == ENT_LEAP_LEFT;
		G.pl.on_ground = false;
		G.pl.jumped = true;
	}
	if (e && e->type == ENT_VINE) {  // 30 frames, then 95 units up a vine (0x8013eff0)
		G.come_t = 95;
		G.come_dx = 0;
		G.come_dy = -1.5f;
		G.pl.climb = CLIMB_VINE;
		G.pl.on_ground = false;
		G.cm.vine_x = G.pl.x;
		G.cm.vine_top = y - (95 + 80) * 1.5f;
		G.cm.vine_bottom = (float)(G.lv.h * LV_TILE);
	}
	if (e && e->type >= ENT_PIPE_UP && e->type <= ENT_PIPE_RIGHT) {
		const float STEP = 1.2f;
		G.come_t = e->type == ENT_PIPE_LEFT || e->type == ENT_PIPE_RIGHT ? 30 : (int)(G.pl.height / STEP) + 4;
		G.come_dx = e->type == ENT_PIPE_LEFT ? -STEP : e->type == ENT_PIPE_RIGHT ? STEP : 0;
		G.come_dy = e->type == ENT_PIPE_UP ? -STEP : e->type == ENT_PIPE_DOWN ? STEP : 0;
		G.pl.facing_left = e->type == ENT_PIPE_LEFT;
		G.pl.x -= G.come_dx * G.come_t;
		G.pl.y -= G.come_dy * G.come_t;
	}
}

#define POLE_HOLD 36      // goal_start, 18 frames at half speed, before the slide

static void snap_camera(void)
{
	G.camX = G.pl.x - (float)g_vw * 0.45f;
	G.camY = G.pl.y - (float)g_vh * 0.7f;
}

// Load an area of the current course. ent_id < 0: course start.
static bool unhandled_known(int t)
{
	return sprites_handles(t) || critters_handles(t) || objects_handles(t) || extras_handles(t) || bosses_handles(t) || bowser_handles(t) || yoshi_handles(t);
}

// The zone the player is in; outside every zone (falling into a pit) the last
// one, so the background doesn't change. -1 without zones.
static int current_zone(void)
{
	if (!G.lv.nzone)            // nothing loaded, or a course without any
		return G.zone = -1;
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (z)
		G.zone = (int)(z - G.lv.zone);
	else if (G.zone < 0 && G.lv.nzone)
		G.zone = 0;
	return G.zone;
}

// He dropped out of the bottom of the zone he was in, and there is no other below.
static bool below_zone(void)
{
	int k = current_zone();
	if (k < 0 || G.pl.y - G.pl.height <= G.lv.zone[k].y + G.lv.zone[k].h)
		return false;
	for (int i = 0; i < G.lv.nzone; i++) {
		const LvZone *z = &G.lv.zone[i];
		if (G.pl.x >= z->x && G.pl.x < z->x + z->w && G.pl.y >= z->y && G.pl.y < z->y + z->h)
			return false;
	}
	return true;
}

// Backgrounds belong to zones, so follow the player's (cheap if unchanged).
static void update_background(void)
{
	int z = current_zone();
	act3d_set_background(G.lv.zone_bg && z >= 0 ? G.lv.zone_bg[z] : NULL);
}

// Gives an area's memory back before the map or the next area loads.
static void end_roof(void)
{
	if (roof_on())
		g_vw = SCREEN_W, g_vh = SCREEN_H;
	roof_close();
}

static void drop_area(void)
{
	if (G.loaded)
		level_free(&G.lv);
	G.loaded = false;
	objects_exit();
	act3d_release_props();
	act3d_set_background(NULL);
	end_roof();
}

// Peach's castle, at the start of World 1
static bool in_castle(void) { return !strcmp(G.course, "01-41"); }

// The Toad houses: no clock, and nothing to die of
static House g_house;
static bool in_house(void) { int n = atoi(G.course + 3); return n >= 26 && n <= 29; }

// All of the room is seen while a game is on.
static void house_view(void)
{
	if ((g_house.kind != HOUSE_PANELS && g_house.kind != HOUSE_CANNONS) || !G.lv.nzone)
		return;
	g_vh = g_house.kind == HOUSE_PANELS ? 480 : 600;
#ifdef DEMO
	demo_log("room %d x %d", G.lv.zone[0].w, G.lv.zone[0].h);
#endif
	g_vw = g_vh * SCREEN_W / SCREEN_H;
}

static void leave_course(void)
{
	drop_area();
	bits_close();
	audio_free_music();
}

// The sounds of the enemies that are here, and of the form he is in
static int g_form_heard = -1;

static void area_sounds(const Level *lv)
{
	for (int i = 0; i < lv->nspr; i++)
		switch (lv->spr[i].type) {
		case 95: case 308: audio_need(SFX_HAMMER, SFX_HAMMER); break;
		case 94:  audio_need(SFX_BOOMERANG, SFX_BOOMERANG); break;
		case 101: case 269: audio_need(SFX_FUSE, SFX_FUSE); audio_need(SFX_BOMB, SFX_BOMB); break;
		case 232: audio_need(SFX_MECHA_UP, SFX_MECHA_UP); break;
		case 118: case 119: audio_need(SFX_BONES_BACK, SFX_BONES_BACK); break;
		case 272: audio_need(SFX_ICE_THAW, SFX_ICE_THAW); break;
		}
}

static void form_sounds(int form)
{
	if (form == g_form_heard)
		return;
	g_form_heard = form;
	if (form == FORM_PROPELLER)
		audio_need(SFX_PROP_UP, SFX_PROP_DRILL_LAND);
	if (form == FORM_PENGUIN)
		audio_need(SFX_BELLY, SFX_PENGUIN_SWIM);
	if (form == FORM_PENGUIN || form == FORM_ICE)
		audio_need(SFX_ICE_THAW, SFX_ICE_THAW);
}

static bool enter_area(int area, int ent_id, bool keep_big)
{
	screen_retry();
	char name[16];
	const char *err = NULL;
	snprintf(name, sizeof name, "%s-%d", G.course, area);
	g_vw = SCREEN_W, g_vh = SCREEN_H;
	bits_clear();
	drop_area();          // everything of the last area first: the tile sheet needs one big piece of memory
	audio_new_area();
	g_form_heard = -1;
	PROF(9, "level", G.loaded = level_load(&G.lv, name, &err));
	falsewall_enter(G.loaded ? &G.lv : NULL);
	if (!G.loaded) {
		snprintf(g_msg, sizeof g_msg, "%s: %s", name, err);
		return false;
	}
	G.area = area;
	G.zone = -1;
	lower_new_area();
	G.cm = (CollMap){ G.lv.coll, G.lv.heights, G.lv.w, G.lv.h, NULL, 0 };
	G.vine_grows = G.on_lift_vine = false;
	sprites_init(&G.spr, (const unsigned short *)G.lv.spr, G.lv.nspr,
	             sizeof(LvSprite) / 2);
	critters_init(&G.crit, &G.lv);
	items_init(&G.its);
	memset(g_fb, 0, sizeof g_fb);
	objects_init(&G.objs, &G.lv, G.stars, G.cp_set && G.cp_area == area);
	extras_init(&G.ext, &G.lv);
	bosses_init(&G.boss, &G.lv);
	bowser_init(&G.bowser, &G.lv);
	memset(&G.ship, 0, sizeof G.ship);
	ice_init(&G.ice, &G.spr, &G.crit, &G.objs);
	bool ride = keep_big && G.pl.ride && !G.pl.dead;
	yoshi_init(&G.yoshi, &G.lv, &G.spr, &G.crit, &G.objs, &G.its, ride);
	area_sounds(&G.lv);
	house_open(&g_house, &G.lv, (int)(svcGetSystemTick() % 6));
	house_preload(&g_house);
	house_view();
	extras_log_unhandled(&G.lv, name, unhandled_known);
	const LvEntrance *e = NULL;
	if (ent_id >= 0)
		e = level_entrance(&G.lv, ent_id);
	if (!e) {
		// course start: entrance 0, else the first normal entrance
		e = level_entrance(&G.lv, 0);
		for (int i = 0; !e && i < G.lv.nent; i++)
			if (G.lv.ent[i].type <= ENT_NORMAL1)
				e = &G.lv.ent[i];
		if (!e && G.lv.nent)
			e = &G.lv.ent[0];
	}
	place_at_entrance(e, keep_big);
	player_ride(&G.pl, ride);
	if (ent_id == AIRSHIP_ENTRANCE && airship_here(&G.lv)) {
		airship_start(&G.ship, &G.lv, &G.pl);
	}
	G.goal = -1;
	for (int i = 0; i < G.spr.ngoal; i++) {
		float g = coll_ground(&G.cm, G.spr.goal[i].x, G.spr.goal[i].y, (float)(G.lv.h * LV_TILE));
		if (g >= 0)
			G.spr.goal[i].y = g;
	}
	{       // the camera belongs where the player comes out, not inside the pipe
		float cx = G.come_dx * G.come_t, cy = G.come_dy * G.come_t;
		snap_camera();
		G.camX += cx;
		G.camY += cy;
	}
	G.new_area = true;
	if (!G.in_wipe_set)
		G.in_wipe = WIPE_CIRCLE;
	G.in_wipe_set = false;
	G.fade_in = wipe_len(G.in_wipe, false);
	points_clear();
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (!z && G.lv.nzone)
		z = &G.lv.zone[0];
	audio_play_music(z ? z->music : 0, false);
	return true;
}

// The menus' own music. It only starts a track when the screen changes.
static void menu_music(void)
{
	static int last = -1;
	int id = -1;
	switch (menu_current()) {
	case MN_TITLE:  id = MUSIC_TITLE; break;
	case MN_SETTINGS:
	case MN_FILE:   id = MUSIC_MENU; break;
	case MN_COURSE: id = wm3d_world() > 0 ? MUSIC_MAP + wm3d_world() : -1; break;
	default: break;
	}
	if (id > 0 && id != last)
		audio_play_music(id, false);
	last = id;
}

// Start (or restart) a course. After a death with the midway flag taken,
// play resumes at the flag.
#define TITLE_COURSE "01-40"
#define LOCK_FREE "01-01"      // the course a locked build still plays

static bool start_course(const char *course, bool fresh)
{
	if (lock_locked() && strncmp(course, LOCK_FREE, 5) && strncmp(course, TITLE_COURSE, 5)) {
		G.lock_out = true;
		return false;
	}
	wm3d_close();           // the map and a course do not both fit comfortably; it reopens by itself
	bits_open();
	snprintf(G.course, sizeof G.course, "%.5s", course);
	act3d_set_world(atoi(course));
	if (fresh) {
		G.new_course = true;
		G.cp_set = false;
		G.saved_stars = 0;
	}
	G.stars = G.saved_stars;
	G.time_tick = 0;
	G.dead_timer = G.clear_timer = G.leave = G.come_t = 0;
	if (G.cp_set) {
		if (!enter_area(G.cp_area, -1, false))
			return false;
		float y = G.cp_y;
		float g = coll_ground(&G.cm, G.cp_x, y - 48.0f, y + 24.0f * 16);
		player_init(&G.pl, G.cp_x, g >= 0 ? g : y);
		act3d_player_reset();
		snap_camera();
	} else if (!enter_area(1, -1, false)) {
		return false;
	}
	if (strcmp(course, TITLE_COURSE) && !staff_on()) {
		SaveStats *st = save_stats();
		player_set_form(&G.pl, st->power);
		if (st->star) {
			G.pl.star = 600;
			st->star = false;
		}
	}
	G.time_left = G.lv.time_limit;
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (!z && G.lv.nzone)
		z = &G.lv.zone[0];
	PROF(10, "music", audio_play_music(z ? z->music : 0, true));   // from the intro
	return true;
}

static void play_zone_music(bool intro)
{
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (!z && G.lv.nzone)
		z = &G.lv.zone[0];
	audio_play_music(z ? z->music : 0, intro);
}

// Is the player trying to go into an entrance (pipe) right now?
static const LvEntrance *pipe_under_player(u32 held)
{
	const Player *p = &G.pl;
	for (int i = 0; i < G.lv.nent; i++) {
		const LvEntrance *e = &G.lv.ent[i];
		if (e->flags & 0x80)
			continue;
		float ex = e->x, ey = e->y;
		switch (e->type) {
		case ENT_PIPE_UP:     // stand on top, press down
			if ((held & KEY_DOWN) && p->on_ground &&
			    p->x >= ex + 6 && p->x <= ex + 42 && fabsf(p->y - ey) < 10)
				return e;
			break;
		case ENT_PIPE_DOWN:   // under a ceiling pipe, press up
			if ((held & KEY_UP) &&
			    p->x >= ex + 6 && p->x <= ex + 42 &&
			    p->y - p->height <= ey + 34 && p->y - p->height >= ey)
				return e;
			break;
		case ENT_PIPE_LEFT:   // pipe opening to the left: walk right into it
			if ((held & KEY_RIGHT) && p->on_ground &&
			    fabsf(p->x - ex) < 14 && fabsf(p->y - (ey + 48)) < 14)
				return e;
			break;
		case ENT_PIPE_RIGHT:
			if ((held & KEY_LEFT) && p->on_ground &&
			    fabsf(p->x - (ex + 48)) < 14 && fabsf(p->y - (ey + 48)) < 14)
				return e;
			break;
		}
	}
	return NULL;
}

// ------------------------------------------------------------ fireballs


static bool g_threw;         // a fireball left this step

static void update_fireballs(Player *pl, u32 down)
{
	bool ice = player_icy(pl);
	if ((pl->fire || ice) && !pl->ride && !pl->dead && !pl->carry && !pl->belly && (down & (KEY_B | KEY_Y))) {
		for (int i = 0; i < MAX_FIREBALLS; i++) {
			Fireball *f = &g_fb[i];
			if (f->alive)
				continue;
			float d = pl->facing_left ? -1.0f : 1.0f;
			*f = (Fireball){ pl->x + d * 10.0f, pl->y - 22.0f, d * 5.4375f, 4.5f, 150, true, ice };
			if (ice)                  // down in front of him (0x801240b0)
				f->vx = d * 3.6f * 1.5f, f->vy = 3.0f * 1.5f;
			audio_sfx(ice ? SFX_THROW_ICE : SFX_FIRE);
			g_threw = true;
			break;
		}
	}
	for (int i = 0; i < MAX_FIREBALLS; i++) {
		Fireball *f = &g_fb[i];
		if (!f->alive)
			continue;
		if (--f->life <= 0) {
			f->alive = false;
			if (f->ice)
				bits_fx(FX_ICE_MISS, f->x, f->y - 5.0f);
			continue;
		}
		float nx = f->x + f->vx;
		if (coll_box_wall(&G.cm, nx, f->y, 4.0f, 8.0f) && coll_box_wall(&G.cm, nx, f->y - 6.0f, 4.0f, 8.0f)) {
			f->alive = false;
			if (f->ice) {
				bits_fx(FX_ICE_MISS, f->x, f->y - 5.0f);
				audio_sfx(SFX_ICE_MISS);
			}
			continue;
		}
		f->x = nx;
		if (f->bounced) {
			float slow = f->vx < 0 ? -1.5f * 1.5f : 1.5f * 1.5f;
			f->vx += clampf(slow - f->vx, -0.06f, 0.06f);
			f->vy = fminf(f->vy + 0.15f * 1.5f, 4.5f);
		} else {
			f->vy = fminf(f->vy + 0.65625f, 6.0f);     // the game's 0.4375, falling at most 4
		}
		float g = coll_ground(&G.cm, f->x, f->y, f->y + f->vy + 2.0f);
		if (g >= 0 && f->vy > 0) {   // bounce along the ground
			f->y = g;
			f->vy = -6.0f;
			if (f->ice && f->bounced) {
				f->alive = false;
				bits_fx(FX_ICE_MISS, f->x, f->y - 5.0f);
				audio_sfx(SFX_ICE_MISS);
				continue;
			}
			if (f->ice) {              // once, in a high arch, slower and slower (0x80124250)
				float d = f->vx < 0 ? -1.0f : 1.0f, run = pl->vx * d / 1.5f;
				run = run < -0.75f ? -0.7875f + 0.6f * (run + 0.75f) : 1.05f * fminf(run, 0.75f) + 0.6f * fmaxf(run - 0.75f, 0);
				f->vx = d * 1.5f * (3.0f + run);
				f->vy = -3.7f * 1.5f;
				f->bounced = true;
			}
		} else {
			f->y += f->vy;
		}
		if (f->y > G.lv.h * LV_TILE + 24 || f->x < G.camX - 40 || f->x > G.camX + SCREEN_W + 40) {
			f->alive = false;
			continue;
		}
		if (f->ice) {
			if (ice_ball(&G.ice, f->x, f->y - 5.0f, 6.0f) || extras_hit(&G.ext, f->x, f->y - 5.0f, 6.0f) ||
			    bosses_hit(&G.boss, f->x, f->y - 5.0f, 6.0f, true) || bowser_hit(&G.bowser, f->x, f->y - 5.0f, 6.0f)) {
				f->alive = false;
				bits_fx(FX_ICE_MISS, f->x, f->y - 5.0f);
			}
			continue;
		}
		if (ice_fire(&G.ice, f->x, f->y - 5.0f, 6.0f) ||
		    sprites_hit(&G.spr, f->x, f->y - 5.0f, 6.0f) ||
		    critters_hit(&G.crit, f->x, f->y - 5.0f, 6.0f) ||
		    objects_hit(&G.objs, f->x, f->y - 5.0f, 6.0f) ||
		    extras_hit(&G.ext, f->x, f->y - 5.0f, 6.0f) ||
		    bosses_hit(&G.boss, f->x, f->y - 5.0f, 6.0f, false) || bowser_hit(&G.bowser, f->x, f->y - 5.0f, 6.0f)) {
			f->alive = false;
			bits_fx(FX_FIREBALL_HIT, f->x, f->y - 5.0f);
			points_add(f->x, f->y - 16.0f, 200);
			G.score += 200;
		}
	}
}

// Of triangles: citro2d's own circles come out square between the 3D passes.
static void disc(float x, float y, float r, u32 c)
{
	for (int i = 0; i < 10; i++) {
		float a = (float)i * 0.6283185f, b = a + 0.6283185f;
		C2D_DrawTriangle(x, y, c, x + r * cosf(a), y + r * sinf(a), c, x + r * cosf(b), y + r * sinf(b), c, 0);
	}
}

static void draw_fireballs(float camX, float camY)
{
	for (int i = 0; i < MAX_FIREBALLS; i++) {
		const Fireball *f = &g_fb[i];
		if (!f->alive)
			continue;
		float x = f->x - camX, y = f->y - 5.0f - camY;
		if (bits_fire(f->ice ? FIRE_ICE : FIRE_MARIO, f->x, f->y - 5.0f))
			continue;
		float t = (f->life & 7) * 0.785f;
		disc(x, y, 6.0f, f->ice ? C2D_Color32(0x40, 0xA0, 0xF0, 0xFF) : C2D_Color32(0xE8, 0x40, 0x10, 0xFF));
		disc(x + cosf(t) * 1.5f, y + sinf(t) * 1.5f, 3.5f, f->ice ? C2D_Color32(0xE0, 0xF8, 0xFF, 0xFF) : C2D_Color32(0xFF, 0xD0, 0x40, 0xFF));
	}
}

// What comes out of the block at that tile.
static void block_gives(int kind, int tx, int ty)
{
	Player *pl = &G.pl;
	if (kind == ITEM_COIN || kind == ITEM_COINS) {
		audio_sfx(SFX_COIN);
		bits_coin(tx, ty);
		G.coins++;
		G.score += 200;
	} else if (kind == ITEM_VINE) {     // grows until something is in its way
		G.cm.vine_x = (float)tx * LV_TILE + 12;
		G.cm.vine_top = G.cm.vine_bottom = (float)ty * LV_TILE;
		G.vine_grows = true;
		audio_sfx(SFX_ITEM);
	} else if (kind == ITEM_SPRING) {
		objects_add_spring(&G.objs, tx, ty);
		audio_sfx(SFX_ITEM);
	} else {
		items_spawn(&G.its, tx, ty, !pl->facing_left, kind);
		audio_sfx(kind == ITEM_PROPELLER ? SFX_ITEM_PROP : kind == ITEM_EGG ? SFX_YOSHI_EGG : SFX_ITEM);
	}
}

static void vine_step(void)
{
	if (!G.vine_grows)
		return;
	G.cm.vine_top -= 3.0f;
	int tx = (int)(G.cm.vine_x / LV_TILE), ty = (int)(G.cm.vine_top / LV_TILE) - 1;
	const LvZone *z = level_zone_at(&G.lv, G.cm.vine_x, G.cm.vine_bottom);
	int t = ty < 0 ? C_SOLID : tx < G.lv.w ? G.lv.coll[ty * G.lv.w + tx] & 0x0F : C_EMPTY;
	if (t == C_SOLID || t == C_BRICK || t == C_QBLOCK || (z && G.cm.vine_top < z->y))
		G.vine_grows = false;
}

// The models of what the area's blocks hold, before he needs them.
static void blocks_preload(void)
{
	bool form[FORM_COUNT] = { false }, egg = false;
	const Player big = { .big = true };
	for (int i = 0; i < G.lv.w * G.lv.h; i++)
		if (((G.lv.coll[i] & 0x0F) == C_QBLOCK || (G.lv.coll[i] & 0x0F) == C_HIDDEN) && G.lv.coll[i] != POW_TILE) {
			int k = block_item(G.lv.coll[i] >> 8, &big), f = items_form(k);
			egg |= k == ITEM_EGG;
			if (f >= 0)
				form[f] = true;
		}
	int kept = save_stats()->reserve ? items_form(save_stats()->reserve - 1) : -1;
	if (kept >= 0)
		form[kept] = true;
	for (int i = FORM_MINI; i < FORM_COUNT; i++)
		if (form[i] || G.pl.form == i)
			act3d_form_preload(i);
	yoshi_preload(&G.yoshi, egg);
	if (form[FORM_PROPELLER]) act3d_prop_preload(A3_PROPELLER);
	if (form[FORM_ICE]) act3d_prop_preload(A3_ICE);
	if (form[FORM_PENGUIN]) act3d_prop_preload(A3_PENGUIN);
	if (form[FORM_MINI]) act3d_prop_preload(A3_MINI);
}

// He takes something to wear. A mushroom is only of use to the small ones.
static void take_form(int form)
{
	Player *pl = &G.pl;
	if (form < 0)
		return;
	if (form == pl->form || (form == FORM_BIG && pl->big)) {
		audio_sfx(SFX_GOT_AGAIN);
		return;
	}
	player_set_form(pl, form);
	audio_sfx(form == FORM_MINI ? SFX_CHANGE_MINI : form == FORM_PROPELLER ? SFX_CHANGE_PROP : form == FORM_PENGUIN ? SFX_CHANGE_PENGUIN : SFX_GROW);
}

// He took an item: what he has no use for goes into the reserve, and so does a suit he
// changes for another. Like on the DS, a mushroom only goes there while it is empty, and
// the big Mario's own mushroom is not kept.
static void fill_reserve(int before, bool was_big, int got)
{
	SaveStats *st = save_stats();
	int form = items_form(got);
	if (form < 0)
		return;
	int keep = form == before || (form == FORM_BIG && was_big) ? got : before == FORM_BIG ? -1 : form_item(before);
	if (keep < 0 || (keep == ITEM_MUSHROOM && st->reserve))
		return;
	st->reserve = keep + 1;
}

// ------------------------------------------------------------ one frame

// What he does himself, apart from the jumps: his feet, his voice, the water.
static void player_sounds(const Player *pl, bool swam, u32 ev)
{
	static bool ground = true, carry;
	static int throw_t;
	int step = act3d_step(pl), kind = pl->on_ground ? player_ground(pl, &G.cm) : 0;
	if (step)
		audio_sfx(kind == GROUND_SNOW ? SFX_STEP_SNOW : kind == GROUND_QUICKSAND ? SFX_STEP_SAND : step == 1 ? SFX_STEP : SFX_STEP_L);
	if (pl->on_ground && !ground && !pl->in_water && !(ev & PLAYER_EV_LAND))
		audio_sfx(SFX_TOUCHDOWN);
	form_sounds(pl->form);
	audio_sfx_while(SFX_BRAKE, pl->skid && pl->on_ground);
	if (pl->in_water != swam) {
		audio_sfx(pl->in_water ? SFX_SPLASH : SFX_SPLASH_OUT);
		bits_fx(FX_SPLASH, pl->x, G.objs.water_y >= 0 ? G.objs.water_y : pl->y);
	}
	if (pl->carry && !carry)
		audio_sfx(SFX_VOICE_LIFT);
	if (pl->throw_t > 0 && throw_t <= 0)
		audio_sfx(SFX_VOICE_THROW);
	ground = pl->on_ground;
	carry = pl->carry;
	throw_t = pl->throw_t;
}

// What the enemies did: their sounds, effects and points.
static void enemy_shouts(void)
{
	for (int i = 0; i < g_nshout; i++) {
		const Shout *s = &g_shout[i];
		bool life = s->score < 0;
		if (s->sfx >= 0 && s->x > G.camX - 60 && s->x < G.camX + (float)g_vw + 60)
			audio_sfx(life ? SFX_ONEUP : s->sfx);
		if (s->fx >= 0)
			bits_fx((BitFx)s->fx, s->x, s->y);
		if (life && G.lives < 99)
			G.lives++;
		if (s->score > 0)
			G.score += s->score;
		if (s->score)
			points_add(s->x, s->y - 8.0f, life ? 0 : s->score);
	}
	g_nshout = 0;
}

// While he is coming in, everything else goes on moving, but nothing can touch him.
static void world_alone(void)
{
	Player ghost = G.pl;
	ghost.dead = true;
	ghost.on_ground = false;
	objects_move(&G.objs, &ghost, G.camX, G.camY);
	G.cm.mv = G.objs.mv;
	G.cm.nmv = G.objs.nmv;
	G.cm.nets = G.objs.gim.nets;
	G.cm.nnets = G.objs.gim.nnets;
	sprites_update(&G.spr, &G.cm, &ghost, G.camX);
	G.crit.water_y = G.objs.water_y;
	critters_update(&G.crit, &G.spr, &G.cm, &ghost, G.camX);
}

// The view at the pole is the Wii's: as wide as a television's, the pole 32 units right of
// its middle, so that the whole fort is in it. On this screen that takes stepping back.
#define GOAL_VIEW_W 640
#define GOAL_VIEW_STEPS 60

static void goal_camera(float gx, float ground)
{
	float t = (float)(g_vw - SCREEN_W) / (GOAL_VIEW_W - SCREEN_W), at = (ground - G.camY) / (float)g_vh;
	if (t < 1.0f) {
		int w = g_vw + (GOAL_VIEW_W - SCREEN_W) / GOAL_VIEW_STEPS;
		float left = GOAL_VIEW_STEPS * (1.0f - t);          // steps to go, this one too
		float to = gx - 48.0f - GOAL_VIEW_W / 2;
		G.camX += (to - G.camX) / left;
		g_vw = w;
		g_vh = w * SCREEN_H / SCREEN_W;
		G.camY = ground - at * (float)g_vh;
	}
}

// The last two figures of the time alike: so many fireworks over the fort, 28 frames apart,
// the last one with a picture. Where from: the middle of its roof (that much is a guess).
static struct { int n, left, wait, colour; } g_works;

static void fireworks_step(float x, float y)
{
	static const s8 P[45][2] = {
		{ 0, 16 },
		{ 64, 16 }, { -64, 16 },
		{ 0, 16 }, { 64, 16 }, { -64, 16 },
		{ 0, 16 }, { -32, 8 }, { 64, 24 }, { -64, 32 },
		{ 0, 16 }, { -32, 8 }, { 80, 24 }, { 32, 24 }, { -64, 32 },
		{ 0, 16 }, { 64, 32 }, { -32, 8 }, { 80, 24 }, { 32, 8 }, { -64, 32 },
		{ 0, 16 }, { 64, 24 }, { -16, 16 }, { 80, 16 }, { -32, 8 }, { 32, 8 }, { -64, 32 },
		{ 0, 16 }, { 48, 24 }, { -32, 32 }, { 16, 16 }, { 80, 16 }, { -32, 8 }, { 32, 8 }, { -64, 32 },
		{ 0, 16 }, { 48, 40 }, { -32, 40 }, { 80, 16 }, { 0, 16 }, { 16, 32 }, { -32, 8 }, { 80, 16 }, { -64, 32 },
	};
	static const BitFx COLOUR[4] = { FX_FIREWORK_Y, FX_FIREWORK_B, FX_FIREWORK_G, FX_FIREWORK_P };
	if (g_works.left <= 0 || --g_works.wait > 0)
		return;
	const s8 *p = P[g_works.n * (g_works.n - 1) / 2 + --g_works.left];
	x += p[0] * 1.5f;
	y -= p[1] * 1.5f;
	if (g_works.left) {
		bits_fx(COLOUR[g_works.colour++ & 3], x, y);
		audio_sfx(SFX_FIREWORK);
	} else {
		bits_fx(g_works.n <= 3 ? FX_FIREWORK_1UP : FX_FIREWORK_K, x, y);
		audio_sfx(SFX_FIREWORK_END);
	}
	g_works.wait = 28;
}

static void goal_act(Player *pl, int what)
{
	pl->goal = what;
	pl->goal_t = 0;
}

// Off the pole's base and into the fort, in the game's order and at its speeds. How
// long he looks to the front before the cap, and just where he lands, are not known.
static void goal_step(Player *pl, float gx, float ground)
{
	const float LAND = gx + 96.0f * 1.5f, DOOR = gx + 168.0f;
	pl->goal_t++;
	switch (pl->goal) {
	case GOAL_POSE:
		if (pl->goal_t >= 20) {
			goal_act(pl, GOAL_HOP);
			pl->on_ground = false;
			pl->vy = -4.928f * 1.5f;
		}
		break;
	case GOAL_HOP:
		pl->x = fminf(pl->x + (LAND - (gx - 8.0f)) / 38.0f, LAND);
		pl->y += pl->vy;
		pl->vy = fminf(pl->vy + 0.28f * 1.5f, 4.0f * 1.5f);
		if (pl->vy > 0 && pl->y >= ground) {
			pl->y = ground;
			pl->vy = 0;
			pl->on_ground = true;
			goal_act(pl, GOAL_LANDED);
		}
		break;
	case GOAL_LANDED:
		if (pl->goal_t >= 20)
			goal_act(pl, GOAL_FRONT);
		break;
	case GOAL_FRONT:
		if (pl->goal_t >= 20)
			goal_act(pl, GOAL_CAP);
		break;
	case GOAL_CAP:
		if (pl->goal_t >= 131)
			goal_act(pl, GOAL_WALK);
		break;
	default:
		pl->vx = pl->x < DOOR ? 1.95f * 1.5f : 0;
		pl->x += pl->vx;
		if (pl->x >= DOOR) {
			fireworks_step(gx + 168.0f, ground - 97.0f * 1.5f);
			if (G.clear_timer > 40 && (!g_works.n || !g_works.left))
				G.clear_timer = g_works.n ? 60 : 40;
			else if (g_works.left && G.clear_timer < 60)
				G.clear_timer = 60;
			if (g_works.n && !g_works.left)
				g_works.n = 0;
		}
		break;
	}
}

static void course_beaten(void)
{
	G.clear_timer = 240;
	G.time_bonus = G.time_left * 50;
	record_clear(false);
	audio_play_music(atoi(G.course + 3) >= 24 ? MUSIC_CASTLE_CLEAR : MUSIC_TOWER_CLEAR, true);
}

// The false wall the player is behind opens around him.
static void update_wall(void)
{
	if (G.loaded)
		falsewall_update(&G.lv, G.zone, G.pl.x, G.pl.y, G.pl.height, G.pl.form == FORM_MINI, G.pl.form == FORM_SMALL);
}

static void update_play(u32 held, u32 down)
{
	Player *pl = &G.pl;
	Level *lv = &G.lv;
	const int MW = lv->w, MH = lv->h;
	u32 ev = 0;

	if (G.leave > 0) {
		// into the pipe, then the wipe, then load the destination
		int before_wipe = G.leave_dx || G.leave_dy ? PIPE_FRAMES : 0;
		G.leave++;
		if (G.leave <= PIPE_FRAMES * 2) {
			pl->x += G.leave_dx;
			pl->y += G.leave_dy;
		}
		if (G.leave > before_wipe + wipe_len(G.leave_wipe, true)) {
			G.leave = 0;
			G.in_wipe = G.leave_wipe;
			G.in_wipe_set = true;
			int area = G.pending_area ? G.pending_area : G.area;
			if (!enter_area(area, G.pending_ent, true))
				enter_area(G.area, -1, true);
		}
		return;
	}
	if (G.fade_in > 0)
		G.fade_in--;
	if (staff_on() && !staff_step()) {
		go_to(GO_MOVIE, MOVIE_AFTER, WIPE_CIRCLE, WIPE_CIRCLE);
		return;
	}

	if (roof_on()) {
		float to;
		bool looks;
		if (!roof_step(pl->x, &to, &looks))
			go_to(GO_MAP, 0, WIPE_CIRCLE, WIPE_CIRCLE);
		pl->looks = looks && pl->vx == 0;
		player_update(pl, &G.cm, pl->x < to ? KEY_DRIGHT : 0, 0);
		if (pl->x > to)
			pl->x = to;
		return;
	}

	if (G.ship.on && G.clear_timer == 0) {
		u32 keys;
		G.cm.mv = G.objs.mv;
		if (G.ship.deck)                 // a boss's floor stays as it was
			G.cm.nmv = G.objs.nmv = airship_movers(&G.ship, G.objs.mv, 0, MAX_MOVERS);
		if (G.leap) {
			if (G.come_t > 0) {
				if (G.fade_in < 30 && --G.come_t == 0)
					pl->vx = 0.75f, pl->vy = -7.5f, audio_sfx(SFX_JUMP);
			} else if (!player_leap_in(pl)) {
				G.leap = false;
			}
			return;
		}
		bits_step();
		points_step();
		if (!airship_step(&G.ship, pl, &keys))
			course_beaten();
		player_update(pl, &G.cm, keys, 0);
		return;
	}

	if (G.dead_timer > 0) {
		// the classic death hop: pause, jump up, fall off the screen
		if (G.dead_timer < 75) {
			G.pl.vy += 0.4f;
			G.pl.y += G.pl.vy;
		} else if (G.dead_timer == 75) {
			G.pl.vy = -7.5f;
		}
		if (--G.dead_timer == 0) {
			if (--G.lives <= 0) {
				G.lives = 0;
				audio_stop_music();
				G.want_menu = MN_GAMEOVER + 1;
			} else {
				go_to(GO_MAP, 0, WIPE_BOWSER, WIPE_CIRCLE);
			}
		}
		return;
	}
	if (G.clear_timer > 0) {
		bits_step();
		points_step();
		if (G.goal >= 0)
			goal_camera(G.spr.goal[G.goal].x, G.spr.goal[G.goal].y);
		if (pl->pole > 0) {
			float foot = G.spr.goal[G.goal].y - LV_TILE;     // on top of the pole's base
			pl->pole++;
			if (pl->pole == POLE_HOLD)
				audio_sfx(SFX_GOAL_FLAG);
			if (pl->pole <= POLE_HOLD) {
				;                        // takes hold first
			} else if (pl->y < foot) {
				pl->y = fminf(pl->y + 1.9f * 1.5f, foot);
				points_move(0, 1.9f * 1.5f);
			} else if (pl->pole > POLE_HOLD + 60 + 10) {   // the flag is down too
				pl->pole = 0;
				goal_act(pl, GOAL_POSE);
			}
		} else if (G.goal >= 0) {
			goal_step(pl, G.spr.goal[G.goal].x, G.spr.goal[G.goal].y);
		} else {
			player_update(pl, &G.cm, 0, 0);
		}
		if (--G.clear_timer == 0) {
			if (lock_locked())
				G.lock_out = true;
			else
				G.want_menu = MN_CLEAR + 1;
		}
		return;
	}

	bits_step();
	points_step();
	if (G.leap) {
		if (G.come_t > 0) {
			if (G.fade_in < 30 && --G.come_t == 0) {
				pl->vx = pl->facing_left ? -0.75f : 0.75f;
				pl->vy = -7.5f;
				audio_sfx(SFX_JUMP);
			}
		} else if (!player_leap_in(pl)) {
			G.leap = false;
		}
		world_alone();
		return;
	}
	if (G.come_t > 0) {              // out of a pipe
		if (G.fade_in < 30) {
			pl->x += G.come_dx;
			pl->y += G.come_dy;
			if (pl->climb)
				pl->vy = G.come_dy;
			if (--G.come_t == 0)
				pl->vx = pl->vy = 0;
		}
		world_alone();
		return;
	}
	const LvEntrance *pipe = G.fade_in ? NULL : pipe_under_player(held);
	if (pipe) {
		G.pending_area = pipe->dest_area;
		G.pending_ent = pipe->dest_id;
		G.leave = 1;
		G.leave_dx = pipe->type == ENT_PIPE_LEFT ? 0.9f : pipe->type == ENT_PIPE_RIGHT ? -0.9f : 0;
		G.leave_dy = pipe->type == ENT_PIPE_UP ? 1.6f : pipe->type == ENT_PIPE_DOWN ? -1.6f : 0;
		G.leave_wipe = pipe->type == ENT_PIPE_UP ? WIPE_DOWN : pipe->type == ENT_PIPE_DOWN ? WIPE_UP : WIPE_CIRCLE;
		if (pipe->type == ENT_PIPE_UP || pipe->type == ENT_PIPE_DOWN)
			pl->x = pipe->x + 24.0f;
		pl->vx = pl->vy = 0;
		audio_sfx(SFX_PIPE);
		return;
	}

	int before = pl->coins;
	vine_step();
	if (!G.vine_grows) {             // a ladder or an ivy he can reach hangs in the vine's place
		float vx, vt, vb;
		if (lift_climb(&G.objs.gim, pl, &vx, &vt, &vb)) {
			if (!G.on_lift_vine) {
				G.own_vine[0] = G.cm.vine_x, G.own_vine[1] = G.cm.vine_top, G.own_vine[2] = G.cm.vine_bottom;
				G.on_lift_vine = true;
			} else if (pl->climb == CLIMB_VINE) {
				pl->x += vx - G.cm.vine_x;       // he swings along
			}
			G.cm.vine_x = vx, G.cm.vine_top = vt, G.cm.vine_bottom = vb;
		} else if (G.on_lift_vine) {
			G.cm.vine_x = G.own_vine[0], G.cm.vine_top = G.own_vine[1], G.cm.vine_bottom = G.own_vine[2];
			G.on_lift_vine = false;
		}
	}
	G.objs.gim.tilt = console_tilt();
	if (G.boss.water > 0 || G.boss.pool >= 0)
		objects_pool(&G.objs, &G.boss.pool, G.boss.left_wall - 48, G.boss.right_wall + 48,
		             G.boss.water > 0 ? G.boss.water : 30000, G.boss.floor + 200);
	objects_move(&G.objs, pl, G.camX, G.camY);
	G.cm.mv = G.objs.mv;
	G.cm.nmv = G.objs.nmv;
	G.cm.nets = G.objs.gim.nets;
	G.cm.nnets = G.objs.gim.nnets;
	if (staff_on())
		G.cm.nmv = G.objs.nmv = staff_movers(pl, G.objs.mv, G.objs.nmv, MAX_MOVERS);
	G.cm.nmv = G.objs.nmv = house_movers(&g_house, G.objs.mv, G.objs.nmv, MAX_MOVERS);
	G.cm.nmv = G.objs.nmv = ice_movers(&G.ice, G.objs.mv, G.objs.nmv, MAX_MOVERS);
	G.cm.nmv = G.objs.nmv = bosses_movers(&G.boss, G.objs.mv, G.objs.nmv, MAX_MOVERS);
	G.cm.nmv = G.objs.nmv = bowser_movers(&G.bowser, G.objs.mv, G.objs.nmv, MAX_MOVERS);
	yoshi_buttons(&G.yoshi, pl, &down);
	bosses_hold(&G.boss, pl, &held, &down);
	bowser_hold(&G.bowser, pl, &held, &down);
	float prev_y = pl->y;
	bool off_wall = !pl->on_ground && pl->wall_dir != 0, swam = pl->in_water;
	if (house_carries(&g_house))
		ev = 0;
	else if (house_holds(&g_house))
		ev = player_update(pl, &G.cm, 0, 0);
	else if (pl->stun > 0) {         // shaken by a Sledge Bro or frozen: each button shortens it
		pl->stun -= pl->iced && down ? 11 : 1;
		if (pl->stun <= 0) {
			pl->stun = 0;
			if (pl->iced)
				pl->invuln = pl->invuln > 60 ? pl->invuln : 60;
			pl->iced = false;
		}
		pl->vx = 0;
		ev = player_update(pl, &G.cm, 0, 0);
	} else
		ev = player_update(pl, &G.cm, held, down);
	if (g_house.kind) {
		house_step(&g_house, &G.lv, &G.cm, pl, held, down, console_tilt());
		house_shout(&g_house);
		if (g_house.state == HS_LEAVE && g_house.t == 17)
			house_done();
	}
	if (staff_on()) {
		int hit = staff_hit(pl->bumped_mover);
		if (hit)
			audio_sfx(hit == STAFF_COIN ? SFX_COIN : SFX_BREAK);
		pl->x = clampf(pl->x, G.camX + PLAYER_HALF_W, G.camX + (float)g_vw - PLAYER_HALF_W);
	}
	ev |= sprites_update(&G.spr, &G.cm, pl, G.camX);
	G.crit.water_y = G.objs.water_y;
	G.crit.cam_y = G.camY;
	ev |= critters_update(&G.crit, &G.spr, &G.cm, pl, G.camX);
	ice_update(&G.ice, &G.cm, pl, held, down, G.camX);
	ObjEvents oe;
	objects_update(&G.objs, pl, prev_y, G.camX, held, &oe);
	if (oe.enter_ent >= 0) {   // into a rolling hill's pipe
		const LvEntrance *e = level_entrance(&G.lv, oe.enter_ent);
		if (e) {
			G.pending_area = e->dest_area;
			G.pending_ent = e->dest_id;
			G.leave = 1;
			G.leave_dx = G.leave_dy = 0;
			G.leave_wipe = WIPE_CIRCLE;
			if (oe.door)
				audio_sfx(SFX_DOOR);
			else if (e->type >= ENT_PIPE_UP && e->type <= ENT_PIPE_RIGHT)
				audio_sfx(SFX_PIPE);
			return;
		}
	}
	G.coins += oe.coins;
	if (oe.red)
		audio_sfx(SFX_RED_COIN);
	else if (oe.coins || pl->coins != before)
		audio_sfx(SFX_COIN);
	if (oe.star)
		audio_sfx(SFX_STAR_COIN);
	if (oe.spring)
		audio_sfx(SFX_SPRING);
	if (G.coins >= 100) {   // 100 coins: extra life
		G.coins -= 100;
		G.lives++;
		audio_sfx(SFX_COINS_100);
	}
	G.score += oe.score;
	G.stars |= oe.star;
	if ((oe.hurt || (ev & PLAYER_EV_SPIKED)) && pl->invuln == 0)
		ev |= PLAYER_EV_HURT;
	if ((oe.kill || below_zone()) && !g_house.kind)
		ev |= PLAYER_EV_FELL;
	if (oe.press)
		audio_sfx(SFX_SWITCH);
	if (oe.broke || oe.bump)
		audio_sfx(oe.broke ? SFX_BREAK : SFX_BUMP);
	if (oe.item >= 0) {   // out of a block that turns
		block_gives(block_item(BLOCK_SPRITE + (oe.item & 15), pl), (int)(oe.item_x / LV_TILE), (int)(oe.item_y / LV_TILE));
	}
	if (oe.reward) {   // all red coins: grow, or an extra life if already big
		if (pl->big)
			G.lives++;
		else
			player_set_big(pl, true);
	}
	ExtraEvents xe;
	extras_update(&G.ext, pl, &G.cm, G.camX, &xe);
	G.score += xe.score;
	if (xe.stomp)
		audio_sfx(SFX_STOMP);
	if (xe.hurt && pl->invuln == 0)
		ev |= PLAYER_EV_HURT;
	if (xe.boss_clear)
		oe.boss_clear = true;
	BossEvents be;
	bosses_update(&G.boss, pl, &G.cm, &be);
	G.score += be.score;
	if (be.hurt && pl->invuln == 0 && pl->star == 0)
		ev |= PLAYER_EV_HURT;
	if (be.clear && airship_here(&G.lv)) {     // it goes on on deck
		G.pending_area = G.area;
		G.pending_ent = AIRSHIP_ENTRANCE;
		G.leave = 1;
		G.leave_dx = G.leave_dy = 0;
		G.leave_wipe = WIPE_CIRCLE;
	} else if (be.clear && !airship_pick_up(&G.ship, &G.lv))
		oe.boss_clear = true;
	BowserEvents ke;
	bowser_update(&G.bowser, pl, &G.lv, &G.cm, G.camX, (float)g_vw, &ke);
	G.score += ke.score;
	if (ke.hurt && pl->invuln == 0 && pl->star == 0)
		ev |= PLAYER_EV_HURT;
	if (ke.clear)
		oe.boss_clear = true;
	if (oe.boss_clear && G.clear_timer == 0)     // tower / castle beaten
		course_beaten();
	if (oe.spawn_goomba)
		sprites_spawn_goomba(&G.spr, oe.spawn_x, oe.spawn_y, pl->x < oe.spawn_x ? -0.6f : 0.6f);
	if (oe.pswitch)
		audio_sfx(SFX_SWITCH);
	if (oe.pow) {
		G.score += 100 * (sprites_pow(&G.spr, G.camX) + critters_pow(&G.crit, G.camX));
		audio_sfx(SFX_POW);
	}
	if (oe.midway) {
		audio_sfx(SFX_MIDWAY);
		bits_fx(FX_MIDWAY, oe.midway_x, oe.midway_y - 48.0f);
		G.cp_set = true;
		G.saved_stars = G.stars;
		G.cp_area = G.area;
		G.cp_x = oe.midway_x;
		G.cp_y = oe.midway_y;
	}
	G.coins += pl->coins - before;
	G.score += (pl->coins - before) * 50;
	enemy_shouts();
	if (ev & PLAYER_EV_LAND) {
		bits_fx(pl->big ? FX_LAND : FX_LAND_SMALL, pl->x, pl->y);
		audio_sfx(SFX_POUND);
	}
	player_sounds(pl, swam, ev);
	if (!pl->dead && (pl->star > 0 || pl->slide == SLIDE_GO))
		objects_star(&G.objs, pl->x, pl->y - pl->height / 2, pl->height / 2, &G.spr.knocks);
	audio_sfx_while(SFX_SLIDE, pl->slide == SLIDE_GO && pl->on_ground);
	if ((pl->skid || (pl->slide == SLIDE_GO && fabsf(pl->vx) > 1.5f)) && pl->on_ground && (G.time_tick & 3) == 0)
		bits_fx(FX_BRAKE, pl->x, pl->y);
	if (off_wall && (ev & PLAYER_EV_JUMP))
		bits_fx(pl->vx > 0 ? FX_KICK_LEFT : FX_KICK_RIGHT, pl->x + (pl->vx > 0 ? -6.0f : 6.0f), pl->y - pl->height * 0.4f);
	if (ev & PLAYER_EV_SPIN)
		audio_sfx(SFX_SPIN_JUMP);
	if (ev & PLAYER_EV_TWIRL)
		audio_sfx(SFX_TWIRL);
	if (ev & PLAYER_EV_PROP) {
		audio_sfx(SFX_PROP_UP);
		audio_sfx(SFX_PROP_VOICE);
		bits_fx(FX_PROP, pl->x, pl->y);
	}
	if (ev & PLAYER_EV_RESPIN)
		audio_sfx(SFX_PROP_SPIN);
	if ((ev & PLAYER_EV_POUND) && pl->prop == PROP_DRILL)
		audio_sfx(SFX_PROP_DRILL);
	audio_sfx_while(SFX_PROP_FLY, pl->prop == PROP_UP || pl->prop == PROP_DOWN);
	audio_sfx_while(SFX_BELLY, pl->belly && pl->on_ground && !pl->on_water);
	audio_sfx_while(SFX_BELLY_WATER, pl->belly && pl->on_water);
	if (pl->belly && pl->on_ground && !pl->on_water && (G.time_tick & 3) == 0)
		bits_fx(FX_BRAKE, pl->x, pl->y);
	if (ev & PLAYER_EV_JUMP) {
		// the second and third jump in a row have their own sounds, and his voice
		static const int JUMPS[3][2] = { { SFX_JUMP_SMALL, SFX_JUMP }, { SFX_JUMP_2_SMALL, SFX_JUMP_2 }, { SFX_JUMP_3_SMALL, SFX_JUMP_3 } };
		int nth = swam || off_wall || pl->chain < 0 || pl->chain > 2 ? 0 : pl->chain;
		audio_sfx(swam ? pl->form == FORM_PENGUIN ? SFX_PENGUIN_SWIM : SFX_SWIM : pl->belly ? SFX_BELLY_JUMP : off_wall ? SFX_WALL_KICK : JUMPS[nth][pl->big]);
		if (off_wall)
			audio_sfx(SFX_VOICE_WALL);
		if (nth)
			audio_sfx(nth == 1 ? SFX_VOICE_2 : SFX_VOICE_3);
	}
	// the in-game clock runs a little faster than real seconds
	if (in_castle()) {               // no clock in there; out through the door he came in by
		const LvZone *z = level_zone_at(&G.lv, pl->x, pl->y);
		if (z && pl->x < z->x + 30.0f && (held & (KEY_LEFT | KEY_CPAD_LEFT)) && T.phase == T_IDLE)
			go_to(GO_MAP, 0, WIPE_CIRCLE, WIPE_CIRCLE);
	} else if (!staff_on() && !in_house() && ++G.time_tick >= 40) {
		G.time_tick = 0;
		if (G.time_left > 0 && --G.time_left == 0 && G.clear_timer == 0) {
			G.timeup = true;        // the time-up screen, then Mario dies
			G.want_menu = MN_TIMEUP + 1;
			audio_stop_music();
		}
	}
	G.its.top = G.camY;
	ev |= items_update(&G.its, &G.cm, pl);
	ev |= yoshi_update(&G.yoshi, &G.cm, pl, G.camX);
	if (G.yoshi.fire) {
		G.yoshi.fire = false;
		float d = pl->facing_left ? -1.0f : 1.0f;
		g_fb[0] = (Fireball){ pl->x + d * 24.0f, pl->y - 22.0f, d * 5.4375f, 4.5f, 150, true, false };
	}
	audio_sfx_while(SFX_YOSHI_FLUTTER, pl->ride && pl->flutter);
	if (ev & PLAYER_EV_POWERUP) {
		G.score += 1000;
		points_add(pl->x, pl->y - pl->height, 1000);
		int before = pl->form;
		bool was_big = pl->big;
		take_form(items_form(G.its.got));
		fill_reserve(before, was_big, G.its.got);
	}
	if (ev & PLAYER_EV_1UP) {
		G.lives++;
		points_add(pl->x, pl->y - pl->height, 0);
		audio_sfx(SFX_ONEUP);
	}
	if (ev & PLAYER_EV_STAR) {
		G.score += 1000;
		points_add(pl->x, pl->y - pl->height, 1000);
		pl->star = 600;
		audio_sfx(SFX_VOICE_STAR);
	}
	if (pl->star > 0)
		ev &= ~PLAYER_EV_HURT;
	if ((ev & PLAYER_EV_HURT) && pl->ride && !(ev & PLAYER_EV_FELL)) {
		yoshi_lose(&G.yoshi, pl);
		ev &= ~PLAYER_EV_HURT;
	}
	if ((ev & PLAYER_EV_HURT) && pl->big && !(ev & PLAYER_EV_FELL)) {
		player_set_form(pl, pl->form == FORM_BIG ? FORM_SMALL : FORM_BIG);   // the suit first
		audio_sfx(SFX_SHRINK);
		pl->invuln = 120;
		ev &= ~PLAYER_EV_HURT;
	}
	update_fireballs(pl, down);
	if (ev & (PLAYER_EV_HURT | PLAYER_EV_FELL)) {
		pl->dead = true;
		pl->ride = false;
		keep_power();
		G.dead_timer = 110;
		if (!(ev & PLAYER_EV_FELL))
			audio_sfx(SFX_VOICE_LAST);
		audio_play_music(MUSIC_DOWN, true);
	}
	for (int i = 0; i < G.spr.ngoal && !pl->dead && G.clear_timer == 0; i++) {
		float gx = G.spr.goal[i].x, gy = G.spr.goal[i].y;
		if (pl->x < gx - 4.0f || pl->x > gx + 24.0f || pl->y > gy + 4.0f || pl->y < gy - 13.0f * LV_TILE)
			continue;
		G.goal = i;
		G.clear_timer = 1200;        // goal_step() ends it, once he is in the fort
		audio_sfx(SFX_GOAL_CATCH);
		pl->x = gx - 8.0f;           // holds on to the pole
		pl->y = fminf(pl->y, gy - LV_TILE);   // which starts on top of its base
		pl->vx = pl->vy = 0;
		pl->facing_left = false;
		pl->pole = 1;
		record_clear(G.spr.goal[i].secret);
		G.time_bonus = G.time_left * 50;
		audio_play_music(MUSIC_CLEAR, true);
		bits_fx(pl->big ? FX_POLE : FX_POLE_SMALL, pl->x, pl->y - pl->height / 2);
		// the higher the better: a row of 15 units each, an extra life at the top
		static const int WORTH[8] = { 0, 4000, 2000, 1000, 800, 400, 200, 100 };
		int row = (int)((178.0f - (gy - pl->y) / 1.5f) / 15.0f), worth = WORTH[row < 0 ? 0 : row > 7 ? 7 : row];
		points_add(gx - 30.0f, pl->y - 12.0f, worth);
		G.score += worth;
		if (!worth) {
			G.lives++;
			audio_sfx(SFX_ONEUP);
		}
		int last = G.time_left % 100;
		g_works.n = g_works.left = last % 11 == 0 ? last / 11 : 0;
		g_works.wait = 10;
	}

	if (ev & PLAYER_EV_COIN) {
		// hide every coin tile that was just collected
		for (int ty = (int)floorf((pl->y - pl->height) / LV_TILE);
		     ty <= (int)floorf(pl->y / LV_TILE); ty++)
			for (int tx = (int)floorf((pl->x - PLAYER_HALF_W) / LV_TILE);
			     tx <= (int)floorf((pl->x + PLAYER_HALF_W) / LV_TILE); tx++) {
				if (tx < 0 || tx >= MW || ty < 0 || ty >= MH)
					continue;
				int i = ty * MW + tx;
				if ((lv->coll[i] & 0x0F) == C_EMPTY && ((lv->coll_src[i] & 0x0F) == C_COIN ||
				    (G.objs.p_timer > 0 && lv->map[i] == G.objs.coin_cell))) {
					if (lv->map[i] != LV_EMPTY)
						bits_fx(FX_COIN, (float)tx * LV_TILE + 12, (float)ty * LV_TILE + 12);
					lv->map[i] = LV_EMPTY;
				}
			}
	}
	if (ev & PLAYER_EV_BUMP) {
		int i = pl->bumped_ty * MW + pl->bumped_tx;
		if (i >= 0 && i < MW * MH && (lv->coll[i] & 0x0F) == C_BRICK && pl->big) {
			lv->coll[i] = C_EMPTY;   // big: smash the brick
			lv->map[i] = LV_EMPTY;
			bits_break(pl->bumped_tx, pl->bumped_ty);
			audio_sfx(SFX_BREAK);
			G.score += 10;
		} else if (i >= 0 && i < MW * MH && ((lv->coll[i] & 0x0F) == C_QBLOCK || (lv->coll[i] & 0x0F) == C_HIDDEN) &&
		           lv->coll[i] != POW_TILE) {
			int code = lv->coll[i] >> 8, left = 0;
			if (code == BLOCK_PSWITCH) {
				objects_add_pswitch(&G.objs, pl->bumped_tx, pl->bumped_ty);
			} else {
				int kind = block_item(code, pl);
				if (kind == ITEM_COINS)
					left = code > BLOCK_COINS ? code - BLOCK_COINS - 1 : 9;
				block_gives(kind, pl->bumped_tx, pl->bumped_ty);
			}
			if (left) {              // more coins in it
				lv->coll[i] = (u16)(C_QBLOCK | (BLOCK_COINS + left) << 8);
			} else {
				lv->coll[i] = C_SOLID;   // then it's a used, solid block
				if (lv->used_block_cell >= 0)
					lv->map[i] = (u16)lv->used_block_cell;
			}
			bits_bump(pl->bumped_tx, pl->bumped_ty, pl->pound != 0);
			audio_sfx(SFX_BUMP);
		} else {
			bits_bump(pl->bumped_tx, pl->bumped_ty, pl->pound != 0);
			audio_sfx(SFX_BUMP);
		}
	}

	// camera: NSMBW-style dead zone. It only scrolls once the player
	// pushes past a band in the middle of the screen, so turning round
	// doesn't swing the view. Vertically it follows the ground the player
	// lands on, and only chases mid-air when the player leaves the band.
	{
		float sx = pl->x - G.camX;
		float lo = SCREEN_W * 0.38f, hi = SCREEN_W * 0.52f;
		float want = G.camX;
		if (sx > hi) want = pl->x - hi;
		else if (sx < lo) want = pl->x - lo;
		float dx = want - G.camX;
		float maxs = fabsf(pl->vx) + 1.5f;          // never outrun the player
		if (dx > maxs) dx = maxs;
		if (dx < -maxs) dx = -maxs;
		G.camX += dx;

		static float ground_y = -1;
		if (pl->on_ground || ground_y < 0) ground_y = pl->y;
		float sy = pl->y - G.camY;
		float tY = ground_y - SCREEN_H * 0.72f;
		if (sy < SCREEN_H * 0.28f) tY = pl->y - SCREEN_H * 0.28f;   // high jump / climbing
		if (sy > SCREEN_H * 0.85f) tY = pl->y - SCREEN_H * 0.85f;   // falling
		G.camY += (tY - G.camY) * 0.12f;
	}
}

#define BOSS_VIEW_W 540

static void clamp_camera(void)
{
	if (g_house.kind == HOUSE_PANELS && g_house.npanel == HOUSE_PANELS_MAX) {      // the whole fence, all the time
		G.camX = (g_house.panel[0].x + g_house.panel[5].x) / 2 - (float)g_vw / 2;
		for (int i = 0; i < g_house.npanel; i++)
			G.camX = fminf(G.camX, g_house.panel[i].x - 60);
	}
	float mid, high = -1;
	float wide = bosses_view(&G.boss, &mid) ? G.boss.view : bowser_view(&G.bowser, &mid, &high) ? G.bowser.view : 0;
	if (G.ship.on && G.ship.deck)
		wide = 1.43f, mid = G.ship.cx, high = G.ship.cy;
	if (wide > 0 && G.goal < 0) {                        // a boss's room is seen whole
		float k = wide >= 1 ? 1 + (wide - 1) : wide * wide * (3 - 2 * wide);
		int h = g_vh;
		g_vw = SCREEN_W + (int)((BOSS_VIEW_W - SCREEN_W) * k);
		g_vh = g_vw * SCREEN_H / SCREEN_W;
		G.camY -= (float)(g_vh - h);
		if (mid >= 0)
			G.camX += (mid - (float)g_vw / 2 - G.camX) * fminf(k, 1);
		if (high >= 0)
			G.camY += (high - G.camY) * fminf(k, 1);
		G.camX = fmaxf(fminf(G.camX, G.pl.x - 36), G.pl.x + 36 - (float)g_vw);     // and he is in it
	}
	float x0 = 0, y0 = 0;
	float x1 = (float)(G.lv.w * LV_TILE - g_vw);
	float y1 = (float)(G.lv.h * LV_TILE - g_vh);
	int k = current_zone();
	if (k >= 0) {
		const LvZone *z = &G.lv.zone[k];
		x0 = z->x; y0 = z->y;
		x1 = z->x + z->w - g_vw;
		y1 = z->y + z->h - g_vh;
		if (x1 < x0) x1 = x0 = z->x + (z->w - g_vw) / 2.0f;
		if (y1 < y0) y1 = y0 = z->y + (z->h - g_vh) / 2.0f;
	}
	G.camX = clampf(G.camX, x0, x1 > x0 ? x1 : x0);
	G.camY = clampf(G.camY, y0, y1 > y0 ? y1 : y0);
	gimmick_camera(&G.objs.gim, &G.camX, &G.camY);
}

// The title screen is a course of its own on the disc, with the logo over it.
static bool g_title_up, g_title_failed;

static void draw_play(C3D_RenderTarget *top, C2D_TextBuf tbuf)
{
	Level *lv = &G.lv;
	// models are swapped here, inside the frame, because the GPU has finished with
	// the last one by now: freeing them in the update could pull them from under it
	if (G.new_course)
		act3d_release_props();
	if (G.new_area) {
		sprites_preload(&G.spr);
		critters_preload(&G.crit);
		blocks_preload();
		PROF(11, "preload", objects_preload(&G.objs));
	}
	G.new_course = G.new_area = false;
	update_background();
	clamp_camera();
	int icx = (int)G.camX, icy = (int)G.camY;
	C2D_TargetClear(top, rgba_to_c2d(lv->bg_color));
	screen_begin(top);

	r3d_state_2d();   // 2D never writes depth, so the models' depth stays clean
	// background: the game's own models, else the pre-rendered picture
	int zi = current_zone();
	r3d_area_light(zi >= 0 && lv->zone_bg ? lv->zone_bg[zi][0].theme : 0);
	float left = 0, zone_top = 0, bottom_cam = (float)(lv->h * LV_TILE - g_vh);
	if (zi >= 0) {
		const LvZone *z = &lv->zone[zi];
		left = z->x;
		zone_top = z->y;
		bottom_cam = (float)(z->y + z->h - g_vh);
	}
	if (!act3d_background(G.camX + g_vw / 2 - left, bottom_cam - G.camY, G.camY - zone_top) && lv->bg_sheet) {
		const Tex3DS_SubTexture *st = lv->bg_img.subtex;
		float bw = st->width, bh = st->height;
		float by = g_vh - bh * 0.55f - (G.camY - bottom_cam) * 0.15f;
		float bx = -fmodf(G.camX * 0.3f, bw);
		for (float x = bx; x < g_vw; x += bw)
			C2D_DrawImageAt(lv->bg_img, x, by, 0.0f, NULL, 1.0f, 1.0f);
	}

	if (g_vh != SCREEN_H)
		stereo_zoom((float)SCREEN_H / (float)g_vh);
	stereo_depth(3.5f);
	draw_layer(lv, lv->map_l2, G.objs.coin_cell, icx, icy, false);
	objects_draw_coins(&G.objs, lv->map_l2, (float)icx, (float)icy, g_anim_frame);
	stereo_depth(2.0f);
	items_draw(&G.its, (float)icx, (float)icy);   // behind blocks while rising
	objects_draw_back(&G.objs, (float)icx, (float)icy, g_anim_frame);   // in pipes
	critters_draw_back(&G.crit, (float)icx, (float)icy);
	// goal: the fort behind, then the pole on its block (models from the disc)
	for (int k = 0; k < G.spr.ngoal; k++) {
		float gx = G.spr.goal[k].x - icx, gy = G.spr.goal[k].y - icy;
		if (gx < -260 || gx > view_w() + 60 || gy < -20 || gy > view_h() + 260)
			continue;
		bool sec = G.spr.goal[k].secret, taken = G.goal == k;
		act3d_prop(sec ? A3_GOAL_FORT_SECRET : A3_GOAL_FORT, gx + 168, gy, false, 0);
		act3d_prop(sec ? A3_GOAL_BASE_SECRET : A3_GOAL_BASE, gx, gy, false, 0);
		if (taken)                       // the flag comes down with the player
			act3d_prop(sec ? A3_GOAL_SECRET_DOWN : A3_GOAL_DOWN, gx, gy - LV_TILE, false, G.pl.pole ? (G.pl.pole > POLE_HOLD ? G.pl.pole - POLE_HOLD : 0) : 60);
		else
			act3d_prop(sec ? A3_GOAL_SECRET : A3_GOAL_FLAG, gx, gy - LV_TILE, false, (int)g_anim_frame);
	}
	bool in_pipe = (G.leave > 0 && (G.leave_dx || G.leave_dy)) || (G.come_t > 0 && !G.pl.climb) || G.leap;
	if (in_pipe && !g_title_up && G.leave <= PIPE_FRAMES * 2)
		draw_player(&G.pl, (float)icx, (float)icy);
	if (roof_on())
		roof_draw((float)icx, (float)icy, true);
	draw_layer(lv, lv->map, G.objs.coin_cell, icx, icy, true);
	if (roof_on())
		roof_draw((float)icx, (float)icy, false);
	r3d_behind(150.0f);         // the player passes in front of these
	objects_draw_coins(&G.objs, lv->map, (float)icx, (float)icy, g_anim_frame);
	if (G.cm.vine_bottom > 0 && !G.on_lift_vine) {      // 461 units long, its tip 13 above the origin
		float at[4][2];
		int n = 0;
		for (float y = G.cm.vine_top + 19; y < G.cm.vine_bottom && n < 4; y += 448 * 1.5f, n++) {
			at[n][0] = G.cm.vine_x - icx;
			at[n][1] = y - icy;
		}
		// out of a block, the rest of it is not to be seen under that
		float low = G.cm.vine_bottom - icy;
		bool cut = low < 240;
		C2D_Flush();
		if (cut && low > 0)
			C3D_SetScissor(GPU_SCISSOR_NORMAL, 240 - (u32)low, 0, 240, 400);
		if (low > 0)
			act3d_copies("block_tsuta", "block_tsuta", NULL, at, n, 0, 0);
		C2D_Flush();
		if (cut)
			C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
	}
	yoshi_draw_bushes(&G.yoshi, (float)icx, (float)icy);
	objects_draw(&G.objs, (float)icx, (float)icy, g_anim_frame);
	r3d_behind(0.0f);

	if (staff_on())
		staff_draw((float)icx, (float)icy);
	r3d_behind(150.0f);
	r3d_one_side(true);
	ice_draw(&G.ice, (float)icx, (float)icy, true);
	ice_draw_player(&G.pl, (float)icx, (float)icy, true);
	r3d_one_side(false);
	r3d_behind(0.0f);
	yoshi_draw(&G.yoshi, (float)icx, (float)icy, g_anim_frame);
	critters_draw(&G.crit, (float)icx, (float)icy);
	sprites_draw(&G.spr, (float)icx, (float)icy);
	extras_draw(&G.ext, (float)icx, (float)icy);
	bosses_draw(&G.boss, (float)icx, (float)icy);
	bowser_draw(&G.bowser, (float)icx, (float)icy);
	airship_draw(&G.ship, (float)icx, (float)icy);
	r3d_behind(-60.0f);         // the front of the ice is in front of who is in it
	r3d_one_side(true);
	ice_draw(&G.ice, (float)icx, (float)icy, false);
	ice_draw_player(&G.pl, (float)icx, (float)icy, false);
	r3d_one_side(false);
	r3d_behind(0.0f);
	house_draw_back(&g_house, (float)icx, (float)icy);
	house_draw_toads(lv, (float)icx, (float)icy, (int)g_anim_frame);
	// once through the fort's door the player is out of sight
	bool inside = G.goal >= 0 && G.goal < G.spr.ngoal && G.pl.goal == GOAL_WALK && G.pl.x > G.spr.goal[G.goal].x + 164.0f &&
	              (G.clear_timer > 0 || menu_current() == MN_CLEAR || T.phase == T_COVER);
	bool l0_behind = falsewall_kind(lv, G.zone) == FW_BEHIND;
	if (l0_behind) {
		draw_layer(lv, lv->map_l0, G.objs.coin_cell, icx, icy, false);
		C2D_Flush();
	}
	if (!g_title_up && !in_pipe && !inside && !g_house.in && !(G.pl.invuln > 0 && (G.pl.invuln / 3) & 1))
		draw_player(&G.pl, (float)icx, (float)icy);

	house_draw_front(&g_house, (float)icx, (float)icy);

	stereo_depth(1.0f);
	if (!l0_behind)
		draw_layer(lv, lv->map_l0, G.objs.coin_cell, icx, icy, false);
	objects_draw_coins(&G.objs, lv->map_l0, (float)icx, (float)icy, g_anim_frame);
	draw_fireballs((float)icx, (float)icy);
	bits_draw_things(lv, (float)icx, (float)icy);
	bits_draw_fx((float)icx, (float)icy, (float)g_vw, (float)g_vh);
	points_draw((float)icx, (float)icy);
	objects_draw_front(&G.objs, (float)icx, (float)icy, g_anim_frame);

	// HUD
	stereo_zoom(1.0f);
	stereo_depth(0.0f);
	r3d_area_light(0);
	C2D_TextBufClear(tbuf);
	if (g_title_up)
		return;               // the title: only the scenery
	// after the goal the time left counts into the score
	int shown = menu_current() == MN_CLEAR ? menu_bonus_shown() : 0;
	HudData hd = { G.lives, G.coins, G.score + shown, G.stars, G.time_left - shown / 50 };
	if (staff_on())
		staff_draw_hud();
	else if (!roof_on() && !in_castle() && !in_house())          // the time has been counted out
		hud_draw(&hd);
	if (g_house.kind)
		house_draw_ui(&g_house);
	int pre = G.leave_dx || G.leave_dy ? PIPE_FRAMES : 0;
	if (G.leave > pre)
		wipe_draw(G.leave_wipe, true, G.leave - pre);
	else if (G.fade_in > 0)
		wipe_draw(G.in_wipe, false, wipe_len(G.in_wipe, false) - G.fade_in);
}

// ------------------------------------------------------------ level select

static char g_levels[MAX_LEVELS][16];
static int g_nlevels;
static char g_courses[MAX_LEVELS][8];
static int g_ncourses;

static int course_index(const char *c)
{
	for (int i = 0; i < g_ncourses; i++)
		if (strncmp(g_courses[i], c, 5) == 0)
			return i;
	return -1;
}

static void record_clear(bool secret)
{
	int i = course_index(G.course);
	if (i < 0)
		return;
	u8 *p = &save_progress()[i];
	int w = atoi(G.course);
	// the end of a world, for the first time: on to the next one
	if (!(*p & WG_CLEARED) && atoi(G.course + 3) == wg_last_course(w) && w < 8) {
		char next[8];
		snprintf(next, sizeof next, "%02d-01", w + 1);
		G.next_course = course_index(next) + 1;
	}
	if (!(*p & WG_CLEARED) || (*p & (WG_NORMAL | WG_SECRET)))    // early saves: all open already
		*p |= secret ? WG_SECRET : WG_NORMAL;
	*p |= WG_CLEARED | ((G.stars & 7) << 1);
	G.cp_set = false;
	keep_power();
	keep_stats();
	save_store();
}

// The game in a Toad house is over: what was won is put away, and back to the map.
static void house_done(void)
{
	SaveStats *st = save_stats();
	for (int i = 0; i < OWN_COUNT; i++)
		st->items[i] = st->items[i] + g_house.got[i] > 99 ? 99 : st->items[i] + g_house.got[i];
	G.lives = G.lives + g_house.ups > 99 ? 99 : G.lives + g_house.ups;
	record_clear(false);
#ifdef DEMO
	demo_log("house done: items %d %d %d %d %d %d %d, lives %d", st->items[0], st->items[1], st->items[2], st->items[3],
	         st->items[4], st->items[5], st->items[6], G.lives);
#endif
	go_to(GO_MAP, 0, WIPE_CIRCLE, WIPE_CIRCLE);
}

static void build_course_list(void)
{
	g_nlevels = level_list(g_levels, MAX_LEVELS);
	g_ncourses = 0;
	for (int i = 0; i < g_nlevels; i++) {
		// "WW-LL-A": one entry per course, from its area 1
		if (strlen(g_levels[i]) >= 7 && strcmp(g_levels[i] + 5, "-1") == 0)
			snprintf(g_courses[g_ncourses++], 8, "%.5s", g_levels[i]);
	}
}

// ------------------------------------------------------------ bottom screen

static bool no_reserve(void)
{
	return !G.loaded || G.pl.dead || G.dead_timer > 0 || G.clear_timer > 0 || G.leave > 0 || G.come_t > 0 || G.leap || G.fade_in > 0 ||
	       G.ship.on || staff_on() || roof_on() || in_house();
}

static void drop_reserve(void)
{
	SaveStats *st = save_stats();
	G.its.top = G.camY;
	if (!st->reserve || no_reserve() || !items_fall(&G.its, st->reserve - 1))
		return;
	st->reserve = 0;
	audio_need(SFX_STOCK_USE, SFX_STOCK_USE);
	audio_sfx(SFX_STOCK_USE);
}

// The Wii game has one screen, and all of it is on the top one. The lower one repeats
// what helps and adds the reserve.
static void draw_lower(C3D_RenderTarget *bot, bool playing)
{
	const SaveStats *st = save_stats();
	LowerView v = { .kind = LOWER_BLACK, .flag_x = -1, .mid_x = -1, .reserve = st->reserve };
	if (movie_playing() || g_title_up || staff_on() || roof_on()) {
		;
	} else if (playing && G.loaded) {
		v.kind = LOWER_COURSE;
		v.course = G.course;
		v.world = atoi(G.course);
		v.lives = G.lives, v.coins = G.coins, v.stars = G.stars;
		v.lv = &G.lv;
		v.x = G.pl.x, v.y = G.pl.y;
		v.zone = level_zone_at(&G.lv, G.pl.x, G.pl.y - 8);
		for (int i = 0; i < G.spr.ngoal && v.zone; i++) {
			const LvZone *z = v.zone;
			float x = G.spr.goal[i].x, y = G.spr.goal[i].y;
			if (!G.spr.goal[i].secret && x >= z->x && x < z->x + z->w && y >= z->y && y <= z->y + z->h)
				v.flag_x = x, v.flag_y = y;
		}
		v.flag_got = G.goal >= 0 && G.pl.pole > POLE_HOLD + 60;
		v.flag_got |= G.goal >= 0 && G.pl.goal != 0;
		for (int i = 0; i < G.lv.nspr && v.zone; i++)
			if (G.lv.spr[i].type == MIDWAY_SPRITE && G.lv.spr[i].zone == v.zone->id)
				v.mid_x = (float)G.lv.spr[i].x + 12, v.mid_y = (float)G.lv.spr[i].y + 24;
		v.mid_got = G.cp_set && G.cp_area == G.area;
	} else if (menu_current() == MN_COURSE && wm3d_world() > 0) {
		v.kind = LOWER_MAP;
		v.world = wm3d_world();
		v.lives = G.lives, v.coins = G.coins;
		const u8 *p = save_progress();
		for (int i = 0; i < g_ncourses; i++)
			v.stars += (p[i] >> 1 & 1) + (p[i] >> 2 & 1) + (p[i] >> 3 & 1);
		v.items = st->items;
	}
	lower_draw(bot, &v);
}

// Where the lower screen was touched just now.
static bool tapped(u32 down, int *x, int *y)
{
	if (!(down & KEY_TOUCH))
		return false;
#ifdef DEMO
	*x = demo_touch[0], *y = demo_touch[1];
#else
	touchPosition t;
	hidTouchRead(&t);
	*x = t.px, *y = t.py;
#endif
	return true;
}

// citro2d's tint table only takes hold if a tinted image is drawn before any 3D:
// otherwise every tinted picture stays white. Draw one in a frame of its own.
static void prime_tint(C3D_RenderTarget *t)
{
	C3D_Tex tex;
	if (!C3D_TexInit(&tex, 8, 8, GPU_RGBA8))
		return;
	memset(tex.data, 0xFF, tex.size);
	C3D_TexFlush(&tex);
	const Tex3DS_SubTexture sub = { 8, 8, 0.0f, 1.0f, 1.0f, 0.0f };
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, C2D_Color32(0, 0, 0, 255), 1.0f);
	demo_work();
	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
	C2D_TargetClear(t, C2D_Color32(0, 0, 0, 255));
	screen_begin(t);
	C2D_DrawImageAt((C2D_Image){ &tex, &sub }, 0, 0, 0, &tint, 1.0f, 1.0f);
	C3D_FrameEnd(0);
	C3D_FrameSync();
	C3D_FrameBegin(C3D_FRAME_SYNCDRAW);   // the GPU is done with the texture after this
	C3D_FrameEnd(0);
	C3D_TexDelete(&tex);
}

// A story scene in place of whatever is up. False: its files are missing.
static void end_staff(void)
{
	staff_close();
	g_vw = SCREEN_W;
	g_vh = SCREEN_H;
}

// The credits are a course: he can play while the names go by.
static bool start_staff(void)
{
	g_title_up = false;
	leave_course();
	menu_close();
	wm3d_close();
	if (!start_course(STAFF_COURSE, true))
		return false;
	g_vw = STAFF_VIEW_W;
	g_vh = STAFF_VIEW_H;
	clamp_camera();
	if (staff_open(G.camX, G.camY + (float)g_vh))
		return true;
	end_staff();
	return false;
}

// The scene on the roof of the castle just beaten. False: this course has none.
static bool start_roof(void)
{
	const LvSprite *at = roof_here(&G.lv);
	if (!at)
		return false;
	leave_course();             // the boss's room makes way first
	if (!enter_area(G.area, ROOF_ENTRANCE, true) || !(at = roof_here(&G.lv)))
		return false;
	G.leap = false;             // he walks in from the side
	G.come_t = 0;
	G.pl.x = (float)at->x - 24.0f;
	float g = ground_below(G.pl.x, (float)at->y - 48.0f);
	if (g >= 0)
		G.pl.y = g;
	G.pl.vx = G.pl.vy = 0;
	G.pl.on_ground = true;
	G.pl.facing_left = false;
	if (!roof_open(at))
		return false;
	g_vw = ROOF_VIEW_W;
	g_vh = ROOF_VIEW_H;
	G.zone = -1;
	const LvZone *z = level_zone_at(&G.lv, (float)at->x + 24.0f, (float)at->y - 24.0f);
	if (z)
		G.zone = (int)(z - G.lv.zone);      // he is still outside it
	G.camX = (float)at->x;
	clamp_camera();
	return true;
}

static bool start_movie(MovieId id)
{
	end_staff();
	if (g_title_up) {
		g_title_up = false;
		audio_stop_music();
	}
	leave_course();
	menu_close();
	wm3d_close();           // the map and a film do not both fit on an old 3DS
	return movie_open(id);
}

// On from a cleared course: to the map, or to the ending if Bowser is beaten.
static void after_course(void)
{
	if (!strcmp(G.course, "08-24"))
		go_to(GO_MOVIE, MOVIE_ENDING, WIPE_CIRCLE, WIPE_CIRCLE);
	else if (!roof_on() && G.loaded && roof_here(&G.lv))
		go_to(GO_ROOF, 0, WIPE_CIRCLE, WIPE_CIRCLE);
	else
		go_to(GO_MAP, 0, WIPE_MARIO, WIPE_CIRCLE);
}

// A story scene has ended: the opening leads to the map, the ending to the credits
// (true: they are played), those to the scene after them, and that one to the title.
static bool movie_over(void)
{
	MovieId was = movie_id();
	movie_close();
	if (was == MOVIE_ENDING) {
		if (start_staff())
			return true;
		if (movie_open(MOVIE_AFTER))
			return false;
	}
	T.go = was == MOVIE_OPENING ? GO_MAP : GO_TITLE;
	T.in = WIPE_CIRCLE;
	T.phase = T_COVER;
	T.t = 9999;            // it is dark already
	return false;
}

// Runs what follows once per eye, with `eye` the target to draw to.
#define EYES(left, right_) \
	for (int e_ = 0; e_ < (stereo_on() ? 2 : 1); e_++) \
		for (C3D_RenderTarget *eye = begin_eye(e_ ? (right_) : (left), e_); eye; eye = NULL)

static C3D_RenderTarget *begin_eye(C3D_RenderTarget *t, bool right)
{
	stereo_eye(right);
	stereo_depth(0.0f);
	return t;
}

// ------------------------------------------------------------ first start, updates

#define NO_COPY "sdmc:/3ds/nsmbw-3ds/no-copy.txt"

static u32 wait_keys(u32 keys)        // 0: the system wants the app closed
{
#ifdef DEMO                           // answers with the first button after two seconds
	for (int i = 0; i < 120 && aptMainLoop(); i++)
		gspWaitForVBlank();
	u16 h, w;
	const u8 *fb = gfxGetFramebuffer(GFX_TOP, GFX_LEFT, &h, &w);
	FILE *raw = fopen("sdmc:/3ds/nsmbw-3ds/demo/first.raw", "wb");
	if (raw) {
		fwrite(fb, 2, (size_t)w * h, raw);
		fclose(raw);
	}
	return keys & KEY_A;
#endif
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & keys)
			return hidKeysDown() & keys;
		gspWaitForVBlank();
	}
	return 0;
}

static bool copy_progress(unsigned long long done, unsigned long long all, void *arg)
{
	int *shown = arg, pc = all ? (int)(done * 100 / all) : 100;
	if (pc != *shown) {
		*shown = pc;
		printf("\x1b[14;4H%3d%%  %llu of %llu MB ", pc, done >> 20, all >> 20);
		printf("\x1b[16;4H");
		for (int i = 0; i < 40; i++)
			putchar(i < pc * 40 / 100 ? '#' : '.');
		gfxFlushBuffers();
		gfxSwapBuffers();
		gspWaitForVBlank();
	}
	return aptMainLoop();
}

// A full build offers to copy its game files to the card, once, for quick updates to
// use. A quick update has none inside and needs that copy. False: close the app.
static bool first_start(void)
{
	DataStamp in = { 0 }, card = { 0 };
	int inside = data_stamp("romfs:/", &in), copied = data_stamp(DATA_DIR, &card);
	FILE *up = fopen("romfs:/update.txt", "r");
	bool update = up != NULL, go_on = true;
	if (up)
		fclose(up);
	hidScanInput();
	bool ask_again = hidKeysHeld() & KEY_Y;
	FILE *no = fopen(NO_COPY, "r");
	if (no)
		fclose(no);
	if (update ? copied == DATA_VERSION
	           : !inside || (copied == inside && card.bytes == in.bytes && data_same_lock("romfs:/", DATA_DIR)) ||
	             (no && !ask_again) || lock_locked())
		return true;

	PrintConsole con;
	consoleInit(GFX_TOP, &con);
	if (update) {
		printf("\n\n  NSMBW 3DS: quick update\n\n");
		printf(copied ? "  This update needs newer game files than the\n  ones on your SD card.\n\n"
		              : "  This is only an update. Its game files are not\n  on your SD card.\n\n");
		printf("  Build the game from your own disc, install it,\n  start it once and choose A to copy the files.\n\n"
		       "  This 3DS's code, for the builder:\n  %s\n\n"
		       "  START: close\n", vault_code());
		wait_keys(KEY_START);
		go_on = false;
	} else {
		FS_ArchiveResource sd = { 0 };
		FSUSER_GetSdmcArchiveResource(&sd);
		unsigned long long room = (unsigned long long)sd.freeClusters * sd.clusterSize;
		printf("\n  NSMBW 3DS: first start\n  Made by MiniBandit\n  github.com/MiniBandit/NSMBW-3DS\n\n"
		       "  Copy the game files to the SD card (%llu MB)?\n"
		       "  Later updates are then a small download, with\n  no need to build the game again.\n\n"
		       "  A: copy (only once)    B: play without\n", in.bytes >> 20);
		u32 k = wait_keys(KEY_A | KEY_B);
		if (!k) {
			go_on = false;
		} else if (k & KEY_B) {
			mkdir("sdmc:/3ds", 0777);
			mkdir("sdmc:/3ds/nsmbw-3ds", 0777);
			FILE *f = fopen(NO_COPY, "w");
			if (f)
				fclose(f);
		} else if (room < in.bytes + (8 << 20)) {
			printf("\n  Not enough room on the SD card (%llu MB free).\n  A: play without copying\n", room >> 20);
			go_on = wait_keys(KEY_A) != 0;
		} else {
			int shown = -1;
			remove(NO_COPY);
			UnpackResult res = unpack_copy("romfs:/", DATA_DIR, copy_progress, &shown);
			if (res == UNPACK_FAILED) {
				printf("\x1b[18;4HThe copy failed. It will be offered again.\n    A: play now\n");
				go_on = wait_keys(KEY_A) != 0;
			} else if (res == UNPACK_STOPPED) {
				go_on = false;        // carries on at the next start
			}
		}
	}
	gfxExit();                             // the text console leaves its own screen setup
	gfxInitDefault();
	return go_on;
}

// ------------------------------------------------------------ the HOME Menu's pictures

#define ART_TRIED "sdmc:/3ds/nsmbw-3ds/icon-tried.txt"

// The title screen's logo, from the player's own files. free() it.
static u32 *title_logo(int *w, int *h)
{
	U8Arc arc;
	if (!u8_open_file(&arc, GAME_FILES "/US/Layout/openingTitle/openingTitle.arc"))
		return NULL;
	unsigned size = 0;
	int fmt;
	const u8 *tpl = u8_find_name(&arc, "wiiMario_Title_logo_local_00.tpl", &size), *data;
	u32 *px = NULL;
	if (tpl && tpl_image(tpl, size, 0, &fmt, w, h, &data) && data + gx_size(fmt, *w, *h) <= tpl + size) {
		px = malloc((size_t)*w * (size_t)*h * 4);
		if (px && !gx_decode(fmt, data, *w, *h, px)) {
			free(px);
			px = NULL;
		}
	}
	u8_close(&arc);
	return px;
}

static bool install(const u8 *cia, u32 size)
{
	Handle h;
	if (R_FAILED(amInit()))
		return false;
	Result r = AM_StartCiaInstall(MEDIATYPE_SD, &h);
	if (R_SUCCEEDED(r)) {
		for (u32 at = 0; at < size && R_SUCCEEDED(r);) {
			u32 n = size - at < 0x10000 ? size - at : 0x10000, put = 0;
			r = FSFILE_Write(h, &put, at, cia + at, n, 0);
			at += put;
			if (R_SUCCEEDED(r) && !put)
				r = -1;
		}
		if (R_SUCCEEDED(r))
			r = AM_FinishCiaInstall(h);
		else
			AM_CancelCIAInstall(h);
	}
	amExit();
	demo_log("home art: install %08lX", r);
	return R_SUCCEEDED(r);
}

// A quick update has plain pictures (homeart.h). Once, it installs itself again with the
// game's. True: that is done, start again. Whatever goes wrong, the game goes on as it is.
static bool own_pictures(void)
{
	FILE *f = lock_locked() ? NULL : fopen("romfs:/again.cia", "rb");
	if (!f) {
		if (!lock_locked())
			remove(ART_TRIED);         // they are in: the next update may try, even one with the same number
		return false;
	}
	char now[32] = "", tried[32] = "";     // the version and which build of it (Makefile)
	FILE *v = fopen("romfs:/update.txt", "r"), *t = fopen(ART_TRIED, "r");
	if (v && !fgets(now, sizeof now, v))
		now[0] = 0;
	if (t && !fgets(tried, sizeof tried, t))
		tried[0] = 0;
	if (v)
		fclose(v);
	if (t)
		fclose(t);
	fseek(f, 0, SEEK_END);
	long size = ftell(f);
	rewind(f);
	int w = 0, h = 0;
	bool done = false;
	u8 *cia = strcmp(now, tried) && size > 0 ? malloc((size_t)size) : NULL;
	u32 *logo = cia && fread(cia, 1, (size_t)size, f) == (size_t)size ? title_logo(&w, &h) : NULL;
	fclose(f);
	bool ready = logo && homeart_put(cia, (size_t)size, logo, w, h);
	demo_log("home art: %ld bytes, logo %dx%d, %s", size, w, h, ready ? "drawn" : "not drawn");
	free(logo);
	if (ready && (t = fopen(ART_TRIED, "w"))) {      // first, so that it can never go round and round
		fputs(now, t);
		fclose(t);
		PrintConsole con;
		consoleInit(GFX_TOP, &con);
		printf("\n  NSMBW 3DS\n\n  Swapping the placeholder icon for the real one...\n\n  The game starts again by itself. The real icon\n  is then on the HOME Menu.\n");
		gfxFlushBuffers();
		gfxSwapBuffers();
		gspWaitForVBlank();
		done = install(cia, (u32)size);
		gfxExit();
		gfxInitDefault();
	}
	free(cia);
	return done;
}

// The game takes 60 steps a second whatever the drawing manages: how many are due for
// this picture. After a stop (loading, the HOME Menu) it goes on where it was.
#ifdef DEMO
int demo_steps = 1;                 // scripts count steps, so there it is one a picture
#endif
static int steps_due(void)
{
	static u32 last;
	u32 now = C3D_FrameCounter(0), n = now - last;
	last = now;
	screen_late(n > 1 && n <= 6);
#ifdef DEMO
	return demo_steps;
#endif
	return n < 1 || n > 6 ? 1 : n > 4 ? 4 : (int)n;
}

int main(void)
{
	osSetSpeedupEnable(true);   // New 3DS: the fast clock and cache (does nothing on an old one)
	gfxInitDefault();
	HIDUSER_EnableAccelerometer();
	romfsInit();
	lock_start();
	if (!first_start()) {
		romfsExit();
		gfxExit();
		return 0;
	}
	if (own_pictures()) {
		u64 id = 0;
		APT_GetProgramID(&id);
		aptSetChainloader(id, MEDIATYPE_SD);
		romfsExit();
		gfxExit();
		return 0;
	}

	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2);        // room for both eyes
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS * 2);
	C2D_Prepare();
	screen_init();
	C3D_RenderTarget *top = screen_left(true), *right = screen_right();
	C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	C2D_TextBuf tbuf = C2D_TextBufNew(512);

	if (!spr_init())
		snprintf(g_msg, sizeof g_msg, "character sprites failed to load");
	audio_init();
	act3d_init();
	extras_config_load();
	config_load();
	audio_volume(g_config.music, g_config.sound);
	build_course_list();
	save_set_courses((const char (*)[8])g_courses, g_ncourses);
	save_load(0);
	menus_init();
	hud_init();
	if (g_ncourses == 0)
		snprintf(g_msg, sizeof g_msg, "no courses in romfs:/lv (run make)");

	prime_tint(top);

#ifdef DEMO
	demo_init();
	demo_log("%s", act3d_status());
#endif
	const char *card_shown_course = "01-01";
	bool playing = false;   // a course is loaded and running (possibly under an overlay)
	take_stats();
	menu_open(g_config.seen_credit ? MN_TITLE : MN_CREDIT, NULL);

	while (aptMainLoop()) {
		audio_update();
		hidScanInput();
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();
		int steps = steps_due();
		g_anim_frame += (u32)steps;
#ifdef DEMO
		float slider = demo_slider;
#else
		float slider = osGet3DSliderState();
#endif
		stereo_frame(right ? slider : 0.0f);
		gfxSet3D(stereo_on());
#ifdef DEMO
		char darg[40];
		switch (demo_step(&down, &held, darg, sizeof darg)) {
		case DEMO_COURSE:
			demo_prof_log("before");
			PROF(0, "all", playing = start_course(darg, true));
			demo_prof_log(darg);
			menu_close();
			if (!playing)
				demo_log("no such course: %s", g_msg);
			break;
		case DEMO_WORLD: {
			char first[8];
			snprintf(first, sizeof first, "%02d-01", atoi(darg));
			MenuData m = { .courses = (const char (*)[8])g_courses, .ncourses = g_ncourses, .progress = save_progress(),
			               .course = first };
			playing = false;
			leave_course();
			menu_open(MN_COURSE, &m);
			if (!wm3d_open(atoi(darg), m.courses, m.ncourses))
				demo_log("map: %s", wm3d_error());
			for (int i = 0; strchr(darg, '-') && i < g_ncourses; i++)
				if (!strcmp(g_courses[i], darg))
					wm3d_goto_course(i);
			break;
		}
		case DEMO_AREA:
			if (!enter_area(atoi(darg), strchr(darg, ',') ? atoi(strchr(darg, ',') + 1) : -1, true))
				demo_log("no such area: %s", g_msg);
			break;
		case DEMO_ARRIVE:
			// every way into every area of this course: is he alive and free 2 s later?
			for (int a = 1; a <= 4; a++) {
				if (!enter_area(a, -1, false))
					continue;
				for (int k = 0; k < G.lv.nent; k++) {
					const LvEntrance *en = &G.lv.ent[k];
					level_reset(&G.lv);
					objects_init(&G.objs, &G.lv, 0, false);
					sprites_init(&G.spr, (const unsigned short *)G.lv.spr, G.lv.nspr, sizeof(LvSprite) / 2);
	critters_init(&G.crit, &G.lv);
					G.dead_timer = G.clear_timer = G.leave = G.fade_in = 0;
					place_at_entrance(en, false);
					snap_camera();
					float x0 = G.pl.x, y0 = G.pl.y;
					int died = 0;
					for (int t = 1; t <= 120 && !died; t++) {
						G.camX = fmaxf(G.pl.x - 200, 0); G.camY = fmaxf(G.pl.y - 150, 0);
						update_play(0, 0);
						update_wall();
						if (G.pl.dead) died = t;
					}
					demo_log("arrive %s-%d ent %d type %d %.0f,%.0f -> %.0f,%.0f %s%d", G.course, a, en->id, en->type,
					         x0, y0, G.pl.x, G.pl.y, died ? "DIED " : coll_box_wall(&G.cm, G.pl.x, G.pl.y - 2, 4, 10) ? "STUCK " :
					         G.pl.on_ground && coll_type(&G.cm, (int)G.pl.x / LV_TILE, (int)(G.pl.y - 1) / LV_TILE) == C_SOLID ? "SUNK " : "ok ", died);
				}
			}
			break;
		case DEMO_STATE:
			demo_prof_log("since");
			demo_log("at %s-%d %.0f,%.0f coins %d score %d p %d blue %d dead %d clear %d climb %d pose %s", G.course, G.area,
			         G.pl.x, G.pl.y, G.coins, G.score, G.objs.p_timer, G.objs.nblue, G.pl.dead, G.clear_timer,
			         G.pl.climb, act3d_player_pose());
			break;
		case DEMO_CLEAR:             // as at the end of the course; 1: by the secret exit
			record_clear(atoi(darg) == 1);
			after_course();
			break;
		case DEMO_SHELL:             // a still shell so many pixels in front of him
			if (G.spr.count > 0)
				G.spr.e[0] = (Enemy){ .x = G.pl.x + (float)atoi(darg), .y = G.pl.y, .alive = true, .active = true,
				                      .kind = EK_SHELL, .sleep = 511 };
			break;
		case DEMO_ROOF:        // the scene after this castle
			go_to(GO_ROOF, 0, WIPE_CIRCLE, WIPE_CIRCLE);
			break;
		case DEMO_STAFF:       // the credits, from a line of them on
			end_staff();
			playing = start_staff();
			staff_skip(atoi(darg));
			break;
		case DEMO_MOVIE:
			playing = false;
			leave_course();
			menu_close();
			if (!start_movie((MovieId)atoi(darg)))
				demo_log("no movie: %s", layout_error());
			break;
		case DEMO_SEEK:
			movie_seek(strtof(darg, NULL));
			break;
		case DEMO_SIZE:              // FORM_*
			if (!strcmp(darg, "ride")) {
				G.yoshi.state = YOSHI_RIDDEN;
				audio_need(SFX_YOSHI_VOICE, SFX_YOSHI_STOMP_7);
				player_ride(&G.pl, true);
			} else
				player_set_form(&G.pl, atoi(darg));
			break;
		case DEMO_MATCH: {     // hangs him before the next panel to hit; b: Bowser's
			bool bad = darg[0] == 'b';
			int one = -1;
			for (int i = 0; i < g_house.npanel; i++)
				if (g_house.panel[i].open && !g_house.panel[i].matched && (g_house.panel[i].item == PANEL_BOWSER) == bad && g_house.panel[i].item != PANEL_JR)
					one = i;
			for (int i = 0; i < g_house.npanel; i++) {
				const HousePanel *q = &g_house.panel[i];
				if (q->open || (one >= 0 ? q->item != g_house.panel[one].item : bad ? q->item != PANEL_BOWSER : q->item >= PANEL_BOWSER))
					continue;
				demo_log("panel %d: item %d", i, q->item);
				G.pl.x = q->x + 12;
				G.pl.y = q->y + G.pl.height * 0.7f;
				G.pl.climb = CLIMB_NET;
				G.pl.vx = G.pl.vy = 0;
				G.pl.on_ground = false;
				break;
			}
			break;
		}
		case DEMO_ITEMS:
			for (int i = 0; i < 7; i++)
				save_stats()->items[i] = atoi(darg) * (i != 3);
			save_stats()->reserve = atoi(darg) ? ITEM_FIRE + 1 : 0;
			break;
		case DEMO_TIME: G.time_left = atoi(darg); break;
		case DEMO_UNDER: {           // on the ground under a block: q, c (with a coin) or b, and which one (b3)
			int want = darg[0] == 'b' ? C_BRICK : C_QBLOCK, nth = atoi(darg + 1);
			const Level *l = &G.lv;
			for (int i = 0; i < l->w * (l->h - 4); i++)
				if ((l->coll[i] & 15) == want && (darg[0] != 'c' || !(l->coll[i] >> 8)) && !(l->coll[i + l->w] & 15) && !(l->coll[i + 2 * l->w] & 15) && nth-- == 0) {
					G.pl.x = (float)(i % l->w) * LV_TILE + 12;
					G.pl.y = coll_ground(&G.cm, G.pl.x, (float)(i / l->w + 2) * LV_TILE, (float)(l->h * LV_TILE));
					G.pl.vx = G.pl.vy = 0;
					snap_camera();
					break;
				}
			break;
		}
		case DEMO_WARP:
			G.pl.x = (float)atoi(darg);
			G.pl.y = strchr(darg, ',') ? (float)atoi(strchr(darg, ',') + 1) : 0;
			{
				float g = coll_ground(&G.cm, G.pl.x, G.pl.y, (float)(G.lv.h * LV_TILE));
				G.pl.y = g >= 0 ? g : G.pl.y;
			}
			snap_camera();
			break;
		case DEMO_QUIT:
			goto done;
		default:
			break;
		}
#endif

		if (G.lock_out) {
			G.lock_out = playing = false;
			audio_stop_music();
			leave_course();
			menu_close();
			lock_open();
		}
		if (lock_showing()) {
			if (down & KEY_START)
				goto done;
			lock_step();
			demo_work();
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			top = screen_left(stereo_on());
			r3d_new_frame();
			EYES(top, right)
				lock_draw_top(eye);
			lock_draw_bottom(bot);
			C3D_FrameEnd(0);
#ifdef DEMO
			demo_frame_end();
#endif
			continue;
		}

		if (movie_playing()) {
			bool more = true;
			for (int i = 0; i < steps && more; i++)     // in time with its sound
				more = movie_step();
			demo_work();
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			top = screen_left(stereo_on());
			r3d_new_frame();
			EYES(top, right)
				movie_draw(eye);
			draw_lower(bot, playing);
			C3D_FrameEnd(0);
#ifdef DEMO
			demo_frame_end();
#endif
			if (!more)
				playing = movie_over();
			continue;
		}

		if (!playing && menu_current() == MN_TITLE) {
			if (!g_title_up && !g_title_failed) {
				g_title_up = start_course(TITLE_COURSE, true);
				g_title_failed = !g_title_up;
				G.course[0] = 0;
			}
		} else if (g_title_up) {
			g_title_up = false;
			audio_stop_music();
			if (!playing)
				leave_course();
		}

		MenuData md = {
			.scene = g_title_up,
			.courses = (const char (*)[8])g_courses, .ncourses = g_ncourses,
			.progress = save_progress(), .course = G.course,
			.lives = G.lives, .coins = G.coins, .score = G.score, .stars = G.stars,
			.time_left = G.time_left, .time_bonus = G.time_bonus,
			.flag_course = G.cp_set ? G.course : NULL, .continues = save_stats()->continues,
		};

		if (T.phase == T_COVER || T.phase == T_CARD) {
			T.t += steps;
			if (T.phase == T_COVER && T.t > wipe_len(T.out, true)) {
				bool card = false;
				audio_stop_music();
				switch (T.go) {
				case GO_COURSE: {
					// the midway flag counts as long as this course is not left for another
					bool again = G.cp_set && !strncmp(G.course, g_courses[T.arg], 5);
					g_msg[0] = 0;
					G.timeup = false;
					card_shown_course = g_courses[T.arg];
					G.in_wipe = T.in;
					G.in_wipe_set = true;
					demo_prof_log("before");
					PROF(0, "all", playing = start_course(g_courses[T.arg], !again));
					demo_prof_log(g_courses[T.arg]);
					audio_stop_music();
					if (playing)
						menu_close();
					else if (!G.lock_out)
						menu_open(MN_COURSE, &md);
					card = playing;
					break;
				}
				case GO_ROOF:
					keep_stats();
					save_store();
					playing = start_roof();
					if (playing) {
						menu_close();
						T.phase = T_IDLE;   // it uncovers itself
						T.t = 0;
						continue;
					}
					// fall through
				case GO_CONTINUE:
				case GO_MAP:
					playing = false;
					if (T.go == GO_CONTINUE) {
						G.lives = 5;
						G.coins = G.score = 0;
						save_stats()->power = save_stats()->reserve = 0;
						G.cp_set = false;
						save_stats()->continues++;
						md.continued = true;
						md.continues = save_stats()->continues;
						md.flag_course = NULL;
					}
					keep_stats();
					save_store();
					leave_course();
					if (G.next_course)
						menu_select_course(G.next_course - 1);
					G.next_course = 0;
					menu_open(MN_COURSE, &md);
					break;
				case GO_LINK:
					wm3d_cross();
					break;
				case GO_WORLD:
					menu_open_world(&md, T.arg);
					break;
				case GO_FILE:
					take_stats();
					G.cp_set = false;
					if (!save_exists(save_current()) && start_movie(MOVIE_OPENING))
						break;
					menu_open(MN_COURSE, &md);
					break;
				case GO_MOVIE:
					playing = false;
					keep_stats();
					save_store();
					G.next_course = 0;
					G.cp_set = false;
					if (!start_movie((MovieId)T.arg))
						menu_open(MN_COURSE, &md);
					break;
				case GO_TITLE:
					keep_stats();
					save_store();
					G.cp_set = false;
					menu_open(MN_TITLE, &md);
					break;
				default:
					break;
				}
				T.phase = card ? T_CARD : T_UNCOVER;
				T.t = 0;
			} else if (T.phase == T_CARD && (T.t > PREGAME_FRAMES || (T.t > 40 && (down & KEY_A)))) {
				T.phase = T_IDLE;        // the course uncovers itself (G.fade_in)
				play_zone_music(true);
			}
			demo_work();
			C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
			top = screen_left(stereo_on());
			r3d_new_frame();
			EYES(top, right) {
			if (T.phase == T_CARD) {
				C2D_TargetClear(eye, C2D_Color32(0, 0, 0, 255));
				screen_begin(eye);
				r3d_state_2d();
				pregame_draw(card_shown_course, G.lives, T.t);
				if (T.t > PREGAME_FRAMES - 16)
					C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(0, 0, 0, 16 * (T.t - PREGAME_FRAMES + 16) > 255 ? 255 : 16 * (T.t - PREGAME_FRAMES + 16)));
			} else if (T.phase == T_COVER) {
				if (playing || (g_title_up && menu_current() == MN_TITLE))
					draw_play(eye, tbuf);
				if (menu_current() != MN_NONE)
					menu_draw(eye, &md);
				screen_begin(eye);
				r3d_state_2d();
				wipe_draw(T.out, true, T.t);
			} else {
				C2D_TargetClear(eye, C2D_Color32(0, 0, 0, 255));
				screen_begin(eye);
			}
			}
			draw_lower(bot, playing);
			C3D_FrameEnd(0);
#ifdef DEMO
			demo_frame_end();
#endif
			continue;
		}
		if (T.phase == T_UNCOVER && (T.t += steps) > wipe_len(T.in, false))
			T.phase = T_IDLE;

		if (!playing || menu_current() != MN_NONE) {
			int tap_x, tap_y;
			if (menu_current() == MN_COURSE && tapped(down, &tap_x, &tap_y) && lower_hit_stock(tap_x, tap_y))
				down |= KEY_Y;           // the stock
			MenuResult r = menu_update(down, held, &md);
			for (int i = 1, id = menu_current(); i < steps && r.act == MA_NONE && menu_current() == (MenuId)id; i++)
				r = menu_update(0, held, &md);
			switch (r.act) {
			case MA_QUIT:
				goto done;
			case MA_PLAY:
				if (r.arg >= 0 && r.arg < g_ncourses)
					go_to(GO_COURSE, r.arg, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_LINK:
				go_to(GO_LINK, 0, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_WORLD:
				go_to(GO_WORLD, r.arg, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_FILE:
				go_to(GO_FILE, 0, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_TITLE:
				go_to(GO_TITLE, 0, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_RESUME:
				menu_close();
				break;
			case MA_RESTART:
				G.timeup = false;
				menu_close();
				start_course(G.course, true);
				break;
			case MA_EXIT:
				if (G.loaded && !G.timeup)
					keep_power();
				go_to(GO_MAP, 0, WIPE_CIRCLE, WIPE_CIRCLE);
				break;
			case MA_CONTINUE:
				G.score += G.time_bonus;
				G.time_left = G.time_bonus = 0;
				after_course();
				break;
			case MA_RETRY:
				if (menu_current() == MN_TIMEUP) {
					menu_close();
					G.timeup = false;
					G.pl.dead = true;
					G.dead_timer = 110;
					audio_play_music(MUSIC_DOWN, true);
				} else {        // game over: the map, and its continue window
					go_to(GO_CONTINUE, 0, WIPE_CIRCLE, WIPE_CIRCLE);
				}
				break;
			default:
				break;
			}
			if (T.phase == T_IDLE || T.phase == T_UNCOVER)
				menu_music();
			if (menu_current() != MN_NONE) {
				demo_work();
				C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
				top = screen_left(stereo_on());
				r3d_new_frame();
				EYES(top, right) {
				if ((playing && menu_is_overlay()) || (g_title_up && menu_current() == MN_TITLE))
					draw_play(eye, tbuf);
				menu_draw(eye, &md);
				if (T.phase == T_UNCOVER) {
					screen_begin(eye);
					r3d_state_2d();
					wipe_draw(T.in, false, T.t);
				}
				}
				draw_lower(bot, playing);
				C3D_FrameEnd(0);
#ifdef DEMO
				demo_frame_end();
#endif
				continue;
			}
		}

		if ((down & KEY_START) && !staff_on()) {
			menu_open(MN_PAUSE, &md);
			audio_sfx(SFX_PAUSE);
			continue;
		}
		int tap_x, tap_y;
		if ((down & KEY_SELECT) || (tapped(down, &tap_x, &tap_y) && lower_hit_reserve(tap_x, tap_y)))
			drop_reserve();
		if (down & KEY_L) {
			act3d_toggle();
			snprintf(g_msg, sizeof g_msg, "%s", act3d_status());
		}

		for (int i = 0; i < steps && G.loaded && !G.want_menu && (T.phase == T_IDLE || T.phase == T_UNCOVER); i++) {
			g_threw = false;
			update_play(held, i ? 0 : down);
			update_wall();
			act3d_player_step(&G.pl, g_threw);
		}
		act3d_headless = lock_locked() && G.clear_timer > 0 && G.goal >= 0 && G.pl.goal >= GOAL_FRONT;   // as he turns to the front
		if (!G.loaded) {        // an area would not load, nor the one before it: back to the map
			keep_stats();
			playing = false;
			leave_course();
			G.want_menu = 0;
			menu_open(MN_COURSE, &md);
			continue;
		}
		if (G.want_menu) {
			md.lives = G.lives; md.score = G.score; md.stars = G.stars;
			md.time_left = G.time_left; md.time_bonus = G.time_bonus;
			menu_open((MenuId)(G.want_menu - 1), &md);
			G.want_menu = 0;
		}

		demo_work();
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		top = screen_left(stereo_on());
		r3d_new_frame();
		EYES(top, right)
			draw_play(eye, tbuf);
		draw_lower(bot, playing);
		C3D_FrameEnd(0);
#ifdef DEMO
		demo_frame_end();
#endif
	}
done:
	act3d_exit();
	hud_exit();
	lower_exit();
	menus_exit();
	audio_exit();
	if (G.loaded)
		level_free(&G.lv);
	spr_exit();
	objects_exit();
	C2D_TextBufDelete(tbuf);
	C2D_Fini();
	C3D_Fini();
	romfsExit();
	gfxExit();
	return 0;
}
