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
#include "player.h"
#include "enemies.h"
#include "audio.h"
#include "items.h"
#include "spr.h"
#include "objects.h"
#include "layout.h"
#include "menus.h"
#include "save.h"
#include "hud.h"
#include "r3d.h"
#include "act3d.h"
#include "extras.h"

#define SCREEN_W 400   // top screen
#define SCREEN_H 240
#define MAX_LEVELS 300
#define FADE_FRAMES 16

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

static C2D_SpriteSheet g_goal_pole, g_goal_fort;
static void record_clear(void);
static char g_msg[64];      // shown on the bottom screen (load errors etc.)
static u32 g_anim_frame;   // advances once per frame, drives tile animations

#define MAX_FIREBALLS 2
typedef struct { float x, y, vx, vy; int life; bool alive; } Fireball;
static Fireball g_fb[MAX_FIREBALLS];


// Draw the visible part of one tile layer. With a player, the block it last
// bumped is drawn raised for a few frames.
static void draw_layer(const Level *lv, const u16 *map, int icx, int icy, const Player *pl)
{
	int tx0 = icx / LV_TILE, ty0 = icy / LV_TILE;
	for (int ty = ty0; ty <= ty0 + SCREEN_H / LV_TILE + 1; ty++) {
		if (ty < 0 || ty >= lv->h)
			continue;
		for (int tx = tx0; tx <= tx0 + SCREEN_W / LV_TILE + 1; tx++) {
			if (tx < 0 || tx >= lv->w)
				continue;
			u16 cell = map[ty * lv->w + tx];
			if (cell == LV_EMPTY)
				continue;
			cell = level_anim_cell(lv, cell, g_anim_frame);
			if (cell >= lv->ntiles)
				continue;
			float px = (float)(tx * LV_TILE - icx);
			float py = (float)(ty * LV_TILE - icy);
			if (pl && pl->bump_timer > 0 && tx == pl->bumped_tx && ty == pl->bumped_ty) {
				int t = pl->bump_timer;
				py -= (float)(t > 4 ? 8 - t : t) * 2.0f;
			}
			C2D_Image img = { lv->img.tex, &lv->subs[cell] };
			C2D_DrawImageAt(img, px, py, 0.0f, NULL, 1.0f, 1.0f);
		}
	}
}

// ------------------------------------------------------------ game state

typedef struct {
	Level lv;
	bool loaded;
	char course[8];          // "01-01"
	int area;
	CollMap cm;
	Player pl;
	Sprites spr;
	Items its;
	Objects objs;
	Extras ext;
	int stars;               // star coins this course (bit per coin)
	bool cp_set;             // midway flag taken: respawn there
	int cp_area;
	float cp_x, cp_y;
	float camX, camY;
	int lives, coins, score, time_left, time_tick;
	int dead_timer, clear_timer;
	int fade;                // >0 fading out before an area change
	int pending_area, pending_ent;
	int fade_in;
	int time_bonus;          // points the time bonus gave at the goal
	int want_menu;           // MenuId + 1 to open after this frame, 0 for none
	bool timeup;             // the time-up screen is open (Mario dies after it)
} Game;

static Game G;

static float ground_below(float x, float y)
{
	float g = coll_ground(&G.cm, x, y - 24.0f, y + 24.0f * 16);
	return g;
}

// Put the player at entrance e of the current area, as if arriving through it.
static void place_at_entrance(const LvEntrance *e, bool keep_big)
{
	bool big = G.pl.big;
	float x = e ? e->x + 24.0f : 48.0f;
	float y = e ? e->y : 0.0f;
	if (e) {
		switch (e->type) {
		case ENT_PIPE_DOWN:   // ceiling pipe: drop out underneath
			y = e->y + 24.0f + 48.0f;
			break;
		case ENT_PIPE_LEFT:
			x = e->x - 12.0f; y = e->y + 48.0f;
			break;
		case ENT_PIPE_RIGHT:
			x = e->x + 60.0f; y = e->y + 48.0f;
			break;
		case ENT_NORMAL: case ENT_NORMAL1: case ENT_DOOR: default:
			x = e->x + 12.0f; y = e->y;
			break;
		case ENT_PIPE_UP:
			break;
		}
	}
	float g = ground_below(x, y);
	if (g >= 0)
		y = g;
	else if (!e)
		coll_find_spawn(&G.cm, &x, &y);
	player_init(&G.pl, x, y);
	if (keep_big && big)
		player_set_big(&G.pl, true);
}

