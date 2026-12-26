// NSMBW-3DS - one course area, loaded from romfs (tools/mklevels.py).
#pragma once

#include <stdbool.h>
#include <3ds.h>
#include <citro2d.h>

#define LV_EMPTY 0xFFFF
#define LV_TILE  24

typedef struct {
	u16 type, x, y;         // pixels, top-left of the sprite's 24 px tile
	u8 settings[6];
	u8 zone, pad;           // id of the zone it belongs to (it may stand just outside)
} LvSprite;

typedef struct {
	u8 id, dest_area, dest_id, type;
	u16 x, y;               // pixels
	u16 flags;              // 0x80: can't be entered (arrival only)
	u8 zone, pad;
} LvEntrance;

typedef struct {
	u16 x, y, w, h;         // pixels
	u8 id, music;
} __attribute__((packed)) LvZone;

// A zone's background layer: its models for the top, the middle and the bottom row
// (0x000A: empty, 0xFFFF: no layer), how fast it scrolls in 1/1000 of the camera's
// movement, its offset in game units (y up), the share of a zoom it follows.
typedef struct {
	u16 id[3], xrate, yrate;
	s16 xoff, yoff;
	u16 zoom;
	s16 haze_near, haze_far; // model z where the theme's haze starts, and where only it is left
	u8 haze[3], theme;       // its colour; the zone's theme (what lights the actors)
} __attribute__((packed)) LvBg;

// A named rectangle in the course.
typedef struct {
	u16 id, x, y, w, h;      // pixels
} __attribute__((packed)) LvLoc;

// A path: the camera or a platform goes from node to node.
typedef struct {
	u16 x, y;                // pixels
	float speed, accel;      // pixels per frame, and per frame squared
	u16 wait, pad;           // frames to stay there
} LvNode;

typedef struct {
	u16 id, count, flags;    // flags 2: round and round
	const LvNode *node;
} LvPath;

typedef struct {
	u16 base, first, frames, speed;
} LvAnim;

// entrance types (Reggie's names)
enum {
	ENT_NORMAL = 0, ENT_NORMAL1 = 1, ENT_DOOR = 2,
	ENT_LEAP = 20, ENT_VINE = 21, ENT_LEAP2 = 23, ENT_LEAP_LEFT = 24,   // the last two in boss rooms
	ENT_PIPE_UP = 3, ENT_PIPE_DOWN = 4, ENT_PIPE_LEFT = 5, ENT_PIPE_RIGHT = 6,
};

typedef struct {
	char name[16];          // e.g. "01-01-1"
	int w, h;               // tiles
	int time_limit;
	u32 bg_color;           // RGBA
	int used_block_cell;    // -1 if none
	LvAnim anim[4];

	const u16 *map_src;     // main layer as loaded
	const u16 *coll_src;
	u16 *map;               // working copies (coins, used blocks change)
	u16 *coll;
	const u16 *map_l0, *map_l2;
	u16 *l2_cut;            // the layer behind once a piece of it is gone (level_cut)
	const u8 *heights;
	int nheights;
	const LvSprite *spr; int nspr;
	const LvEntrance *ent; int nent;
	const LvZone *zone; int nzone;
	const u8 *view;         // per zone: how many half tiles high the Wii shows it; NULL in older files
	const LvBg (*zone_bg)[2]; // per zone: bgA (near), bgB (far); NULL in old packages
	const LvLoc *loc; int nloc;
	u16 event_cell[5];          // tiles for blocks an event brings (0xFFFF none)
	u16 chunk_cell[3];          // and the pieces of a brick
	LvPath path[16]; int npath;
	int theme;                  // which rolling hills: 0 grass, 1 volcano, 2 underground

	int bga, bgb;            // background ids (0xFFFF none)
	int qblock_cell, brick_cell;   // sheet cells for block sprites (-1 none)
	C2D_SpriteSheet bg_sheet; // near background (bgA), tiled horizontally
	C2D_Image bg_img;

	C2D_SpriteSheet sheet;
	C2D_Image img;
	Tex3DS_SubTexture *subs;
	int ntiles;
	void *blob;
} Level;

// Load romfs:/lv/<name>.lvl + .t3x. Returns false (and sets *err) on failure.
bool level_load(Level *lv, const char *name, const char **err);
void level_free(Level *lv);
// Restore coins and blocks to the course start.
void level_reset(Level *lv);
// A cell of the course breaks: gone from both layers until the next level_reset.
void level_cut(Level *lv, int cell);
// Cell to draw for map cell c (animated tiles step with frame).
u16 level_anim_cell(const Level *lv, u16 c, u32 frame);
const LvEntrance *level_entrance(const Level *lv, int id);
// How much of the course is seen in a zone, from top to bottom, pixels.
int level_view(const Level *lv, int zone);
// Zone containing the point, or NULL.
const LvLoc *level_loc(const Level *lv, int id);
const LvPath *level_path(const Level *lv, int id);
const LvZone *level_zone_at(const Level *lv, float x, float y);
const LvZone *level_zone(const Level *lv, int id);

// romfs:/lv/index.txt
int level_list(char names[][16], int max);
