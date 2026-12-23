#include "staff.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "act3d.h"
#include "demo.h"
#include "gamefiles.h"
#include "screens.h"
#include "vault.h"

#define U 1.5f                     // pixels to one of the Wii's
#define SIZE 24                    // a brick
#define COLUMNS 28
#define SPEED (0.41185f * U)       // the program's own: the whole text takes three minutes
#define FIRST 16                   // steps before the text starts
#define LAST 180                   // and after it is through
#define CARD 240                   // "The End" stays that long
#define SPACE 255
#define USED_CELL 4
#define ACROSS 16
#define ID 10000                   // Mover.id of the first brick
#define BITS 24
#define POPS 6

typedef struct { u8 cell, coins, gone, used, bump; } Letter;

static struct {
	bool on;
	int lines, t, over;
	float left, bottom, up;        // up: how far the text has come
	u8 *column;
	Letter (*letter)[COLUMNS];
	C2D_SpriteSheet sheet;
	C2D_Image img;
	int coins, best, got;          // got: when the last one came, S.t
	struct { float x, y, vx, vy; int part, t; } bit[BITS];
	struct { float x, y; int t; } pop[POPS];
} S;

static u8 *whole(const char *path, size_t *size)
{
	FILE *f = data_fopen(path);
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	rewind(f);
	u8 *b = n > 0 ? malloc((size_t)n) : NULL;
	if (b && vault_read(f, b, (size_t)n) != (size_t)n) {
		free(b);
		b = NULL;
	}
	fclose(f);
	*size = b ? (size_t)n : 0;
	return b;
}

// What is in a brick: the text names a few, the rest is chance (0x80b62200).
static int coins_in(int kind)
{
	if (kind)
		return kind == 1 ? 10 : 0;
	int r = rand() % 101;
	return r <= 2 ? 10 : r <= 22 ? 1 : 0;
}

static bool read_text(const u8 *d, size_t n)
{
	if (n < 2)
		return false;
	S.lines = d[0] | d[1] << 8;
	S.column = calloc((size_t)S.lines, 1);
	S.letter = calloc((size_t)S.lines, sizeof *S.letter);
	if (!S.column || !S.letter)
		return false;
	size_t at = 2;
	for (int i = 0; i < S.lines; i++) {
		if (at + 2 > n || at + 2 + 2 * (size_t)d[at + 1] > n)
			return false;
		int count = d[at + 1];
		S.column[i] = d[at];
		at += 2;
		for (int k = 0; k < COLUMNS; k++)
			S.letter[i][k].gone = true;
		for (int k = 0; k < count; k++, at += 2) {
			int c = S.column[i] + k;
			if (c < COLUMNS && d[at] != SPACE)
				S.letter[i][c] = (Letter){ .cell = d[at], .coins = (u8)coins_in(d[at + 1]) };
		}
	}
	return S.lines > 0;
}

bool staff_open(float left, float bottom)
{
	int best = S.best;
	staff_close();
	S.best = best;
	size_t n;
	u8 *d = whole("romfs:/film/staff.bin", &n);
	bool ok = d && read_text(d, n);
	free(d);
	d = ok ? whole("romfs:/film/staff.t3x", &n) : NULL;
	if (d)
		S.sheet = C2D_SpriteSheetLoadFromMem(d, n);
	free(d);
	if (!S.sheet) {
		demo_log("credits: could not be read");
		staff_close();
		return false;
	}
	S.img = C2D_SpriteSheetGetImage(S.sheet, 0);
	C3D_TexSetFilter(S.img.tex, GPU_LINEAR, GPU_LINEAR);
	S.left = left + (STAFF_VIEW_W - COLUMNS * SIZE) / 2.0f;
	S.bottom = bottom;
	S.on = true;
	return true;
}

