#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <citro2d.h>
#include "hud.h"
#include "layout.h"

static Layout *g_lay;
static bool g_use_layout;
static C2D_TextBuf g_tb;

// The game's HUD (Layout/gameScene) is drawn for a 4:3 screen with the lives and
// coins on the left, score and time on the right. The 3DS top screen is wider,
// so the two sides are pushed out to its edges instead of stretching the layout.
#define SIDE_SPREAD 76.0f

void hud_init(void)
{
	g_tb = C2D_TextBufNew(512);
	char path[256];
	if (!layout_find_arc("gameScene", path, sizeof path))
		return;
	Layout *l = layout_load(path, NULL);
	if (!l)
		return;
	static const char *const need[] = { "T_left_00", "T_coin_00", "T_score_00", "T_time_00", NULL };
	for (int i = 0; need[i]; i++)
		if (layout_pane(l, need[i]) < 0) {
			layout_free(l);
			return;
		}
	// one player: Luigi and the two Toads, and the helper-mode notes, stay hidden
	static const char *const hide[] = { "P_luijiIcon_00", "P_kinoB_00", "P_kinoY_00", "N_otasukeChu_00",
	                                    "N_otasukeInfo_00", NULL };
	for (int i = 0; hide[i]; i++)
		layout_set_visible(l, hide[i], false);
	layout_nudge(l, "N_proportionL_00", -SIDE_SPREAD, 0);
	layout_nudge(l, "N_proportionR_00", SIDE_SPREAD, 0);
	g_lay = l;
	g_use_layout = true;
}

void hud_exit(void)
{
	layout_free(g_lay);
	g_lay = NULL;
	C2D_TextBufDelete(g_tb);
}

const char *hud_mode(void) { return g_use_layout ? "layout" : "native"; }

static void text(const char *s, float x, float y, float sc, u32 col, u32 flags)
{
	C2D_Text t;
	C2D_TextParse(&t, g_tb, s);
	C2D_TextOptimize(&t);
	C2D_DrawText(&t, C2D_WithColor | flags, x + 1.5f, y + 1.5f, 0, sc, sc, C2D_Color32(0, 0, 0, 170));
	C2D_DrawText(&t, C2D_WithColor | flags, x, y, 0, sc, sc, col);
}

void hud_draw(const HudData *d)
{
	char b[32];
	if (g_use_layout) {
		static HudData last = { -1, -1, -1, -1, -1 };
		if (d->lives != last.lives) {
			snprintf(b, sizeof b, "%d", d->lives);
			layout_set_text(g_lay, "T_left_00", b);
		}
		if (d->coins != last.coins) {
			snprintf(b, sizeof b, "%d", d->coins);
			layout_set_text(g_lay, "T_coin_00", b);
		}
		if (d->score != last.score) {
			snprintf(b, sizeof b, "%07d", d->score);
			layout_set_text(g_lay, "T_score_00", b);
		}
		if (d->time_left != last.time_left) {
			snprintf(b, sizeof b, "%d", d->time_left);
			layout_set_text(g_lay, "T_time_00", b);
		}
		if (d->stars != last.stars) {
			static const char *const on[3] = { "P_collection_00", "P_collection_01", "P_collection_02" };
			for (int k = 0; k < 3; k++)
				layout_set_visible(g_lay, on[k], (d->stars >> k) & 1);
		}
		last = *d;
		layout_pose(g_lay, 0, NULL, NULL);
		layout_draw(g_lay, 200, 120, 400, 240);
		return;
	}
	C2D_TextBufClear(g_tb);
	const u32 white = C2D_Color32(255, 255, 255, 255), gold = C2D_Color32(255, 224, 48, 255);
	// lives: a red badge with an M
	C2D_DrawCircleSolid(16, 17, 0, 11, C2D_Color32(0xE0, 0x20, 0x20, 255));
	text("M", 16, 6, 0.6f, white, C2D_AlignCenter);
	snprintf(b, sizeof b, "x %d", d->lives);
	text(b, 32, 6, 0.65f, white, 0);
	// coins
	C2D_DrawCircleSolid(92, 17, 0, 9, gold);
	C2D_DrawCircleSolid(92, 17, 0, 5, C2D_Color32(0xFF, 0xF0, 0x90, 255));
	snprintf(b, sizeof b, "x %02d", d->coins);
	text(b, 106, 6, 0.65f, white, 0);
	// star coins
	for (int k = 0; k < 3; k++)
		C2D_DrawCircleSolid(170 + k * 20, 17, 0, 8,
		                    (d->stars & (1 << k)) ? gold : C2D_Color32(0x30, 0x40, 0x70, 200));
	snprintf(b, sizeof b, "%07d", d->score);
	text(b, 262, 6, 0.65f, white, C2D_AlignRight);
	snprintf(b, sizeof b, "TIME %03d", d->time_left);
	text(b, 392, 6, 0.65f, d->time_left <= 100 ? C2D_Color32(255, 96, 80, 255) : white, C2D_AlignRight);
}
