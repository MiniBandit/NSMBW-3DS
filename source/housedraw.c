// See housedraw.h.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "housedraw.h"
#include "act3d.h"
#include "audio.h"
#include "bits.h"
#include "msgtext.h"
#include "screens.h"

#define U 1.5f
#define DEG 57.29578f

void house_preload(const House *h)
{
	if (h->kind)
		audio_need(SFX_FENCE_HIT, SFX_CHEST_ITEM);
}

void house_shout(const House *h)
{
	bool cannons = h->kind == HOUSE_CANNONS;
	for (int i = 0; i < h->nev; i++) {
		const HouseEvent *e = &h->ev[i];
		int s = -1, fx = -1;
		switch (e->what) {
		case HE_PANEL_HIT:   s = SFX_PANEL_HIT; break;
		case HE_FENCE_HIT:   s = SFX_FENCE_HIT; break;
		case HE_PANEL_OPEN:  s = SFX_PANEL_OPEN; fx = FX_PANEL_OPEN; break;
		case HE_PAIR:
			if (e->arg >= 0)
				s = SFX_PAIR, fx = FX_PAIR + e->arg;
			break;
		case HE_NO_PAIR:     s = SFX_NO_PAIR; break;
		case HE_BOWSER:
		case HE_JR:          s = SFX_PANEL_BAD; fx = FX_PANEL_BAD; break;
		case HE_PAIR_BOWSER: s = SFX_PAIR_BOWSER; fx = FX_PANEL_LOST; break;
		case HE_PAIR_JR:     s = SFX_PAIR_JR; fx = FX_PANEL_LOST; break;
		case HE_REVEAL:      s = SFX_ALL_OPEN; break;
		case HE_REVEALED:    s = SFX_ALL_OPENED; break;
		case HE_PERFECT:     s = SFX_PANEL_ALL; break;
		case HE_WINDOW:      s = SFX_GAME_WINDOW; break;
		case HE_CLICK:       s = SFX_GAME_CLICK; break;
		case HE_CLOSE:       s = SFX_GAME_CLOSE; break;
		case HE_BEGIN:       s = SFX_GAME_BEGIN; break;
		case HE_WIN:
			audio_play_music(MUSIC_HOUSE_WON, true);
			s = cannons ? SFX_CANNON_WIN : SFX_PANEL_WIN;
			break;
		case HE_LOSE:
			audio_play_music(MUSIC_HOUSE_LOST, true);
			s = cannons ? SFX_CANNON_LOSE : SFX_PANEL_LOSE;
			break;
		case HE_IN_CANNON:   s = SFX_CANNON_IN; break;
		case HE_SHOT:        audio_sfx(SFX_CANNON_VOICE); s = SFX_CANNON_SHOT; break;
		case HE_POP:         s = SFX_BALLOON_1 + (e->arg < 1 ? 0 : e->arg > 4 ? 3 : e->arg - 1); fx = FX_BALLOON; break;
		case HE_CHEST_OPEN:  s = SFX_CHEST_OPEN; fx = FX_CHEST; break;
		case HE_CHEST_ITEM:  s = SFX_CHEST_ITEM; break;
		}
		if (s >= 0)
			audio_sfx(s);
		if (fx >= 0)
			bits_fx((BitFx)fx, e->x, e->y);
	}
	if (cannons)
		audio_sfx_while(SFX_CANNON_AIM, h->in && fabsf(h->aim - h->angle) > 0.08f);
}

// ------------------------------------------------------------ the things

static void panel(const HousePanel *q, float cam_x, float cam_y)
{
	float a = q->turn ? 360.0f * (float)q->turn / PANEL_TURN : 0;
	bool shown = q->open || a >= 90.0f;           // the picture changes while it is edge on
	char name[32];
	snprintf(name, sizeof name, "MG_RotatePanel#%c,panel=%c", shown ? '1' + q->item : '0',
	         !shown ? '0' : q->matched ? '1' : q->item >= PANEL_BOWSER ? '2' : '0');
	const float at[1][2] = { { q->x - cam_x, q->y - cam_y } };
	act3d_copies_yaw(a);
	act3d_copies("MG_RotatePanel", name, NULL, at, 1, 0, 0);
}

static void cannon(const House *h, int i, float cam_x, float cam_y)
{
	const HouseCannon *c = &h->cannon[i];
	const float at[1][2] = { { c->x - cam_x, c->y - cam_y } };
	act3d_aim("MG_remo_cannon", "MG_remo_cannon", "cannon", -c->angle * DEG);
	act3d_copies("MG_remo_cannon", "MG_remo_cannon", c->shot ? "shoot" : NULL, at, 1, 0, c->shot);
	if (h->in != i + 1)
		return;
	const float joint[1][2] = { { c->x - cam_x, c->y - CANNON_JOINT * U - cam_y } };
	act3d_copies("MG_remo_cannon", "MG_remo_cannon_guide", NULL, joint, 1, c->angle, 0);
}

