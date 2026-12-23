// See screens.h.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "screens.h"
#include "wmgraph.h"
#include "msgtext.h"
#include "gamefiles.h"

#define BLACK C2D_Color32(0, 0, 0, 255)
#define MAX_KEPT 20

static struct { const char *name; Layout *l; bool tried; } g_kept[MAX_KEPT];
static int g_nkept;

static void hide(Layout *l, const char *const *names)
{
	for (; *names; names++)
		layout_set_visible(l, *names, false);
}

static void text2(Layout *l, const char *a, const char *b, const char *s)   // a text and its shadow
{
	layout_set_text(l, a, s);
	layout_set_text(l, b, s);
}

static void number(Layout *l, const char *pane, int v)
{
	char b[16];
	snprintf(b, sizeof b, "%d", v);
	layout_set_text(l, pane, b);
}

// What the game sets up once after loading a layout.
static void prepare(const char *name, Layout *l)
{
	msg_load_disc();
	if (!strcmp(name, "preGame")) {
		static const char *const h[] = { "P_coin_00", "P_free_00", "N_otasukePlay_00", "W_info_00", "N_batt", "N_luiji_00",
		                                 "N_kinoB_01", "N_kinoY_00", "T_recommend_00", "P_coinStage_00", NULL };
		hide(l, h);
		layout_set_text(l, "T_world_00", msg_get(147));
		layout_set_text(l, "T_-_00", "-");
		text2(l, "T_x_00", "T_x_10", "x");
		layout_nudge(l, "N_zanki_00", 0, -56);     // to N_zankiPos_00, the place for one player
	} else if (!strcmp(name, "corseSelectUIGuide")) {
		static const char *const h[] = { "P_zankiBase2P_00", "W_zankiBase2P_00", "P_zankiBase3P_00", "W_zankiBase3P_00",
		                                 "P_zankiBase4P_00", "P_luigiFace_00", "P_BkinoFace_00", "P_YkinoFace_00",
		                                 "N_mapArrow_00", "N_guideViewC_00", "N_guideViewL_00", NULL };
		hide(l, h);
		layout_nudge(l, "N_proportionL_00", -SCREEN_SPREAD, 0);
		layout_nudge(l, "N_proportionR_00", SCREEN_SPREAD, 0);
		layout_set_text(l, "T_world_00", msg_get(147));
		layout_set_text(l, "T_worldNum_01", "-");
		layout_set_text(l, "T_x_01", "x");
		char b[96];
		snprintf(b, sizeof b, "L/R  %s", msg_get(196));
		layout_set_text(l, "T_guideViewR_00", b);
		snprintf(b, sizeof b, "START  %s", msg_get(197));
		layout_set_text(l, "T_guideViewL_01", b);
	} else if (!strcmp(name, "stockItemShadow")) {      // only the numbers of it
		static const char *const h[] = { "P_buttonBaseS_00", "P_buttonBaseS_01", "P_buttonBaseS_02", "P_buttonBaseS_03",
		                                 "P_buttonBaseS_04", "P_buttonBaseS_05", "P_buttonBaseS_06", NULL };
		hide(l, h);
	} else if (!strcmp(name, "stockItem")) {
		layout_set_text(l, "T_titleStock_00", msg_get(129));
		layout_nudge(l, "N_title", -SCREEN_SPREAD, 0);
		layout_nudge(l, "N_back_00", SCREEN_SPREAD, 0);
	} else if (!strcmp(name, "corseSelectMenu")) {
		layout_set_text(l, "T_back", msg_get(107));
		layout_nudge(l, "N_back", SCREEN_SPREAD, 0);
	} else if (!strcmp(name, "staffCredit")) {      // one player: his coins, and the most so far
		static const char *const h[] = { "N_luigi_00", "N_kinoY_00", "N_kinoB_00", NULL };
		hide(l, h);
		layout_set_text(l, "T_highScore_00", msg_get(465));
		layout_nudge(l, "N_proportionL_00", -SCREEN_SPREAD, 0);
		layout_nudge(l, "N_proportionR_00", SCREEN_SPREAD, 0);
	} else if (!strcmp(name, "TheEnd")) {
		layout_set_text(l, "T_TheEnd_00", msg_get(466));
	} else if (!strcmp(name, "yesnoWindow")) {
		static const char *const h[] = { "N_otehonText_00", "N_saveIcon_00", NULL };
		hide(l, h);
		text2(l, "T_yes_00", "T_yes_01", msg_get(38));
		text2(l, "T_no_00", "T_no_01", msg_get(39));
		text2(l, "T_center_00", "T_center_01", msg_get(40));
	} else if (!strcmp(name, "continue")) {
		static const char *const h[] = { "N_dateFile_02P", "N_dateFile_03P", "N_dateFile_04P", NULL };
		hide(l, h);
		layout_nudge(l, "N_dateFile_01P", 0, -126);   // to N_1P_Pos_00
		layout_set_text(l, "T_conTitle_00", msg_get(253));
		layout_set_text(l, "T_Time_00", "");
		layout_set_text(l, "T_playerZanki_00", "x");
	} else if (!strcmp(name, "worldCollectionCoin")) {
		layout_set_text(l, "T_titleCoin_00", msg_get(158));
		layout_set_text(l, "T_back_00", msg_get(107));
		layout_nudge(l, "N_titlePos_00", -SCREEN_SPREAD, 0);
		layout_nudge(l, "N_backPos_00", SCREEN_SPREAD, 0);
	} else if (!strcmp(name, "worldCollectionCoinDate")) {
		static const char *const h[] = { "W_fileter_00", "P_topFileter", "P_coinFileter_00", "P_coinFileter_01",
		                                 "P_coinFileter_02", NULL };
		hide(l, h);
		layout_set_text(l, "T_-_00", "-");
	} else if (!strcmp(name, "pointGet")) {
		static const char *const h[] = { "N_coin_00", "T_red2_00", NULL };
		hide(l, h);
	}
}

