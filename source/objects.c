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
#include "player.h"
#include "spr.h"
#include "items.h"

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
	O_ROT_QBLOCK = 255,
	O_ROT_BRICK = 256,
	O_ROT_COIN = 253,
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
	O_HAMMERBRO = 95,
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
	// made at run time
	O_BULLET = 1003,
	O_PROJ_RING = 1002,
	O_PROJ_FIRE = 1000,
	O_PROJ_HAMMER = 1001,
};

// True for sprite ids the code handles by name (for the unhandled-sprite log).
bool objects_handles(int t)
{
	static const int ids[] = {
		O_STAR_COIN, O_PLATFORM_H, O_PLATFORM_V, O_PIRANHA_PIPE,
		O_PIRANHA_GROUND, O_RED_COIN, O_COIN, O_MIDWAY, O_QBLOCK, O_BRICK,
		O_HILL, O_HILL_PIPE, O_HILL_PIPES8, O_WATER, O_LAVA, O_POISON,
		O_SPRING, O_SPRING_BLOCK, O_POW, O_QBLOCK_TOAD, O_ROULETTE,
		O_ROT_QBLOCK, O_ROT_BRICK, O_ROT_COIN, O_RED_RING, O_DOOR,
		O_DOOR_GHOST, O_DOOR_TOWER, O_DOOR_CASTLE, O_PIRANHA_DOWN,
		O_PIRANHA_RIGHT, O_PIRANHA_LEFT, O_VENUS_UP, O_CHEEP, O_CHEEP_BIG,
		O_CHEEP_SPINY, O_THWOMP, O_THWOMP_BIG, O_HAMMERBRO, O_LINE_QBLOCK,
		O_LINE_BRICK, O_LARRY, O_WENDY, O_IGGY, O_LEMMY, O_MORTON, O_ROY,
		O_LUDWIG, O_FIREBAR, O_MUSHROOM, O_TOWER_BLOCK, O_MUSHROOM_V,
		O_PIPE_GEN, O_PODOBOO, O_BOO, O_LAUNCHER,
	};
	for (unsigned i = 0; i < sizeof ids / sizeof *ids; i++)
		if (ids[i] == t)
			return true;
	return false;
}


// rolling hill textures (tools/mklevels.py renders the disc's models)
enum { HT_S, HT_M, HT_L, HT_D, HT_D8, HT_COUNT };
static const char *const hill_files[HT_COUNT] = {
	"romfs:/lv/hill_S.t3x", "romfs:/lv/hill_M.t3x", "romfs:/lv/hill_L.t3x",
	"romfs:/lv/hill_D.t3x", "romfs:/lv/hill_D8.t3x",
};
static C2D_SpriteSheet hill_sheet[HT_COUNT];
static C2D_Image hill_img[HT_COUNT];
#define HILL_TEX_PX 512.0f
#define DEG (3.14159265f / 180.0f)

static bool hill_texture(int t)
{
	if (!hill_sheet[t]) {
		hill_sheet[t] = C2D_SpriteSheetLoad(hill_files[t]);
		if (!hill_sheet[t])
			return false;
		hill_img[t] = C2D_SpriteSheetGetImage(hill_sheet[t], 0);
		C3D_TexSetFilter(hill_img[t].tex, GPU_LINEAR, GPU_LINEAR);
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
	case O_HAMMERBRO:
		return true;
	}
	return false;
}