void house_draw_back(const House *h, float cam_x, float cam_y)
{
	if (h->kind == HOUSE_PANELS) {
		for (int i = 0; i < h->npanel; i++)
			panel(&h->panel[i], cam_x, cam_y);
	} else if (h->kind == HOUSE_CHEST) {
		act3d_actor("treasure_box", "treasure_box", "open", h->cx - cam_x, h->cy - cam_y, 1.0f, 0, 0, (float)h->chest_t, true);
	}
}

void house_draw_front(const House *h, float cam_x, float cam_y)
{
	if (h->kind == HOUSE_CANNONS) {
		for (int i = 0; i < h->nballoon; i++) {
			const HouseBalloon *a = &h->balloon[i];
			float x = a->r.x - cam_x, y = a->r.y - cam_y;
			if (a->popped || x < -60 || x > 1000 || y < -60 || y > 700)
				continue;
			const float at[1][2] = { { x, y } };
			act3d_copies("MG_balloon", "MG_balloon_center", NULL, at, 1, 0, 0);
			act3d_balloon(x, y, 0.8f + 0.1f * (float)a->ups, a->ups);
		}
		for (int i = 0; i < h->ncannon; i++)
			cannon(h, i, cam_x, cam_y);
	} else if (h->kind == HOUSE_CHEST && h->chest_t >= 5) {
		// up out of the chest at 4 units a frame, slower by 3/16 each
		float t = fminf((float)(h->chest_t - 5), 4.0f / 0.1875f);
		float up = 20.0f + 4.0f * t - 0.09375f * t * t;
		act3d_prop(A3_STAR, h->cx - cam_x, h->cy - up * U - cam_y, false, h->chest_t);
	}
}

void house_draw_toads(const Level *lv, float cam_x, float cam_y, int tick)
{
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *s = &lv->spr[i];
		float x = (float)s->x + 12 - cam_x, y = (float)s->y + 24 - cam_y;
		if (s->type == 432 && x > -60 && x < 460 && y > -20 && y < 320)
			act3d_toad(x, y, tick);
	}
}

// ------------------------------------------------------------ the windows

static void put2(Layout *l, const char *a, const char *b, const char *text)
{
	char s[256];
	snprintf(s, sizeof s, "%s", text);
	if (strlen(s) > 30 && !strchr(s, '\n')) {        // too long for the window: on two lines
		char *half = strchr(s + strlen(s) / 2, ' ');
		if (half)
			*half = '\n';
	}
	layout_set_text(l, a, s);
	layout_set_text(l, b, s);
}

// The part both games' windows have in common: the title that slides past, the window
// coming in, staying and going. Which of the two pages it shows is set by the caller.
static bool frame_pose(const House *h, Layout *l, Pose *p, const char *title)
{
	int n = pose_len(l, "inTitle"), out = pose_len(l, "outTitle"), win = pose_len(l, "inWindow");
	if (h->state == HS_START) {
		if (h->t < n)
			pose_once(p, l, "inTitle", title, h->t);
		else if (h->t < HOUSE_TITLE_T - out)
			pose_loop(p, l, "weitTitle", title, h->t - n);
		else
			pose_once(p, l, "outTitle", title, h->t - (HOUSE_TITLE_T - out));
		return true;
	}
	if (h->state == HS_RULES || h->state == HS_RESULT) {
		if (h->t < win)
			pose_once(p, l, "inWindow", "A00_Window", h->t);
		else
			pose_loop(p, l, "loopWindow", "A00_Window", h->t - win);
		return true;
	}
	if ((h->state == HS_PLAY && h->played < win) || (h->state == HS_LEAVE && h->t < win)) {
		pose_once(p, l, "outWindow", "A00_Window", h->state == HS_PLAY ? h->played : h->t);
		return true;
	}
	return false;
}