Layout *screen_layout(const char *name)
{
	for (int i = 0; i < g_nkept; i++)
		if (!strcmp(g_kept[i].name, name))
			return g_kept[i].l;
	if (g_nkept == MAX_KEPT)
		return NULL;
	char path[128];
	snprintf(path, sizeof path, GAME_FILES "/Layout/%s/%s.arc", name, name);
	Layout *l = layout_load(path, NULL);
	g_kept[g_nkept].name = name;
	g_kept[g_nkept++].l = l;
	if (l)
		prepare(name, l);
	return l;
}

void screen_draw(Layout *l) { layout_draw(l, 200, 120, 400, 240); }

void screens_init(void)
{
	static const char *const w[] = { "wipeCircle", "wipeMario", "wipeKuppa", "wipeDokan", "preGame", "pointGet" };
	for (unsigned i = 0; i < sizeof w / sizeof *w; i++)
		screen_layout(w[i]);
}

void screens_exit(void)
{
	for (int i = 0; i < g_nkept; i++)
		layout_free(g_kept[i].l);
	g_nkept = 0;
}

// ------------------------------------------------------------ poses

int pose_len(Layout *l, const char *anim)
{
	int a = l ? layout_anim(l, anim) : -1;
	return a >= 0 ? layout_anim_frames(l, a) : 0;
}

static void pose_add(Pose *p, Layout *l, const char *anim, const char *group, int t, bool loop)
{
	int a = layout_anim(l, anim), n = a >= 0 ? layout_anim_frames(l, a) : 0;
	int g = group ? layout_group(l, group) : -1;
	if (n <= 0 || p->n == (int)(sizeof p->a / sizeof *p->a) || (group && g < 0))
		return;
	if (t < 0)
		t = 0;
	p->a[p->n] = a;
	p->g[p->n] = g;
	p->f[p->n++] = (float)(loop ? t % n : t < n ? t : n - 1);
}

void pose_once(Pose *p, Layout *l, const char *anim, const char *group, int t) { pose_add(p, l, anim, group, t, false); }
void pose_loop(Pose *p, Layout *l, const char *anim, const char *group, int t) { pose_add(p, l, anim, group, t, true); }
void pose_apply(const Pose *p, Layout *l) { layout_pose_groups(l, p->n, p->a, p->f, p->g); }

// ------------------------------------------------------------ wipes

// The circle, Mario and Bowser wipes are a window whose frame is a mask with a hole
// in it: the window's own size says how large the hole is (16 units: shut).
static const struct { const char *arc, *pane, *tex; bool half; } HOLE[3] = {
	{ "wipeCircle", "W_circle_00", "im_wipeCircle_00.tpl", true },
	{ "wipeMario", "W_Mario_00", "im_wipeMario_01.tpl", false },
	{ "wipeKuppa", "W_kuppa_00", "im_wipeKuppa_03.tpl", true },
};

