// NSMBW-3DS - course objects: coins, red coins, star coins, midway flag,
// ? / brick block sprites, moving platforms and piranha plants.
//
// Sprite ids and settings follow Reggie's spritedata (nybble 1 = high nybble
// of the first settings byte).

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <3ds.h>
#include <citro2d.h>
#include "objects.h"
#include "gamefiles.h"
#include "player.h"
#include "spr.h"
#include "stereo.h"
#include "items.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"

enum {
	O_STAR_COIN = 32,
	O_PLATFORM_H = 23,
	O_PLATFORM_V = 31,
	O_PIRANHA_PIPE = 65,
	O_PIRANHA_GROUND = 73,
	O_RED_COIN = 144,
	O_COIN = 147,
	O_MIDWAY = 188,
	O_QBLOCK = 207,
	O_BRICK = 209,
	O_HILL = 212,
	O_HILL_PIPE = 355,
	O_HILL_PIPES8 = 360,
	O_WATER = 138,
	O_LAVA = 139,
	O_POISON = 216,
	O_SPRING = 148,
	O_SPRING_BLOCK = 223,
	O_POW = 386,
	O_QBLOCK_TOAD = 422,
	O_ROULETTE = 176,
	O_RED_RING = 156,
	O_DOOR = 259,
	O_DOOR_GHOST = 276,
	O_DOOR_TOWER = 277,
	O_DOOR_CASTLE = 278,
	O_PIRANHA_DOWN = 66,
	O_PIRANHA_RIGHT = 67,
	O_PIRANHA_LEFT = 68,
	O_VENUS_UP = 69,
	O_CHEEP = 115,
	O_CHEEP_BIG = 334,
	O_CHEEP_SPINY = 395,
	O_THWOMP = 47,
	O_THWOMP_BIG = 48,
	O_HAMMERBRO = 95, O_FIREBRO = 80, O_BOOMBRO = 94,
	O_LINE_QBLOCK = 402,
	O_LINE_BRICK = 403,
	O_LARRY = 189, O_WENDY = 336, O_IGGY = 337, O_LEMMY = 340,
	O_MORTON = 344, O_ROY = 347, O_LUDWIG = 348,
	O_FIREBAR = 62,
	O_MUSHROOM = 441,
	O_TOWER_BLOCK = 356,
	O_MUSHROOM_V = 382,
	O_PIPE_GEN = 99,
	O_PODOBOO = 46,
	O_BOO = 131,
	O_LAUNCHER = 92,
	O_PSWITCH = 41,
	O_PSWITCH_BLOCK = 44,
	O_BLUE_COIN = 237,
	O_EXIT = 179,
	O_SIGN = 310,
	// made at run time
	O_BULLET = 1003,
	O_PROJ_RING = 1002,
	O_PROJ_FIRE = 1000,
	O_PROJ_HAMMER = 1001,
	O_PROJ_BALL = 1010,      // a Fire Bro's: bounces
	O_PROJ_BOOM = 1011,      // a boomerang

};

// The castle fights use the same seven bosses as the towers.
static int tower_boss(int t)
{
	switch (t) {
	case 192: return O_LARRY;
	case 364: return O_ROY;
	case 381: return O_LEMMY;
	case 375: return O_WENDY;
	case 372: return O_IGGY;
	case 349: return O_MORTON;
	case 365: return O_LUDWIG;
	}
	return t;
}

// True for sprite ids the code handles by name (for the unhandled-sprite log).
bool objects_handles(int t)
{
	if (gimmick_handles(t))
		return true;
	static const int ids[] = {
		O_STAR_COIN, O_PLATFORM_H, O_PLATFORM_V, O_PIRANHA_PIPE,
		O_PIRANHA_GROUND, O_RED_COIN, O_COIN, O_MIDWAY, O_QBLOCK, O_BRICK,
		O_HILL, O_HILL_PIPE, O_HILL_PIPES8, O_WATER, O_LAVA, O_POISON,
		O_SPRING, O_SPRING_BLOCK, O_POW, O_QBLOCK_TOAD, O_ROULETTE,
		O_RED_RING, O_DOOR,
		O_DOOR_GHOST, O_DOOR_TOWER, O_DOOR_CASTLE, O_PIRANHA_DOWN,
		O_PIRANHA_RIGHT, O_PIRANHA_LEFT, O_VENUS_UP, O_CHEEP, O_CHEEP_BIG,
		O_CHEEP_SPINY, O_THWOMP, O_THWOMP_BIG, O_HAMMERBRO, O_FIREBRO, O_BOOMBRO, O_LINE_QBLOCK,
		O_LINE_BRICK, O_LARRY, O_WENDY, O_IGGY, O_LEMMY, O_MORTON, O_ROY,
		O_LUDWIG, O_FIREBAR, O_MUSHROOM, O_TOWER_BLOCK, O_MUSHROOM_V,
		O_PIPE_GEN, O_PODOBOO, O_BOO, O_LAUNCHER, O_PSWITCH, O_PSWITCH_BLOCK,
		O_BLUE_COIN, O_EXIT, O_SIGN,
	};
	if (tower_boss(t) != t)
		return true;
	for (unsigned i = 0; i < sizeof ids / sizeof *ids; i++)
		if (ids[i] == t)
			return true;
	return false;
}


// rolling hill textures (tools/mklevels.py renders the disc's models)
enum { HT_S, HT_M, HT_L, HT_D, HT_D8, HT_COUNT };
static const char *const hill_names[HT_COUNT] = { "S", "M", "L", "D", "D8" };
static const char *const hill_themes[] = { "", "_koopa", "_chika" };   // by Level.theme
static int hill_theme;
static C2D_SpriteSheet hill_sheet[HT_COUNT];
static C2D_Image hill_img[HT_COUNT];
#define HILL_EDGE 4          // clear pixels around the hill in its picture (tools/mklevels.py)
#define DEG (3.14159265f / 180.0f)