void objects_init(Objects *s, Level *lv, int star_have, bool past_midway)
{
	s->count = 0;
	s->riding = -1;
	s->lv = lv;
	s->water_y = s->lava_y = -1.0f;
	s->poison = false;
	s->red_got = 0;
	// red coins wait for their ring (same event id) to be passed through
	int ring_events[8], nrings = 0;
	for (int i = 0; i < lv->nspr && nrings < 8; i++)
		if (lv->spr[i].type == O_RED_RING)
			ring_events[nrings++] = lv->spr[i].settings[1];
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *sp = &lv->spr[i];
		int type = sp->type;
		int tx = sp->x / LV_TILE, ty = sp->y / LV_TILE;

		if (type == O_WATER) {
			s->water_y = sp->y;
			continue;
		}
		if (type == O_LAVA || type == O_POISON) {
			s->lava_y = sp->y;
			s->poison = type == O_POISON;
			continue;
		}
		if (type == O_QBLOCK_TOAD || type == O_ROULETTE || type == O_ROT_QBLOCK) {
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			int k = ty * lv->w + tx;
			lv->coll[k] = C_QBLOCK | ((type == O_ROT_QBLOCK ? 0 : BLOCK_POWERUP) << 8);
			if (lv->qblock_cell >= 0)
				lv->map[k] = (u16)lv->qblock_cell;
			continue;
		}
		if (type == O_ROT_BRICK)
			type = O_BRICK;
		if (type == O_ROT_COIN)
			type = O_COIN;
		if (type == O_LINE_QBLOCK)
			type = O_QBLOCK;
		if (type == O_LINE_BRICK)
			type = O_BRICK;
		if (type == O_QBLOCK || type == O_BRICK) {
			// block sprites become map tiles: they act like the tile blocks
			if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
				continue;
			int c = nyb(sp->settings, 12);
			int item = (c == 0 || c == 1 || c == 10) ? 0 :
			           c == 11 ? BLOCK_1UP : (c == 7 || c == 8) ? BLOCK_STAR : BLOCK_POWERUP;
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
			o->vx = -0.8f;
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
			if (type == O_MUSHROOM_V) {
				o->range = (float)((sp->settings[4] >> 4) * 16 + (sp->settings[4] & 15)) * LV_TILE;
				o->vy = nyb(sp->settings, 6) ? 0.8f : -0.8f;
			}
			// stem down to the ground below the middle
			CollMap cm = { lv->coll, lv->heights, lv->w, lv->h };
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
			o->timer = 60 + nyb(sp->settings, 12) * 20;
			break;
		case O_LAUNCHER:
			o->hp = 2 + nyb(sp->settings, 11);       // height in tiles
			o->pipes = nyb(sp->settings, 10);        // 0 both ways, 1 left, 2 right
			o->timer = 90 + (i * 41) % 120;
			break;
		case O_HAMMERBRO:
			o->timer = 40 + (i * 23) % 60;      // throw timer
			o->anim = (i * 17) % 120;           // jump timer
			o->vx = 0.5f;
			break;
		case O_RED_COIN:
			for (int k = 0; k < nrings; k++)
				if (ring_events[k] == sp->settings[1])
					o->state = 1;            // hidden until the ring
			o->timer = sp->settings[1];
			break;
		case O_RED_RING:
			o->timer = sp->settings[1];      // event id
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
				ru = hill_radius_units[nyb(sp->settings, 7) & 7];
			o->r = ru * 1.5f;
			o->cx = sp->x + 12.0f;
			o->cy = sp->y + o->r;
			o->tex = type == O_HILL_PIPE ? HT_D : type == O_HILL_PIPES8 ? HT_D8 :
			         ru <= 160 ? HT_S : ru <= 256 ? HT_M : HT_L;
			int speed = type == O_HILL ? 0 : nyb(sp->settings, 11);
			bool cw = nyb(sp->settings, 12) != 0;
			o->omega = (0.6f + 0.4f * speed) / o->r * (cw ? 1.0f : -1.0f);
			o->pipes = type == O_HILL_PIPE ? 1 : type == O_HILL_PIPES8 ? 8 : 0;
			o->ent = -1;
			o->ang = 0;
			if (o->pipes) {
				o->ent = nyb(sp->settings, 10);
				const LvEntrance *e = level_entrance(lv, o->ent);
				if (e) {
					// line a pipe up with where the course puts the entrance;
					// pipe k sits at (90 deg - ang + k * 360/n), y up
					float a = atan2f(o->cy - e->y, e->x + 12.0f - o->cx);
					o->ang = 90.0f * DEG - a;
				}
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

void objects_move(Objects *s, Player *p)
{
	if (s->water_y >= 0) {
		float body = p->y - p->height * 0.6f;
		p->in_water = body > s->water_y + 4.0f;
		p->at_surface = fabsf(body - s->water_y) < 12.0f;
	} else {
		p->in_water = p->at_surface = false;
	}
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (is_hill(o->type)) {
			o->ang += o->omega;
			if (s->riding == i && !p->dead)   // the surface carries the rider
				p->x += o->omega * (o->cy - p->y);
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
			if (s->riding == i && !p->dead) {
				p->x += o->x - px;
				p->y += o->y - py;
			}
			continue;
		}
		if (o->type != O_PLATFORM_H && o->type != O_PLATFORM_V && o->type != O_MUSHROOM_V)
			continue;
		float px = o->x, py = o->y;
		if (o->range <= 0) {
			continue;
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
		if (s->riding == i && !p->dead) {   // carry the rider
			p->x += o->x - px;
			p->y += o->y - py;
		}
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
		                  o->type == O_PROJ_RING || o->type == O_BULLET)) {
			*o = (Obj){ .type = type, .alive = true, .x = x, .y = y, .vx = vx, .vy = vy,
			            .timer = 240, .ent = -1 };
			return;
		}
	}
	if (s->count < MAX_OBJECTS)
		s->o[s->count++] = (Obj){ .type = type, .alive = true, .x = x, .y = y,
		                          .vx = vx, .vy = vy, .timer = 240, .ent = -1 };
}

bool objects_hit(Objects *s, float x, float y, float r)
{
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive)
			continue;
		float cx, cy, half;
		switch (o->type) {
		case O_CHEEP: case O_CHEEP_BIG: case O_CHEEP_SPINY:
			cx = o->x + 12; cy = o->y + 12; half = 12; break;
		case O_HAMMERBRO:
			cx = o->x + 12; cy = o->y + 6; half = 16; break;
		case O_PIRANHA_PIPE: case O_PIRANHA_DOWN: case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT: case O_VENUS_UP:
			if (o->w < 0.3f) continue;
			piranha_centre(o, o->w, &cx, &cy); half = 14; break;
		case O_PIRANHA_GROUND:
			cx = o->x + 12; cy = o->y + 6; half = 14; break;
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG:
			if (o->state != 0) continue;
			if (fabsf(x - (o->x + 12)) < 18 + r && y > o->y - 20 && y < o->y + 24 + r) {
				o->w += 1.0f;   // counted in objects_update
				return true;
			}
			continue;
		default:
			continue;
		}
		if (fabsf(x - cx) < half + r && fabsf(y - cy) < half + r) {
			o->alive = false;
			return true;
		}
	}
	return false;
}

