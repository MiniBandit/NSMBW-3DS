// See lower.h.
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "lower.h"
#include "items.h"
#include "player.h"
#include "layout.h"
#include "msgtext.h"
#include "r3d.h"
#include "screens.h"
#include "stereo.h"

#define COL(r, g, b, a) C2D_Color32(r, g, b, a)
#define BAR_H 34
#define SCENE_H 152
#define SLOT_X 160
#define SLOT_Y 88
#define SLOT_R 34
#define BOX_X 8              // the strip the small map or the stock is in
#define BOX_Y 148
#define BOX_W 304
#define BOX_H 84
#define TEX_W 512
#define TEX_H 128

static C3D_Tex g_tex;            // the zone, a texel per tile (or per few)
static bool g_tex_ok, g_made;
static Tex3DS_SubTexture g_sub;
static const LvZone *g_zone;
static float g_mx, g_my, g_mw, g_mh;    // where the small map stands on the screen

// What is on the screen now.
typedef struct {
	int kind, world, lives, coins, stars, reserve, hx, hy, fx, fy, mx, my, got, items[7];
	char course[8];
	const LvZone *zone;
} Shown;
static Shown g_shown = { .kind = -1 };
static int g_age;

static const char *const STOCK[7] = { "im_kinoko_02.tpl", "im_fireFlower_02.tpl", "im_propeller_02.tpl", "im_iceFlower_02.tpl",
                                      "im_penguin_02.tpl", "im_mameKinoko_02.tpl", "im_star_02.tpl" };

static const char *item_picture(int kind)
{
	switch (kind) {
	case ITEM_MUSHROOM:  return STOCK[0];
	case ITEM_FIRE:      return STOCK[1];
	case ITEM_PROPELLER: return STOCK[2];
	case ITEM_ICE:       return STOCK[3];
	case ITEM_PENGUIN:   return STOCK[4];
	case ITEM_MINI:      return STOCK[5];
	default:             return NULL;
	}
}

// A picture of one of the game's layouts, its middle at (x, y).
static void icon(const char *layout, const char *tex, float x, float y, float size, float alpha)
{
	C2D_Image im;
	Tex3DS_SubTexture sub;
	Layout *l = tex ? screen_layout(layout) : NULL;
	if (!l || !layout_image(l, tex, &im, &sub))
		return;
	float s = size / (float)sub.width;
	C2D_ImageTint t;
	C2D_AlphaImageTint(&t, alpha);
	C2D_DrawImageAt(im, x - size / 2, y - s * (float)sub.height / 2, 0, &t, s, s);
}

static void words(const char *pane, const char *s, float x, float y, float size, int align)
{
	Layout *l = screen_layout("preGame");
	if (!l)
		return;
	for (int i = 0; i < 4; i++)
		layout_text(l, pane, s, x + (i & 1 ? 1.5f : -1.5f), y + (i & 2 ? 1.5f : -1.0f), size, COL(0, 0, 0, 200), align);
	layout_text(l, pane, s, x, y, size, COL(255, 255, 255, 255), align);
}

// citro2d's own circles come out square among the game's tinted pictures.
static void disc(float x, float y, float z, float r, u32 c)
{
	const int n = r > 20 ? 40 : 20;
	for (int i = 0; i < n; i++) {
		float a = (float)i * 6.2832f / (float)n, b = (float)(i + 1) * 6.2832f / (float)n;
		C2D_DrawTriangle(x, y, c, x + r * cosf(a), y + r * sinf(a), c, x + r * cosf(b), y + r * sinf(b), c, z);
	}
}

static void box(float x, float y, float w, float h, float r, u32 c)
{
	C2D_DrawRectSolid(x + r, y, 0, w - 2 * r, h, c);
	C2D_DrawRectSolid(x, y + r, 0, r, h - 2 * r, c);
	C2D_DrawRectSolid(x + w - r, y + r, 0, r, h - 2 * r, c);
	for (int i = 0; i < 4; i++)
		disc(i & 1 ? x + w - r : x + r, i & 2 ? y + h - r : y + r, 0, r, c);
}

// ------------------------------------------------------------ the small map

