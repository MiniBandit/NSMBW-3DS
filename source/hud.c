#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <citro2d.h>
#include "hud.h"
#include "layout.h"

static Layout *g_lay;
static bool g_use_layout;

// The game's HUD (Layout/gameScene) is drawn for a 4:3 screen with the lives and
// coins on the left, score and time on the right. The 3DS top screen is wider,
// so the two sides are pushed out to its edges instead of stretching the layout.
#define SIDE_SPREAD 76.0f

void hud_init(void)
{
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
}

const char *hud_mode(void) { return g_use_layout ? "layout" : "native"; }

void hud_draw(const HudData *d)
{
	char b[32];
	if (!g_use_layout)
		return;
	{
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
	// no layout (the game's gameScene.arc is missing): nothing is drawn, rather than text in another font
}