void objects_update(Objects *s, Player *p, float prev_y, float cam_x, u32 held,
                    ObjEvents *ev)
{
	memset(ev, 0, sizeof *ev);
	ev->enter_ent = -1;
	int rode = -1;
	for (int i = 0; i < s->count; i++) {
		Obj *o = &s->o[i];
		if (!o->alive)
			continue;
		o->anim++;
		if (o->x < cam_x - 200 || o->x > cam_x + 600) {
			if (o->type != O_PLATFORM_H && o->type != O_PLATFORM_V && !is_hill(o->type) &&
			    o->type != O_MUSHROOM && o->type != O_MUSHROOM_V && o->type != O_TOWER_BLOCK &&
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
				if (o->type == O_RED_COIN && ++s->red_got == 8)
					ev->reward = true;
			}
			break;
		case O_RED_RING:
			if (!p->dead && player_overlaps(p, o->x - 12, o->y - 12, o->x + 36, o->y + 48)) {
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
			    fabsf(p->x - (o->x + 12)) < 14 && fabsf(p->y - (o->y + 48)) < 12)
				ev->enter_ent = o->ent;
			break;
		case O_STAR_COIN:
			if (!p->dead && player_overlaps(p, o->x, o->y, o->x + 48, o->y + 48)) {
				o->alive = false;
				ev->star |= 1 << o->state;
				ev->score += 4000;
			}
			break;
		case O_MIDWAY:
			if (o->state == 0 && !p->dead && p->x >= o->x + 12) {
				o->state = 1;
				ev->midway = true;
				ev->midway_x = o->x + 12;
				ev->midway_y = o->y + 24;
				if (!p->big)
					player_set_big(p, true);   // the midway flag powers you up
			}
			break;
		case O_TOWER_BLOCK: {
			if (p->dead)
				break;
			float l = o->x, t = o->y, r = o->x + o->w, b = o->y + o->r;
			if (!(p->x + PLAYER_HALF_W > l && p->x - PLAYER_HALF_W < r &&
			      p->y > t && p->y - p->height < b))
				break;
			if (p->vy >= 0 && prev_y <= t + 6) {                // on top
				p->y = t; p->vy = 0; p->on_ground = true; rode = i;
			} else if (p->vy < 0 && prev_y - p->height >= b - 8) {   // head
				p->y = b + p->height; p->vy = 0;
			} else if (p->x < (l + r) / 2) {                     // sides
				p->x = l - PLAYER_HALF_W; p->vx = 0;
			} else {
				p->x = r + PLAYER_HALF_W; p->vx = 0;
			}
			break;
		}
		case O_PIPE_GEN:
			if (--o->timer <= 0) {
				o->timer = 220;
				ev->spawn_goomba = true;
				ev->spawn_x = o->x + 24;
				ev->spawn_y = o->y + (o->pipes == 1 ? 48 : 0);
			}
			break;
		case O_MUSHROOM:
		case O_MUSHROOM_V:
		case O_PLATFORM_H:
		case O_PLATFORM_V: {
			float top = o->y;
			bool over = p->x + PLAYER_HALF_W > o->x && p->x - PLAYER_HALF_W < o->x + o->w;
			if (!p->dead && over && p->vy >= 0 && prev_y <= top + 4 && p->y >= top) {
				p->y = top;
				p->vy = 0;
				p->on_ground = true;
				rode = i;
			}
			break;
		}
		case O_PIRANHA_DOWN:
		case O_PIRANHA_RIGHT:
		case O_PIRANHA_LEFT:
		case O_VENUS_UP:
		case O_PIRANHA_PIPE: {
			// hidden -> rising -> up -> sinking; stays down while the
			// player stands right next to the pipe
			const int RISE = 30, UP = 70, DOWN = 90;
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
				if (d > 1.0f)
					spawn_proj(s, O_PROJ_FIRE, cx, cy - 10, dx / d * 1.6f, dy / d * 1.6f);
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
					o->vx += dx / d * 0.03f;
					o->vy += dy / d * 0.03f;
				}
				float sp = sqrtf(o->vx * o->vx + o->vy * o->vy);
				if (sp > 1.1f) { o->vx *= 1.1f / sp; o->vy *= 1.1f / sp; }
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
					o->alive = false;         // out of the water: stompable
					p->vy = -4.2f;
					ev->score += 100;
				} else {
					ev->hurt = true;
				}
			}
			break;
		}
		case O_THWOMP:
		case O_THWOMP_BIG: {
			float cx = o->x + 24, w = o->type == O_THWOMP_BIG ? 48.0f : 28.0f;
			float h = o->type == O_THWOMP_BIG ? 96.0f : 62.0f;
			if (o->state == 0) {
				if (fabsf(p->x - cx) < w + 30 && p->y > o->y && !p->dead)
					o->state = 1, o->vy = 0;
			} else if (o->state == 1) {          // slam down
				o->vy = fminf(o->vy + 0.6f, 8.0f);
				CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h };
				float g = coll_ground(&cm, cx, o->y + h, o->y + h + o->vy + 1.0f);
				if (g >= 0) { o->y = g - h; o->state = 2; o->timer = 60; }
				else o->y += o->vy;
				if (o->y > s->lv->h * LV_TILE) { o->state = 2; o->timer = 60; }
			} else if (o->state == 2) {
				if (--o->timer <= 0) o->state = 3;
			} else {                             // back up
				o->y -= 1.0f;
				if (o->y <= o->oy) { o->y = o->oy; o->state = 0; }
			}
			if (!p->dead && player_overlaps(p, cx - w, o->y, cx + w, o->y + h))
				ev->hurt = true;
			break;
		}
		case O_HAMMERBRO: {
			CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h };
			float fx = o->x + 12, fy = o->y + 24;   // feet
			// pace back and forth around where it started
			fx += o->vx;
			if (fx > o->ox + 12 + 24 || fx < o->ox + 12 - 24)
				o->vx = -o->vx;
			// hop now and then
			if (++o->anim >= 150 && o->vy == 0) { o->vy = -7.0f; o->anim = 0; }
			o->vy += 0.35f;
			if (o->vy > 6.0f) o->vy = 6.0f;
			float g = coll_ground(&cm, fx, fy, fy + o->vy + 1.0f);
			if (o->vy >= 0 && g >= 0) { fy = g; o->vy = 0; }
			else fy += o->vy;
			o->x = fx - 12;
			o->y = fy - 24;
			if (fy > s->lv->h * LV_TILE + 48) { o->alive = false; break; }
			// throw hammers at the player
			if (--o->timer <= 0) {
				o->timer = 70;
				float d = p->x < fx ? -1.0f : 1.0f;
				spawn_proj(s, O_PROJ_HAMMER, fx + d * 8, fy - 40, d * 1.8f, -6.0f);
			}
			if (!p->dead && player_overlaps(p, fx - 10, fy - 36, fx + 10, fy)) {
				if (p->vy > 0.5f && p->y < fy - 20) {
					o->alive = false;
					p->vy = p->jump_held ? -6.8f : -4.2f;
					ev->score += 1000;
				} else {
					ev->hurt = true;
				}
			}
			break;
		}
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG: {
			CollMap cm = { s->lv->coll, s->lv->heights, s->lv->w, s->lv->h };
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
				if (--o->timer <= 0) { o->state = 0; o->timer = 90; o->vx = 0; }
			} else {
				float dx = p->x - fx;
				o->vx = fabsf(dx) > 40 ? (dx < 0 ? -0.9f : 0.9f) : 0;
				if (o->anim % 150 == 0 && o->vy == 0)
					o->vy = -8.0f;                  // jump
				if (--o->timer <= 0) {              // magic shot at the player
					o->timer = 110;
					float dy = (p->y - p->height / 2) - (fy - 30);
					float d = sqrtf(dx * dx + dy * dy);
					if (d > 1)
						spawn_proj(s, O_PROJ_RING, fx, fy - 30, dx / d * 2.2f, dy / d * 2.2f);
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
						else { o->state = 1; o->timer = 150; o->vx = 0; }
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
		case O_PODOBOO:
			if (o->state == 0) {
				if (--o->timer <= 0) { o->state = 1; o->vy = -9.5f; }
			} else {
				o->vy += 0.3f;
				o->y += o->vy;
				if (o->y >= o->oy && o->vy > 0) { o->y = o->oy; o->state = 0; o->timer = 110; }
			}
			if (o->state && !p->dead && player_overlaps(p, o->x + 2, o->y, o->x + 22, o->y + 24))
				ev->hurt = true;
			break;
		case O_BOO: {
			// creeps up while the player looks away; hides its face otherwise
			float cx = o->x + 12, cy = o->y + 12;
			bool behind = (p->x < cx) == p->facing_left;
			o->state = behind ? 0 : 1;
			if (behind) {
				float dx = p->x - cx, dy = (p->y - p->height / 2) - cy;
				float d = sqrtf(dx * dx + dy * dy);
				if (d > 1 && d < 400) { o->x += dx / d * 0.7f; o->y += dy / d * 0.7f; }
				o->vx = dx;
			}
			if (!p->dead && player_overlaps(p, cx - 14, cy - 14, cx + 14, cy + 14))
				ev->hurt = true;
			break;
		}
		case O_LAUNCHER:
			if (--o->timer <= 0) {
				o->timer = 200;
				float mx = o->x + 12;
				int dir = o->pipes == 1 ? -1 : o->pipes == 2 ? 1 : (p->x < mx ? -1 : 1);
				if (fabsf(p->x - mx) > 48 && fabsf(p->x - mx) < 400)
					spawn_proj(s, O_BULLET, mx + dir * 16, o->y + 12, dir * 2.0f, 0);
			}
			break;
		case O_BULLET:
			o->x += o->vx;
			if (--o->timer <= 0) { o->alive = false; break; }
			if (!p->dead && player_overlaps(p, o->x - 12, o->y - 9, o->x + 12, o->y + 9)) {
				if (p->vy > 0.5f && p->y < o->y) {   // stomp it
					o->alive = false;
					p->vy = p->jump_held ? -6.8f : -4.2f;
					ev->score += 200;
				} else {
					ev->hurt = true;
				}
			}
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
				p->y = top;
				p->vy = (held & (KEY_A | KEY_X)) ? -12.5f : -8.0f;
				p->jump_held = (held & (KEY_A | KEY_X)) != 0;
				p->on_ground = false;
				o->timer = 10;   // squash for a moment
			}
			if (o->timer > 0)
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
			float top = o->cy - sqrtf(o->r * o->r - dx * dx);
			bool was = s->riding == i;
			bool landing = p->vy >= 0 && prev_y <= top + 6.0f && p->y >= top - 1.0f;
			bool follow = was && p->vy >= 0 && fabsf(p->y - top) < 10.0f;
			if ((landing || follow) && (rode < 0 || top < p->y)) {
				p->y = top;
				p->vy = 0;
				p->on_ground = true;
				rode = i;
			}
			// pipes: one near the top and the player on it pressing down
			if (rode == i && o->pipes && o->ent >= 0 && (held & KEY_DOWN)) {
				float step = 2.0f * 3.14159265f / o->pipes;
				for (int k = 0; k < o->pipes; k++) {
					float a = 90.0f * DEG - o->ang + k * step;   // y up
					float c = cosf(a), sn = sinf(a);
					if (sn < 0.97f)
						continue;
					float px = o->cx + o->r * c;
					if (fabsf(p->x - px) < 18.0f)
						ev->enter_ent = o->ent;
				}
			}
			break;
		}
		}
	}
	s->riding = rode;
	if (p->star > 0)
		ev->hurt = false;
	if (s->lava_y >= 0 && !p->dead && p->y > s->lava_y + 8.0f)
		ev->kill = true;
}

