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

typedef struct {
	u16 base, first, frames, speed;
} LvAnim;

// entrance types (Reggie's names)
enum {
	ENT_NORMAL = 0, ENT_NORMAL1 = 1, ENT_DOOR = 2,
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
	const u8 *heights;
	int nheights;
	const LvSprite *spr; int nspr;
	const LvEntrance *ent; int nent;
	const LvZone *zone; int nzone;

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
// Cell to draw for map cell c (animated tiles step with frame).
u16 level_anim_cell(const Level *lv, u16 c, u32 frame);
const LvEntrance *level_entrance(const Level *lv, int id);
// Zone containing the point, or NULL.
const LvZone *level_zone_at(const Level *lv, float x, float y);

// romfs:/lv/index.txt
int level_list(char names[][16], int max);