static void snap_camera(void)
{
	G.camX = G.pl.x - SCREEN_W * 0.45f;
	G.camY = G.pl.y - SCREEN_H * 0.7f;
}

// Load an area of the current course. ent_id < 0: course start.
static bool unhandled_known(int t)
{
	return sprites_handles(t) || objects_handles(t) || extras_handles(t);
}

static bool enter_area(int area, int ent_id, bool keep_big)
{
	char name[16];
	const char *err = NULL;
	snprintf(name, sizeof name, "%s-%d", G.course, area);
	if (G.loaded)
		level_free(&G.lv);
	G.loaded = level_load(&G.lv, name, &err);
	if (!G.loaded) {
		snprintf(g_msg, sizeof g_msg, "%s: %s", name, err);
		return false;
	}
	G.area = area;
	act3d_set_background(G.lv.bga, G.lv.bgb);
	G.cm = (CollMap){ G.lv.coll, G.lv.heights, G.lv.w, G.lv.h };
	sprites_init(&G.spr, (const unsigned short *)G.lv.spr, G.lv.nspr,
	             sizeof(LvSprite) / 2);
	items_init(&G.its);
	memset(g_fb, 0, sizeof g_fb);
	objects_init(&G.objs, &G.lv, G.stars, G.cp_set && G.cp_area == area);
	extras_init(&G.ext, &G.lv);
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
	if (G.spr.goal_x >= 0) {
		float g = coll_ground(&G.cm, G.spr.goal_x + 12.0f, 0.0f, (float)(G.lv.h * LV_TILE));
		G.spr.goal_y = g >= 0 ? g : (float)(G.lv.h * LV_TILE);
	}
	snap_camera();
	G.fade_in = FADE_FRAMES;
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (!z && G.lv.nzone)
		z = &G.lv.zone[0];
	audio_play_music(z ? z->music : 0, false);
	return true;
}