static bool hill_texture(int t)
{
	if (!hill_sheet[t]) {
		// the theme's own, else its one hill for every size, else the grassy one
		const char *th = hill_themes[hill_theme];
		char path[64];
		snprintf(path, sizeof path, "romfs:/lv/hill_%s%s.t3x", hill_names[t], th);
		hill_sheet[t] = sheet_open(path);
		if (!hill_sheet[t] && hill_theme && t < HT_L) {
			snprintf(path, sizeof path, "romfs:/lv/hill_L%s.t3x", th);
			hill_sheet[t] = sheet_open(path);
		}
		if (!hill_sheet[t]) {
			snprintf(path, sizeof path, "romfs:/lv/hill_%s.t3x", hill_names[t]);
			hill_sheet[t] = sheet_open(path);
		}
		if (!hill_sheet[t])
			return false;
		hill_img[t] = C2D_SpriteSheetGetImage(hill_sheet[t], 0);
		C3D_TexSetFilter(hill_img[t].tex, GPU_LINEAR, GPU_LINEAR);
		// the default wrap reads a border colour past the edge, which showed as a
		// thin dark line along each side of the turning picture
		C3D_TexSetWrap(hill_img[t].tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	}
	return true;
}

void objects_exit(void)
{
	for (int t = 0; t < HT_COUNT; t++) {
		if (hill_sheet[t])
			C2D_SpriteSheetFree(hill_sheet[t]);
		hill_sheet[t] = NULL;
	}
}

// radius in game units (16 per tile) for sprite 212's size setting
static const int hill_radius_units[8] = { 16, 144, 256, 400, 512, 80, 112, 160 };

#define PLAT_H 12.0f

static int nyb(const u8 *set, int n)
{
	u8 b = set[(n - 1) / 2];
	return (n & 1) ? (b >> 4) : (b & 15);
}

static bool is_boss(int t)
{
	return t == O_LARRY || t == O_WENDY || t == O_IGGY || t == O_LEMMY ||
	       t == O_MORTON || t == O_ROY || t == O_LUDWIG;
}

// sprite frames per boss: wait (2 frames), jump, hurt, shell (2 frames)
static void boss_frames(int t, int *wait, int *jump, int *hurt, int *shell)
{
	switch (t) {
#define B(T, N) case T: *wait = SPR_BOSS_##N##_WAIT; *jump = SPR_BOSS_##N##_JUMP; \
	*hurt = SPR_BOSS_##N##_HURT; *shell = SPR_BOSS_##N##_SHELL; break;
	B(O_WENDY, WENDY) B(O_IGGY, IGGY) B(O_LEMMY, LEMMY) B(O_MORTON, MORTON)
	B(O_ROY, ROY) B(O_LUDWIG, LUDWIG)
	default: B(O_LARRY, LARRY)
#undef B
	}
}

static bool tracked(int type)
{
	if (type == O_MUSHROOM || type == O_MUSHROOM_V || type == O_PIPE_GEN || type == O_TOWER_BLOCK)
		return true;
	if (is_boss(type) || type == O_FIREBAR || type == O_PODOBOO || type == O_BOO ||
	    type == O_LAUNCHER)
		return true;
	switch (type) {
	case O_STAR_COIN: case O_PLATFORM_H: case O_PLATFORM_V:
	case O_PIRANHA_PIPE: case O_PIRANHA_GROUND: case O_RED_COIN:
	case O_COIN: case O_MIDWAY:
	case O_HILL: case O_HILL_PIPE: case O_HILL_PIPES8:
	case O_SPRING: case O_SPRING_BLOCK: case O_POW:
	case O_RED_RING: case O_DOOR: case O_DOOR_GHOST: case O_DOOR_TOWER: case O_DOOR_CASTLE:
	case O_PIRANHA_DOWN: case O_PIRANHA_RIGHT: case O_PIRANHA_LEFT: case O_VENUS_UP:
	case O_CHEEP: case O_CHEEP_BIG: case O_CHEEP_SPINY: case O_THWOMP: case O_THWOMP_BIG:
	case O_HAMMERBRO: case O_FIREBRO: case O_BOOMBRO: case O_PSWITCH: case O_EXIT: case O_SIGN:
		return true;
	}
	return false;
}

// ---------------------------------------------------------------- P-switch
// While it runs, bricks are coins, coins are bricks and the blue coins show.

#define P_FRAMES 600

static u8 *p_mark;           // per map cell: 1 was a coin, 2 was a brick
static u16 *p_map;           // what the cell looked like

static void p_free(void)
{
	free(p_mark);
	free(p_map);
	p_mark = NULL;
	p_map = NULL;
}

static void p_begin(Objects *s)
{
	bool running = s->p_timer > 0;
	s->p_timer = P_FRAMES;
	if (running)
		return;
	Level *lv = s->lv;
	int n = lv->w * lv->h;
	p_free();
	p_mark = calloc(n, 1);
	p_map = malloc(n * sizeof *p_map);
	if (!p_mark || !p_map) {
		p_free();                // the blue coins still show
		return;
	}
	for (int i = 0; i < n; i++) {
		p_map[i] = lv->map[i];
		if ((lv->coll[i] & 0x0F) == C_COIN && lv->brick_cell >= 0) {
			p_mark[i] = 1;
			lv->coll[i] = C_BRICK;
			lv->map[i] = (u16)lv->brick_cell;
		} else if (lv->coll[i] == C_BRICK) {
			p_mark[i] = 2;
			lv->coll[i] = C_COIN;
			lv->map[i] = s->coin_cell >= 0 ? (u16)s->coin_cell : LV_EMPTY;   // else see objects_draw
		}
	}
}

static void p_end(Objects *s, const Player *p)
{
	Level *lv = s->lv;
	for (int i = 0; p_mark && i < lv->w * lv->h; i++) {
		if (p_mark[i] == 1 && lv->coll[i] == C_BRICK) {
			lv->coll[i] = C_COIN;
			lv->map[i] = p_map[i];
		} else if (p_mark[i] == 2 && lv->coll[i] == C_COIN) {
			float x = (float)(i % lv->w * LV_TILE), y = (float)(i / lv->w * LV_TILE);
			bool in = p->x + PLAYER_HALF_W > x && p->x - PLAYER_HALF_W < x + LV_TILE &&
			          p->y > y && p->y - p->height < y + LV_TILE;
			lv->coll[i] = in ? C_EMPTY : C_BRICK;   // never close on the player
			lv->map[i] = in ? LV_EMPTY : p_map[i];
		}
	}
	p_free();
}

static bool solid_at(const Level *lv, int tx, int ty)
{
	if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
		return false;
	int t = lv->coll[ty * lv->w + tx] & 0x0F;
	return t != C_EMPTY && t != C_COIN && t != C_FENCE && t != C_RAIL && t != C_HIDDEN;
}

void objects_add_spring(Objects *s, int tx, int ty)
{
	if (s->count >= MAX_OBJECTS)
		return;
	Obj *o = &s->o[s->count++];
	*o = (Obj){ .type = O_SPRING, .alive = true, .ent = -1 };
	o->x = o->ox = (float)(tx * LV_TILE);
	o->y = o->oy = (float)((ty - 1) * LV_TILE);
}

void objects_add_pswitch(Objects *s, int tx, int ty)
{
	if (s->count >= MAX_OBJECTS)
		return;
	Obj *o = &s->o[s->count++];
	*o = (Obj){ .type = O_PSWITCH, .alive = true, .ent = -1 };
	o->x = o->ox = (float)(tx * LV_TILE);
	o->y = o->oy = (float)((ty - 1) * LV_TILE);
}

static void add_liquid(Objects *s, const LvSprite *sp)
{
	if (s->nliquid >= (int)(sizeof s->liquid / sizeof *s->liquid))
		return;
	const LvLoc *l = sp->settings[5] & 0x7F ? level_loc(s->lv, sp->settings[5] & 0x7F) : NULL;
	const LvZone *z = level_zone(s->lv, sp->zone);
	int i = s->nliquid++;
	s->liquid[i].kind = sp->type == O_WATER ? 0 : sp->type == O_LAVA ? 1 : 2;
	s->liquid[i].x0 = l ? l->x : z ? z->x : 0;
	s->liquid[i].x1 = l ? l->x + l->w : z ? z->x + z->w : s->lv->w * LV_TILE;
	s->liquid[i].top = l ? l->y : sp->y;
	s->liquid[i].y0 = l ? l->y : z ? z->y : 0;                 // where the player can meet it
	s->liquid[i].y1 = l ? l->y + l->h : z ? z->y + z->h : s->lv->h * LV_TILE;
}

// Set water_y / lava_y from the pools at (x, y).
static void find_liquid(Objects *s, float x, float y)
{
	s->water_y = s->lava_y = -1.0f;
	for (int i = 0; i < s->nliquid; i++) {
		if (x < s->liquid[i].x0 || x >= s->liquid[i].x1 || y < s->liquid[i].y0 - 48.0f || y > s->liquid[i].y1 + 96.0f)
			continue;
		if (s->liquid[i].kind == 0) {
			s->water_y = s->liquid[i].top;
		} else {
			s->lava_y = s->liquid[i].top;
			s->poison = s->liquid[i].kind == 2;
		}
	}
}

void objects_init(Objects *s, Level *lv, int star_have, bool past_midway)
{
	s->count = 0;
	s->nmv = 0;
	s->crushed = false;
	s->lv = lv;
	gimmick_init(&s->gim, lv);
	int theme = lv->theme < (int)(sizeof hill_themes / sizeof *hill_themes) ? lv->theme : 0;
	if (theme != hill_theme) {
		objects_exit();          // the other theme's hill pictures
		hill_theme = theme;
	}
	s->water_y = s->lava_y = -1.0f;
	s->poison = false;
	s->nliquid = 0;
	s->red_got = 0;
	s->nblue = s->p_timer = 0;
	s->coin_cell = -1;
	for (int i = 0; i < lv->w * lv->h && s->coin_cell < 0; i++)
		if ((lv->coll_src[i] & 0x0F) == C_COIN && lv->map_src[i] != LV_EMPTY)
			s->coin_cell = lv->map_src[i];
	p_free();
	// red coins wait for their ring (same event id) to be passed through
	int ring_events[8], nrings = 0;
	for (int i = 0; i < lv->nspr && nrings < 8; i++)
		if (lv->spr[i].type == O_RED_RING)
			ring_events[nrings++] = lv->spr[i].settings[1];
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *sp = &lv->spr[i];
		int type = tower_boss(sp->type);
		int tx = sp->x / LV_TILE, ty = sp->y / LV_TILE;

		if (type == O_WATER || type == O_LAVA || type == O_POISON) {
			add_liquid(s, sp);
			continue;
		}
		if (type == O_QBLOCK_TOAD || type == O_ROULETTE) {
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			int k = ty * lv->w + tx;
			lv->coll[k] = C_QBLOCK | (BLOCK_POWERUP << 8);
			if (lv->qblock_cell >= 0)
				lv->map[k] = (u16)lv->qblock_cell;
			continue;
		}
		if (type == O_BLUE_COIN) {
			if (s->nblue < MAX_BLUE) {
				s->blue[s->nblue].x = sp->x;
				s->blue[s->nblue].y = sp->y;
				s->blue[s->nblue++].taken = false;
			}
			continue;
		}
		if (type == O_PSWITCH_BLOCK) {     // looks like a brick
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			lv->coll[ty * lv->w + tx] = C_QBLOCK | (BLOCK_PSWITCH << 8);
			if (lv->brick_cell >= 0)
				lv->map[ty * lv->w + tx] = (u16)lv->brick_cell;
			continue;
		}
		if (type == O_LINE_QBLOCK)
			type = O_QBLOCK;
		if (type == O_LINE_BRICK)
			type = O_BRICK;
		if (type == O_QBLOCK || type == O_BRICK) {
			// block sprites become map tiles: they act like the tile blocks
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			int c = nyb(sp->settings, 12);
			int item = c <= 1 ? 0 : BLOCK_SPRITE + c;
			int k = ty * lv->w + tx;
			if (type == O_QBLOCK) {
				lv->coll[k] = C_QBLOCK | (item << 8);
				if (lv->qblock_cell >= 0)
					lv->map[k] = (u16)lv->qblock_cell;
			} else {
				lv->coll[k] = c ? (C_QBLOCK | (item << 8)) : C_BRICK;
				if (lv->brick_cell >= 0)
					lv->map[k] = (u16)lv->brick_cell;
			}
			continue;
		}
		if (!tracked(type) || s->count >= MAX_OBJECTS)
			continue;
		if (type == O_STAR_COIN && (star_have & (1 << nyb(sp->settings, 10))))
			continue;
		Obj *o = &s->o[s->count++];
		memset(o, 0, sizeof *o);
		o->type = type;
		o->ent = -1;
		o->alive = true;
		o->x = o->ox = sp->x;
		o->y = o->oy = sp->y;
		switch (type) {
		case O_PLATFORM_H:
		case O_PLATFORM_V: {
			int w = nyb(sp->settings, 12);
			o->w = (float)((w ? w : 1) + 1) * LV_TILE;
			o->range = (float)nyb(sp->settings, 10) * LV_TILE;
			float sp_ = nyb(sp->settings, 6) ? 0.5f : 1.0f;
			o->state = nyb(sp->settings, 7) & 1;   // 0 gold, 1 silver
			bool rev = nyb(sp->settings, 8) == 1;
			if (type == O_PLATFORM_H)
				o->vx = rev ? -sp_ : sp_;
			else
				o->vy = rev ? sp_ : -sp_;
			break;
		}
		case O_EXIT:
			// a region that leads into one of the course's entrances
			o->w = (nyb(sp->settings, 10) + 1) * (float)LV_TILE;
			o->r = (nyb(sp->settings, 11) + 1) * (float)LV_TILE;   // height
			o->ent = nyb(sp->settings, 12);
			break;
		case O_SIGN:
			o->state = nyb(sp->settings, 12);   // which way it points
			break;
		case O_PSWITCH:
			// on a ceiling when only the tile above holds it
			o->pipes = !solid_at(lv, tx, ty + 1) && solid_at(lv, tx, ty - 1);
			o->hp = sp->settings[1];             // the event it sets
			break;
		case O_STAR_COIN:
			o->state = nyb(sp->settings, 10);   // coin number
			break;
		case O_MIDWAY:
			if (past_midway)
				o->state = 1;
			break;
		case O_PIRANHA_PIPE:
		case O_PIRANHA_DOWN:
		case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT:
		case O_VENUS_UP:
			o->timer = 60 + (i * 37) % 90;      // stagger them
			break;
		case O_CHEEP:
		case O_CHEEP_BIG:
			o->vx = -0.75f;
			o->timer = 200;
			break;
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG:
			o->hp = 3;
			o->timer = 90;                       // shot timer
			o->anim = 0;
			break;
		case O_MUSHROOM:
		case O_MUSHROOM_V: {
			// state bit 0: thick caps (2 tiles a piece); pipes: middle pieces
			bool thick = type == O_MUSHROOM ? nyb(sp->settings, 11) != 0 : false;
			int len = type == O_MUSHROOM ? nyb(sp->settings, 12) : 2;
			o->state = thick;
			o->pipes = (u8)len;
			o->w = (len + 2) * (thick ? 2 : 1) * (float)LV_TILE;
			if (type == O_MUSHROOM) {
				// its middle is here (0x80942220): a thick one's on the tile's top
				// right corner, a thin one's on the tile or the line to its right
				o->x += (thick || len % 2 == 0 ? 24.0f : 12.0f) - o->w / 2;
				if (thick)
					o->y -= 24.0f;
			}
			if (type == O_MUSHROOM_V) {
				o->range = (float)((sp->settings[4] >> 4) * 16 + (sp->settings[4] & 15)) * LV_TILE;
				o->vy = nyb(sp->settings, 6) ? 0.8f : -0.8f;
			}
			// stem down to the ground below the middle
			CollMap cm = { lv->coll, lv->heights, lv->w, lv->h, NULL, 0 };
			float g = coll_ground(&cm, o->x + o->w / 2, o->y + 24, (float)(lv->h * LV_TILE));
			o->hp = g >= 0 ? (int)((g - o->y) / LV_TILE) : 6;
			break;
		}
		case O_TOWER_BLOCK: {
			// stone block that slides out and back; solid on all sides
			static const float speeds[4] = { 0.5f, 1.0f, 2.0f, 3.0f };
			int dir = nyb(sp->settings, 6) & 3;
			float spd = speeds[nyb(sp->settings, 10) & 3];
			o->vx = dir == 0 ? spd : dir == 1 ? -spd : 0;
			o->vy = dir == 2 ? -spd : dir == 3 ? spd : 0;
			o->range = (float)nyb(sp->settings, 9) * LV_TILE;
			o->w = (2 + nyb(sp->settings, 12)) * (float)LV_TILE;
			o->r = (2 + nyb(sp->settings, 11)) * (float)LV_TILE;   // height
			o->hp = 30 + nyb(sp->settings, 7) * 30;              // wait before moving
			o->pipes = (u8)(nyb(sp->settings, 8) * 2 + 2);       // wait before return (x15)
			o->timer = o->hp;
			break;
		}
		case O_PIPE_GEN:
			o->timer = 120;
			o->pipes = nyb(sp->settings, 12);   // exit direction
			break;
		case O_FIREBAR: {
			int len = nyb(sp->settings, 12);
			o->hp = len ? len + 1 : 5;               // fireballs in the bar
			o->omega = (nyb(sp->settings, 10) ? 0.035f : 0.018f) *
			           (nyb(sp->settings, 9) ? 1.0f : -1.0f);
			o->pipes = nyb(sp->settings, 11) ? 2 : 1;   // double bar
			o->cx = sp->x + (nyb(sp->settings, 7) ? 24.0f : 12.0f);
			o->cy = sp->y + 12.0f;
			break;
		}
		case O_PODOBOO:
			o->hp = nyb(sp->settings, 12) * 60;      // frames in the lava
			if (o->hp < 2)
				o->hp = 2;
			o->state = 1;
			break;
		case O_LAUNCHER:
			o->hp = 2 + nyb(sp->settings, 11);       // height in tiles
			o->pipes = nyb(sp->settings, 10);        // 0 both ways, 1 left, 2 right
			o->timer = 90 + (i * 41) % 120;
			break;
		case O_HAMMERBRO: case O_FIREBRO: case O_BOOMBRO:
			o->timer = 40 + (i * 23) % 60;      // throw timer
			o->anim = (i * 17) % 120;           // jump timer
			o->vx = 0.9f;                       // 0.6 of the game's units
			break;
		case O_RED_COIN:
			for (int k = 0; k < nrings; k++)
				if (ring_events[k] == sp->settings[1])
					o->state = 1;            // hidden until the ring
			o->timer = sp->settings[1];
			break;
		case O_RED_RING:
			o->timer = sp->settings[1];      // event id
			o->w = (nyb(sp->settings, 12) & 1) ? 12.0f : 0.0f;   // half a tile to the right
			break;
		case O_DOOR:
		case O_DOOR_GHOST:
		case O_DOOR_TOWER:
		case O_DOOR_CASTLE:
			// the door's entrance stands at its feet
			for (int k = 0; k < lv->nent; k++) {
				const LvEntrance *e = &lv->ent[k];
				if (abs((int)e->x - (int)sp->x) <= 12 && abs((int)e->y - (int)(sp->y + 48)) <= 12 &&
				    !(e->flags & 0x80) && (e->dest_area || e->dest_id))
					o->ent = e->id;
			}
			break;
		case O_POW:
			if (tx >= 0 && ty >= 0 && tx < lv->w && ty < lv->h)
				lv->coll[ty * lv->w + tx] = POW_TILE;
			o->state = 3;                        // uses left
			break;
		case O_HILL:
		case O_HILL_PIPE:
		case O_HILL_PIPES8: {
			// the sprite marks the top of the circle
			int ru = 400;
			if (type == O_HILL)
				ru = nyb(sp->settings, 7) & 7 ? hill_radius_units[nyb(sp->settings, 7) & 7]
				                              : 16 * (nyb(sp->settings, 9) * 16 + nyb(sp->settings, 10) + 1);
			o->r = ru * 1.5f;
			o->cx = sp->x + 12.0f;
			o->cy = sp->y + o->r;
			o->tex = type == O_HILL_PIPE ? HT_D : type == O_HILL_PIPES8 ? HT_D8 :
			         ru <= 160 ? HT_S : ru <= 256 ? HT_M : HT_L;
			// whole steps of 1/65536 turn a frame (0x808b1640)
			int turn = (int)(32.0f * (float)(1 + nyb(sp->settings, 11)) * 160.0f / (float)ru);
			o->omega = (float)turn * (2.0f * 3.14159265f / 65536.0f) * (nyb(sp->settings, 12) & 1 ? 1.0f : -1.0f);
			o->pipes = type == O_HILL_PIPE ? 1 : type == O_HILL_PIPES8 ? 8 : 0;
			o->ent = -1;
			o->ang = 0;
			if (o->pipes) {
				o->ent = nyb(sp->settings, 10);
				o->ang = (float)nyb(sp->settings, 6) * 22.5f * DEG;
			}
			break;
		}
		}
	}
}

