// NSMBW-3DS - character sprite sheet.
#include <stdlib.h>
#include "spr.h"

#include "gamefiles.h"

#define SPR_ROWS (SPR_SHEET_H / SPR_CELL)
#include "spr_offs.h"   // per-cell horizontal centre (tools/mkoffs.py)
#define FEET_PAD 1   // empty pixels under the feet in each cell

static C2D_SpriteSheet g_sheet;
static C3D_Tex *g_tex;
static Tex3DS_SubTexture g_sub[SPR_COLS * SPR_ROWS];

C2D_SpriteSheet sheet_open(const char *path)
{
	FILE *f = data_fopen(path);
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	// all of it at once: unpacking straight from the file reads it in little bits
	void *b = n > 0 ? malloc((size_t)n) : NULL;
	C2D_SpriteSheet s = b && vault_read(f, b, (size_t)n) == (size_t)n ? C2D_SpriteSheetLoadFromMem(b, (size_t)n) : NULL;
	free(b);
	fclose(f);
	return s;
}

bool spr_init(void)
{
	g_sheet = sheet_open("romfs:/spr.t3x");   // never in the program: it is the game's art
	if (!g_sheet)
		return false;
	C2D_Image img = C2D_SpriteSheetGetImage(g_sheet, 0);
	g_tex = img.tex;
	// smoothing would mix in the empty pixels around a piece: lines between the pieces of a lift
	C3D_TexSetFilter(g_tex, GPU_NEAREST, GPU_NEAREST);
	for (int i = 0; i < SPR_COLS * SPR_ROWS; i++) {
		int cx = i % SPR_COLS, cy = i / SPR_COLS;
		Tex3DS_SubTexture *s = &g_sub[i];
		s->width = SPR_CELL;
		s->height = SPR_CELL;
		s->left = (float)(cx * SPR_CELL) / SPR_SHEET_W;
		s->right = (float)(cx * SPR_CELL + SPR_CELL) / SPR_SHEET_W;
		s->top = 1.0f - (float)(cy * SPR_CELL) / SPR_SHEET_H;
		s->bottom = 1.0f - (float)(cy * SPR_CELL + SPR_CELL) / SPR_SHEET_H;
	}
	return true;
}

void spr_exit(void)
{
	if (g_sheet)
		C2D_SpriteSheetFree(g_sheet);
	g_sheet = NULL;
}

void spr_draw(int cell, float x, float y, bool flip)
{
	if (!g_sheet || cell < 0 || cell >= SPR_COLS * SPR_ROWS)
		return;
	C2D_Image img = { g_tex, &g_sub[cell] };
	// stand on the floor: drop by the empty rows under this frame's feet
	int feet = (cell < (int)sizeof SPR_FEET) ? SPR_FEET[cell] : FEET_PAD;
	float top = y - SPR_CELL + feet;
	// keep the character itself centred on x whichever way it faces
	float off = (cell < (int)(sizeof SPR_OFFS / sizeof *SPR_OFFS)) ? SPR_OFFS[cell] : 0.0f;
	if (flip)
		C2D_DrawImageAt(img, x + SPR_CELL / 2 + off, top, 0.0f, NULL, -1.0f, 1.0f);
	else
		C2D_DrawImageAt(img, x - SPR_CELL / 2 - off, top, 0.0f, NULL, 1.0f, 1.0f);
}

void spr_draw_rot(int cell, float cx, float cy, float angle)
{
	if (!g_sheet || cell < 0 || cell >= SPR_COLS * SPR_ROWS)
		return;
	C2D_Image img = { g_tex, &g_sub[cell] };
	C2D_DrawImageAtRotated(img, cx, cy, 0.0f, angle, NULL, 1.0f, 1.0f);
}

void spr_draw_tint(int cell, float x, float y, bool flip, u32 color, float blend)
{
	if (!g_sheet || cell < 0 || cell >= SPR_COLS * SPR_ROWS)
		return;
	C2D_Image img = { g_tex, &g_sub[cell] };
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, color, blend);
	// stand on the floor: drop by the empty rows under this frame's feet
	int feet = (cell < (int)sizeof SPR_FEET) ? SPR_FEET[cell] : FEET_PAD;
	float top = y - SPR_CELL + feet;
	// keep the character itself centred on x whichever way it faces
	float off = (cell < (int)(sizeof SPR_OFFS / sizeof *SPR_OFFS)) ? SPR_OFFS[cell] : 0.0f;
	if (flip)
		C2D_DrawImageAt(img, x + SPR_CELL / 2 + off, top, 0.0f, &tint, -1.0f, 1.0f);
	else
		C2D_DrawImageAt(img, x - SPR_CELL / 2 - off, top, 0.0f, &tint, 1.0f, 1.0f);
}
