#include <stdio.h>
#include <string.h>
#include "ui2.h"
#include "spr.h"

#define COL(r, g, b, a) C2D_Color32(r, g, b, a)
#define MM_COLS 150
#define MM_X 10
#define MM_Y 118
#define MM_W 300
#define MM_H 50

static int g_tops[MM_COLS];
static int g_map_h = 1, g_ready;

static void text(C2D_TextBuf tb, const char *s, float x, float y, float sc, u32 col, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, tb, s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x + 1.0f, y + 1.0f, 0, sc, sc, COL(0, 0, 0, 160));
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, sc, sc, col);
}

void ui2_button(C2D_TextBuf tb, const UiBtn *b, bool hot)
{
	u32 edge = hot ? COL(255, 255, 255, 255) : COL(0x60, 0x30, 0x10, 255);
	u32 body = hot ? COL(0xF8, 0xB8, 0x20, 255) : COL(0xD8, 0x78, 0x18, 255);
	C2D_DrawRectSolid(b->x - 2, b->y - 2, 0, b->w + 4, b->h + 4, edge);
	C2D_DrawRectSolid(b->x, b->y, 0, b->w, b->h, body);
	C2D_DrawRectangle(b->x, b->y, 0, b->w, b->h * 0.45f, COL(255, 255, 255, 46), COL(255, 255, 255, 46),
	                  COL(255, 255, 255, 0), COL(255, 255, 255, 0));
	if (b->label && b->label[0]) {
		float sc = b->h >= 36 ? 0.7f : 0.55f;
		text(tb, b->label, b->x + b->w * 0.5f, b->y + b->h * 0.5f - 8.0f * sc * 1.4f, sc,
		     hot ? COL(255, 255, 255, 255) : COL(255, 244, 220, 255), C2D_AlignCenter);
	}
}

void ui2_set_level(const CollMap *m)
{
	static uint8_t solid[256];
	if (!solid[C_SOLID]) {
		solid[C_SOLID] = solid[C_QBLOCK] = solid[C_BRICK] = solid[C_HARD] = solid[C_SPIKE] = 1;
	}
	g_ready = 0;
	if (!m || !m->cells || m->w <= 0 || m->h <= 0)
		return;
	ui_minimap_tops(m->cells, m->w, m->h, solid, MM_COLS, g_tops);
	g_map_h = m->h;
	g_ready = 1;
}

static const UiBtn PLAY_BTNS[3] = {
	{ 10, 190, 92, 40, "Pause", KEY_START, -1 },
	{ 114, 190, 92, 40, "3D on/off", KEY_L, -1 },
	{ 218, 190, 92, 40, "Restart", KEY_SELECT, -1 },
};

u32 ui2_play_tap(int px, int py)
{
	int i = ui_hit(PLAY_BTNS, 3, px, py);
	return i < 0 ? 0 : PLAY_BTNS[i].key;
}

void ui2_draw_play(C2D_TextBuf tb, const Ui2Play *d, bool three_d)
{
	const u32 white = COL(255, 255, 255, 255), soft = COL(176, 192, 232, 255), gold = COL(255, 224, 48, 255);
	char line[96];
	C2D_DrawRectSolid(0, 0, 0, 320, 240, COL(0x14, 0x24, 0x50, 255));
	C2D_DrawRectSolid(0, 0, 0, 320, 30, COL(0x0C, 0x18, 0x38, 255));
	text(tb, d->course_label ? d->course_label : "", 160, 6, 0.7f, gold, C2D_AlignCenter);

	// lives, coins, star coins
	spr_draw(d->fire ? SPR_P_FIRE_WAIT : d->big ? SPR_P_BIG_WAIT : SPR_P_SMALL_WAIT, 30, 78, false);
	snprintf(line, sizeof line, "x %d", d->lives);
	text(tb, line, 52, 48, 0.8f, white, 0);
	spr_draw(SPR_COIN, 142, 72, false);
	snprintf(line, sizeof line, "x %02d", d->coins);
	text(tb, line, 160, 48, 0.8f, white, 0);
	for (int k = 0; k < 3; k++) {
		float x = 248 + k * 26;
		if (d->stars & (1 << k))
			spr_draw(SPR_STAR_COIN, x, 76, false);
		else
			C2D_DrawCircleSolid(x, 62, 0, 9, COL(0x30, 0x40, 0x70, 255));
	}
	snprintf(line, sizeof line, "Score %07d", d->score);
	text(tb, line, 20, 88, 0.6f, soft, 0);
	snprintf(line, sizeof line, "Time %03d", d->time_left);
	text(tb, line, 300, 88, 0.6f, d->time_left <= 100 ? COL(255, 120, 120, 255) : soft, C2D_AlignRight);

	// minimap: terrain columns, the visible span, the goal and Mario
	C2D_DrawRectSolid(MM_X - 2, MM_Y - 2, 0, MM_W + 4, MM_H + 4, white);
	C2D_DrawRectSolid(MM_X, MM_Y, 0, MM_W, MM_H, COL(0x28, 0x44, 0x88, 255));
	if (g_ready && d->level_w > 0) {
		float cw = (float)MM_W / MM_COLS;
		for (int c = 0; c < MM_COLS; c++) {
			if (g_tops[c] >= g_map_h)
				continue;
			float top = (float)g_tops[c] / g_map_h * MM_H;
			C2D_DrawRectSolid(MM_X + c * cw, MM_Y + top, 0, cw + 0.5f, MM_H - top, COL(0x58, 0xA8, 0x48, 255));
		}
		float sx = (float)MM_W / d->level_w;
		float vx = d->cam_x * sx;
		if (vx < 0) vx = 0;
		float vw = d->view_w * sx;
		if (vx + vw > MM_W) vw = MM_W - vx;
		if (vw > 0) {
			C2D_DrawRectSolid(MM_X + vx, MM_Y, 0, vw, 2, white);
			C2D_DrawRectSolid(MM_X + vx, MM_Y + MM_H - 2, 0, vw, 2, white);
		}
		if (d->goal_x >= 0)
			C2D_DrawRectSolid(MM_X + d->goal_x * sx - 1, MM_Y, 0, 3, MM_H, gold);
		float mx = MM_X + d->px * sx, my = MM_Y + d->py / d->level_h * MM_H;
		if (mx < MM_X) mx = MM_X;
		if (mx > MM_X + MM_W) mx = MM_X + MM_W;
		if (my < MM_Y) my = MM_Y;
		if (my > MM_Y + MM_H) my = MM_Y + MM_H;
		C2D_DrawCircleSolid(mx, my, 0, 3.5f, COL(255, 60, 60, 255));
	}
	text(tb, "Course map", 160, MM_Y + MM_H + 4, 0.4f, soft, C2D_AlignCenter);
	for (int i = 0; i < 3; i++) {
		UiBtn b = PLAY_BTNS[i];
		ui2_button(tb, &b, i == 1 && three_d);
	}
	if (d->note && d->note[0])
		text(tb, d->note, 160, 34, 0.4f, COL(255, 128, 128, 255), C2D_AlignCenter);
}