static const char *pipe_anim(Wipe w, bool cover)
{
	return cover ? (w == WIPE_DOWN ? "inBlackDown" : "inBlackUp") : (w == WIPE_DOWN ? "outBlackDown" : "outBlackUp");
}

int wipe_len(Wipe w, bool cover)
{
	int n = w >= WIPE_DOWN ? pose_len(screen_layout("wipeDokan"), pipe_anim(w, cover))
	                       : pose_len(screen_layout(HOLE[w].arc), cover ? "inWindow" : "outWindow");
	return n > 0 ? n : 20;
}

void wipe_draw(Wipe w, bool cover, int t)
{
	Layout *l = screen_layout(w >= WIPE_DOWN ? "wipeDokan" : HOLE[w].arc);
	int n = wipe_len(w, cover);
	if (cover && t >= n - 1) {
		C2D_DrawRectSolid(0, 0, 0, 400, 240, BLACK);
		return;
	}
	if (!l) {
		C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(0, 0, 0, 255 * (cover ? t : n - t) / n));
		return;
	}
	Pose p = { 0 };
	pose_once(&p, l, w >= WIPE_DOWN ? pipe_anim(w, cover) : cover ? "inWindow" : "outWindow", NULL, t);
	pose_apply(&p, l);
	if (w >= WIPE_DOWN) {
		screen_draw(l);
		return;
	}
	const LytPane *pane = &layout_data(l)->pane[layout_pane(l, HOLE[w].pane)];
	float size = (pane->w - 16.0f) * 512.0f * SCREEN_SCALE;     // the hole's size in pixels
	C2D_Image im;
	Tex3DS_SubTexture sub;
	if (size < 2.0f || !layout_image(l, HOLE[w].tex, &im, &sub)) {
		C2D_DrawRectSolid(0, 0, 0, 400, 240, BLACK);
		return;
	}
	float hh = size, hw = size * sub.width * (HOLE[w].half ? 2.0f : 1.0f) / sub.height;
	float x0 = 200 - hw / 2, y0 = 120 - hh / 2;
	C2D_ImageTint tint;
	C2D_PlainImageTint(&tint, BLACK, 1.0f);
	C2D_DrawParams dp = { { x0, y0, HOLE[w].half ? hw / 2 : hw, hh }, { 0, 0 }, 0, 0 };
	C2D_DrawImage(im, &dp, &tint);
	if (HOLE[w].half) {
		dp.pos.x = 200;
		dp.pos.w = -hw / 2;
		C2D_DrawImage(im, &dp, &tint);
	}
	// black all round
	if (y0 > 0) {
		C2D_DrawRectSolid(0, 0, 0, 400, y0 + 0.5f, BLACK);
		C2D_DrawRectSolid(0, y0 + hh - 0.5f, 0, 400, 240, BLACK);
	}
	if (x0 > 0) {
		C2D_DrawRectSolid(0, y0, 0, x0 + 0.5f, hh, BLACK);
		C2D_DrawRectSolid(x0 + hw - 0.5f, y0, 0, 400, hh, BLACK);
	}
}

// ------------------------------------------------------------ before a course

void course_parts(const char *c, int *world, char num[4], bool *picture)
{
	int n = atoi(c + 3);
	*world = atoi(c);
	*picture = n > 19;
	if (n <= 19)
		snprintf(num, 4, "%d", n);
	else      // places in the game's icon font
		snprintf(num, 4, "%c", n <= 21 ? '0' : n <= 23 ? '/' : n <= 25 ? '.' : n == 26 ? '9' : n == 27 ? '3' : n == 28 ? '8' :
		         n == 29 ? (*world == 4 || *world == 7 ? '8' : '3') : n <= 35 ? '>' : n == 36 ? '1' : n == 41 ? '7' : '2');
}

void pregame_draw(const char *course, int lives, int t)
{
	Layout *l = screen_layout("preGame");
	C2D_DrawRectSolid(0, 0, 0, 400, 240, BLACK);
	if (!l)
		return;
	int w;
	char num[4], bar[16];
	bool pic;
	course_parts(course, &w, num, &pic);
	for (int i = 1; i <= 9; i++) {
		snprintf(bar, sizeof bar, "P_W%d_00", i);
		layout_set_visible(l, bar, i == w);
	}
	number(l, "T_worldNum_00", w);
	layout_set_visible(l, "T_corseNum_00", !pic);
	layout_set_visible(l, "T_pictureFont_00", pic);
	layout_set_text(l, pic ? "T_pictureFont_00" : "T_corseNum_00", num);
	number(l, "T_remainder_00", lives);
	number(l, "T_remainder_10", lives);
	Pose p = { 0 };
	pose_once(&p, l, "slide_Title", "C01_title", t);
	pose_once(&p, l, "inTitle", "C00_title", t);
	pose_apply(&p, l);
	screen_draw(l);
}