// Ground at a tile. What a false wall or the front layer covers counts as ground: the
// map doesn't give secrets away.
static bool ground(const Level *lv, int x, int y)
{
	if (x < 0 || y < 0 || x >= lv->w || y >= lv->h)
		return false;
	int i = y * lv->w + x, t = lv->coll_src[i] & 0x0F;
	return t == C_SOLID || t == C_SLOPE || t == C_ONEWAY || t == C_HARD || t == C_BRICK || t == C_QBLOCK || t == C_SPIKE ||
	       (lv->map_l0 && lv->map_l0[i] != LV_EMPTY);
}

static void make_map(const Level *lv, const LvZone *z)
{
	g_made = false;
	g_zone = z;
	if (!lv || !z || !lv->coll_src)
		return;
	if (!g_tex_ok) {
		if (!C3D_TexInit(&g_tex, TEX_W, TEX_H, GPU_A8))
			return;
		C3D_TexSetFilter(&g_tex, GPU_LINEAR, GPU_LINEAR);
		g_tex_ok = true;
	}
	int x0 = z->x / LV_TILE, y0 = z->y / LV_TILE;
	int w = (z->w + LV_TILE - 1) / LV_TILE, h = (z->h + LV_TILE - 1) / LV_TILE;
	if (w < 1 || h < 1)
		return;
	int step = 1;
	while (w / step > TEX_W - 2 || h / step > TEX_H - 2)
		step++;
	int tw = (w + step - 1) / step, th = (h + step - 1) / step;
	memset(g_tex.data, 0, g_tex.size);
	u8 *out = g_tex.data;
	for (int y = 0; y < th; y++)
		for (int x = 0; x < tw; x++) {
			bool on = false;
			for (int k = 0; k < step * step && !on; k++)
				on = ground(lv, x0 + x * step + k % step, y0 + y * step + k / step);
			if (!on)
				continue;
			int at = 0;                  // 8 x 8 blocks, in Z order inside
			for (int b = 0; b < 3; b++)
				at |= (x >> b & 1) << (2 * b) | (y >> b & 1) << (2 * b + 1);
			out[((y >> 3) * (TEX_W >> 3) + (x >> 3)) * 64 + at] = 255;
		}
	C3D_TexFlush(&g_tex);
	g_sub = (Tex3DS_SubTexture){ (u16)tw, (u16)th, 0.0f, 1.0f, (float)tw / TEX_W, 1.0f - (float)th / TEX_H };
	// as large as fits; long courses are stretched upwards, towers sideways
	const float room_w = BOX_W - 24, room_h = BOX_H - 20;
	float sx = room_w / (float)w, sy = room_h / (float)h;
	sx = fminf(sx, sy * 5);
	sy = fminf(sy, sx * 3);
	g_mw = sx * (float)w;
	g_mh = sy * (float)h;
	g_mx = BOX_X + (BOX_W - g_mw) / 2;
	g_my = BOX_Y + BOX_H - 6 - g_mh - (room_h - g_mh) / 2;
	g_made = true;
}

static void place(const LvZone *z, float x, float y, int *sx, int *sy)
{
	float u = (x - z->x) / z->w, v = (y - z->y) / z->h;
	*sx = (int)lroundf(g_mx + g_mw * fmaxf(0, fminf(1, u)));
	*sy = (int)lroundf(g_my + g_mh * fmaxf(0, fminf(1, v)));
}

void lower_new_area(void)
{
	g_zone = NULL;
	g_made = false;
	g_shown.kind = -1;
}

void lower_exit(void)
{
	if (g_tex_ok)
		C3D_TexDelete(&g_tex);
	g_tex_ok = false;
}

// ------------------------------------------------------------ the whole screen

bool lower_hit_reserve(int px, int py)
{
	int dx = px - SLOT_X, dy = py - SLOT_Y;
	return dx * dx + dy * dy < (SLOT_R + 12) * (SLOT_R + 12);
}

bool lower_hit_stock(int px, int py)
{
	return px >= BOX_X && px < BOX_X + BOX_W && py >= BOX_Y && py < BOX_Y + BOX_H;
}