static bool player_overlaps(const Player *p, float l, float t, float r, float b)
{
	// hazards use a slightly smaller box than the sprite so near-misses
	// don't count (the original is forgiving in the same way)
	const float hw = PLAYER_HALF_W - 3.0f;
	return p->x + hw > l && p->x - hw < r &&
	       p->y - 2.0f > t && p->y - p->height + 4.0f < b;
}

static bool is_hill(int t)
{
	return t == O_HILL || t == O_HILL_PIPE || t == O_HILL_PIPES8;
}

static void add_mover(Objects *s, const Player *p, const Mover *m)
{
	float x = m->round ? m->cx : (m->x0 + m->x1) * 0.5f, half = m->round ? m->r : (m->x1 - m->x0) * 0.5f;
	if (s->nmv < MAX_MOVERS && fabsf(x - p->x) < half + 700.0f)
		s->mv[s->nmv++] = *m;
}

// Coming out of a hill's pipe: one of its slots is where the course puts the entrance.
void objects_arrive(Objects *s, int ent)
{
	const LvEntrance *e = level_entrance(s->lv, ent);
	for (int i = 0; e && i < s->count; i++) {
		Obj *o = &s->o[i];
		if (is_hill(o->type) && o->pipes && o->ent == ent)
			o->ang = atan2f(e->x + 12.0f - o->cx, o->cy - e->y);
	}
}

void objects_move(Objects *s, Player *p, float cam_x, float cam_y)
{
	s->nmv = gimmick_move(&s->gim, p, cam_x, cam_y, s->mv, 0, MAX_MOVERS - 32);
	find_liquid(s, p->x, p->y);
	float ball = gimmick_water(&s->gim, p->x, p->y - p->height * 0.6f);
	if (ball >= 0)
		s->water_y = ball;
	if (s->water_y >= 0) {
		float body = p->y - p->height * 0.6f;
		p->in_water = body > s->water_y + 4.0f;
		p->at_surface = fabsf(body - s->water_y) < 12.0f;
	} else {
		p->in_water = p->at_surface = false;
	}
	p->glide_y = ball < 0 && !p->in_water ? s->water_y : 0;
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (is_hill(o->type)) {
			o->ang += o->omega;
			add_mover(s, p, &(Mover){ .round = true, .cx = o->cx, .cy = o->cy, .r = o->r, .omega = o->omega,
			                              .slots = o->pipes, .ang = o->ang });
			continue;
		}
		if (o->type == O_TOWER_BLOCK) {
			float px = o->x, py = o->y;
			// state 0 wait, 1 out, 2 wait, 3 back
			if (o->state == 0 || o->state == 2) {
				if (--o->timer <= 0)
					o->state++;
			} else {
				float sgn = o->state == 1 ? 1.0f : -1.0f;
				o->x += o->vx * sgn;
				o->y += o->vy * sgn;
				float d = fabsf(o->x - o->ox) + fabsf(o->y - o->oy);
				if (o->state == 1 && d >= o->range) {
					o->state = 2; o->timer = o->pipes * 15;
				} else if (o->state == 3 && (d <= 0.5f || (o->x - o->ox) * o->vx < 0 ||
				                             (o->y - o->oy) * o->vy < 0)) {
					o->x = o->ox; o->y = o->oy; o->state = 0; o->timer = o->hp;
				}
			}
			add_mover(s, p, &(Mover){ .solid = true, .x0 = o->x, .x1 = o->x + o->w, .top = o->y, .bottom = o->y + o->r,
			                         .dx = o->x - px, .dy = o->y - py });
			continue;
		}
		if (o->type != O_PLATFORM_H && o->type != O_PLATFORM_V && o->type != O_MUSHROOM_V && o->type != O_MUSHROOM)
			continue;
		float px = o->x, py = o->y;
		if (o->range <= 0) {
			;                        // stays where it is
		} else if (o->type == O_PLATFORM_H) {
			o->x += o->vx;
			if (o->x > o->ox + o->range || o->x < o->ox) {
				o->vx = -o->vx;
				o->x = fminf(fmaxf(o->x, o->ox), o->ox + o->range);
			}
		} else if (o->type == O_MUSHROOM_V && o->vy > 0) {   // starts going down
			o->y += o->vy;
			if (o->y > o->oy + o->range || o->y < o->oy) {
				o->vy = -o->vy;
				o->y = fminf(fmaxf(o->y, o->oy), o->oy + o->range);
			}
		} else {
			o->y += o->vy;
			if (o->y < o->oy - o->range || o->y > o->oy) {
				o->vy = -o->vy;
				o->y = fminf(fmaxf(o->y, o->oy - o->range), o->oy);
			}
		}
		add_mover(s, p, &(Mover){ .x0 = o->x, .x1 = o->x + o->w, .top = o->y, .bottom = o->y + 12.0f,
		                         .dx = o->x - px, .dy = o->y - py });
	}
	// carry and push the player; everything else asks for itself when it moves
	CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv };
	s->crushed = false;
	if (!p->dead) {
		if (p->on_ground && p->vy >= 0)
			coll_carry(&cm, &p->x, &p->y, PLAYER_HALF_W, p->height);
		s->crushed = coll_push(&cm, &p->x, &p->y, PLAYER_HALF_W, p->height);
	}
}

// where a pipe piranha's head is, `out` of the way out of its pipe
static void piranha_centre(const Obj *o, float out, float *cx, float *cy)
{
	float bx = o->x + 24, by = o->y + 24, dx = 0, dy = -1;   // up: pipe top
	switch (o->type) {
	case O_PIRANHA_DOWN:  by = o->y; dy = 1; break;
	case O_PIRANHA_RIGHT: bx = o->x + 24; by = o->y + 24; dx = 1; dy = 0; break;
	case O_PIRANHA_LEFT:  bx = o->x;      by = o->y + 24; dx = -1; dy = 0; break;
	}
	*cx = bx + dx * (44.0f * out - 12.0f);
	*cy = by + dy * (44.0f * out - 12.0f);
}

static void spawn_proj(Objects *s, int type, float x, float y, float vx, float vy)
{
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive && (o->type == O_PROJ_FIRE || o->type == O_PROJ_HAMMER ||
		                  o->type == O_PROJ_RING || o->type == O_BULLET || o->type == O_PROJ_BALL || o->type == O_PROJ_BOOM)) {
			*o = (Obj){ .type = type, .alive = true, .x = x, .y = y, .vx = vx, .vy = vy,
			            .timer = 240, .ent = -1 };
			s->shot = o;
			return;
		}
	}
	s->shot = s->count < MAX_OBJECTS ? &s->o[s->count] : NULL;
	if (s->count < MAX_OBJECTS)
		s->o[s->count++] = (Obj){ .type = type, .alive = true, .x = x, .y = y,
		                          .vx = vx, .vy = vy, .timer = 240, .ent = -1 };
}

// Knocked out by what came from x: plants burst, the others fly off.
static void knock(Obj *o, float x)
{
	float cx = o->x + 12, cy = o->y + 8;
	switch (o->type) {
	case O_PIRANHA_PIPE: case O_PIRANHA_DOWN: case O_PIRANHA_RIGHT: case O_PIRANHA_LEFT: case O_VENUS_UP:
		piranha_centre(o, o->w, &cx, &cy);
		shout(SFX_PIPE_PLANT_DOWN, FX_BURST, 0, cx, cy);
		o->alive = false;
		return;
	case O_PIRANHA_GROUND:
		shout(SFX_PLANT_DOWN, FX_BURST, 0, cx, cy);
		o->alive = false;
		return;
	default:
		fall_start(&o->fall, x < cx ? 1.0f : -1.0f, o->vx < 0);
	}
}