// ------------------------------------------------------------ the map

void mapui_draw(const MapUi *m)
{
	Layout *l = screen_layout("corseSelectUIGuide");
	if (!l)
		return;
	char two[8];
	snprintf(two, sizeof two, "%02d", m->lives % 100);
	layout_set_text(l, "T_lifeNumber_00", two);
	number(l, "T_worldNum_00", m->world);
	bool pic = false;
	char num[4] = "";
	int w;
	if (m->course)
		course_parts(m->course, &w, num, &pic);
	layout_set_visible(l, "T_worldNum_01", m->course != NULL);
	layout_set_visible(l, "T_cSelect_00", m->course && !pic);
	layout_set_visible(l, "T_cSelect_pic", m->course && pic);
	layout_set_text(l, pic ? "T_cSelect_pic" : "T_cSelect_00", num);
	int n = m->course ? atoi(m->course + 3) : 0;
	layout_set_visible(l, "N_cC_02", n > 0 && (n <= 25 || (n >= 37 && n < 40)));
	static const char *const on[3] = { "P_cC_1_00", "P_cC_2_00", "P_cC_3_00" };
	for (int i = 0; i < 3; i++)
		layout_set_visible(l, on[i], (m->stars >> i) & 1);
	layout_set_visible(l, "P_flagSkull_00", m->flag);
	layout_set_visible(l, "N_left_00", !m->menu);   // the menu's own Back stands there
	Pose p = { 0 };
	pose_once(&p, l, "inInfo", NULL, m->t);
	pose_apply(&p, l);
	screen_draw(l);
}

// Buttons play their "on" animation when chosen, "off" when left.
static void buttons(Pose *p, Layout *l, const char *const *groups, int n, int sel, int dt, const char *on,
                    const char *off, const char *idle)
{
	int non = pose_len(l, on);
	for (int i = 0; i < n; i++) {
		if (i != sel)
			pose_once(p, l, off, groups[i], dt);
		else if (dt < non)
			pose_once(p, l, on, groups[i], dt);
		else
			pose_loop(p, l, idle, groups[i], dt - non);
	}
}

void settings_draw(const char *const rows[4], int sel, int t, int sel_t)
{
	Layout *l = screen_layout("corseSelectMenu");
	if (!l)
		return;
	static const char *const pane[4][2] = { { "T_corseSelect_01", "T_corseSelectS01" }, { "T_corseSelect_02", "T_corseSelectS02" },
	                                        { "T_corseSelect_03", "T_corseSelectS03" }, { "T_corseSelect_05", "T_corseSelectS04" } };
	static char last[4][48];
	for (int i = 0; i < 4; i++)
		if (strncmp(last[i], rows[i], sizeof last[i] - 1)) {
			text2(l, pane[i][0], pane[i][1], rows[i]);
			snprintf(last[i], sizeof last[i], "%s", rows[i]);
		}
	static const char *const g[4] = { "B01_Button", "B02_Button", "B03_Button", "B04_Button" };
	Pose p = { 0 };
	pose_once(&p, l, "inWindow", "A00_Window", t);
	buttons(&p, l, g, 4, sel, t - sel_t, "onButton", "offButon", "idleButton");
	pose_apply(&p, l);
	screen_draw(l);
}

void mapmenu_draw(int sel, int t, int sel_t, bool can_save)
{
	(void)can_save;
	C2D_DrawRectSolid(0, 0, 0, 400, 240, C2D_Color32(0, 0, 0, t < 10 ? t * 10 : 100));
	settings_draw((const char *const[4]){ msg_get(103), msg_get(104), msg_get(105), msg_get(106) }, sel, t, sel_t);
}

void ask_draw(int msg, bool yes_no, int sel, int t, int sel_t)
{
	ask_text_draw(msg_get(msg), yes_no, sel, t, sel_t);
}