static void header(const LowerView *v)
{
	Layout *l = screen_layout("preGame");
	char tex[32];
	int n = v->world >= 1 && v->world <= 9 ? v->world : 1;
	static const char *const BAR[9] = { "1_00", "2_01", "3_02", "4_01", "5_00", "6_00", "7_00", "8_01", "9_00" };
	snprintf(tex, sizeof tex, "im_worldBase_%s.tpl", BAR[n - 1]);
	C2D_Image im;
	Tex3DS_SubTexture sub;
	if (l && layout_image(l, tex, &im, &sub)) {   // the world's own picture, large
		const float k = 2.3f, y = SCENE_H - k * (float)sub.height;
		C2D_DrawImageAt(im, -8, y, 0, NULL, k, k);
		// it goes over into plain sky above
		static const u8 SKY[9][3] = { { 92, 172, 240 }, { 100, 146, 220 }, { 190, 200, 224 }, { 20, 112, 184 }, { 24, 92, 72 },
		                              { 120, 190, 222 }, { 56, 116, 220 }, { 168, 52, 12 }, { 170, 150, 224 } };
		const u8 *c = SKY[n - 1];
		u32 sky = COL(c[0], c[1], c[2], 255), none = COL(c[0], c[1], c[2], 0);
		C2D_DrawRectSolid(0, 0, 0, 320, y, sky);
		C2D_DrawRectangle(0, y, 0, 320, 44, sky, sky, none, none);
	}
	C2D_DrawRectangle(0, 0, 0, 320, BAR_H + 10, COL(0, 0, 0, 120), COL(0, 0, 0, 120), COL(0, 0, 0, 0), COL(0, 0, 0, 0));
	char b[64];
	if (v->kind == LOWER_MAP) {
		snprintf(b, sizeof b, "%s %d", msg_get(147), v->world);
		words("T_world_00", b, 160, BAR_H / 2, 21, 1);
		return;
	}
	int w;
	char num[4];
	bool pic;
	course_parts(v->course, &w, num, &pic);
	snprintf(b, sizeof b, "%s %d-", msg_get(147), w);
	words("T_world_00", b, 188, BAR_H / 2, 21, 2);
	words(pic ? "T_pictureFont_00" : "T_world_00", num, 191, BAR_H / 2, pic ? 25 : 21, 0);
}

// Bowser's flag as on the world map, or a red one once it is his.
static void flag(float x, float y, bool got)
{
	const u32 red = COL(248, 56, 40, 255);
	y = fmaxf(y, BOX_Y + 32);
	C2D_DrawRectSolid(x - 1, y - 26, 0, 2, 26, COL(255, 255, 255, 255));
	if (got)
		C2D_DrawTriangle(x + 1, y - 26, red, x + 16, y - 20, red, x + 1, y - 14, red, 0);
	else
		icon("corseSelectUIGuide", "im_middleFlagSkull_05.tpl", x + 10, y - 19, 18, 1);
}