static int boss_sfx(int type)       // of its four sounds the first
{
	return type == O_LARRY ? SFX_LARRY_SHOT : type == O_WENDY ? SFX_WENDY_SHOT : type == O_IGGY ? SFX_IGGY_SHOT :
	       type == O_LEMMY ? SFX_LEMMY_SHOT : type == O_MORTON ? SFX_MORTON_SHOT : type == O_ROY ? SFX_ROY_SHOT : SFX_LUDWIG_SHOT;
}
enum { V_SHOT, V_OUT, V_HURT, V_LOSE };

static bool hit_at(Objects *s, float x, float y, float r, int *star)
{
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive || o->fall.on || o->frozen)
			continue;
		float cx, cy, half;
		switch (o->type) {
		case O_CHEEP: case O_CHEEP_BIG: case O_CHEEP_SPINY:
			cx = o->x + 12; cy = o->y + 12; half = 12; break;
		case O_HAMMERBRO: case O_FIREBRO: case O_BOOMBRO:
			cx = o->x + 12; cy = o->y + 6; half = 16; break;
		case O_PIRANHA_PIPE: case O_PIRANHA_DOWN: case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT: case O_VENUS_UP:
			if (o->w < 0.3f) continue;
			piranha_centre(o, o->w, &cx, &cy); half = 14; break;
		case O_BOO:
			if (!star) continue;         // a fireball goes through it
			cx = o->x + 12; cy = o->y + 12; half = 14; break;
		case O_PIRANHA_GROUND:
			cx = o->x + 12; cy = o->y + 6; half = 14; break;
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG:
			if (o->state != 0 || star) continue;
			if (fabsf(x - (o->x + 12)) < 18 + r && y > o->y - 20 && y < o->y + 24 + r) {
				o->w += 1.0f;   // counted in objects_update
				return true;
			}
			continue;
		default:
			continue;
		}
		if (fabsf(x - cx) < half + r && fabsf(y - cy) < half + r) {
			knock(o, x);
			if (o->type == O_BOO)
				shout(SFX_BOO_DOWN, -1, 0, cx, cy);
			if (star)
				shout_nth(SFX_DOWN_1, (*star)++, FX_HIT, cx, cy);
			else
				shout(SFX_DOWN, FX_HIT, 0, cx, cy);
			return true;
		}
	}
	return false;
}

bool objects_hit(Objects *s, float x, float y, float r) { return hit_at(s, x, y, r, NULL); }
int objects_ball(const Objects *s, float x, float y, float r)
{
	for (int i = 0; i < s->count; i++)
		if (s->o[i].alive && !s->o[i].frozen && s->o[i].type == O_PROJ_BALL && fabsf(s->o[i].x + 12 - x) < 12 + r && fabsf(s->o[i].y + 12 - y) < 12 + r)
			return i;
	return -1;
}

int objects_freeze(Objects *s, float x, float y, float r, FrozenBox *box)
{
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive || o->fall.on || o->frozen)
			continue;
		float cx, cy, hw = 15, h = 30;
		bool fixed = true;
		switch (o->type) {
		case O_CHEEP: case O_CHEEP_BIG: case O_CHEEP_SPINY:
			cx = o->x + 12; cy = o->y + 12; break;
		case O_HAMMERBRO: case O_FIREBRO: case O_BOOMBRO:
			cx = o->x + 12; cy = o->y + 1.5f; h = 45; hw = 18; fixed = false; break;
		case O_PIRANHA_PIPE: case O_PIRANHA_DOWN: case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT: case O_VENUS_UP:
			if (o->w < 0.6f) continue;
			piranha_centre(o, o->w, &cx, &cy); hw = 18; h = 42; break;
		case O_PIRANHA_GROUND:
			cx = o->x + 12; cy = o->y + 3; hw = 18; h = 42; break;
		case O_THWOMP: case O_THWOMP_BIG:
			cx = o->x + (o->type == O_THWOMP ? 24 : 48); cy = cx - o->x + o->y;
			if (fabsf(x - cx) < cx - o->x + r && fabsf(y - cy) < cx - o->x + r)
				return FREEZE_NOTHING;
			continue;
		default:
			if (is_boss(o->type) && o->state == 0 && fabsf(x - (o->x + 12)) < 18 + r && y > o->y - 20 && y < o->y + 24 + r)
				return FREEZE_NOTHING;
			continue;
		}
		if (fabsf(x - cx) >= hw + r || fabsf(y - cy) >= h / 2 + r)
			continue;
		*box = (FrozenBox){ cx, cy + h / 2, o->x, o->y, hw, h, fixed };
		return i;
	}
	return FREEZE_MISS;
}

void objects_star(Objects *s, float x, float y, float r, int *row) { hit_at(s, x, y, r, row); }

// The middle of a door: two tiles wide, or three in forts and castles.
static float door_x(const Obj *o)
{
	return o->x + (o->type == O_DOOR_TOWER || o->type == O_DOOR_CASTLE ? 36.0f : 24.0f);
}

