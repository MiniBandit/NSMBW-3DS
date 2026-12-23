#include "filmfx.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "demo.h"
#include "gamefiles.h"
#include "r3d.h"
#include "vault.h"

#define ACROSS 8                  // pictures in a row of the sheet
#define PUFFS 700                 // at once, all effects together
#define RUNS 300

typedef struct {
	s16 x, y, z, rot;            // 1/16 units, 1/10000 radians
	u16 w, h;                    // half the size, 1/16 units
	u8 cell, flags;              // flags: 1 adds light, 2 and 4 mirrored
	u16 pad;
	u8 light[4], dark[4];
} Puff;
_Static_assert(sizeof(Puff) == 24, "as tools/mkfx.py writes it");

static struct {
	u8 *data;
	const u16 *effect;           // first picture, how many
	const u32 *start;            // each picture's first puff
	const Puff *puff;
	int effects, step;
	C2D_SpriteSheet sheet;
	C3D_Tex *tex;
	BrVert *v[2];                // the graphics chip still reads one while the other fills
	int side, n, runs;
	FilmPuffs run[RUNS];
} F;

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

static bool read_file(const char *path)
{
	size_t n;
	F.data = whole(path, &n);
	if (!F.data || n < 16 || memcmp(F.data, "NFX1", 4))
		return false;
	const u16 *h = (const u16 *)(void *)(F.data + 4);
	F.effects = h[0];
	F.step = h[1] ? h[1] : 1;
	F.effect = h + 2;
	if (F.effects < 1 || 8 + (size_t)F.effects * 4 > n)
		return false;
	size_t pictures = (size_t)F.effect[2 * (F.effects - 1)] + F.effect[2 * F.effects - 1] + 1;
	size_t at = 8 + (size_t)F.effects * 4;
	if (at + pictures * 4 > n)
		return false;
	F.start = (const u32 *)(void *)(F.data + at);
	at += pictures * 4;
	F.puff = (const Puff *)(void *)(F.data + at);
	return at + (size_t)F.start[pictures - 1] * sizeof(Puff) <= n;
}

bool filmfx_open(const char *name)
{
	filmfx_close();
	size_t n;
	char path[2][48];
	snprintf(path[0], sizeof path[0], "romfs:/film/%s.fx", name);
	snprintf(path[1], sizeof path[1], "romfs:/film/%s_fx.t3x", name);
	u8 *t = read_file(path[0]) ? whole(path[1], &n) : NULL;
	if (t)
		F.sheet = C2D_SpriteSheetLoadFromMem(t, n);
	free(t);
	if (F.sheet) {
		F.tex = C2D_SpriteSheetGetImage(F.sheet, 0).tex;
		C3D_TexSetFilter(F.tex, GPU_LINEAR, GPU_LINEAR);
		for (int i = 0; i < 2; i++)
			F.v[i] = linearAlloc(PUFFS * 6 * sizeof(BrVert));
	}
	if (!F.v[0] || !F.v[1]) {
		demo_log("%s effects: could not be read", name);
		filmfx_close();
		return false;
	}
	return true;
}

void filmfx_close(void)
{
	for (int i = 0; i < 2; i++)
		if (F.v[i])
			linearFree(F.v[i]);
	if (F.sheet)
		C2D_SpriteSheetFree(F.sheet);
	free(F.data);
	memset(&F, 0, sizeof F);
}

void filmfx_begin(void)
{
	F.side ^= 1;
	F.n = F.runs = 0;
}

int filmfx_count(void) { return F.tex ? F.effects : 0; }

void filmfx_add(int effect, float age, float x, float y, float z, float scale)
{
	if (!F.tex || effect < 0 || effect >= F.effects || age < 0.0f)
		return;
	int k = (int)age / F.step;
	if (k >= F.effect[2 * effect + 1])
		return;
	k += F.effect[2 * effect];
	scale /= 16.0f;
	for (u32 i = F.start[k]; i < F.start[k + 1] && F.n < PUFFS; i++) {
		const Puff *p = &F.puff[i];
		u32 dark;
		memcpy(&dark, p->dark, 4);
		bool add = p->flags & 1;
		FilmPuffs *r = F.runs ? &F.run[F.runs - 1] : NULL;
		if (!r || r->dark != dark || r->add != add) {
			if (F.runs == RUNS)
				return;
			r = &F.run[F.runs++];
			*r = (FilmPuffs){ F.n * 6, 0, dark, add };
		}
		r->count += 6;
		float c = cosf(p->rot * 1e-4f), s = sinf(p->rot * 1e-4f), w = p->w * scale, h = p->h * scale;
		// half a dot in from the edge, so that the neighbour on the sheet stays out
		float u0 = (p->cell % ACROSS + 0.008f) / ACROSS, u1 = (p->cell % ACROSS + 0.992f) / ACROSS;
		float down = (float)(ACROSS * F.tex->height / F.tex->width);
		float v0 = 1.0f - (p->cell / ACROSS + 0.008f) / down, v1 = 1.0f - (p->cell / ACROSS + 0.992f) / down;
		static const s8 q[6][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
		BrVert *v = &F.v[F.side][6 * F.n++];
		for (int j = 0; j < 6; j++) {
			float dx = q[j][0] * w, dy = q[j][1] * h;
			bool right = (q[j][0] > 0) != !!(p->flags & 2), top = (q[j][1] > 0) != !!(p->flags & 4);
			v[j] = (BrVert){ .x = x + p->x * scale + dx * c - dy * s, .y = y + p->y * scale + dx * s + dy * c,
			                 .z = z + p->z * scale, .u = right ? u1 : u0, .v = top ? v0 : v1, .n = { 0, 127, 0, 0 },
			                 .c = { p->light[0], p->light[1], p->light[2], p->light[3] } };
		}
	}
}

void filmfx_draw(void)
{
	if (!F.n)
		return;
	GSPGPU_FlushDataCache(F.v[F.side], (u32)F.n * 6 * sizeof(BrVert));
	r3d_film_puffs(F.tex, F.v[F.side], F.run, F.runs);
}
