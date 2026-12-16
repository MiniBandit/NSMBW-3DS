// NSMBW-3DS - World 1-1 layer 1 with a playable placeholder player.
//
// Generated data (build/gen, gitignored):
//   tools/mk3dtex.py -> tile sheet (bg.t3x) + render tilemap (bg.map), assets.S
//   tools/mkcoll.py  -> collision map (bg_coll.bin) + slope heights, coll.S
//
// Controls: D-pad / circle pad move, A or X jump, B or Y run,
// SELECT respawn, START quit.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <3ds.h>
#include <citro2d.h>
#include "bg_meta.h"
#include "coll_meta.h"
#include "player.h"
#include "enemies.h"
#include "audio.h"
#include "items.h"

extern const unsigned char  bg_t3x[];
extern const unsigned char  bg_t3x_end[];
extern const unsigned short bg_map[];
extern const unsigned short bg_map_end[];
extern const unsigned short bg_map_l0[];   // drawn in front of the player
extern const unsigned short bg_map_l2[];   // drawn behind the main layer
extern const unsigned short bg_coll[];
extern const unsigned char  bg_heights[];
extern const unsigned short bg_sprites[];

#define BG_EMPTY 0xFFFF

#define SCREEN_W 400   // top screen
#define SCREEN_H 240

// One sub-texture per 32x32 cell of the sheet (UVs cover the 24x24 tile).
static Tex3DS_SubTexture g_subs[BG_SHEET_COLS * (BG_SHEET_H / BG_CELL_PX)];

static void build_subs(void)
{
	for (int cy = 0; cy < BG_SHEET_H / BG_CELL_PX; cy++) {
		for (int cx = 0; cx < BG_SHEET_COLS; cx++) {
			Tex3DS_SubTexture *s = &g_subs[cy * BG_SHEET_COLS + cx];
			s->width  = BG_TILE_PX;
			s->height = BG_TILE_PX;
			// 3DS textures are stored upside-down: flip V.
			s->left   = (float)(cx * BG_CELL_PX) / (float)BG_SHEET_W;
			s->right  = (float)(cx * BG_CELL_PX + BG_TILE_PX) / (float)BG_SHEET_W;
			s->top    = 1.0f - (float)(cy * BG_CELL_PX) / (float)BG_SHEET_H;
			s->bottom = 1.0f - (float)(cy * BG_CELL_PX + BG_TILE_PX) / (float)BG_SHEET_H;
		}
	}
}

static float clampf(float v, float lo, float hi)
{
	return v < lo ? lo : (v > hi ? hi : v);
}

// Placeholder player: a plain box with eyes and feet, until the game's own
// player model is converted.
static void draw_player(const Player *p, float camX, float camY)
{
	float x = p->x - camX;
	float y = p->y - camY;
	float w = PLAYER_HALF_W * 2;
	float l = x - PLAYER_HALF_W;
	float H = p->height;
	float top = y - H;
	u32 body  = C2D_Color32(0x18, 0xA8, 0x98, 0xFF);
	u32 dark  = C2D_Color32(0x10, 0x50, 0x48, 0xFF);
	u32 white = C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF);
	u32 black = C2D_Color32(0x10, 0x10, 0x10, 0xFF);

	int step = (p->on_ground && fabsf(p->vx) > 0.1f) ? (p->anim / 6) & 1 : 0;
	bool right = !p->facing_left;

	C2D_DrawRectSolid(l, top + 1, 0, w, H - 4, dark);
	C2D_DrawRectSolid(l + 1, top, 0, w - 2, H - 4, body);
	// eyes look the way it is facing
	float ex = right ? l + w - 8 : l + 2;
	C2D_DrawRectSolid(ex, top + 5, 0, 3, 4, white);
	C2D_DrawRectSolid(ex + 4, top + 5, 0, 3, 4, white);
	C2D_DrawRectSolid(ex + (right ? 1 : 0), top + 6, 0, 2, 2, black);
	C2D_DrawRectSolid(ex + 4 + (right ? 1 : 0), top + 6, 0, 2, 2, black);
	// feet
	float fy = y - 4;
	if (!p->on_ground) {
		C2D_DrawRectSolid(l, fy - 1, 0, 6, 4, dark);
		C2D_DrawRectSolid(l + w - 6, fy + 1, 0, 6, 3, dark);
	} else {
		float o = step ? 2 : 0;
		C2D_DrawRectSolid(l + 1 - o, fy, 0, 6, 4, dark);
		C2D_DrawRectSolid(l + w - 7 + o, fy, 0, 6, 4, dark);
	}
}