void objects_update(Objects *s, Player *p, float prev_y, float cam_x, u32 held,
                    ObjEvents *ev)
{
	memset(ev, 0, sizeof *ev);
	ev->enter_ent = -1;
	GimEvents ge;
	gimmick_update(&s->gim, p, &(CollMap){ s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv }, &ge);
	ev->coins = ge.coins;
	ev->score = ge.score;
	ev->item = ge.item;
	ev->item_x = ge.item_x;
	ev->item_y = ge.item_y;
	ev->broke = ge.broke;
	ev->bump = ge.bump;
	ev->press = ge.press;
	ev->spring = ge.spring;
	ev->hurt = ge.hurt;
	ev->kill = ge.kill;
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive)
			continue;
		if (o->fall.on) {
			if (!fall_step(&o->fall, &o->x, &o->y, (float)(s->lv->h * LV_TILE + 80)))
				o->alive = false;
			continue;
		}
		if (o->frozen)
			continue;
		o->anim++;
		if (o->x < cam_x - 200 || o->x > cam_x + 600) {
			if (o->type != O_PLATFORM_H && o->type != O_PLATFORM_V && !is_hill(o->type) &&
			    o->type != O_MUSHROOM && o->type != O_MUSHROOM_V && o->type != O_TOWER_BLOCK &&
			    o->type != O_EXIT &&
			    !is_boss(o->type))
				continue;
		}
		switch (o->type) {
		case O_COIN:
		case O_RED_COIN:
			if (o->state == 1)   // red coin not shown yet
				break;
			if (!p->dead && player_overlaps(p, o->x + 4, o->y + 2, o->x + 20, o->y + 22)) {
				o->alive = false;
				ev->coins += 1;
				ev->score += o->type == O_RED_COIN ? 200 : 50;
				ev->red |= o->type == O_RED_COIN;
				if (o->type == O_RED_COIN && ++s->red_got == 8)
					ev->reward = true;
			}
			break;
		case O_RED_RING:
			if (!p->dead && player_overlaps(p, o->x + o->w - 12, o->y - 9, o->x + o->w + 36, o->y + 57)) {
				o->alive = false;
				for (int k = 0; k < s->count; k++)
					if (s->o[k].type == O_RED_COIN && s->o[k].timer == o->timer)
						s->o[k].state = 0;
				ev->score += 100;
			}
			break;
		case O_DOOR:
		case O_DOOR_GHOST:
		case O_DOOR_TOWER:
		case O_DOOR_CASTLE:
			if (o->ent >= 0 && !p->dead && (held & KEY_UP) && p->on_ground &&
			    fabsf(p->x - door_x(o)) < 14 && fabsf(p->y - (o->y + 72)) < 12)
				ev->door = true;
			if (ev->door)
				ev->enter_ent = o->ent;
			break;
		case O_STAR_COIN:
			if (!p->dead && player_overlaps(p, o->x, o->y, o->x + 48, o->y + 48)) {
				o->alive = false;
				ev->star |= 1 << o->state;
				ev->score += 4000;
			}
			break;
		case O_EXIT: {
			bool in = !p->dead && p->x > o->x && p->x < o->x + o->w &&
			          p->y > o->y && p->y - p->height < o->y + o->r;
			const LvEntrance *e = level_entrance(s->lv, o->ent);
			// state 1: the player has been seen outside, so arriving in it is safe
			if (!in)
				o->state = 1;
			else if (o->state == 1 && e && (e->dest_area || e->dest_id)) {
				o->state = 0;
				ev->enter_ent = o->ent;
			}
			break;
		}
		case O_PSWITCH: {
			if (o->state) {               // pressed: flat for a moment, then gone
				if (--o->timer <= 0)
					o->alive = false;
				break;
			}
			bool over = p->x + PLAYER_HALF_W > o->x + 2 && p->x - PLAYER_HALF_W < o->x + 22;
			bool hit;
			if (o->pipes) {               // hanging: pushed up with the head
				float head = p->y - p->height;
				hit = p->vy < 0 && head <= o->y + 22 && head > o->y;
			} else {
				hit = p->vy >= 0 && prev_y <= o->y + 10 && p->y >= o->y + 4;
			}
			if (!p->dead && over && hit) {
				o->state = 1;
				o->timer = 30;
				p->vy = o->pipes ? 1.0f : -4.0f;
				if (!o->pipes)
					p->on_ground = false;
				p_begin(s);
				gimmick_set_event(&s->gim, o->hp, true);
				ev->pswitch = true;
			}
			break;
		}
		case O_MIDWAY:
			if (o->timer > 0 && o->timer < 10000)
				o->timer++;
			if (o->state == 0 && !p->dead && p->x >= o->x + 12) {
				o->state = 1;
				o->timer = 1;
				ev->midway = true;
				ev->midway_x = o->x + 12;
				ev->midway_y = o->y + 24;
				if (!p->big)
					player_set_big(p, true);   // the midway flag powers you up
			}
			break;
		case O_PIPE_GEN:
			if (--o->timer <= 0) {
				o->timer = 220;
				ev->spawn_goomba = true;
				ev->spawn_x = o->x + 24;
				ev->spawn_y = o->y + (o->pipes == 1 ? 48 : 0);
			}
			break;
		case O_PIRANHA_DOWN:
		case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT:
		case O_VENUS_UP:
		case O_PIRANHA_PIPE: {
			// hidden -> rising -> up -> sinking; stays down while the
			// player stands right next to the pipe
			const int RISE = 32, UP = 72, DOWN = 96;
			if (o->state == 0) {
				bool near = fabsf(p->x - (o->x + 24)) < 36;
				if (--o->timer <= 0 && !near) { o->state = 1; o->timer = RISE; }
				else if (o->timer <= 0) o->timer = 20;
			} else if (o->state == 1 && --o->timer <= 0) { o->state = 2; o->timer = UP; }
			else if (o->state == 2 && --o->timer <= 0) { o->state = 3; o->timer = RISE; }
			else if (o->state == 3 && --o->timer <= 0) { o->state = 0; o->timer = DOWN; }
			float out = 0;   // 0..1 how far out of the pipe
			if (o->state == 1) out = 1.0f - o->timer / (float)RISE;
			else if (o->state == 2) out = 1.0f;
			else if (o->state == 3) out = o->timer / (float)RISE;
			if (out > 0.3f) {
				float cx, cy;
				piranha_centre(o, out, &cx, &cy);
				if (!p->dead && player_overlaps(p, cx - 13, cy - 16, cx + 13, cy + 16))
					ev->hurt = true;
			}
			// venus fire trap: one fireball at the player when fully out
			if (o->type == O_VENUS_UP && o->state == 2 && o->timer == 40) {
				float cx, cy;
				piranha_centre(o, 1.0f, &cx, &cy);
				float dx = p->x - cx, dy = (p->y - p->height / 2) - cy;
				float d = sqrtf(dx * dx + dy * dy);
				if (d > 1.0f) {
					spawn_proj(s, O_PROJ_FIRE, cx, cy - 10, dx / d * 1.6f, dy / d * 1.6f);
					shout(SFX_PLANT_FIRE, -1, 0, cx, cy);
				}
			}
			o->w = out;
			break;
		}
		case O_CHEEP:
		case O_CHEEP_BIG:
		case O_CHEEP_SPINY: {
			if (o->type == O_CHEEP_SPINY) {   // homes in slowly
				float dx = p->x - (o->x + 12), dy = (p->y - 12) - (o->y + 12);
				float d = sqrtf(dx * dx + dy * dy);
				if (d > 1.0f && d < 300.0f) {
					o->vx += dx / d * 0.046875f;
					o->vy += dy / d * 0.046875f;
				}
				float sp = sqrtf(o->vx * o->vx + o->vy * o->vy);
				if (sp > 1.125f) { o->vx *= 1.125f / sp; o->vy *= 1.125f / sp; }
				o->x += o->vx;
				o->y += o->vy;
			} else {
				o->x += o->vx;
				o->y = o->oy + 6.0f * sinf(o->anim * 0.05f);
				if (--o->timer <= 0) { o->vx = -o->vx; o->timer = 200; }
			}
			float half = o->type == O_CHEEP_BIG ? 20.0f : 11.0f;
			if (!p->dead && player_overlaps(p, o->x + 12 - half, o->y + 12 - half,
			                                 o->x + 12 + half, o->y + 12 + half)) {
				if (!p->in_water && p->vy > 0.5f && o->type == O_CHEEP) {
					fall_start(&o->fall, 1, true);   // out of the water: stompable
					o->fall.vx = o->fall.vy = 0;
					player_bounce(p);
					shout(SFX_STOMP, FX_HIT, 100, p->x, p->y);
				} else {
					ev->hurt = true;
				}
			}
			break;
		}
		case O_THWOMP:
		case O_THWOMP_BIG: {
			// (0x80b92f10 and on: falls at 0.25 up to 8, lies for 64 frames, climbs
			// at 0.875, and is ready again 12 frames later)
			bool big = o->type == O_THWOMP_BIG;
			float cx = o->x + (big ? 48.0f : 24.0f), w = big ? 55.0f : 28.0f, h = big ? 127.5f : 63.0f;
			if (o->state == 0) {
				if (o->timer > 0)
					o->timer--;
				else if (fabsf(p->x - cx) < (big ? 120.0f : 72.0f) && p->y > o->y && !p->dead)
					o->state = 1, o->vy = 0;
			} else if (o->state == 1) {          // slam down
				o->vy = fminf(o->vy + 0.375f, 12.0f);
				CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv };
				float g = coll_ground(&cm, cx, o->y + h, o->y + h + o->vy + 1.0f);
				if (g >= 0) { o->y = g - h; o->state = 2; o->timer = 64; shout(big ? SFX_THWOMP_BIG : SFX_THWOMP, FX_POUND, 0, cx, g); }
				else o->y += o->vy;
				if (o->y > s->lv->h * LV_TILE) { o->state = 2; o->timer = 60; }
			} else if (o->state == 2) {
				if (--o->timer <= 0) o->state = 3;
			} else {                             // back up
				o->y -= 1.3125f;
				if (o->y <= o->oy) { o->y = o->oy; o->state = 0; o->timer = 12; }
			}
			if (!p->dead && player_overlaps(p, cx - w, o->y, cx + w, o->y + h))
				ev->hurt = true;
			break;
		}
		case O_HAMMERBRO: case O_FIREBRO: case O_BOOMBRO: {
			CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv };
			float fx = o->x + 12, fy = o->y + 24;   // feet
			// pace back and forth around where it started
			fx += o->vx;
			if (fx > o->ox + 12 + 24 || fx < o->ox + 12 - 24)
				o->vx = -o->vx;
			// hop now and then
			// (times and heights 0x80c6da88, 0x80c6ce88, 0x80c6bb08; one Fire Bro hop in seven is higher)
			static const s16 HOP[3][4] = { { 90, 110, 90, 100 }, { 76, 108, 140, 124 }, { 270, 330, 360, 300 } };
			if (o->tex)
				o->tex--;
			s->look_x = p->x - 12;
			int bro = o->type == O_FIREBRO ? 1 : o->type == O_BOOMBRO ? 2 : 0;
			if (++o->anim >= HOP[bro][o->hp & 3] && o->vy == 0) {
				o->vy = bro == 1 ? (o->hp % 7 == 6 ? -5.25f : -3.75f) : o->hp & 1 ? -9.0f : -4.5f;
				o->hp++;
				o->anim = 0;
			}
			o->vy += 0.28125f;
			if (o->vy > 6.0f) o->vy = 6.0f;
			float g = coll_ground(&cm, fx, fy, fy + o->vy + 1.0f);
			if (o->vy >= 0 && g >= 0) { fy = g; o->vy = 0; }
			else fy += o->vy;
			o->x = fx - 12;
			o->y = fy - 24;
			if (fy > s->lv->h * LV_TILE + 48) { o->alive = false; break; }
			// throw hammers at the player
			if (--o->timer <= 0 && bro) {
				float d = p->x < fx ? -1.0f : 1.0f;
				if (bro == 1) {
					o->timer = 10 + (int)((unsigned)(o->hp * 53 + o->anim * 7) % 110);
					shout(SFX_BRO_FIRE, -1, 0, fx, fy);
					spawn_proj(s, O_PROJ_BALL, fx + d * 12, fy - 36, d * 1.8125f * 1.5f, 1.5f * 1.5f);
				} else {                 // two, one soon after the other
					o->state ^= 1;
					o->timer = o->state ? 60 : 300;
					spawn_proj(s, O_PROJ_BOOM, fx + d * 12, fy - 36, d * 2.0f * 1.5f, -1.2f * 1.5f);
					if (s->shot) {
						s->shot->ox = fx;        // it comes back to here
						s->shot->w = d;
					}
				}
				o->tex = 20;                 // the arm is still out
			} else if (o->timer <= 0) {
				o->timer = 70;
				float d = p->x < fx ? -1.0f : 1.0f;
				spawn_proj(s, O_PROJ_HAMMER, fx + d * 8, fy - 40, d * 1.8f, -6.0f);
			}
			if (!p->dead && player_overlaps(p, fx - 10, fy - 36, fx + 10, fy)) {
				if (p->vy > 0.5f && p->y < fy - 20) {
					fall_start(&o->fall, 1, o->vx < 0);
					o->fall.vx = o->fall.vy = 0;
					player_bounce(p);
					shout(SFX_STOMP, FX_HIT, 1000, p->x, p->y);
				} else {
					ev->hurt = true;
				}
			}
			break;
		}
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG: {
			CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv };
			float fx = o->x + 12, fy = o->y + 24;   // feet
			if (o->state == 2) {                    // beaten: spin away
				o->y -= 2.0f;
				if (++o->anim > 70) {
					o->alive = false;
					ev->boss_clear = true;
				}
				break;
			}
			if (o->state == 0 && fabsf(p->x - fx) > 320 && o->anim == 0)
				break;                              // waits until the player is near
			o->anim++;
			bool shell = o->state == 1;
			if (shell) {                            // slides about in its shell
				if (o->vx == 0) o->vx = p->x < fx ? -3.2f : 3.2f;
				if (--o->timer <= 0) { o->state = 0; o->timer = 90; o->vx = 0; shout(boss_sfx(o->type) + V_OUT, -1, 0, fx, fy); }
			} else {
				float dx = p->x - fx;
				o->vx = fabsf(dx) > 40 ? (dx < 0 ? -0.9f : 0.9f) : 0;
				if (o->anim % 150 == 0 && o->vy == 0)
					o->vy = -8.0f, shout(SFX_BOSS_JUMP, -1, 0, fx, fy);
				if (--o->timer <= 0) {              // magic shot at the player
					o->timer = 110;
					float dy = (p->y - p->height / 2) - (fy - 30);
					float d = sqrtf(dx * dx + dy * dy);
					if (d > 1) {
						spawn_proj(s, O_PROJ_RING, fx, fy - 30, dx / d * 2.2f, dy / d * 2.2f);
						if (s->shot)
							s->shot->hp = o->type;      // whose it is
						shout(SFX_BOSS_MAGIC, -1, 0, fx, fy);
						shout(boss_sfx(o->type) + V_SHOT, -1, 0, fx, fy);
					}
				}
			}
			float nx = fx + o->vx;
			// turn at walls, and at ledges while on the ground
			bool ledge = o->vy == 0 && o->vx != 0 &&
			             coll_ground(&cm, nx + (o->vx > 0 ? 14 : -14), fy - 4, fy + 30) < 0;
			if (coll_box_wall(&cm, nx, fy, 14, 40) || ledge)
				o->vx = shell ? -o->vx : 0;
			else
				fx = nx;
			o->vy += 0.4f;
			if (o->vy > 7.0f) o->vy = 7.0f;
			float g = coll_ground(&cm, fx, fy, fy + o->vy + 1.0f);
			if (o->vy > 3.0f && g >= 0)
				shout(SFX_BOSS_LAND, FX_LAND, 0, fx, g);
			if (o->vy >= 0 && g >= 0) { fy = g; o->vy = 0; }
			else fy += o->vy;
			if (fy > s->lv->h * LV_TILE + 48) {     // fell out: counts as beaten
				o->state = 2; o->anim = 60;
			}
			o->x = fx - 12;
			o->y = fy - 24;
			// fireballs land through objects_hit (4 make one hit)
			if (o->w >= 4.0f) {
				o->w = 0;
				if (--o->hp <= 0) { o->state = 2; o->anim = 0; ev->score += 10000; }
				shout(boss_sfx(o->type) + (o->hp <= 0 ? V_LOSE : V_HURT), FX_HIT, 0, fx, fy - 24);
			}
			if (p->dead || o->state == 2)
				break;
			float top = fy - (shell ? 22.0f : 44.0f);
			if (player_overlaps(p, fx - 16, top, fx + 16, fy)) {
				if (p->vy > 0.5f && p->y < top + 16) {          // stomp
					p->vy = -8.0f;
					p->on_ground = false;
					if (!shell) {
						ev->score += 1000;
						if (--o->hp <= 0) { o->state = 2; o->anim = 0; ev->score += 10000; }
						else { o->state = 1; o->timer = 150; o->vx = 0; shout(SFX_BOSS_SHELL, -1, 0, fx, fy); }
						shout(o->hp <= 0 ? SFX_BOSS_LAST : SFX_BOSS_HIT, FX_HIT, 0, p->x, p->y);
						shout(boss_sfx(o->type) + (o->hp <= 0 ? V_LOSE : V_HURT), -1, 0, fx, fy);
					}
				} else {
					ev->hurt = true;
				}
			}
			break;
		}
		case O_FIREBAR: {
			o->ang += o->omega;
			for (int k = 0; k < o->hp; k++) {
				for (int side = 0; side < o->pipes; side++) {
					float a = o->ang + side * 3.14159f, r = k * 12.0f;
					float bx = o->cx + cosf(a) * r, by = o->cy + sinf(a) * r;
					if (!p->dead && player_overlaps(p, bx - 5, by - 5, bx + 5, by + 5))
						ev->hurt = true;
				}
			}
			break;
		}
		case O_PODOBOO: {
			// (0x80b6da20 and on) it starts at the top of its arc and falls into the
			// lava; when its wait is over it is thrown just hard enough to get back
			const float G = 0.125f * 1.5f;
			float bottom = s->lv->h * LV_TILE;
			for (int k = 0; k < s->nliquid; k++)
				if (o->x + 12 >= s->liquid[k].x0 && o->x + 12 < s->liquid[k].x1 && s->liquid[k].top > o->oy)
					bottom = fminf(bottom, s->liquid[k].top);
			if (o->state == 0) {
				if (--o->timer <= 0) {
					o->state = 1;
					shout(SFX_PODOBOO, -1, 0, o->x + 12, o->y);
					o->vy = -fminf(sqrtf(2.0f * G * fmaxf(o->y - o->oy, 24.0f)), 12.0f);
				}
			} else {
				o->vy += G;
				o->y += o->vy;
				if (o->vy > 0 && o->y >= bottom) {
					o->y = bottom;
					shout(SFX_PODOBOO_IN, -1, 0, o->x + 12, o->y);
					o->state = 0;
					o->timer = o->hp;
				}
			}
			if (o->state && !p->dead && player_overlaps(p, o->x + 2, o->y, o->x + 22, o->y + 24))
				ev->hurt = true;
			break;
		}
		case O_BOO: {
			// creeps up while the player looks away; hides its face otherwise
			float cx = o->x + 12, cy = o->y + 12;
			bool behind = (p->x < cx) == p->facing_left;
			if (!behind && !o->state)        // caught looking: hides its face
				shout(SFX_BOO_STOP, -1, 0, cx, cy);
			o->state = behind ? 0 : 1;
			if (behind) {
				float dx = p->x - cx, dy = (p->y - p->height / 2) - cy;
				float d = sqrtf(dx * dx + dy * dy);
				if (d > 1 && d < 400) { o->x += dx / d * 1.05f; o->y += dy / d * 1.05f; }
				o->vx = dx;
			}
			if (!p->dead && player_overlaps(p, cx - 14, cy - 14, cx + 14, cy + 14))
				ev->hurt = true;
			break;
		}
		case O_LAUNCHER:
			if (--o->timer <= 0) {
				o->timer = 192;
				float mx = o->x + 12;
				int dir = o->pipes == 1 ? -1 : o->pipes == 2 ? 1 : (p->x < mx ? -1 : 1);
				if (fabsf(p->x - mx) > 48 && fabsf(p->x - mx) < 400)
					spawn_proj(s, O_BULLET, mx + dir * 16, o->y + 12, dir * 1.5f, 0), shout(SFX_BULLET, -1, 0, mx, o->y);
			}
			break;
		case O_BULLET:
			o->x += o->vx;
			if (--o->timer <= 0) { o->alive = false; break; }
			if (!p->dead && player_overlaps(p, o->x - 12, o->y - 9, o->x + 12, o->y + 9)) {
				if (p->vy > 0.5f && p->y < o->y) {   // stomp it
					fall_start(&o->fall, 1, o->vx < 0);
					o->fall.vx = o->vx;
					o->fall.vy = 0;
					player_bounce(p);
					shout(SFX_STOMP, FX_HIT, 200, p->x, p->y);
				} else {
					ev->hurt = true;
				}
			}
			break;
		case O_PROJ_BALL: {          // 0x808abb70, bounces 0x808abcd0
			CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h, s->mv, s->nmv };
			o->vy = fminf(o->vy + 0.4375f * 1.5f, 4.0f * 1.5f);
			float g = o->vy > 0 ? coll_ground(&cm, o->x, o->y, o->y + 6 + o->vy) : -1;
			o->x += o->vx;
			o->y += o->vy;
			if (g >= 0) {
				o->y = g - 6;
				o->vy = -3.0f * 1.5f;
				o->vx = (o->vx < 0 ? -2.625f : 2.625f) * 1.5f;
			}
			if (--o->timer <= 0 || o->y > s->lv->h * LV_TILE || coll_box_wall(&cm, o->x, o->y + 4, 5, 8))
				o->alive = false;
			else if (!p->dead && player_overlaps(p, o->x - 6, o->y - 6, o->x + 6, o->y + 6))
				ev->hurt = true;
			break;
		}
		case O_PROJ_BOOM:            // out for 80 frames, then back (0x80889b30, 0x80889e70)
			o->anim++;
			if (o->state == 0) {
				if (o->anim > 30)
					o->vy = fminf(o->vy + 0.0625f * 1.5f, 1.125f * 1.5f);
				if (o->anim > 80)
					o->vx -= o->w * 0.0625f * 1.5f;
				if (o->vx * o->w < 0) {
					o->state = 1;
					o->vy = 0;
				}
			} else if (fabsf(o->vx) < 3.0f) {
				o->vx -= o->w * 0.0625f * 1.5f;
			}
			o->x += o->vx;
			o->y += o->vy;
			if (o->anim > 420 || (o->state && fabsf(o->x - o->ox) < 15))
				o->alive = false;
			else if (!p->dead && player_overlaps(p, o->x - 8, o->y - 8, o->x + 8, o->y + 8))
				ev->hurt = true;
			break;
		case O_PROJ_RING:
		case O_PROJ_FIRE:
		case O_PROJ_HAMMER:
			o->x += o->vx;
			o->y += o->vy;
			if (o->type == O_PROJ_HAMMER)
				o->vy += 0.25f;
			if (--o->timer <= 0 || o->y > s->lv->h * LV_TILE)
				o->alive = false;
			else if (!p->dead && player_overlaps(p, o->x - 6, o->y - 6, o->x + 6, o->y + 6))
				ev->hurt = true;
			break;
		case O_PIRANHA_GROUND:
			if (!p->dead && player_overlaps(p, o->x + 2, o->y - 12, o->x + 22, o->y + 24))
				ev->hurt = true;
			break;
		case O_SPRING:
		case O_SPRING_BLOCK: {
			// land on it: bounce, higher with A held
			float top = o->y + (o->type == O_SPRING ? 6.0f : 0.0f);
			bool over = p->x + PLAYER_HALF_W > o->x && p->x - PLAYER_HALF_W < o->x + 24;
			if (!p->dead && over && p->vy >= 0 && prev_y <= top + 4 && p->y >= top) {
				o->timer = 15;   // it gives for 5 frames, then throws him
			}
			if (o->timer > 10) {
				p->y = top;
				p->vy = 0;
				if (--o->timer == 10) {
					p->vy = -1.5f * (held & (KEY_A | KEY_X) ? 4.628f : 4.428f);
					p->on_ground = false;
					ev->spring = true;
				}
			} else if (o->timer > 0)
				o->timer--;
			break;
		}
		case O_POW: {
			int tx = (int)(o->x / LV_TILE), ty = (int)(o->y / LV_TILE);
			if (o->state > 0 && p->bump_timer == 8 && p->bumped_tx == tx && p->bumped_ty == ty) {
				ev->pow = true;
				o->timer = 12;
				if (--o->state == 0) {   // used up
					o->alive = false;
					s->lv->coll[ty * s->lv->w + tx] = C_EMPTY;
				}
			}
			if (o->timer > 0)
				o->timer--;
			break;
		}
		case O_HILL:
		case O_HILL_PIPE:
		case O_HILL_PIPES8: {
			if (p->dead)
				break;
			float dx = p->x - o->cx;
			if (fabsf(dx) > o->r * 0.9f)   // too steep to stand on
				break;
			// down in a slot, on the pipe's mouth
			float deep = o->r - hypotf(dx, p->y - o->cy);
			if (p->on_ground && deep > 40.0f * 1.5f && deep < 56.0f * 1.5f && o->pipes && o->ent >= 0 && (held & KEY_DOWN))
				ev->enter_ent = o->ent;
			break;
		}
		}
	}
	bool hammer = false, boom = false;
	for (int i = 0; i < s->count; i++) {
		const Obj *o = &s->o[i];
		bool near = o->alive && o->x > cam_x - 60 && o->x < cam_x + view_w() + 60;
		hammer |= near && o->type == O_PROJ_HAMMER;
		boom |= near && o->type == O_PROJ_BOOM;
	}
	audio_sfx_while(SFX_HAMMER, hammer);
	audio_sfx_while(SFX_BOOMERANG, boom);
	if (s->p_timer > 0) {
		for (int i = 0; i < s->nblue; i++) {
			float x = s->blue[i].x, y = s->blue[i].y;
			if (!s->blue[i].taken && !p->dead && player_overlaps(p, x + 4, y + 2, x + 20, y + 22)) {
				s->blue[i].taken = true;
				ev->coins++;
				ev->score += 50;
			}
		}
		if (--s->p_timer == 0)
			p_end(s, p);
	}
	if (p->star > 0)
		ev->hurt = false;
	if (s->crushed && !p->dead)
		ev->kill = true;
	if (s->lava_y >= 0 && !p->dead && p->y > s->lava_y + 8.0f)
		ev->kill = true;
}