// Start (or restart) a course. After a death with the midway flag taken,
// play resumes at the flag.
static bool start_course(const char *course, bool fresh)
{
	snprintf(G.course, sizeof G.course, "%.5s", course);
	if (fresh) {
		G.cp_set = false;
		G.stars = 0;
	}
	G.time_tick = 0;
	G.dead_timer = G.clear_timer = G.fade = 0;
	if (G.cp_set) {
		if (!enter_area(G.cp_area, -1, false))
			return false;
		float y = G.cp_y;
		float g = coll_ground(&G.cm, G.cp_x, y - 48.0f, y + 24.0f * 16);
		player_init(&G.pl, G.cp_x, g >= 0 ? g : y);
		snap_camera();
	} else if (!enter_area(1, -1, false)) {
		return false;
	}
	G.time_left = G.lv.time_limit;
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (!z && G.lv.nzone)
		z = &G.lv.zone[0];
	audio_play_music(z ? z->music : 0, true);   // from the intro
	return true;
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


static void update_fireballs(Player *pl, u32 down)
{
	if (pl->fire && !pl->dead && (down & (KEY_B | KEY_Y))) {
		for (int i = 0; i < MAX_FIREBALLS; i++) {
			Fireball *f = &g_fb[i];
			if (f->alive)
				continue;
			float d = pl->facing_left ? -1.0f : 1.0f;
			*f = (Fireball){ pl->x + d * 10.0f, pl->y - 22.0f, d * 4.5f, 2.0f, 150, true };
			audio_sfx(SFX_FIRE);
			break;
		}
	}
	for (int i = 0; i < MAX_FIREBALLS; i++) {
		Fireball *f = &g_fb[i];
		if (!f->alive)
			continue;
		if (--f->life <= 0) { f->alive = false; continue; }
		float nx = f->x + f->vx;
		if (coll_box_wall(&G.cm, nx, f->y, 4.0f, 8.0f) && coll_box_wall(&G.cm, nx, f->y - 6.0f, 4.0f, 8.0f)) {
			f->alive = false;
			continue;
		}
		f->x = nx;
		f->vy += 0.45f;
		if (f->vy > 6.0f) f->vy = 6.0f;
		float g = coll_ground(&G.cm, f->x, f->y, f->y + f->vy + 2.0f);
		if (g >= 0 && f->vy > 0) {   // bounce along the ground
			f->y = g;
			f->vy = -3.8f;
		} else {
			f->y += f->vy;
		}
		if (f->y > G.lv.h * LV_TILE + 24 || f->x < G.camX - 40 || f->x > G.camX + SCREEN_W + 40) {
			f->alive = false;
			continue;
		}
		if (sprites_hit(&G.spr, f->x, f->y - 5.0f, 6.0f) ||
		    objects_hit(&G.objs, f->x, f->y - 5.0f, 6.0f) ||
		    extras_hit(&G.ext, f->x, f->y - 5.0f, 6.0f)) {
			f->alive = false;
			G.score += 100;
		}
	}
}

static void draw_fireballs(float camX, float camY)
{
	for (int i = 0; i < MAX_FIREBALLS; i++) {
		const Fireball *f = &g_fb[i];
		if (!f->alive)
			continue;
		float x = f->x - camX, y = f->y - 5.0f - camY;
		float t = (f->life & 7) * 0.785f;
		C2D_DrawCircleSolid(x, y, 0, 6.0f, C2D_Color32(0xE8, 0x40, 0x10, 0xFF));
		C2D_DrawCircleSolid(x + cosf(t) * 1.5f, y + sinf(t) * 1.5f, 0, 3.5f, C2D_Color32(0xFF, 0xD0, 0x40, 0xFF));
	}
}

// ------------------------------------------------------------ one frame

static void update_play(u32 held, u32 down)
{
	Player *pl = &G.pl;
	Level *lv = &G.lv;
	const int MW = lv->w, MH = lv->h;
	u32 ev = 0;

	if (G.fade > 0) {
		// going down a pipe: fade out, then load the destination
		if (--G.fade == 0) {
			int area = G.pending_area ? G.pending_area : G.area;
			if (!enter_area(area, G.pending_ent, true))
				enter_area(G.area, -1, true);
		}
		return;
	}
	if (G.fade_in > 0)
		G.fade_in--;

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
				start_course(G.course, false);
			}
		}
		return;
	}
	if (G.clear_timer > 0) {
		player_update(pl, &G.cm, KEY_RIGHT, 0);
		if (--G.clear_timer == 0)
			G.want_menu = MN_CLEAR + 1;
		return;
	}

	const LvEntrance *pipe = G.fade_in ? NULL : pipe_under_player(held);
	if (pipe) {
		G.pending_area = pipe->dest_area;
		G.pending_ent = pipe->dest_id;
		G.fade = FADE_FRAMES;
		audio_sfx(SFX_PIPE);
		return;
	}

	int before = pl->coins;
	objects_move(&G.objs, pl);
	float prev_y = pl->y;
	ev = player_update(pl, &G.cm, held, down);
	ev |= sprites_update(&G.spr, &G.cm, pl, G.camX);
	ObjEvents oe;
	objects_update(&G.objs, pl, prev_y, G.camX, held, &oe);
	if (oe.enter_ent >= 0) {   // into a rolling hill's pipe
		const LvEntrance *e = level_entrance(&G.lv, oe.enter_ent);
		if (e) {
			G.pending_area = e->dest_area;
			G.pending_ent = e->dest_id;
			G.fade = FADE_FRAMES;
			return;
		}
	}
	G.coins += oe.coins;
	if (oe.coins || pl->coins != before)
		audio_sfx(SFX_COIN);
	if (G.coins >= 100) {   // 100 coins: extra life
		G.coins -= 100;
		G.lives++;
		audio_sfx(SFX_ONEUP);
	}
	G.score += oe.score;
	G.stars |= oe.star;
	if (oe.hurt && pl->invuln == 0)
		ev |= PLAYER_EV_HURT;
	if (oe.kill)
		ev |= PLAYER_EV_FELL;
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
	if (oe.boss_clear && G.clear_timer == 0) {   // tower / castle beaten
		G.clear_timer = 240;
		G.time_bonus = G.time_left * 50;
		G.score += G.time_bonus;
		record_clear();
		audio_play_music(atoi(G.course + 3) >= 24 ? MUSIC_CASTLE_CLEAR : MUSIC_TOWER_CLEAR, true);
	}
	if (oe.spawn_goomba)
		sprites_spawn_goomba(&G.spr, oe.spawn_x, oe.spawn_y, pl->x < oe.spawn_x ? -0.6f : 0.6f);
	if (oe.pow) {
		G.score += 100 * sprites_pow(&G.spr, G.camX);
		audio_sfx(SFX_POW);
	}
	if (oe.midway) {
		G.cp_set = true;
		G.cp_area = G.area;
		G.cp_x = oe.midway_x;
		G.cp_y = oe.midway_y;
	}
	G.coins += pl->coins - before;
	G.score += (pl->coins - before) * 50;
	if (ev & PLAYER_EV_STOMP) {
		G.score += 100;
		audio_sfx(SFX_STOMP);
	}
	if (ev & PLAYER_EV_JUMP)
		audio_sfx(SFX_JUMP);
	// the in-game clock runs a little faster than real seconds
	if (++G.time_tick >= 40) {
		G.time_tick = 0;
		if (G.time_left > 0 && --G.time_left == 0 && G.clear_timer == 0) {
			G.timeup = true;        // the time-up screen, then Mario dies
			G.want_menu = MN_TIMEUP + 1;
			audio_stop_music();
		}
	}
	ev |= items_update(&G.its, &G.cm, pl);
	if (ev & (PLAYER_EV_POWERUP | PLAYER_EV_FIRE))
		audio_sfx(SFX_GROW);
	if (ev & PLAYER_EV_POWERUP) {
		G.score += 1000;
		player_set_big(pl, true);
	}
	if (ev & PLAYER_EV_1UP) {
		G.lives++;
		audio_sfx(SFX_ONEUP);
	}
	if (ev & PLAYER_EV_STAR) {
		G.score += 1000;
		pl->star = 600;
	}
	if (ev & PLAYER_EV_FIRE) {
		G.score += 1000;
		player_set_big(pl, true);
		pl->fire = true;
	}
	if (pl->star > 0)
		ev &= ~PLAYER_EV_HURT;
	if ((ev & PLAYER_EV_HURT) && pl->big && !(ev & PLAYER_EV_FELL)) {
		if (pl->fire)
			pl->fire = false;         // fire -> big
		else
			player_set_big(pl, false);   // big -> small instead of dying
		pl->invuln = 120;
		ev &= ~PLAYER_EV_HURT;
	}
	update_fireballs(pl, down);
	if (ev & (PLAYER_EV_HURT | PLAYER_EV_FELL)) {
		pl->dead = true;
		G.dead_timer = 110;
		audio_play_music(MUSIC_DOWN, true);
	}
	if (G.spr.goal_x >= 0 && pl->x >= G.spr.goal_x + 12.0f && !pl->dead) {
		G.clear_timer = 240;
		record_clear();
		G.time_bonus = G.time_left * 50;
		G.score += G.time_bonus;
		audio_play_music(MUSIC_CLEAR, true);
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
				if ((lv->coll[i] & 0xFF) == C_EMPTY && (lv->coll_src[i] & 0xFF) == C_COIN)
					lv->map[i] = LV_EMPTY;
			}
	}
	if (ev & PLAYER_EV_BUMP) {
		int i = pl->bumped_ty * MW + pl->bumped_tx;
		if (i >= 0 && i < MW * MH && (lv->coll[i] & 0xFF) == C_BRICK && pl->big) {
			lv->coll[i] = C_EMPTY;   // big: smash the brick
			lv->map[i] = LV_EMPTY;
			audio_sfx(SFX_BREAK);
			G.score += 50;
		} else if (i >= 0 && i < MW * MH && (lv->coll[i] & 0xFF) == C_QBLOCK &&
		           lv->coll[i] != POW_TILE) {
			if (lv->coll[i] >> 8) {   // holds an item: out comes a power-up
				// small: a mushroom; already big: a fire flower
				int code = lv->coll[i] >> 8;
				int kind = code == BLOCK_1UP ? ITEM_1UP : code == BLOCK_STAR ? ITEM_STAR :
				           pl->big ? ITEM_FIRE : ITEM_MUSHROOM;
				items_spawn(&G.its, pl->bumped_tx, pl->bumped_ty, !pl->facing_left, kind);
			} else {
				pl->coins++;
				G.coins++;
				G.score += 200;
			}
			lv->coll[i] = C_SOLID;   // then it's a used, solid block
			if (lv->used_block_cell >= 0)
				lv->map[i] = (u16)lv->used_block_cell;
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

static void clamp_camera(void)
{
	float x0 = 0, y0 = 0;
	float x1 = (float)(G.lv.w * LV_TILE - SCREEN_W);
	float y1 = (float)(G.lv.h * LV_TILE - SCREEN_H);
	const LvZone *z = level_zone_at(&G.lv, G.pl.x, G.pl.y);
	if (z) {
		x0 = z->x; y0 = z->y;
		x1 = z->x + z->w - SCREEN_W;
		y1 = z->y + z->h - SCREEN_H;
		if (x1 < x0) x1 = x0 = z->x + (z->w - SCREEN_W) / 2.0f;
		if (y1 < y0) y1 = y0 = z->y + (z->h - SCREEN_H) / 2.0f;
	}
	G.camX = clampf(G.camX, x0, x1 > x0 ? x1 : x0);
	G.camY = clampf(G.camY, y0, y1 > y0 ? y1 : y0);
}

static void draw_play(C3D_RenderTarget *top, C2D_TextBuf tbuf)
{
	Level *lv = &G.lv;
	clamp_camera();
	int icx = (int)G.camX, icy = (int)G.camY;
	C2D_TargetClear(top, rgba_to_c2d(lv->bg_color));
	C2D_SceneBegin(top);

	r3d_state_2d();   // 2D never writes depth, so the models' depth stays clean
	// background: the game's own models when they load (both layers, tiled
	// sideways with parallax), else the pre-rendered picture
	float bottom_cam = (float)(lv->h * LV_TILE - SCREEN_H);
	{
		const LvZone *z = level_zone_at(lv, G.pl.x, G.pl.y);
		if (z)
			bottom_cam = (float)(z->y + z->h - SCREEN_H);
	}
	if (!act3d_background(G.camX, G.camY, bottom_cam) && lv->bg_sheet) {
		const Tex3DS_SubTexture *st = lv->bg_img.subtex;
		float bw = st->width, bh = st->height;
		float by = SCREEN_H - bh * 0.55f - (G.camY - bottom_cam) * 0.15f;
		float bx = -fmodf(G.camX * 0.3f, bw);
		for (float x = bx; x < SCREEN_W; x += bw)
			C2D_DrawImageAt(lv->bg_img, x, by, 0.0f, NULL, 1.0f, 1.0f);
	}

	draw_layer(lv, lv->map_l2, icx, icy, NULL);
	items_draw(&G.its, (float)icx, (float)icy);   // behind blocks while rising
	objects_draw_back(&G.objs, (float)icx, (float)icy, g_anim_frame);   // in pipes
	// goal: the fort behind, then the pole on its block (models from the disc)
	if (G.spr.goal_x >= 0) {
		float gx = G.spr.goal_x + 12.0f - icx, gy = G.spr.goal_y - icy;
		if (g_goal_fort) {
			C2D_Image im = C2D_SpriteSheetGetImage(g_goal_fort, 0);
			C2D_DrawImageAt(im, gx + 168 - im.subtex->width / 2, gy - im.subtex->height, 0, NULL, 1, 1);
		}
		if (g_goal_pole) {
			C2D_Image im = C2D_SpriteSheetGetImage(g_goal_pole, 0);
			C2D_DrawImageAt(im, gx - im.subtex->width / 2, gy - im.subtex->height, 0, NULL, 1, 1);
		} else {
			C2D_DrawRectSolid(gx - 2, gy - 9 * LV_TILE, 0, 4, 9 * LV_TILE, C2D_Color32(0x30, 0xB0, 0x40, 0xFF));
		}
	}
	draw_layer(lv, lv->map, icx, icy, &G.pl);
	objects_draw(&G.objs, (float)icx, (float)icy, g_anim_frame);

	sprites_draw(&G.spr, (float)icx, (float)icy);
	extras_draw(&G.ext, (float)icx, (float)icy);
	if (!(G.pl.invuln > 0 && (G.pl.invuln / 3) & 1))
		draw_player(&G.pl, (float)icx, (float)icy);

	draw_layer(lv, lv->map_l0, icx, icy, NULL);
	draw_fireballs((float)icx, (float)icy);
	objects_draw_front(&G.objs, (float)icx, (float)icy, g_anim_frame);

	// HUD
	C2D_TextBufClear(tbuf);
	HudData hd = { G.lives, G.coins, G.score, G.stars, G.time_left };
	hud_draw(&hd);
	if (G.clear_timer > 0 || G.dead_timer > 0) {
		C2D_Text big;
		C2D_TextParse(&big, tbuf, G.clear_timer > 0 ? "COURSE CLEAR!" : "TOO BAD!");
		C2D_TextOptimize(&big);
		C2D_DrawText(&big, C2D_WithColor | C2D_AlignCenter, 201, 101, 0, 1.2f, 1.2f, C2D_Color32(0, 0, 0, 0xA0));
		C2D_DrawText(&big, C2D_WithColor | C2D_AlignCenter, 200, 100, 0, 1.2f, 1.2f, C2D_Color32(0xFF, 0xE0, 0x30, 0xFF));
	}

	// fades between areas
	int a = 0;
	if (G.fade > 0)
		a = 255 * (FADE_FRAMES - G.fade) / FADE_FRAMES;
	else if (G.fade_in > 0)
		a = 255 * G.fade_in / FADE_FRAMES;
	if (a > 0)
		C2D_DrawRectSolid(0, 0, 0, SCREEN_W, SCREEN_H, C2D_Color32(0, 0, 0, a));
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

static void record_clear(void)
{
	int i = course_index(G.course);
	if (i < 0)
		return;
	save_progress()[i] |= 1 | ((G.stars & 7) << 1);
	save_store();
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

static void text(C2D_TextBuf buf, const char *str, float x, float y, float sc, u32 col, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, buf, str);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, sc, sc, col);
}

// The bottom screen during play.
static void draw_bottom_play(C3D_RenderTarget *bot, C2D_TextBuf buf)
{
	const u32 white = C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF);
	const u32 soft = C2D_Color32(0xB0, 0xC0, 0xE8, 0xFF);
	const u32 gold = C2D_Color32(0xFF, 0xE0, 0x30, 0xFF);
	char line[96];
	C2D_TargetClear(bot, C2D_Color32(0x14, 0x24, 0x50, 0xFF));
	C2D_SceneBegin(bot);
	C2D_TextBufClear(buf);
	C2D_DrawRectSolid(0, 0, 0, 320, 34, C2D_Color32(0x0C, 0x18, 0x38, 0xFF));
	course_label(G.course, line, sizeof line);
	text(buf, line, 160, 8, 0.7f, gold, C2D_AlignCenter);
	spr_draw(G.pl.fire ? SPR_P_FIRE_WAIT : G.pl.big ? SPR_P_BIG_WAIT : SPR_P_SMALL_WAIT, 34, 96, false);
	snprintf(line, sizeof line, "x %d", G.lives);
	text(buf, line, 58, 66, 0.8f, white, 0);
	spr_draw(SPR_COIN, 180, 92, false);
	snprintf(line, sizeof line, "x %02d", G.coins);
	text(buf, line, 198, 66, 0.8f, white, 0);
	snprintf(line, sizeof line, "score %07d     time %03d", G.score, G.time_left);
	text(buf, line, 160, 112, 0.6f, soft, C2D_AlignCenter);
	for (int k = 0; k < 3; k++) {
		float x = 100 + k * 60;
		if (G.stars & (1 << k))
			spr_draw(SPR_STAR_COIN, x, 196, false);
		else
			C2D_DrawCircleSolid(x, 172, 0, 20, C2D_Color32(0x30, 0x40, 0x70, 0xFF));
	}
	text(buf, act3d_status(), 160, 196, 0.4f, soft, C2D_AlignCenter);
	text(buf, "START pause   SELECT restart   L: 3D on/off", 160, 218, 0.4f, soft, C2D_AlignCenter);
	if (g_msg[0])
		text(buf, g_msg, 160, 36, 0.45f, C2D_Color32(0xFF, 0x80, 0x80, 0xFF), C2D_AlignCenter);
}

int main(void)
{
	gfxInitDefault();
	romfsInit();

	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();
	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
	C3D_RenderTarget *bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
	C2D_TextBuf tbuf = C2D_TextBufNew(512);
	C2D_TextBuf bbuf = C2D_TextBufNew(512);

	if (!spr_init())
		snprintf(g_msg, sizeof g_msg, "character sprites failed to load");
	g_goal_pole = C2D_SpriteSheetLoad("romfs:/lv/goal_pole.t3x");
	g_goal_fort = C2D_SpriteSheetLoad("romfs:/lv/goal_fort.t3x");
	audio_init();
	act3d_init();
	extras_config_load();
	build_course_list();
	save_set_courses((const char (*)[8])g_courses, g_ncourses);
	save_load(0);
	menus_init();
	hud_init();
	if (g_ncourses == 0)
		snprintf(g_msg, sizeof g_msg, "no courses in romfs:/lv (run make)");

	bool playing = false;   // a course is loaded and running (possibly under an overlay)
	G.lives = 5;
	menu_open(MN_TITLE, NULL);

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();
		g_anim_frame++;

		MenuData md = {
			.courses = (const char (*)[8])g_courses, .ncourses = g_ncourses,
			.progress = save_progress(), .course = G.course,
			.lives = G.lives, .coins = G.coins, .score = G.score, .stars = G.stars,
			.time_left = G.time_left, .time_bonus = G.time_bonus,
		};

		if (!playing || menu_current() != MN_NONE) {
			MenuResult r = menu_update(down, held, &md);
			switch (r.act) {
			case MA_QUIT:
				goto done;
			case MA_PLAY:
				if (r.arg >= 0 && r.arg < g_ncourses) {
					G.coins = G.score = 0;
					G.lives = 5;
					g_msg[0] = 0;
					G.timeup = false;
					playing = start_course(g_courses[r.arg], true);
					if (playing)
						menu_close();
					else
						menu_open(MN_COURSE, &md);
				}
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
				audio_stop_music();
				playing = false;
				menu_open(MN_COURSE, &md);
				break;
			case MA_CONTINUE:
				audio_stop_music();
				playing = false;
				menu_open(MN_COURSE, &md);
				break;
			case MA_RETRY:
				if (menu_current() == MN_TIMEUP) {
					menu_close();
					G.timeup = false;
					G.pl.dead = true;
					G.dead_timer = 110;
					audio_play_music(MUSIC_DOWN, true);
				} else {        // game over: continue with fresh lives
					menu_close();
					G.lives = 5;
					G.coins = G.score = 0;
					start_course(G.course, true);
				}
				break;
			default:
				break;
			}
			if (menu_current() != MN_NONE) {
				C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
				if (playing && menu_is_overlay())
					draw_play(top, tbuf);
				menu_draw(top, bot, &md);
				C3D_FrameEnd(0);
				continue;
			}
		}

		if (down & KEY_START) {
			menu_open(MN_PAUSE, &md);
			continue;
		}
		if (down & KEY_L) {
			act3d_toggle();
			snprintf(g_msg, sizeof g_msg, "%s", act3d_status());
		}
		if (down & KEY_SELECT)
			start_course(G.course, true);

		update_play(held, down);
		if (G.want_menu) {
			md.lives = G.lives; md.score = G.score; md.stars = G.stars;
			md.time_left = G.time_left; md.time_bonus = G.time_bonus;
			menu_open((MenuId)(G.want_menu - 1), &md);
			G.want_menu = 0;
		}

		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		draw_play(top, tbuf);
		draw_bottom_play(bot, bbuf);
		C3D_FrameEnd(0);
	}
done:
	act3d_exit();
	hud_exit();
	menus_exit();
	audio_exit();
	if (G.loaded)
		level_free(&G.lv);
	spr_exit();
	objects_exit();
	C2D_TextBufDelete(tbuf);
	C2D_TextBufDelete(bbuf);
	C2D_Fini();
	C3D_Fini();
	romfsExit();
	gfxExit();
	return 0;
}