static void panel_ui(const House *h)
{
	static const struct { int own; const char *pane, *text, *group; } ITEM[OWN_COUNT] = {
		{ OWN_MUSHROOM, "N_Skino_00", "T_xNum_00", "C00_Skino_00" },
		{ OWN_FIRE, "N_fire_00", "T_xNum_01", "C01_fire_00" },
		{ OWN_PROPELLER, "N_pro_00", "T_xNum_02", "C02_pro_00" },
		{ OWN_PENGUIN, "N_pen_00", "T_xNum_03", "C03_pen_00" },
		{ OWN_MINI, "N_mame_00", "T_xNum_04", "C04_mame_00" },
		{ OWN_ICE, "N_ice_00", "T_xNum_05", "C05_ice_00" },
		{ OWN_STAR, "N_star_00", "T_xNum_06", "C06_star_00" },
	};
	static const float SPACE[8] = { 0, 0, 100, 90, 80, 75.5f, 68, 58 };
	Layout *l = screen_layout("miniGameWire");
	Pose p = { 0 };
	if (!l || !frame_pose(h, l, &p, "D00_title"))
		return;
	bool title = h->state == HS_START, result = h->state >= HS_RESULT;
	int kinds = 0, k = 0;
	for (int i = 0; i < OWN_COUNT; i++)
		kinds += h->got[i] > 0;
	layout_set_visible(l, "N_gameWire_00", true);
	layout_set_visible(l, "P_BG_00", !title);
	layout_set_visible(l, "W_gameWire_00", !title);
	layout_set_visible(l, "P_titleBase_00", title);
	layout_set_visible(l, "W_turnS_00", false);
	layout_set_visible(l, "N_result_01", false);
	layout_set_visible(l, "N_info_00", !title && !result);
	layout_set_visible(l, "N_result_00", !title && result);
	if (title) {
		layout_set_text(l, "T_title_00", msg_get(438));
	} else if (!result) {
		put2(l, "T_infoS_00", "T_info_00", msg_with(439, "Y"));
		layout_set_text(l, "T_info_02", msg_get(440));
		layout_set_text(l, "T_info_01", msg_get(435));
		pose_loop(&p, l, "loopDokiDoki", "B00_DokiDoki", h->t);
	} else {
		layout_set_text(l, "T_info_03", msg_get(kinds ? 436 : 430));
		put2(l, "T_infoS_01", "T_itemInfo_00", kinds ? msg_with(443, "Y") : msg_get(441));
	}
	for (int i = 0; i < OWN_COUNT; i++) {
		int n = h->got[ITEM[i].own];
		bool on = result && !title && n > 0;
		layout_set_visible(l, ITEM[i].pane, on);
		if (!on)
			continue;
		char b[16];
		snprintf(b, sizeof b, "x%d", n);
		layout_set_text(l, ITEM[i].text, b);
		layout_place(l, ITEM[i].pane, ((float)k - (float)(kinds - 1) / 2) * SPACE[kinds], 18);
		k++;
		int in = pose_len(l, "inItem"), t = h->state == HS_RESULT ? h->t - 16 - 6 * k : 1000;
		if (t < in)
			pose_once(&p, l, "inItem", ITEM[i].group, t);
		else
			pose_loop(&p, l, "loopGetNum", ITEM[i].group, t - in);
	}
	pose_apply(&p, l);
	screen_draw(l);
}

static void cannon_ui(const House *h)
{
	Layout *l = screen_layout("miniGameCannon");
	Pose p = { 0 };
	if (!l || !frame_pose(h, l, &p, "E00_title"))
		return;
	bool title = h->state == HS_START, result = h->state >= HS_RESULT;
	layout_set_visible(l, "P_BG_00", !title);
	layout_set_visible(l, "W_gameCannon_00", !title);
	layout_set_visible(l, "P_titleBase_00", title);
	layout_set_visible(l, "N_result_01", false);
	layout_set_visible(l, "N_info_00", !title && !result);
	layout_set_visible(l, "N_result_00", !title && result);
	layout_set_visible(l, "N_2P_00", false);
	layout_set_visible(l, "N_3P_00", false);
	layout_set_visible(l, "N_4P_00", false);
	// (this one is not a part of the window: it is there once that has come)
	int t = h->t - 16;
	bool num = h->state == HS_RESULT && t >= 0;
	layout_set_visible(l, "N_1P_00", num);
	if (title) {
		layout_set_text(l, "T_title_00", msg_get(432));
	} else if (!result) {
		put2(l, "T_infoS_00", "T_info_00", msg_get(427));
		layout_set_text(l, "T_info_01", msg_get(428));
		layout_set_text(l, "T_info_02", msg_with(429, "A"));
		pose_loop(&p, l, "loopYokoIncline", "B00_Yokomochi", h->t);
	} else {
		char b[8], text[256];
		snprintf(b, sizeof b, "%d", h->ups);
		snprintf(text, sizeof text, "%s", msg_with(431, b));
		layout_set_text(l, "T_info_03", msg_get(430));
		layout_set_text(l, "T_1Up_00", text);
		layout_place(l, "N_1P_00", 0, -17);
		int in = pose_len(l, "inPlayer");
		if (num && t < in)
			pose_once(&p, l, "inPlayer", "D00_1P_00", t);
		else if (num && h->ups)
			pose_loop(&p, l, "loop1UP", "D00_1P_00", t - in);
	}
	pose_apply(&p, l);
	screen_draw(l);
}

void house_draw_ui(const House *h)
{
	if (h->kind == HOUSE_PANELS)
		panel_ui(h);
	else if (h->kind == HOUSE_CANNONS)
		cannon_ui(h);
}