// The first model of a boss (see A3_BOSS), -1 for anything else.
static int boss_model(int t)
{
	static const int order[A3_BOSSES] = { O_LARRY, O_WENDY, O_IGGY, O_LEMMY, O_MORTON, O_ROY, O_LUDWIG };
	for (int i = 0; i < A3_BOSSES; i++)
		if (order[i] == t)
			return A3_BOSS + i * A3_BOSS_POSES;
	return -1;
}

static const char *const DOOR[4][2] = {
		{ "obj_door", "obj_doorA" }, { "obj_door_obake", "obj_obake_door" },
		{ "obj_door_torideboss", "obj_door_torideboss" }, { "obj_door_shiroboss", "obj_door_shiroboss" },
};
// the game's own pieces, 16 units square: a strip along the top, the rest below it
static const char *const LIQUID[3][3] = {
	{ "obj_waterhalf", "obj_waterhalf_top", "obj_waterhalf_under" }, { "obj_magma", "obj_magma_top", "obj_magma_under" },
	{ "obj_poisonwater", "obj_poisonwater_top", "obj_poisonwater_under" },
};

static int door_kind(int type) { return type == O_DOOR ? 0 : type - O_DOOR_GHOST + 1; }

void objects_preload(const Objects *s)
{
	gimmick_preload(&s->gim);
	static const float nowhere[1][2];
	act3d_prop_preload(A3_COIN);
	act3d_copies("obj_coin", "obj_coin", NULL, nowhere, 0, 0, 0);
	if (s->nblue) {
		act3d_prop_preload(A3_BLUE_COIN);
		act3d_prop_preload(A3_PSWITCH);
	}
	for (int i = 0; i < s->nliquid; i++)
		for (int k = 1; k < 3; k++)
			act3d_copies(LIQUID[s->liquid[i].kind][0], LIQUID[s->liquid[i].kind][k], NULL, nowhere, 0, 0, 0);
	for (int i = 0; i < s->count; i++) {
		int t = s->o[i].type, b = boss_model(t);
		if (is_boss(t)) {
			audio_need(SFX_BOSS_JUMP, SFX_BOSS_MAGIC);
			audio_need(boss_sfx(t), boss_sfx(t) + V_LOSE);
		}
		switch (t) {
		case O_COIN: act3d_prop_preload(A3_COIN); break;
		case O_PSWITCH: act3d_prop_preload(A3_PSWITCH); break;
		case O_SIGN: act3d_prop_preload(A3_SIGN); break;
		case O_RED_COIN: act3d_prop_preload(A3_RED_COIN); break;
		case O_RED_RING: act3d_prop_preload(A3_RED_RING); break;
		case O_STAR_COIN: act3d_prop_preload(A3_STAR_COIN); break;
		case O_MIDWAY: act3d_prop_preload(A3_MIDWAY); act3d_prop_preload(A3_MIDWAY_ON); break;
		case O_PIRANHA_PIPE: case O_PIRANHA_GROUND: case O_PIRANHA_DOWN:
		case O_PIRANHA_LEFT: case O_PIRANHA_RIGHT: case O_VENUS_UP:
			act3d_prop_preload(A3_PIRANHA);
			break;
		case O_CHEEP: case O_CHEEP_BIG: act3d_prop_preload(A3_CHEEP); break;
		case O_CHEEP_SPINY: act3d_prop_preload(A3_CHEEP_SPINY); break;
		case O_THWOMP: act3d_prop_preload(A3_THWOMP); break;
		case O_THWOMP_BIG: act3d_prop_preload(A3_THWOMP_BIG); break;
		case O_FIREBRO: case O_BOOMBRO: {
			static const float none[1][2];
			act3d_copies("bros", s->o[i].type == O_FIREBRO ? "bros#1" : "bros#2", "walk", none, 0, 0, 0);
			if (s->o[i].type == O_BOOMBRO)
				act3d_copies("bros", "bros_boomerang", NULL, none, 0, 0, 0);
			break;
		}
		case O_HAMMERBRO: act3d_prop_preload(A3_HAMMERBRO); act3d_prop_preload(A3_HAMMER); break;
		case O_LAUNCHER: act3d_prop_preload(A3_BULLET); break;
		case O_BOO: act3d_prop_preload(A3_BOO); break;
		case O_DOOR: case O_DOOR_GHOST: case O_DOOR_TOWER: case O_DOOR_CASTLE:
			act3d_copies(DOOR[door_kind(t)][0], DOOR[door_kind(t)][1], NULL, nowhere, 0, 0, 0);
			break;
		case O_PODOBOO: act3d_prop_preload(A3_PODOBOO); break;
		default: break;
		}
		if (b >= 0) {
			act3d_prop_preload(b + A3_WAIT);
			act3d_prop_preload(b + A3_SPIN);
		}
	}
}

