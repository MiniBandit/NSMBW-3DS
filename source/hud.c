#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <citro2d.h>
#include "hud.h"
#include "layout.h"

enum { R_LIVES, R_COINS, R_SCORE, R_TIME, R_STAR0, R_STAR1, R_STAR2, R_COUNT };

static Layout *g_lay;
static int g_pane[R_COUNT];       // -1 when the layout has no pane for the role
static bool g_use_layout;
static C2D_TextBuf g_tb;

static bool has(const char *hay, const char *needle)
{
	size_t n = strlen(needle);
	for (; *hay; hay++) {
		size_t i = 0;
		while (i < n && hay[i] && tolower((unsigned char)hay[i]) == needle[i])
			i++;
		if (i == n)
			return true;
	}
	return false;
}

// Find the text pane for a role by the words its name usually carries.
static int find_text(const Lyt *y, const char *const *words)
{
	for (int i = 0; i < y->npane; i++) {
		if (y->pane[i].kind != LYT_TEXT)
			continue;
		for (int w = 0; words[w]; w++)
			if (has(y->pane[i].name, words[w]))
				return i;
	}
	return -1;
}

void hud_init(void)
{
	g_tb = C2D_TextBufNew(512);
	for (int i = 0; i < R_COUNT; i++)
		g_pane[i] = -1;
	// The game's HUD layout draws every player's panes at once (the game hides
	// the unused ones with logic this port does not have yet; on a console the
	// text came out overlapped and garbled). It is opt-in until that is done:
	// create sdmc:/3ds/nsmbw-3ds/hud_layout.txt to try it.
	FILE *opt = fopen("sdmc:/3ds/nsmbw-3ds/hud_layout.txt", "r");
	if (!opt)
		return;
	fclose(opt);
	static const char *const cands[] = { "gameScene", "gameSetup", "game_scene", "gameHud", NULL };
	for (int c = 0; cands[c] && !g_lay; c++) {
		char path[256];
		if (!layout_find_arc(cands[c], path, sizeof path))
			continue;
		Layout *l = layout_load(path, NULL);
		if (!l)
			continue;
		const Lyt *y = layout_data(l);
		static const char *const w_life[] = { "life", "zanki", "player", "mario", NULL };
		static const char *const w_coin[] = { "coin", NULL };
		static const char *const w_score[] = { "score", NULL };
		static const char *const w_time[] = { "time", "timer", NULL };
		g_pane[R_LIVES] = find_text(y, w_life);
		g_pane[R_COINS] = find_text(y, w_coin);
		g_pane[R_SCORE] = find_text(y, w_score);
		g_pane[R_TIME] = find_text(y, w_time);
		int found = 0;
		for (int i = R_LIVES; i <= R_TIME; i++)
			found += g_pane[i] >= 0;
		if (found >= 3) {
			g_lay = l;
			g_use_layout = true;
		} else {
			layout_free(l);
		}
	}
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

static void set(Layout *l, int role, const char *s)
{
	if (g_pane[role] >= 0)
		lyt_set_text(layout_data(l), g_pane[role], s);
}

void hud_draw(const HudData *d)
{
	char b[32];
	if (g_use_layout) {
		snprintf(b, sizeof b, "%d", d->lives);
		set(g_lay, R_LIVES, b);
		snprintf(b, sizeof b, "%d", d->coins);
		set(g_lay, R_COINS, b);
		snprintf(b, sizeof b, "%07d", d->score);
		set(g_lay, R_SCORE, b);
		snprintf(b, sizeof b, "%d", d->time_left);
		set(g_lay, R_TIME, b);
		layout_pose(g_lay, 0, NULL, NULL);
		layout_draw_fill(g_lay, 200, 120, 400, 240);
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