void staff_close(void)
{
	if (S.sheet)
		C2D_SpriteSheetFree(S.sheet);
	free(S.column);
	free(S.letter);
	int best = S.coins > S.best ? S.coins : S.best;
	memset(&S, 0, sizeof S);
	S.best = best;
}

bool staff_on(void) { return S.on; }

void staff_skip(int line) { S.up = (float)(line * SIZE); }

// Middle of a line's bricks: it starts just below the view.
static float line_y(int line) { return S.bottom + 8 * U + (float)(line * SIZE) - S.up; }

static int first_line(void)        // the uppermost one still to be seen
{
	int i = (int)ceilf((S.up - STAFF_VIEW_H - 16 * U) / SIZE);
	return i < 0 ? 0 : i;
}

static int last_line(void)
{
	int i = (int)(S.up / SIZE);
	return i < S.lines ? i : S.lines - 1;
}

bool staff_step(void)
{
	S.t++;
	if (S.t > FIRST)
		S.up += SPEED;
	for (int i = first_line(); i <= last_line(); i++)
		for (int k = 0; k < COLUMNS; k++)
			if (S.letter[i][k].bump)
				S.letter[i][k].bump--;
	for (int i = 0; i < BITS; i++)
		if (S.bit[i].t && S.bit[i].t++) {
			S.bit[i].vy += 0.1875f * U;
			S.bit[i].x += S.bit[i].vx;
			S.bit[i].y += S.bit[i].vy;
			if (S.bit[i].t > 90)
				S.bit[i].t = 0;
		}
	for (int i = 0; i < POPS; i++)
		if (S.pop[i].t && ++S.pop[i].t > 30)
			S.pop[i].t = 0;
	if (first_line() >= S.lines)
		S.over++;
	return S.over < LAST + CARD;
}

int staff_movers(const Player *p, Mover *mv, int n, int max)
{
	if (!S.on)
		return n;
	int c0 = (int)floorf((p->x - S.left) / SIZE) - 2;
	for (int i = first_line(); i <= last_line(); i++) {
		float y = line_y(i);
		if (y < p->y - p->height - 60 || y > p->y + 60)
			continue;
		for (int k = c0 < 0 ? 0 : c0; k <= c0 + 4 && k < COLUMNS && n < max; k++) {
			if (S.letter[i][k].gone)
				continue;
			float x = S.left + (float)(k * SIZE);
			mv[n++] = (Mover){ .solid = true, .x0 = x, .x1 = x + SIZE, .top = y - SIZE / 2, .bottom = y + SIZE / 2,
			                   .dy = S.t > FIRST ? -SPEED : 0, .id = ID + i * COLUMNS + k };
		}
	}
	return n;
}

int staff_hit(int id)
{
	id -= ID;
	if (!S.on || id < 0 || id >= S.lines * COLUMNS)
		return STAFF_NOTHING;
	Letter *l = &S.letter[id / COLUMNS][id % COLUMNS];
	if (l->gone || l->used)
		return STAFF_NOTHING;
	float x = S.left + (float)(id % COLUMNS * SIZE) + SIZE / 2, y = line_y(id / COLUMNS);
	if (l->coins) {
		l->bump = 8;
		l->used = --l->coins == 0;
		S.coins++;
		S.got = S.t;
		for (int i = 0; i < POPS; i++)
			if (!S.pop[i].t) {
				S.pop[i].x = x;
				S.pop[i].y = y;
				S.pop[i].t = 1;
				break;
			}
		return STAFF_COIN;
	}
	l->gone = true;
	for (int i = 0, k = 0; i < BITS && k < 4; i++)
		if (!S.bit[i].t) {
			S.bit[i].x = x + (k & 1 ? 6 : -6);
			S.bit[i].y = y + (k & 2 ? 6 : -6);
			S.bit[i].vx = (k & 1 ? 1.0f : -1.0f) * U;
			S.bit[i].vy = (k & 2 ? -2.5f : -4.0f) * U;
			S.bit[i].part = k++;
			S.bit[i].t = 1;
		}
	return STAFF_BROKE;
}