// Every coin is the disc's one model, all turning together; x, y: its middle.
#define COIN_BATCH 32
static float coin_at[COIN_BATCH][2];
static int coin_n;

static void coins_flush(u32 frame)
{
	if (!coin_n)
		return;
	act3d_copies_yaw((float)(frame % 72) * 5.0f);
	if (!act3d_copies("obj_coin", "obj_coin", NULL, coin_at, coin_n, 0, 0))
		for (int i = 0; i < coin_n; i++)
			spr_draw(SPR_COIN + (frame / 8) % SPR_COIN_N, coin_at[i][0], coin_at[i][1] + 12, false);
	coin_n = 0;
}

static void draw_coin(float x, float y, u32 frame)
{
	if (coin_n == COIN_BATCH)
		coins_flush(frame);
	coin_at[coin_n][0] = x;
	coin_at[coin_n++][1] = y;
}

// The coins that are part of the course's tiles: the tile sheet only has a still picture.
void objects_draw_coins(const Objects *s, const u16 *map, float cam_x, float cam_y, u32 frame)
{
	const Level *lv = s->lv;
	int x0 = (int)cam_x / LV_TILE - 1, y0 = (int)cam_y / LV_TILE;
	int down = (int)view_h() / LV_TILE + 1, across = (int)view_w() / LV_TILE + 3;
	for (int ty = y0 < 0 ? 0 : y0; ty <= y0 + down && ty < lv->h; ty++)
		for (int tx = x0 < 0 ? 0 : x0; tx <= x0 + across && tx < lv->w; tx++) {
			int i = ty * lv->w + tx;
			if ((s->coin_cell >= 0 && map[i] == s->coin_cell) ||
			    (map == lv->map && p_mark && p_mark[i] == 2 && lv->coll[i] == C_COIN))
				draw_coin(tx * LV_TILE + 12 - cam_x, ty * LV_TILE + 12 - cam_y, frame);
		}
	coins_flush(frame);
}

// Coins laid inside a pipe are behind its wall.
static bool in_pipe(const Level *lv, const Obj *o)
{
	int tx = (int)(o->x + 12) / LV_TILE, ty = (int)(o->y + 12) / LV_TILE;
	return solid_at(lv, tx, ty) && (lv->coll[ty * lv->w + tx] & 0x0F) == C_SOLID;
}

void objects_draw_back(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	for (int i = 0; i < s->count; i++) {
		const Obj *o = &s->o[i];
		if (o->alive && o->type == O_COIN && in_pipe(s->lv, o)) {
			float x = o->x - cam_x, y = o->y - cam_y;
			if (x > -24 && x < 400 && y > -24 && y < 240)
				draw_coin(x + 12, y + 12, frame);
			continue;
		}
		if (o->alive && o->w > 0.0f && (o->type == O_PIRANHA_DOWN || o->type == O_PIRANHA_RIGHT ||
		                                o->type == O_PIRANHA_LEFT || o->type == O_VENUS_UP)) {
			float cx, cy;
			piranha_centre(o, o->w, &cx, &cy);
			float ang = o->type == O_PIRANHA_DOWN ? 3.14159f : o->type == O_PIRANHA_RIGHT ? 1.5708f :
			            o->type == O_PIRANHA_LEFT ? -1.5708f : 0.0f;
			// (the sprite's feet are 30 px below its middle)
			if (!act3d_prop_rot(A3_PIRANHA, cx - cam_x, cy - cam_y, 30.0f, ang, (int)frame))
				spr_draw_rot(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, cx - cam_x, cy - cam_y, ang);
			continue;
		}
		if (is_hill(o->type)) {
			float x = o->cx - cam_x, y = o->cy - cam_y;
			if (x + o->r < 0 || x - o->r > 400 || y - o->r > 240 || y + o->r < 0)
				continue;
			if (!hill_texture(o->tex))
				continue;
			// the pipes at the bottom of the slots: mouth and body (0x808b2a70)
			for (int k = 0; k < o->pipes; k++) {
				float a = o->ang + (float)k * 2.0f * 3.14159265f / (float)o->pipes, s = sinf(a), c = cosf(a);
				float body[1][2] = { { x + 328.0f * 1.5f * s, y - 328.0f * 1.5f * c } };
				float mouth[1][2] = { { x + 336.0f * 1.5f * s, y - 336.0f * 1.5f * c } };
				if (c < 0.2f || body[0][0] < -60 || body[0][0] > view_w() + 60 || body[0][1] < -60 || body[0][1] > view_h() + 60)
					continue;
				act3d_copies("obj_dokan", "obj_dokan_B", NULL, body, 1, a, 0);
				act3d_copies("obj_dokan", "obj_dokan_A", NULL, mouth, 1, a, 0);
			}
			float sc = 2.0f * o->r / (float)(hill_img[o->tex].subtex->width - 2 * HILL_EDGE);
			C2D_DrawImageAtRotated(hill_img[o->tex], x, y, 0.0f, o->ang, NULL, sc, sc);
			continue;
		}
		if (!o->alive || o->type != O_PIRANHA_PIPE || o->w <= 0.0f)
			continue;
		float x = o->x + 24 - cam_x;
		float y = o->y + 24 - cam_y - 44.0f * o->w + 30.0f;
		if (x < -64 || x > 464 || y < -64 || y > 304)
			continue;
		if (!act3d_prop(A3_PIRANHA, x, y, false, (int)frame))
			spr_draw(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, x, y, false);
	}
	coins_flush(frame);
}

static void draw_door(int type, float x, float y)
{
	static const int SPRITE[4] = { SPR_DOOR, SPR_DOOR_GHOST, SPR_DOOR_TOWER, SPR_DOOR_CASTLE };
	int k = door_kind(type);
	const float at[1][2] = { { x, y } };
	if (act3d_copies(DOOR[k][0], DOOR[k][1], NULL, at, 1, 0, 0))
		return;
	spr_draw(SPRITE[k], x, y, false);
}