// Draw the visible part of one tile layer. With a player, the block it last
// bumped is drawn raised for a few frames.
static u32 g_anim_frame;   // advances once per frame, drives tile animations

static inline u16 animate_cell(u16 cell)
{
#ifdef ANIM_HATENA_BASE
	if (cell == ANIM_HATENA_BASE)
		return ANIM_HATENA_FIRST + (g_anim_frame / ANIM_HATENA_SPEED) % ANIM_HATENA_FRAMES;
#endif
#ifdef ANIM_BLOCK_BASE
	if (cell == ANIM_BLOCK_BASE)
		return ANIM_BLOCK_FIRST + (g_anim_frame / ANIM_BLOCK_SPEED) % ANIM_BLOCK_FRAMES;
#endif
#ifdef ANIM_TUKA_BASE
	if (cell == ANIM_TUKA_BASE)
		return ANIM_TUKA_FIRST + (g_anim_frame / ANIM_TUKA_SPEED) % ANIM_TUKA_FRAMES;
#endif
	return cell;
}

static void draw_layer(const u16 *map, const C2D_Image *atlas, int icx, int icy,
                       const Player *pl)
{
	int tx0 = icx / BG_TILE_PX, ty0 = icy / BG_TILE_PX;
	for (int ty = ty0; ty <= ty0 + SCREEN_H / BG_TILE_PX + 1; ty++) {
		if (ty < 0 || ty >= BG_MAP_H)
			continue;
		for (int tx = tx0; tx <= tx0 + SCREEN_W / BG_TILE_PX + 1; tx++) {
			if (tx < 0 || tx >= BG_MAP_W)
				continue;
			u16 cell = map[ty * BG_MAP_W + tx];
			if (cell == BG_EMPTY)
				continue;
			float px = (float)(tx * BG_TILE_PX - icx);
			float py = (float)(ty * BG_TILE_PX - icy);
			if (pl && pl->bump_timer > 0 && tx == pl->bumped_tx && ty == pl->bumped_ty) {
				int t = pl->bump_timer;
				py -= (float)(t > 4 ? 8 - t : t) * 2.0f;
			}
			C2D_Image img = { atlas->tex, &g_subs[animate_cell(cell)] };
			C2D_DrawImageAt(img, px, py, 0.0f, NULL, 1.0f, 1.0f);
		}
	}
}

static void wait_start(void)
{
	while (aptMainLoop()) {
		hidScanInput();
		if (hidKeysDown() & KEY_START)
			break;
		gspWaitForVBlank();
	}
}