static void draw(const LowerView *v, const Shown *s)
{
	static const u8 SHADE[9][3] = { { 36, 112, 60 }, { 150, 96, 30 }, { 48, 96, 160 }, { 20, 100, 140 }, { 24, 84, 56 },
	                                { 96, 84, 76 }, { 48, 104, 184 }, { 130, 36, 16 }, { 104, 60, 150 } };
	const u8 *c = SHADE[v->world >= 1 && v->world <= 9 ? v->world - 1 : 0];
	u32 hi = COL(c[0], c[1], c[2], 255), lo = COL(c[0] / 3, c[1] / 3, c[2] / 3, 255);
	char b[24];
	C2D_DrawRectangle(0, 0, 0, 320, 240, hi, hi, lo, lo);
	header(v);

	icon("preGame", "im_marioIcon_01.tpl", 28, 66, 34, 1);
	snprintf(b, sizeof b, "x %d", v->lives);
	words("T_remainder_00", b, 50, 67, 20, 0);
	icon("preGame", "im_coin_00.tpl", 28, 108, 30, 1);
	snprintf(b, sizeof b, "x %02d", v->coins);
	words("T_remainder_00", b, 50, 109, 20, 0);

	if (v->kind == LOWER_COURSE) {
		for (int i = 0; i < 3; i++) {
			bool got = v->stars >> i & 1;
			icon("gameScene", got ? "im_collectionCoin_01.tpl" : "im_collectionOff_00.tpl", (float)(224 + 35 * i), 87, 31, got ? 1 : 0.7f);
		}
	} else {
		icon("gameScene", "im_collectionCoin_01.tpl", 232, 87, 32, 1);
		snprintf(b, sizeof b, "x %d", v->stars);
		words("T_remainder_00", b, 254, 88, 20, 0);
	}

	// the item in reserve
	disc(SLOT_X, SLOT_Y, 0, SLOT_R + 3, COL(255, 255, 255, 255));
	disc(SLOT_X, SLOT_Y, 0, SLOT_R, v->reserve ? COL(40, 120, 216, 255) : COL(24, 40, 72, 255));
	if (v->reserve)
		icon("stockItem", item_picture(v->reserve - 1), SLOT_X, SLOT_Y, 52, 1);

	box(BOX_X - 2, BOX_Y - 2, BOX_W + 4, BOX_H + 4, 12, COL(255, 255, 255, 255));
	box(BOX_X, BOX_Y, BOX_W, BOX_H, 10, COL(16, 28, 56, 255));
	if (v->kind == LOWER_MAP) {
		for (int i = 0; i < 7 && v->items; i++) {
			float x = (float)(BOX_X + 24 + i * 43);
			icon("stockItem", STOCK[i], x, BOX_Y + 32, 38, v->items[i] ? 1 : 0.3f);
			snprintf(b, sizeof b, "%d", v->items[i]);
			words("T_remainder_00", b, x, BOX_Y + 66, 17, 1);
		}
		return;
	}
	if (!g_made)
		return;
	C2D_ImageTint t;
	C2D_PlainImageTint(&t, COL(120, 208, 96, 255), 1.0f);
	C2D_DrawImageAt((C2D_Image){ &g_tex, &g_sub }, g_mx, g_my, 0, &t, g_mw / (float)g_sub.width, g_mh / (float)g_sub.height);
	if (s->mx >= 0)
		flag((float)s->mx, (float)s->my, s->got & 1);
	if (s->fx >= 0)
		flag((float)s->fx, (float)s->fy, s->got & 2);
	icon("preGame", "im_marioIcon_01.tpl", (float)s->hx, fmaxf((float)s->hy - 10, BOX_Y + 12), 24, 1);
}

void lower_draw(C3D_RenderTarget *bot, const LowerView *v)
{
	Shown s;
	memset(&s, 0, sizeof s);
	s.kind = v->kind;
	s.fx = s.mx = -1;
	if (v->kind != LOWER_BLACK) {
		s.world = v->world, s.lives = v->lives, s.coins = v->coins, s.stars = v->stars, s.reserve = v->reserve;
		if (v->items)
			memcpy(s.items, v->items, sizeof s.items);
	}
	if (v->kind == LOWER_COURSE) {
		snprintf(s.course, sizeof s.course, "%s", v->course);
		if (v->zone && v->zone != g_zone)
			make_map(v->lv, v->zone);
		s.zone = g_zone;
		if (g_made) {
			place(g_zone, v->x, v->y, &s.hx, &s.hy);
			if (v->flag_x >= 0)
				place(g_zone, v->flag_x, v->flag_y, &s.fx, &s.fy);
			if (v->mid_x >= 0)
				place(g_zone, v->mid_x, v->mid_y, &s.mx, &s.my);
			s.got = v->mid_got | v->flag_got << 1;
		}
	}
	// his head takes a step every few frames; and now and then all is drawn again, in case
	// something else has been there
	g_age++;
	Shown same = s;
	same.hx = g_shown.hx, same.hy = g_shown.hy;
	if (!memcmp(&same, &g_shown, sizeof s) && g_age < (s.hx != g_shown.hx || s.hy != g_shown.hy ? 8 : 120))
		return;
	g_shown = s;
	g_age = 0;
	C2D_TargetClear(bot, COL(0, 0, 0, 255));
	C2D_SceneBegin(bot);         // a screen nothing is drawn on isn't sent
	r3d_state_2d();
	stereo_depth(0);
	if (v->kind != LOWER_BLACK)
		draw(v, &s);
}