void ask_text_draw(const char *text, bool yes_no, int sel, int t, int sel_t)
{
	Layout *l = screen_layout("yesnoWindow");
	if (!l)
		return;
	static char last[256];
	if (strncmp(last, text, sizeof last - 1)) {
		text2(l, "T_question_00", "T_questionS_00", text);
		snprintf(last, sizeof last, "%s", text);
	}
	layout_set_visible(l, "P_yesBase_00", yes_no);
	layout_set_visible(l, "P_noBase_00", yes_no);
	layout_set_visible(l, "P_centerBase_00", !yes_no);
	static const char *const two[2] = { "B01_noButton_00", "B00_yesButton_00" }, *const one[1] = { "B02_centerButton" };
	int nin = pose_len(l, "inWindow"), nb = pose_len(l, "inYesNoButton");
	Pose p = { 0 };
	pose_once(&p, l, "inBG", "C00_BG_00", t);
	if (t < nin)
		pose_once(&p, l, "inWindow", "A00_inWindow", t);
	else
		pose_loop(&p, l, "loopWindow", "A00_inWindow", t - nin);
	if (t < nin + nb) {
		for (int i = 0; i < (yes_no ? 2 : 1); i++)
			pose_once(&p, l, "inYesNoButton", yes_no ? two[i] : one[i], t - nin);
	} else {
		int since = sel_t > nin + nb ? sel_t : nin + nb;
		buttons(&p, l, yes_no ? two : one, yes_no ? 2 : 1, yes_no ? sel : 0, t - since, "onYesNoButton", "offYesNoButton",
		        "idleYesNoButton");
	}
	pose_apply(&p, l);
	screen_draw(l);
}

void continue_draw(int used, int lives_after, int t)
{
	Layout *l = screen_layout("continue");
	if (!l)
		return;
	const int COUNT = 50, REFILL = 80, OUT = CONTINUE_FRAMES - 21;
	number(l, "T_conTime_00", t < COUNT ? used - 1 : used);
	number(l, "T_playerZanki_04", t < REFILL ? 0 : lives_after);
	Pose p = { 0 };
	pose_once(&p, l, t < OUT ? "inBG" : "outBG", "D00_bg", t < OUT ? t : t - OUT);
	pose_once(&p, l, t < OUT ? "inWindow" : "outWindow", "A00_window", t < OUT ? t : t - OUT);
	if (t >= COUNT)
		pose_once(&p, l, "countContinue", "B00_contTime", t - COUNT);
	if (t >= REFILL) {
		pose_once(&p, l, "zankiRecover", "C00_zankiRecover", t - REFILL);
		pose_once(&p, l, "colorRecover", "E00_colorRecover", t - REFILL);
	}
	pose_apply(&p, l);
	screen_draw(l);
}

// ------------------------------------------------------------ the items

void stock_draw(const int *items, int sel, int t, int sel_t, int hit, bool works)
{
	static const char *const group[7] = { "B00_itemButton", "B01_itemButton", "B02_itemButton", "B06_itemButton",
	                                      "B04_itemButton", "B05_itemButton", "B03_itemButton" };
	static const char *const icon[7] = { "P_iconKinoko_00", "P_iconFlower_00", "P_iconPro_00", "P_iconIce_00",
	                                     "P_iconPen_00", "P_mameKinoko_00", "P_iconStar_00" };
	static const char *const rest[7][2] = { { "T_itemRest_07", "T_itemRest_00" }, { "T_itemRest_08", "T_itemRest_01" },
	                                        { "T_itemRest_09", "T_itemRest_02" }, { "T_itemRest_10", "T_itemRest_06" },
	                                        { "T_itemRest_11", "T_itemRest_04" }, { "T_itemRest_12", "T_itemRest_05" },
	                                        { "T_itemRest_13", "T_itemRest_03" } };
	Layout *l = screen_layout("stockItem"), *n = screen_layout("stockItemShadow");
	if (!l || !n)
		return;
	char b[64];
	for (int i = 0; i < 7; i++) {
		snprintf(b, sizeof b, "%d", items[i]);
		layout_set_text(n, rest[i][0], "x");
		layout_set_text(n, rest[i][1], b);
		layout_set_alpha(l, icon[i], items[i] ? 1.0f : 0.35f);
	}
	layout_set_text(l, "T_titleUse_01", works ? msg_with(143, "A") : "Not in this version yet");
	int in = pose_len(l, "inWindow");
	Pose p = { 0 };
	pose_once(&p, l, "inWindow", NULL, t);
	if (t >= in) {
		buttons(&p, l, group, 7, sel, t - (sel_t > in ? sel_t : in), "itemOnButton", "itemOffButton", "itemIdleButton");
		if (hit)
			pose_once(&p, l, "itemHitButton", group[sel], t - hit);
	}
	pose_apply(&p, l);
	screen_draw(l);
	if (t >= in) {
		layout_pose(n, 0, NULL, NULL);
		screen_draw(n);
	}
}