// part: -1 the whole cell, else one quarter of it
static void cell_at(int cell, float x, float y, int part, float turn)
{
	float w = 1.0f / ACROSS, u = (float)(cell % ACROSS) * w, v = 1.0f - (float)(cell / ACROSS) * w;
	Tex3DS_SubTexture sub = { SIZE, SIZE, u, v, u + w, v - w };
	if (part >= 0) {
		sub.width = sub.height = SIZE / 2;
		sub.left += part & 1 ? w / 2 : 0;
		sub.top -= part & 2 ? w / 2 : 0;
		sub.right = sub.left + w / 2;
		sub.bottom = sub.top - w / 2;
	}
	C2D_DrawParams p = { { x, y, sub.width, sub.height }, { sub.width / 2.0f, sub.height / 2.0f }, 0.0f, turn };
	C2D_DrawImage((C2D_Image){ S.img.tex, &sub }, &p, NULL);
}

void staff_draw(float cam_x, float cam_y)
{
	int f = S.t % 68, brick = f < 50 ? 0 : f < 56 ? 1 : f < 62 ? 2 : 3;      // a glint runs over them
	for (int i = 0; i < POPS; i++)
		if (S.pop[i].t) {
			float t = (float)S.pop[i].t, at[1][2] = { { S.pop[i].x - cam_x, S.pop[i].y - cam_y - 12 - t * 6.0f + t * t * 0.14f } };
			act3d_copies_yaw(t * 24.0f);
			act3d_copies("obj_coin", "obj_coin", NULL, (const float (*)[2])at, 1, 0, 0);
		}
	for (int i = first_line(); i <= last_line(); i++)
		for (int k = 0; k < COLUMNS; k++) {
			const Letter *l = &S.letter[i][k];
			if (l->gone)
				continue;
			float x = S.left + (float)(k * SIZE) + SIZE / 2 - cam_x, y = line_y(i) - cam_y;
			if (l->bump)
				y -= (float)(l->bump > 4 ? 8 - l->bump : l->bump) * 2.0f;
			cell_at(l->used ? USED_CELL : brick, x, y, -1, 0);
			if (!l->used)
				cell_at(l->cell, x, y, -1, 0);
		}
	for (int i = 0; i < BITS; i++)
		if (S.bit[i].t)
			cell_at(brick, S.bit[i].x - cam_x, S.bit[i].y - cam_y, S.bit[i].part, (float)S.bit[i].t * (S.bit[i].part & 1 ? 0.2f : -0.2f));
}

void staff_draw_hud(void)
{
	Layout *l = screen_layout("staffCredit");
	if (l) {
		char n[12];
		snprintf(n, sizeof n, "%d", S.coins);
		layout_set_text(l, "T_coin_00", n);
		snprintf(n, sizeof n, "%d", S.coins > S.best ? S.coins : S.best);
		layout_set_text(l, "T_coin_04", n);
		Pose p = { 0 };
		if (S.over)
			pose_once(&p, l, "winPlayer", "A00_1P", S.over);
		else if (S.got)
			pose_once(&p, l, "loopPlayerScore", "A00_1P", S.t - S.got);
		else
			pose_once(&p, l, "inPlayerScore", "A00_1P", S.t);
		bool record = S.over && S.coins > S.best;
		pose_once(&p, l, record ? "newHighScore" : "inHighScore", "B00_score", record ? S.over : S.t);
		pose_apply(&p, l);
		screen_draw(l);
	}
	int t = S.over - LAST;
	Layout *e = t >= 0 ? screen_layout("TheEnd") : NULL;
	if (e) {
		Pose p = { 0 };
		int out = CARD - pose_len(e, "outDraw");
		pose_once(&p, e, t < out ? "inDraw" : "outDraw", "A00_draw", t < out ? t : t - out);
		pose_apply(&p, e);
		screen_draw(e);
	}
}