void objects_draw_back(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	for (int i = 0; i < s->count; i++) {
		const Obj *o = &s->o[i];
		if (o->alive && o->w > 0.0f && (o->type == O_PIRANHA_DOWN || o->type == O_PIRANHA_RIGHT ||
		                                o->type == O_PIRANHA_LEFT || o->type == O_VENUS_UP)) {
			float cx, cy;
			piranha_centre(o, o->w, &cx, &cy);
			float ang = o->type == O_PIRANHA_DOWN ? 3.14159f : o->type == O_PIRANHA_RIGHT ? 1.5708f :
			            o->type == O_PIRANHA_LEFT ? -1.5708f : 0.0f;
			spr_draw_rot(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, cx - cam_x, cy - cam_y, ang);
			continue;
		}
		if (is_hill(o->type)) {
			float x = o->cx - cam_x, y = o->cy - cam_y;
			if (x + o->r < 0 || x - o->r > 400 || y - o->r > 240 || y + o->r < 0)
				continue;
			if (!hill_texture(o->tex))
				continue;
			float sc = 2.0f * o->r / HILL_TEX_PX;
			C2D_DrawImageAtRotated(hill_img[o->tex], x, y, 0.0f, o->ang, NULL, sc, sc);
			continue;
		}
		if (!o->alive || o->type != O_PIRANHA_PIPE || o->w <= 0.0f)
			continue;
		float x = o->x + 24 - cam_x;
		float y = o->y + 24 - cam_y - 44.0f * o->w + 30.0f;
		if (x < -64 || x > 464 || y < -64 || y > 304)
			continue;
		spr_draw(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, x, y, false);
	}
}