int main(void)
{
	gfxInitDefault();
	consoleInit(GFX_BOTTOM, NULL);

	C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
	C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
	C2D_Prepare();

	C3D_RenderTarget *top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

	C2D_SpriteSheet sheet = C2D_SpriteSheetLoadFromMem(
		bg_t3x, (size_t)(bg_t3x_end - bg_t3x));
	if (!sheet) {
		printf("sprite sheet load failed\nSTART to quit\n");
		wait_start();
		gfxExit();
		return 1;
	}
	C2D_Image atlas = C2D_SpriteSheetGetImage(sheet, 0);
	C3D_TexSetFilter(atlas.tex, GPU_NEAREST, GPU_NEAREST);
	build_subs();

	if (BG_MAP_W != COLL_MAP_W || BG_MAP_H != COLL_MAP_H) {
		printf("map size mismatch: render %dx%d coll %dx%d\nSTART to quit\n",
		       BG_MAP_W, BG_MAP_H, COLL_MAP_W, COLL_MAP_H);
		wait_start();
		gfxExit();
		return 1;
	}

	// RAM copies, so collected coins and used blocks can change.
	const int MW = BG_MAP_W, MH = BG_MAP_H;
	u16 *render = malloc(sizeof(u16) * MW * MH);
	u16 *cells = malloc(sizeof(u16) * MW * MH);
	CollMap cm = { cells, bg_heights, MW, MH };

	// spawn at the course's first entrance, standing on the ground below it
	float sx = (float)COLL_SPAWN_X, sy = (float)COLL_SPAWN_Y;
	{
		memcpy(cells, bg_coll, sizeof(u16) * MW * MH);
		float g = coll_ground(&cm, sx, sy - 24.0f, sy + 24.0f * 12);
		if (g >= 0)
			sy = g;
		else
			coll_find_spawn(&cm, &sx, &sy);
	}

	Player pl;
	Sprites spr;
	Items its;
	int lives = 5, total_coins = 0, score = 0;
	int time_left = 300, time_tick = 0;   // course time limit (course1.bin block 1)
	int dead_timer = 0, clear_timer = 0;

	// (re)start the course: fresh map, sprites and player
	#define RESTART() do { \
		memcpy(render, bg_map, sizeof(u16) * MW * MH); \
		memcpy(cells, bg_coll, sizeof(u16) * MW * MH); \
		sprites_init(&spr, bg_sprites, COLL_SPRITES); \
		items_init(&its); \
		player_init(&pl, sx, sy); \
		time_left = 300; time_tick = 0; \
		audio_play_music(); \
	} while (0)
	audio_init();
	RESTART();
	if (spr.goal_x >= 0) {
		float g = coll_ground(&cm, spr.goal_x + 12.0f, 0.0f, (float)(MH * BG_TILE_PX));
		spr.goal_y = g >= 0 ? g : (float)(MH * BG_TILE_PX);
	}

	C2D_TextBuf tbuf = C2D_TextBufNew(256);
	C2D_Text txt;
	char line[64];

	const float max_cam_x = (float)(MW * BG_TILE_PX - SCREEN_W);
	const float max_cam_y = (float)(MH * BG_TILE_PX - SCREEN_H);
	float camX = clampf(pl.x - SCREEN_W * 0.4f, 0, max_cam_x);
	float camY = clampf(pl.y - SCREEN_H * 0.7f, 0, max_cam_y);
	u32 frame = 0;

	printf("\x1b[1;1HNSMBW-3DS  World 1-1\n\n");
	printf("D-pad / circle pad: move\nA: jump   B: run\n");
	printf("SELECT: restart   START: quit\n");
	if (!audio_ok())
		printf("\n(no sound: dump the DSP firmware\n with DSP1 to hear music)\n");

	while (aptMainLoop()) {
		hidScanInput();
		u32 down = hidKeysDown();
		u32 held = hidKeysHeld();
		if (down & KEY_START)
			break;
		if (down & KEY_SELECT) {
			RESTART();
			dead_timer = clear_timer = 0;
		}

		u32 ev = 0;
		if (dead_timer > 0) {
			// death pause, then restart the course
			if (--dead_timer == 0) {
				if (--lives <= 0)
					lives = 5;
				RESTART();
			}
		} else if (clear_timer > 0) {
			// walk on after the goal, then start again
			player_update(&pl, &cm, KEY_RIGHT, 0);
			if (--clear_timer == 0)
				RESTART();
		} else {
			int before = pl.coins;
			ev = player_update(&pl, &cm, held, down);
			ev |= sprites_update(&spr, &cm, &pl, camX);
			total_coins += pl.coins - before;
			score += (pl.coins - before) * 50;
			if (ev & PLAYER_EV_STOMP)
				score += 100;
			if (ev & PLAYER_EV_POWERUP)
				score += 1000;
			// the in-game clock runs a little faster than real seconds
			if (++time_tick >= 40) {
				time_tick = 0;
				if (time_left > 0 && --time_left == 0)
					ev |= PLAYER_EV_FELL;   // time up
			}
			ev |= items_update(&its, &cm, &pl);
			if (ev & PLAYER_EV_POWERUP)
				player_set_big(&pl, true);
			if ((ev & PLAYER_EV_HURT) && pl.big && !(ev & PLAYER_EV_FELL)) {
				player_set_big(&pl, false);   // shrink instead of dying
				pl.invuln = 120;
				ev &= ~PLAYER_EV_HURT;
			}
			if (ev & (PLAYER_EV_HURT | PLAYER_EV_FELL)) {
				pl.dead = true;
				dead_timer = 90;
				audio_stop_music();
			}
			if (spr.goal_x >= 0 && pl.x >= spr.goal_x + 12.0f && !pl.dead) {
				clear_timer = 240;
				score += time_left * 50;   // time bonus
				audio_stop_music();
			}
		}
		if (ev & PLAYER_EV_COIN) {
			// hide every coin tile that was just collected
			for (int ty = (int)floorf((pl.y - pl.height) / BG_TILE_PX);
			     ty <= (int)floorf(pl.y / BG_TILE_PX); ty++)
				for (int tx = (int)floorf((pl.x - PLAYER_HALF_W) / BG_TILE_PX);
				     tx <= (int)floorf((pl.x + PLAYER_HALF_W) / BG_TILE_PX); tx++) {
					if (tx < 0 || tx >= MW || ty < 0 || ty >= MH)
						continue;
					int i = ty * MW + tx;
					if ((cells[i] & 0xFF) == C_EMPTY && (bg_coll[i] & 0xFF) == C_COIN)
						render[i] = BG_EMPTY;
				}
		}
		if (ev & PLAYER_EV_BUMP) {
			int i = pl.bumped_ty * MW + pl.bumped_tx;
			if ((cells[i] & 0xFF) == C_QBLOCK) {
				if (cells[i] >> 8) {   // holds an item: out comes a power-up
					items_spawn(&its, pl.bumped_tx, pl.bumped_ty, !pl.facing_left);
				} else {
					pl.coins++;
					total_coins++;
					score += 200;
				}
				cells[i] = C_SOLID;   // then it's a used, solid block
#ifdef BG_USED_BLOCK_CELL
				render[i] = BG_USED_BLOCK_CELL;
#endif
			}
		}

		// camera: lead in the direction of travel, feet in the lower part
		float targetX = pl.x - SCREEN_W * (pl.facing_left ? 0.6f : 0.4f);
		float targetY = pl.y - SCREEN_H * 0.7f;
		camX += (targetX - camX) * 0.12f;
		camY += (targetY - camY) * 0.10f;
		camX = clampf(camX, 0, max_cam_x);
		camY = clampf(camY, 0, max_cam_y);
		int icx = (int)camX, icy = (int)camY;

		g_anim_frame++;
		C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
		C2D_TargetClear(top, C2D_Color32(0x5C, 0x94, 0xFC, 0xFF));
		C2D_SceneBegin(top);

		draw_layer(bg_map_l2, &atlas, icx, icy, NULL);
		items_draw(&its, (float)icx, (float)icy);   // behind blocks while rising
		draw_layer(render, &atlas, icx, icy, &pl);

		// goal pole
		if (spr.goal_x >= 0) {
			float gx = spr.goal_x + 12.0f - icx, gy = spr.goal_y - icy;
			C2D_DrawRectSolid(gx - 2, gy - 9 * BG_TILE_PX, 0, 4, 9 * BG_TILE_PX, C2D_Color32(0x30, 0xB0, 0x40, 0xFF));
			C2D_DrawCircleSolid(gx, gy - 9 * BG_TILE_PX, 0, 6, C2D_Color32(0xF0, 0xD0, 0x20, 0xFF));
			C2D_DrawRectSolid(gx - 12, gy - 6, 0, 24, 6, C2D_Color32(0x80, 0x60, 0x30, 0xFF));
		}
		sprites_draw(&spr, (float)icx, (float)icy);
		if ((!pl.dead || (dead_timer / 6) & 1) && !(pl.invuln > 0 && (pl.invuln / 3) & 1))
			draw_player(&pl, (float)icx, (float)icy);

		draw_layer(bg_map_l0, &atlas, icx, icy, NULL);

		// HUD
		C2D_TextBufClear(tbuf);
		snprintf(line, sizeof line, "x%d   coins %02d   score %07d   time %03d",
		         lives, total_coins, score, time_left);
		C2D_TextParse(&txt, tbuf, line);
		C2D_TextOptimize(&txt);
		C2D_DrawText(&txt, C2D_WithColor, 9, 7, 0, 0.6f, 0.6f, C2D_Color32(0, 0, 0, 0xA0));
		C2D_DrawText(&txt, C2D_WithColor, 8, 6, 0, 0.6f, 0.6f, C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF));
		if (clear_timer > 0 || dead_timer > 0) {
			C2D_Text big;
			C2D_TextParse(&big, tbuf, clear_timer > 0 ? "COURSE CLEAR!" : "TOO BAD!");
			C2D_TextOptimize(&big);
			C2D_DrawText(&big, C2D_WithColor | C2D_AlignCenter, 201, 101, 0, 1.2f, 1.2f, C2D_Color32(0, 0, 0, 0xA0));
			C2D_DrawText(&big, C2D_WithColor | C2D_AlignCenter, 200, 100, 0, 1.2f, 1.2f, C2D_Color32(0xFF, 0xE0, 0x30, 0xFF));
		}
		C3D_FrameEnd(0);

		if ((frame++ % 15) == 0) {
			printf("\x1b[12;1Hlives %d   coins %3d   \n", lives, total_coins);
			printf("pos %5.0f,%4.0f %s\n", pl.x, pl.y, pl.on_ground ? "ground" : "air   ");
			printf("cpu %4.1f%%  gpu %4.1f%%   \n",
			       C3D_GetProcessingTime() * 6.0f, C3D_GetDrawingTime() * 6.0f);
		}
	}

	audio_exit();
	C2D_TextBufDelete(tbuf);
	free(render);
	free(cells);
	C2D_SpriteSheetFree(sheet);
	C2D_Fini();
	C3D_Fini();
	gfxExit();
	return 0;
}