// ------------------------------------------------------------ star coins

void coins_draw(int world, const char (*courses)[8], int n, const u8 *progress, int t)
{
	Layout *l = screen_layout("worldCollectionCoin"), *base = screen_layout("worldCollectionCoinBase"),
	       *bar = screen_layout("worldCollectionCoinDate");
	if (!l || !base || !bar)
		return;
	char b[32];
	snprintf(b, sizeof b, "%s %d", msg_get(161), world);
	layout_set_text(l, "T_world_00", b);
	Pose p = { 0 };
	pose_once(&p, l, "inWindow", "A00_Window", t);
	pose_apply(&p, l);
	screen_draw(l);
	int nin = pose_len(l, "inWindow");
	if (t < nin)
		return;
	const float cy = 120 + 24 * SCREEN_SCALE;
	Pose q = { 0 };
	pose_loop(&q, base, "loop_check", NULL, t);
	pose_apply(&q, base);
	layout_draw(base, 200, cy, 400, 240);
	int k = 0;
	for (int i = 0; i < n && k < 10; i++) {
		int w, num = atoi(courses[i] + 3);
		if (atoi(courses[i]) != world || !wg_has_coins(num))
			continue;
		bool pic;
		course_parts(courses[i], &w, b, &pic);
		number(bar, "T_worldNum_00", w);
		layout_set_visible(bar, "T_pictureFont_00", pic);
		layout_set_visible(bar, "T_corseNum_00", !pic);
		layout_set_text(bar, pic ? "T_pictureFont_00" : "T_corseNum_00", b);
		static const char *const on[3] = { "P_coin_1_00", "P_coin_2_00", "P_coin_3_00" };
		for (int s = 0; s < 3; s++)
			layout_set_visible(bar, on[s], (progress[i] >> (s + 1)) & 1);
		layout_pose(bar, 0, NULL, NULL);
		layout_draw(bar, 200 + (k < 5 ? -128 : 128) * SCREEN_SCALE, cy - (96 - 48 * (k % 5)) * SCREEN_SCALE, 400, 240);
		k++;
	}
}

// ------------------------------------------------------------ points

#define MAX_POINTS 12
static struct { float x, y; int v, t; } g_pt[MAX_POINTS];

void points_clear(void) { memset(g_pt, 0, sizeof g_pt); }

void points_step(void)
{
	for (int i = 0; i < MAX_POINTS; i++)
		if (g_pt[i].t > 0)
			g_pt[i].t--;
}

void points_move(float dx, float dy)
{
	for (int i = 0; i < MAX_POINTS; i++) {
		g_pt[i].x += dx;
		g_pt[i].y += dy;
	}
}

void points_add(float x, float y, int v)
{
	int k = 0;
	for (int i = 1; i < MAX_POINTS; i++)      // a free one, or the oldest
		if (g_pt[i].t < g_pt[k].t)
			k = i;
	g_pt[k].x = x;
	g_pt[k].y = y;
	g_pt[k].v = v;
	g_pt[k].t = 50;
}

void points_draw(float cam_x, float cam_y)
{
	Layout *l = screen_layout("pointGet");
	if (!l)
		return;
	for (int i = 0; i < MAX_POINTS; i++) {
		if (g_pt[i].t <= 0)
			continue;
		int age = 50 - g_pt[i].t;
		int v = g_pt[i].v;
		const char *pane = v == 0 ? "T_1UP_00" : v < 1000 ? "T_100_00" : "T_1000_00";
		layout_set_visible(l, "T_1UP_00", v == 0);
		layout_set_visible(l, "T_100_00", v > 0 && v < 1000);
		layout_set_visible(l, "T_1000_00", v >= 1000);
		if (v)
			number(l, pane, v);
		else
			layout_set_text(l, pane, "1UP");
		layout_pose(l, 0, NULL, NULL);
		float up = age < 25 ? age * 1.1f : 27.5f;
		layout_draw(l, g_pt[i].x - cam_x, g_pt[i].y - cam_y - up, 400, 240);
	}
}