void objects_draw(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	for (int i = 0; i < s->count; i++) {
		const Obj *o = &s->o[i];
		if (!o->alive)
			continue;
		float x = o->x - cam_x, y = o->y - cam_y;
		if (x < -100 || x > 500 || y < -100 || y > 340)
			continue;
		switch (o->type) {
		case O_COIN:
			spr_draw(SPR_COIN + (frame / 8) % SPR_COIN_N, x + 12, y + 24, false);
			break;
		case O_RED_RING:
			spr_draw(SPR_RED_RING + (frame / 10) % SPR_RED_RING_N, x + 12, y + 48, false);
			break;
		case O_DOOR:
			spr_draw(SPR_DOOR, x + 12, y + 48, false);
			break;
		case O_DOOR_GHOST:
			spr_draw(SPR_DOOR_GHOST, x + 12, y + 48, false);
			break;
		case O_DOOR_TOWER:
			spr_draw(SPR_DOOR_TOWER, x + 12, y + 48, false);
			break;
		case O_DOOR_CASTLE:
			spr_draw(SPR_DOOR_CASTLE, x + 12, y + 48, false);
			break;
		case O_RED_COIN:
			if (o->state == 1)
				break;
			spr_draw(SPR_RED_COIN + (frame / 8) % SPR_RED_COIN_N, x + 12, y + 24, false);
			break;
		case O_STAR_COIN:
			spr_draw(SPR_STAR_COIN + (frame / 10) % SPR_STAR_COIN_N, x + 24, y + 48, false);
			break;
		case O_MIDWAY:
			spr_draw(SPR_MIDWAY, x + 12, y + 24, false);
			if (o->state)   // taken: a small marker on top
				C2D_DrawCircleSolid(x + 12, y - 36, 0, 4, C2D_Color32(0xF0, 0xD0, 0x20, 0xFF));
			break;
		case O_PIRANHA_GROUND:
			spr_draw(SPR_PIRANHA + (frame / 8) % SPR_PIRANHA_N, x + 12, y + 24, false);
			break;
		case O_CHEEP:
		case O_CHEEP_BIG:
			spr_draw(SPR_CHEEP + (frame / 8) % SPR_CHEEP_N, x + 12, y + 30, o->vx < 0);
			break;
		case O_CHEEP_SPINY:
			spr_draw(SPR_CHEEP_SPINY + (frame / 8) % SPR_CHEEP_SPINY_N, x + 12, y + 30, o->vx < 0);
			break;
		case O_THWOMP:
		case O_THWOMP_BIG:
			spr_draw(SPR_THWOMP, x + 24, y + 63, false);
			break;
		case O_HAMMERBRO:
			if (o->timer > 60)
				spr_draw(SPR_HAMMERBRO_THROW, x + 12, y + 24, o->vx < 0);
			else
				spr_draw(SPR_HAMMERBRO + (frame / 10) % SPR_HAMMERBRO_N, x + 12, y + 24, false);
			break;
		case O_PROJ_HAMMER:
			spr_draw_rot(SPR_HAMMER, x, y, frame * 0.4f);
			break;
		case O_FIREBAR:
			for (int k = 0; k < o->hp; k++)
				for (int side = 0; side < o->pipes; side++) {
					float a = o->ang + side * 3.14159f, r = k * 12.0f;
					float bx = o->cx - cam_x + cosf(a) * r, by = o->cy - cam_y + sinf(a) * r;
					C2D_DrawCircleSolid(bx, by, 0, 6.0f, C2D_Color32(0xE8, 0x40, 0x10, 0xFF));
					C2D_DrawCircleSolid(bx, by, 0, 3.5f, C2D_Color32(0xFF, 0xD0, 0x40, 0xFF));
				}
			break;
		case O_PODOBOO:
			if (o->state)
				spr_draw(SPR_PODOBOO + ((frame / 6) & 1), x + 12, y + 26, false);
			break;
		case O_BOO:
			spr_draw(o->state ? SPR_BOO_SHY : SPR_BOO + ((frame / 20) & 1), x + 12, y + 30, o->vx < 0);
			break;
		case O_LAUNCHER:
			// skull top, then barrel down to the ground
			spr_draw(SPR_CANNON_ROOT, x + 12, y + 48, false);
			for (int k = 2; k < o->hp; k += 2)
				spr_draw(SPR_CANNON_BODY, x + 12, y + 48 + k * LV_TILE, false);
			break;
		case O_BULLET:
			spr_draw(SPR_BULLET, x, y + 12, o->vx < 0);
			break;
		case O_PROJ_RING:
			C2D_DrawCircleSolid(x, y, 0, 8.0f, C2D_Color32(0xF0, 0x40, 0xC0, 0xFF));
			C2D_DrawCircleSolid(x, y, 0, 5.0f, C2D_Color32(0xFF, 0xE0, 0x60, 0xFF));
			C2D_DrawCircleSolid(x, y, 0, 2.5f, C2D_Color32(0x60, 0x10, 0x60, 0xFF));
			break;
		case O_LARRY: case O_WENDY: case O_IGGY: case O_LEMMY:
		case O_MORTON: case O_ROY: case O_LUDWIG: {
			int wait, jump, hurt, shell;
			boss_frames(o->type, &wait, &jump, &hurt, &shell);
			bool left = o->vx < 0;
			if (o->state == 2)
				spr_draw_rot(shell + ((frame / 4) & 1), x + 12, y, frame * 0.3f);
			else if (o->state == 1)
				spr_draw(o->timer > 130 ? hurt : shell + ((frame / 4) & 1), x + 12, y + 24, false);
			else if (o->vy != 0)
				spr_draw(jump, x + 12, y + 24, left);
			else
				spr_draw(wait + ((frame / 20) & 1), x + 12, y + 24, left);
			// hit points
			for (int k = 0; k < o->hp && o->state != 2; k++)
				C2D_DrawCircleSolid(x + 4 + k * 8, y - 36, 0, 3, C2D_Color32(0xFF, 0x40, 0x40, 0xFF));
			break;
		}
		case O_PROJ_FIRE:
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
}

void objects_draw_front(const Objects *s, float cam_x, float cam_y, u32 frame)
{
	if (s->water_y >= 0) {
		float y = s->water_y - cam_y;
		if (y < 240) {
			float wave = 2.0f * sinf(frame * 0.05f);
			C2D_DrawRectSolid(0, y + wave, 0, 400, 240 - y - wave, C2D_Color32(0x20, 0x60, 0xD0, 0x50));
			C2D_DrawRectSolid(0, y + wave, 0, 400, 2, C2D_Color32(0xC0, 0xE8, 0xFF, 0xA0));
		}
	}
	if (s->lava_y >= 0) {
		float y = s->lava_y - cam_y;
		if (y < 240) {
			float wave = 2.0f * sinf(frame * 0.04f);
			u32 body = s->poison ? C2D_Color32(0x60, 0x20, 0x80, 0xE0) : C2D_Color32(0xE0, 0x40, 0x10, 0xF0);
			u32 top = s->poison ? C2D_Color32(0xA0, 0x60, 0xC0, 0xFF) : C2D_Color32(0xFF, 0xB0, 0x30, 0xFF);
			C2D_DrawRectSolid(0, y + wave, 0, 400, 240 - y - wave, body);
			C2D_DrawRectSolid(0, y + wave, 0, 400, 3, top);
		}
	}
}
