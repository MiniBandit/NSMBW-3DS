// See lower.h.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lower.h"
#include "items.h"
#include "layout.h"
#include "msgtext.h"
#include "r3d.h"
#include "screens.h"
#include "stereo.h"

#define COL(r, g, b, a) C2D_Color32(r, g, b, a)
#define ITEM_X 160           // the item in reserve, its middle
#define ITEM_Y 116
#define ITEM_SIZE 104
#define ROW_Y 210            // lives, star coins, coins
#define STOCK_Y 44           // on the world map: the stock, in two rows
#define STOCK_H 142
#define POP 12               // frames a new item takes to come up

// What is on the screen now.
typedef struct {
	int kind, world, lives, coins, stars, reserve, pop, items[7];
	char course[8];
} Shown;
static Shown g_shown = { .kind = -1 };
static int g_age, g_pop;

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

// The world's own picture from the card before a course, under plain sky.
static void scene(int world)
{
	static const char *const BAR[9] = { "1_00", "2_01", "3_02", "4_01", "5_00", "6_00", "7_00", "8_01", "9_00" };
	static const u8 SKY[9][3] = { { 92, 172, 240 }, { 100, 146, 220 }, { 190, 200, 224 }, { 20, 112, 184 }, { 24, 92, 72 },
	                              { 120, 190, 222 }, { 56, 116, 220 }, { 168, 52, 12 }, { 170, 150, 224 } };
	int n = world >= 1 && world <= 9 ? world - 1 : 0;
	char tex[32];
	C2D_Image im;
	Tex3DS_SubTexture sub;
	Layout *l = screen_layout("preGame");
	snprintf(tex, sizeof tex, "im_worldBase_%s.tpl", BAR[n]);
	const u8 *c = SKY[n];
	u32 sky = COL(c[0], c[1], c[2], 255), none = COL(c[0], c[1], c[2], 0), clear = COL(0, 0, 0, 0);
	C2D_DrawRectSolid(0, 0, 0, 320, 240, sky);
	if (l && layout_image(l, tex, &im, &sub)) {
		const float k = 3.2f, y = 240 - k * (float)sub.height;
		C2D_DrawImageAt(im, -8, y, 0, NULL, k, k);
		C2D_DrawRectangle(0, y, 0, 320, 56, sky, sky, none, none);
	}
	C2D_DrawRectangle(0, 0, 0, 320, 50, COL(0, 0, 0, 110), COL(0, 0, 0, 110), clear, clear);
	C2D_DrawRectangle(0, 170, 0, 320, 70, clear, clear, COL(0, 0, 0, 130), COL(0, 0, 0, 130));
}

static void title(const LowerView *v)
{
	const float y = 21, size = 25;
	char b[48], num[4];
	if (v->kind == LOWER_MAP) {
		snprintf(b, sizeof b, "%s %d", msg_get(147), v->world);
		words("T_world_00", b, 160, y, size, 1);
		return;
	}
	int w;
	bool pic;
	course_parts(v->course, &w, num, &pic);
	snprintf(b, sizeof b, "%s %d-", msg_get(147), w);
	words("T_world_00", b, 193, y, size, 2);
	words(pic ? "T_pictureFont_00" : "T_world_00", num, 196, y, pic ? 30 : size, 0);
}

static void counter(const char *tex, const char *fmt, int n, float x, float y, float size)
{
	char b[16];
	icon("preGame", tex, x, y, size, 1);
	snprintf(b, sizeof b, fmt, n);
	words("T_remainder_00", b, x + size * 0.62f, y + 1, size * 0.62f, 0);
}

static void coins3(const LowerView *v, float x, float y, float step, float size)
{
	for (int i = 0; i < 3; i++) {
		bool got = v->stars >> i & 1;
		if (!got)
			disc(x + step * (float)i, y, 0, size * 0.45f, COL(0, 0, 0, 90));
		icon("gameScene", got ? "im_collectionCoin_01.tpl" : "im_collectionOff_00.tpl", x + step * (float)i, y, size, 1);
	}
}

static void glow(float x, float y, float r, u8 a)
{
	const u32 in = COL(255, 255, 255, a), out = COL(255, 255, 255, 0);
	for (int i = 0; i < 48; i++) {
		float p = (float)i * 6.2832f / 48, q = (float)(i + 1) * 6.2832f / 48;
		C2D_DrawTriangle(x, y, in, x + r * cosf(p), y + r * sinf(p), out, x + r * cosf(q), y + r * sinf(q), out, 0);
	}
}

static void stock(const LowerView *v)
{
	char b[16];
	for (int i = 0; i < 7 && v->items; i++) {
		const bool low = i > 3;
		const float x = low ? 88 + 72 * (float)(i - 4) : 52 + 72 * (float)i, y = STOCK_Y + (low ? 104.0f : 34.0f);
		icon("stockItem", STOCK[i], x, y, 48, v->items[i] ? 1 : 0.3f);
		snprintf(b, sizeof b, "%d", v->items[i]);
		words("T_remainder_00", b, x + 23, y + 18, 19, 1);
	}
}

static void draw(const LowerView *v, const Shown *s)
{
	scene(v->world);
	title(v);
	if (v->kind == LOWER_MAP) {
		char b[16];
		stock(v);
		icon("gameScene", "im_collectionCoin_01.tpl", 138, ROW_Y, 36, 1);
		snprintf(b, sizeof b, "x %d", v->stars);
		words("T_remainder_00", b, 161, ROW_Y + 1, 23, 0);
	} else {
		if (v->reserve) {
			const float in = 1 + 0.3f * sinf(3.1416f * (float)s->pop / POP);
			glow(ITEM_X, ITEM_Y, 86, 210);
			icon("stockItem", item_picture(v->reserve - 1), ITEM_X, ITEM_Y, ITEM_SIZE * in, 1);
		}
		if (!v->house)
			coins3(v, 122, ROW_Y, 39, 36);
	}
	counter("im_marioIcon_01.tpl", "x %d", v->lives, 28, ROW_Y, 38);
	counter("im_coin_00.tpl", "x %02d", v->coins, 246, ROW_Y, 32);
}

// ------------------------------------------------------------ the whole screen

bool lower_hit_reserve(int px, int py)
{
	return abs(px - ITEM_X) < 68 && abs(py - ITEM_Y) < 66;
}

bool lower_hit_stock(int px, int py)
{
	return px > 16 && px < 304 && py >= STOCK_Y && py < STOCK_Y + STOCK_H;
}

void lower_draw(C3D_RenderTarget *bot, const LowerView *v)
{
	Shown s;
	memset(&s, 0, sizeof s);
	s.kind = v->kind;
	if (v->kind != LOWER_BLACK) {
		s.world = v->world, s.lives = v->lives, s.coins = v->coins, s.stars = v->stars;
		if (v->items)
			memcpy(s.items, v->items, sizeof s.items);
	}
	if (v->kind == LOWER_COURSE) {
		snprintf(s.course, sizeof s.course, "%s", v->course);
		s.reserve = v->reserve;
		if (s.reserve && g_shown.kind == LOWER_COURSE && s.reserve != g_shown.reserve)
			g_pop = POP;             // a new one: it comes up
		else if (g_pop > 0)
			g_pop--;
		s.pop = g_pop;
	}
	// now and then all is drawn again, in case something else has been there
	if (!memcmp(&s, &g_shown, sizeof s) && ++g_age < 120)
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