void objects_draw(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	gimmick_draw(&s->gim, cam_x, cam_y, frame);
	if (s->p_timer > 120 || (s->p_timer & 4)) {   // they blink when time is short
		for (int i = 0; i < s->nblue; i++) {
			float x = s->blue[i].x - cam_x, y = s->blue[i].y - cam_y;
			if (s->blue[i].taken || x < -24 || x > 400 || y < -24 || y > 240)
				continue;
			if (!act3d_prop_rot(A3_BLUE_COIN, x + 12, y + 12, -1.0f, 0, (int)frame))
				spr_draw(SPR_COIN + (frame / 8) % SPR_COIN_N, x + 12, y + 24, false);
		}
	}
	for (int i = 0; i < s->count; i++) {
		const Obj *o = &s->o[i];
		if (!o->alive)
			continue;
		act3d_tumble(o->fall.on ? o->fall.pitch : 0, 16, o->fall.on ? o->fall.yaw : 0);
		float x = o->x - cam_x, y = o->y - cam_y;
		if (x + o->w < -100 || x > 500 || y < -100 || y > 340)
			continue;
		switch (o->type) {
		case O_COIN:
			if (!in_pipe(s->lv, o))
				draw_coin(x + 12, y + 12, frame);
			break;
		case O_PSWITCH:
			if (o->pipes ? !act3d_prop_rot(A3_PSWITCH, x + 12, y, 0, 3.14159f, 0)
			             : !act3d_prop(o->state ? A3_PSWITCH_DOWN : A3_PSWITCH, x + 12, y + 24, false,
			                           o->state ? 60 - o->timer * 2 : 0))
				C2D_DrawRectSolid(x + 3, y + (o->state ? 18 : 8), 0, 18, o->state ? 6 : 16,
				                  C2D_Color32(0x30, 0x60, 0xE0, 0xFF));
			break;
		case O_SIGN:
			act3d_prop(A3_SIGN, x + 12, y + 24, false, o->state);
			break;
		case O_RED_RING:
			if (!act3d_prop(A3_RED_RING, x + 12 + o->w, y + 24, false, (int)frame))
				spr_draw(SPR_RED_RING + (frame / 10) % SPR_RED_RING_N, x + 12 + o->w, y + 24, false);
			break;
		case O_DOOR:
		case O_DOOR_GHOST:
		case O_DOOR_TOWER:
		case O_DOOR_CASTLE:
			draw_door(o->type, door_x(o) - cam_x, y + 72);
			break;
		case O_RED_COIN:
			if (o->state == 1)
				break;
			if (!act3d_prop_rot(A3_RED_COIN, x + 12, y + 12, -1.0f, 0, (int)frame))
				spr_draw(SPR_RED_COIN + (frame / 8) % SPR_RED_COIN_N, x + 12, y + 24, false);
			break;
		case O_STAR_COIN:
			if (!act3d_prop(A3_STAR_COIN, x + 24, y + 48, false, (int)frame))
				spr_draw(SPR_STAR_COIN + (frame / 10) % SPR_STAR_COIN_N, x + 24, y + 48, false);
			break;
		case O_MIDWAY:
			// passing it swings the pole round to the player's own flag
			if (!act3d_prop(o->state == 0 ? A3_MIDWAY : o->timer > 0 && o->timer < 152 ? A3_MIDWAY_SWING : A3_MIDWAY_ON,
			                x + 12, y + 24, false, o->state && o->timer < 152 ? o->timer : (int)frame))
				spr_draw(SPR_MIDWAY, x + 12, y + 24, false);
			break;
		case O_PIRANHA_GROUND:
			if (!act3d_prop(A3_PIRANHA, x + 12, y + 24, false, (int)frame))
				spr_draw(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, x + 12, y + 24, false);
			break;
		case O_CHEEP:
		case O_CHEEP_BIG:
			if (!act3d_prop(A3_CHEEP, x + 12, y + 30, o->vx < 0, (int)frame))
				spr_draw(SPR_CHEEP + (frame / 8) % SPR_CHEEP_N, x + 12, y + 30, o->vx < 0);
			break;
		case O_CHEEP_SPINY:
			if (!act3d_prop(A3_CHEEP_SPINY, x + 12, y + 30, o->vx < 0, (int)frame))
				spr_draw(SPR_CHEEP_SPINY + (frame / 8) % SPR_CHEEP_SPINY_N, x + 12, y + 30, o->vx < 0);
			break;
		case O_THWOMP:
			if (!act3d_prop(A3_THWOMP, x + 24, y + 63, false, 0))
				spr_draw(SPR_THWOMP, x + 24, y + 63, false);
			break;
		case O_THWOMP_BIG:
			act3d_prop(A3_THWOMP_BIG, x + 48, y + 127.5f, false, 0);
			break;
		case O_FIREBRO: case O_BOOMBRO: {
			float at[1][2] = { { x + 12, y + 24 } };
			act3d_copies_yaw(s->look_x < o->x ? -60 : 60);
			act3d_copies("bros", o->type == O_FIREBRO ? "bros#1" : "bros#2", o->tex ? "throw" : "walk", at, 1, 0,
			             o->tex ? 24 - o->tex : (int)(frame % 40));
			break;
		}
		case O_PROJ_BOOM: {
			float at[1][2] = { { x, y } };
			act3d_copies("bros", "bros_boomerang", NULL, at, 1, (float)o->anim * -0.2f * o->w, 0);
			break;
		}
		case O_HAMMERBRO:
			if (act3d_prop(o->timer > 60 ? A3_HAMMERBRO_THROW : A3_HAMMERBRO, x + 12, y + 24,
			               o->vx < 0, o->timer > 60 ? o->timer - 60 : (int)frame))
				break;
			if (o->timer > 60)
				spr_draw(SPR_HAMMERBRO_THROW, x + 12, y + 24, o->vx < 0);
			else
				spr_draw(SPR_HAMMERBRO + (frame / 10) % SPR_HAMMERBRO_N, x + 12, y + 24, false);
			break;
		case O_PROJ_HAMMER:
			if (!act3d_prop_rot(A3_HAMMER, x, y, -1.0f, frame * 0.4f, 0))
				spr_draw_rot(SPR_HAMMER, x, y, frame * 0.4f);
			break;
		case O_FIREBAR:
			for (int k = 0; k < o->hp; k++)
				for (int side = 0; side < o->pipes; side++) {
					float a = o->ang + side * 3.14159f, r = k * 12.0f;
					float bx = o->cx - cam_x + cosf(a) * r, by = o->cy - cam_y + sinf(a) * r;
					if (bits_fire(FIRE_BAR, bx + cam_x, by + cam_y))
						continue;
					C2D_DrawCircleSolid(bx, by, 0, 6.0f, C2D_Color32(0xE8, 0x40, 0x10, 0xFF));
					C2D_DrawCircleSolid(bx, by, 0, 3.5f, C2D_Color32(0xFF, 0xD0, 0x40, 0xFF));
				}
			break;
		case O_PODOBOO:
			if (o->state && !act3d_prop(A3_PODOBOO, x + 12, y + 26, false, (int)frame))
				spr_draw(SPR_PODOBOO + ((frame / 6) & 1), x + 12, y + 26, false);
			break;
		case O_BOO:
			if (!act3d_prop(o->state ? A3_BOO_SHY : A3_BOO, x + 12, y + 30, o->vx < 0, (int)frame))
				spr_draw(o->state ? SPR_BOO_SHY : SPR_BOO + ((frame / 20) & 1), x + 12, y + 30, o->vx < 0);
			break;
		case O_LAUNCHER:
			// skull top, then barrel down to the ground
			spr_draw(SPR_CANNON_ROOT, x + 12, y + 48, false);
			for (int k = 2; k < o->hp; k += 2)
				spr_draw(SPR_CANNON_BODY, x + 12, y + 48 + k * LV_TILE, false);
			break;
		case O_BULLET:
			if (!act3d_prop(A3_BULLET, x, y + 12, o->vx < 0, 0))
				spr_draw(SPR_BULLET, x, y + 12, o->vx < 0);
			break;
		case O_PROJ_RING: {
			const float at[1][2] = { { x, y } };
			if (o->hp == O_WENDY ? act3d_copies("wendy", "wendy_ring", NULL, at, 1, 0, 0)
			                     : bits_fire(o->hp == O_LARRY ? FIRE_LARRY : o->hp == O_LUDWIG ? FIRE_LUDWIG : o->hp == O_MORTON ? FIRE_MORTON :
			                                 o->hp == O_ROY ? FIRE_ROY : FIRE_IGGY, x + cam_x, y + cam_y))
				break;
			C2D_DrawCircleSolid(x, y, 0, 8.0f, C2D_Color32(0xF0, 0x40, 0xC0, 0xFF));
			C2D_DrawCircleSolid(x, y, 0, 5.0f, C2D_Color32(0xFF, 0xE0, 0x60, 0xFF));
			C2D_DrawCircleSolid(x, y, 0, 2.5f, C2D_Color32(0x60, 0x10, 0x60, 0xFF));
			break;
		}
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG: {
			int wait, jump, hurt, shell;
			boss_frames(o->type, &wait, &jump, &hurt, &shell);
			bool left = o->vx < 0;
			int bm = boss_model(o->type);
			bool drawn;
			if (o->state == 2)
				drawn = act3d_prop_rot(bm + A3_SPIN, x + 12, y, -1.0f, frame * 0.3f, 0);
			else if (o->state == 1)
				drawn = act3d_prop(bm + (o->timer > 130 ? A3_HURT : A3_SPIN), x + 12, y + 24, false, (int)frame);
			else
				drawn = act3d_prop(bm + (o->vy != 0 ? A3_JUMP : A3_WAIT), x + 12, y + 24, left, (int)frame);
			if (drawn)
				;
			else if (o->state == 2)
				spr_draw_rot(shell + ((frame / 4) & 1), x + 12, y, frame * 0.3f);
			else if (o->state == 1)
				spr_draw(o->timer > 130 ? hurt : shell + ((frame / 4) & 1), x + 12, y + 24, false);
			else if (o->vy != 0)
				spr_draw(jump, x + 12, y + 24, left);
			else
				spr_draw(wait + ((frame / 20) & 1), x + 12, y + 24, left);
			break;
		}
		case O_PROJ_FIRE: case O_PROJ_BALL:
			if (bits_fire(FIRE_FOE, x + cam_x, y + cam_y))
				break;
			C2D_DrawCircleSolid(x, y, 0, 5.0f, C2D_Color32(0xE8, 0x40, 0x10, 0xFF));
			C2D_DrawCircleSolid(x, y, 0, 3.0f, C2D_Color32(0xFF, 0xD0, 0x40, 0xFF));
			break;
		case O_SPRING:
			spr_draw(SPR_SPRING, x + 12, y + 24 + (o->timer ? 2 : 0), false);
			break;
		case O_SPRING_BLOCK:
			spr_draw(SPR_SPRING_BLOCK, x + 12, y + 24 + (o->timer ? 2 : 0), false);
			break;
		case O_POW:
			spr_draw(SPR_POW, x + 12, y + 24 - (o->timer > 6 ? 12 - o->timer : o->timer), false);
			break;
		case O_TOWER_BLOCK: {
			int nx = (int)(o->w / LV_TILE), ny = (int)(o->r / LV_TILE);
			for (int ty = 0; ty < ny; ty++)
				for (int tx = 0; tx < nx; tx++) {
					int row = ty == 0 ? 0 : ty == ny - 1 ? 2 : 1;
					int c;
					if (tx == 0) c = row == 0 ? SPR_TB_L1 : row == 1 ? SPR_TB_L2 : SPR_TB_L3;
					else if (tx == nx - 1) c = row == 0 ? SPR_TB_R1 : row == 1 ? SPR_TB_R2 : SPR_TB_R3;
					else c = row == 0 ? SPR_TB_M1 : row == 1 ? SPR_TB_M4 : SPR_TB_M3;
					spr_draw(c, x + 12 + tx * LV_TILE, y + 24 + ty * LV_TILE, false);
				}
			break;
		}
		case O_MUSHROOM:
		case O_MUSHROOM_V: {
			bool thick = o->state & 1;
			float piece = thick ? 48.0f : 24.0f;
			int n = o->pipes + 2;
			// (the stems under fixed mushrooms are part of the course tiles)
			for (int k = 0; k < n; k++) {
				int c = k == 0 ? (thick ? SPR_MUSH_T_L : SPR_MUSH_S_L) :
				        k == n - 1 ? (thick ? SPR_MUSH_T_R : SPR_MUSH_S_R) :
				        (thick ? SPR_MUSH_T_M : SPR_MUSH_S_M);
				spr_draw(c, x + piece / 2 + k * piece, y + piece, false);
			}
			break;
		}
		case O_PLATFORM_H:
		case O_PLATFORM_V: {
			// the game's platform pieces: left end, middle, right end
			bool silver = o->state == 1;
			int L = silver ? SPR_PLAT_SILVER_L : SPR_PLAT_GOLD_L;
			int M = silver ? SPR_PLAT_SILVER_M : SPR_PLAT_GOLD_M;
			int R = silver ? SPR_PLAT_SILVER_R : SPR_PLAT_GOLD_R;
			int n = (int)(o->w / LV_TILE);
			for (int k = 0; k < n; k++)
				spr_draw(k == 0 ? L : k == n - 1 ? R : M, x + 12 + k * LV_TILE, y + 24, false);
			break;
		}
		}
	}
	coins_flush(frame);
}

void objects_draw_front(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	gimmick_draw_front(&s->gim, cam_x, cam_y);
	const struct { u32 body, top; float line, rate; } LOOK[3] = {
		{ C2D_Color32(0x20, 0x60, 0xD0, 0x50), C2D_Color32(0xC0, 0xE8, 0xFF, 0xA0), 2, 0.05f },
		{ C2D_Color32(0xE0, 0x40, 0x10, 0xF0), C2D_Color32(0xFF, 0xB0, 0x30, 0xFF), 3, 0.04f },
		{ C2D_Color32(0x60, 0x20, 0x80, 0xE0), C2D_Color32(0xA0, 0x60, 0xC0, 0xFF), 3, 0.04f },
	};
	for (int i = 0; i < s->nliquid; i++) {
		int k = s->liquid[i].kind;
		float x0 = fmaxf(s->liquid[i].x0 - cam_x, 0), x1 = fminf(s->liquid[i].x1 - cam_x, 400);
		float y0 = s->liquid[i].top - cam_y + 2.0f * sinf(frame * LOOK[k].rate), y1 = fminf(s->liquid[i].y1 - cam_y, 240);
		if (x1 <= x0 || y1 <= y0 || y0 >= 240)
			continue;
		float at[20 * 11][2], left = x0 - fmodf(cam_x + x0, 24) + 12;
		int nt = 0;
		for (float yy = y0 + 12; yy < y1 + 12; yy += 24)
			for (float xx = left; xx < x1 + 12 && nt < 220; xx += 24)
				at[nt][0] = xx, at[nt++][1] = yy;
		int across = (int)ceilf((x1 + 12 - left) / 24);
		if (across > nt)
			across = nt;
		if (act3d_copies(LIQUID[k][0], LIQUID[k][1], NULL, at, across, 0, 0)) {
			// water and poison darken once from the surface to the bottom; lava's pattern repeats
			float deep = s->liquid[i].y1 - cam_y - (y0 + 24);
			if (k != 1 && nt > across && deep > 0) {
				for (int j = 0; j < across; j++)
					at[across + j][1] = y0 + 24 + deep / 2;
				nt = 2 * across;
				act3d_stretch(deep / 24);
			}
			if (nt == across || act3d_copies(LIQUID[k][0], LIQUID[k][2], NULL, at + across, nt - across, 0, 0))
				continue;
		}
		C2D_DrawRectSolid(x0, y0, 0, x1 - x0, y1 - y0, LOOK[k].body);
		C2D_DrawRectSolid(x0, y0, 0, x1 - x0, LOOK[k].line, LOOK[k].top);
	}
}
