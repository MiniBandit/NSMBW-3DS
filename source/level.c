// NSMBW-3DS - course area loader.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "level.h"
#include "player.h"
#include "gamefiles.h"
#include "spr.h"

typedef struct {
	char magic[4];
	u16 w, h, sheet_w, sheet_h, cols, ntiles, time, nheights;
	u32 bg;
	s16 used_block;
	LvAnim anim[4];
	u16 nspr, nent, nzone;
} __attribute__((packed)) LvHeader;

static void *read_file(const char *path, size_t *size)
{
	FILE *f = data_fopen(path);
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	void *buf = malloc(n > 0 ? n : 1);
	if (buf && vault_read(f, buf, (size_t)n) != (size_t)n) {
		free(buf);
		buf = NULL;
	}
	fclose(f);
	if (size)
		*size = (size_t)n;
	return buf;
}

// What follows the theme: event tiles and paths. Older files end before it.
static void read_tail(Level *lv, const u8 *q, const u8 *end)
{
	for (int i = 0; i < 5; i++)
		lv->event_cell[i] = LV_EMPTY;
	lv->chunk_cell[0] = lv->chunk_cell[1] = lv->chunk_cell[2] = LV_EMPTY;
	if (q + 2 > end)
		return;
	int n = q[0] | q[1] << 8;
	q += 2;
	if (q + n * 2 + 2 > end)
		return;
	for (int i = 0; i < n && i < 8; i++)
		*(i < 5 ? &lv->event_cell[i] : &lv->chunk_cell[i - 5]) = (u16)(q[i * 2] | q[i * 2 + 1] << 8);
	q += n * 2;
	n = q[0] | q[1] << 8;
	q += 2;
	int k = 0;
	for (; k < n && q + 6 <= end; k++) {
		LvPath p = { .id = (u16)(q[0] | q[1] << 8), .count = (u16)(q[2] | q[3] << 8),
		             .flags = (u16)(q[4] | q[5] << 8), .node = (const LvNode *)(q + 6) };
		q += 6 + p.count * sizeof(LvNode);
		if (q > end)
			return;
		if (p.count && lv->npath < (int)(sizeof lv->path / sizeof *lv->path))
			lv->path[lv->npath++] = p;
	}
	if (k == n && q + 4 + lv->nzone <= end && !memcmp(q, "VIEW", 4))
		lv->view = q + 4;
}

bool level_load(Level *lv, const char *name, const char **err)
{
	char path[64];
	memset(lv, 0, sizeof *lv);
	snprintf(lv->name, sizeof lv->name, "%s", name);

	size_t size;
	snprintf(path, sizeof path, "romfs:/lv/%s.lvl", name);
	u8 *b = read_file(path, &size);
	if (!b) { *err = "level file missing"; return false; }
	const LvHeader *hd = (const LvHeader *)b;
	if (size < sizeof *hd || memcmp(hd->magic, "NLV6", 4) != 0) {
		free(b);
		*err = "bad level file";
		return false;
	}
	lv->blob = b;
	lv->w = hd->w;
	lv->h = hd->h;
	lv->time_limit = hd->time ? hd->time : 300;
	lv->bg_color = hd->bg;
	lv->used_block_cell = hd->used_block;
	memcpy(lv->anim, hd->anim, sizeof lv->anim);
	lv->nheights = hd->nheights;
	lv->ntiles = hd->ntiles;

	size_t cells = (size_t)lv->w * lv->h;
	const u8 *p = b + sizeof *hd;
	lv->map_src = (const u16 *)p; p += cells * 2;
	lv->map_l0 = (const u16 *)p;  p += cells * 2;
	lv->map_l2 = (const u16 *)p;  p += cells * 2;
	lv->coll_src = (const u16 *)p; p += cells * 2;
	lv->heights = p;               p += (lv->nheights * LV_TILE + 1) & ~1;
	lv->spr = (const LvSprite *)p;   lv->nspr = hd->nspr;   p += hd->nspr * sizeof(LvSprite);
	lv->ent = (const LvEntrance *)p; lv->nent = hd->nent;   p += hd->nent * sizeof(LvEntrance);
	lv->zone = (const LvZone *)p;    lv->nzone = hd->nzone; p += hd->nzone * sizeof(LvZone);
	lv->bga = lv->bgb = 0xFFFF;
	lv->qblock_cell = lv->brick_cell = -1;
	if ((size_t)(p - b) + 4 <= size) {
		lv->bga = p[0] | (p[1] << 8);
		lv->bgb = p[2] | (p[3] << 8);
	}
	if ((size_t)(p - b) + 8 <= size) {
		int q = p[4] | (p[5] << 8), br = p[6] | (p[7] << 8);
		lv->qblock_cell = q == 0xFFFF ? -1 : q;
		lv->brick_cell = br == 0xFFFF ? -1 : br;
	}
	if ((size_t)(p - b) + 8 + (size_t)lv->nzone * sizeof(LvBg[2]) <= size)
	{
		lv->zone_bg = (const LvBg (*)[2])(p + 8);
		const u8 *q = p + 8 + (size_t)lv->nzone * sizeof(LvBg[2]);
		if ((size_t)(q - b) + 2 <= size) {
			int n = q[0] | q[1] << 8;
			if ((size_t)(q - b) + 2 + (size_t)n * sizeof(LvLoc) <= size) {
				lv->loc = (const LvLoc *)(q + 2);
				lv->nloc = n;
				q += 2 + (size_t)n * sizeof(LvLoc);
				if ((size_t)(q - b) + 2 <= size)
					lv->theme = q[0] | q[1] << 8;
				read_tail(lv, q + 2, b + size);
			}
		}
	}
	if ((size_t)(p - b) > size) {
		level_free(lv);
		*err = "truncated level file";
		return false;
	}

	lv->map = malloc(cells * 2);
	lv->coll = malloc(cells * 2);
	if (!lv->map || !lv->coll) {
		level_free(lv);
		*err = "out of memory";
		return false;
	}
	level_reset(lv);

	snprintf(path, sizeof path, "romfs:/lv/%s.t3x", name);
	lv->sheet = sheet_open(path);
	if (!lv->sheet) {
		level_free(lv);
		*err = "tile sheet missing";
		return false;
	}
	lv->img = C2D_SpriteSheetGetImage(lv->sheet, 0);
	C3D_TexSetFilter(lv->img.tex, GPU_NEAREST, GPU_NEAREST);
	if (lv->bga != 0xFFFF) {
		snprintf(path, sizeof path, "romfs:/lv/bgA_%04X.t3x", lv->bga);
		lv->bg_sheet = sheet_open(path);
		if (lv->bg_sheet) {
			lv->bg_img = C2D_SpriteSheetGetImage(lv->bg_sheet, 0);
			C3D_TexSetFilter(lv->bg_img.tex, GPU_LINEAR, GPU_LINEAR);
		}
	}
	float tw = (float)hd->sheet_w, th = (float)hd->sheet_h;
	lv->subs = malloc(sizeof(Tex3DS_SubTexture) * (lv->ntiles ? lv->ntiles : 1));
	if (!lv->subs) {
		level_free(lv);
		*err = "out of memory";
		return false;
	}
	for (int i = 0; i < lv->ntiles; i++) {
		int cx = i % hd->cols, cy = i / hd->cols;
		Tex3DS_SubTexture *s = &lv->subs[i];
		s->width = LV_TILE;
		s->height = LV_TILE;
		s->left = (cx * LV_TILE) / tw;
		s->right = (cx * LV_TILE + LV_TILE) / tw;
		s->top = 1.0f - (cy * LV_TILE) / th;
		s->bottom = 1.0f - (cy * LV_TILE + LV_TILE) / th;
	}
	return true;
}

void level_free(Level *lv)
{
	if (lv->sheet)
		C2D_SpriteSheetFree(lv->sheet);
	if (lv->bg_sheet)
		C2D_SpriteSheetFree(lv->bg_sheet);
	free(lv->subs);
	free(lv->map);
	free(lv->coll);
	free(lv->l2_cut);
	free(lv->blob);
	memset(lv, 0, sizeof *lv);
}

void level_cut(Level *lv, int c)
{
	size_t cells = (size_t)lv->w * lv->h;
	if (!lv->l2_cut && (lv->l2_cut = malloc(cells * 2))) {
		memcpy(lv->l2_cut, lv->map_l2, cells * 2);
		lv->map_l2 = lv->l2_cut;
	}
	lv->map[c] = LV_EMPTY;
	lv->coll[c] = 0;
	if (lv->l2_cut)
		lv->l2_cut[c] = LV_EMPTY;
}

void level_reset(Level *lv)
{
	size_t cells = (size_t)lv->w * lv->h;
	memcpy(lv->map, lv->map_src, cells * 2);
	memcpy(lv->coll, lv->coll_src, cells * 2);
	if (lv->l2_cut)
		memcpy(lv->l2_cut, lv->map_src + 2 * cells, cells * 2);
	for (size_t i = 0; i < cells; i++)
		if ((lv->coll[i] & 0x0F) == C_QBLOCK && lv->coll[i] >> 8 > 0 && lv->coll[i] >> 8 < 16) {
			lv->coll[i] = (u16)((lv->coll[i] & ~0x0F) | C_HIDDEN);
			lv->map[i] = LV_EMPTY;
		}
	const u16 *back = lv->map_src + 2 * cells;
	for (size_t i = 0; i < cells && !lv->l2_cut && lv->qblock_cell >= 0; i++)
		if (back[i] == lv->qblock_cell && (lv->l2_cut = malloc(cells * 2))) {
			memcpy(lv->l2_cut, back, cells * 2);
			lv->map_l2 = lv->l2_cut;
		}
	// ledges nobody sees: game data built before 0.3.6 drew them as ? blocks
	for (size_t i = 0; i < cells && lv->qblock_cell >= 0; i++) {
		int t = lv->coll[i] & 0x0F;
		if (lv->map[i] == lv->qblock_cell && t != C_QBLOCK && t != C_BRICK)
			lv->map[i] = LV_EMPTY;
		if (lv->l2_cut && lv->l2_cut[i] == lv->qblock_cell)
			lv->l2_cut[i] = LV_EMPTY;
	}
}

u16 level_anim_cell(const Level *lv, u16 c, u32 frame)
{
	for (int i = 0; i < 4; i++) {
		const LvAnim *a = &lv->anim[i];
		if (a->base == c && a->frames && a->speed)
			return a->first + (frame / a->speed) % a->frames;
	}
	return c;
}

const LvEntrance *level_entrance(const Level *lv, int id)
{
	for (int i = 0; i < lv->nent; i++)
		if (lv->ent[i].id == id)
			return &lv->ent[i];
	return NULL;
}

const LvLoc *level_loc(const Level *lv, int id)
{
	for (int i = 0; i < lv->nloc; i++)
		if (lv->loc[i].id == id)
			return &lv->loc[i];
	return NULL;
}

const LvPath *level_path(const Level *lv, int id)
{
	for (int i = 0; i < lv->npath; i++)
		if (lv->path[i].id == id)
			return &lv->path[i];
	return NULL;
}

const LvZone *level_zone_at(const Level *lv, float x, float y)
{
	for (int i = 0; i < lv->nzone; i++) {
		const LvZone *z = &lv->zone[i];
		if (x >= z->x && x < z->x + z->w && y >= z->y - 48 && y < z->y + z->h + 48)
			return z;
	}
	return NULL;
}

const LvZone *level_zone(const Level *lv, int id)
{
	for (int i = 0; i < lv->nzone; i++)
		if (lv->zone[i].id == id)
			return &lv->zone[i];
	return NULL;
}

int level_list(char names[][16], int max)
{
	FILE *f = data_fopen("romfs:/lv/index.txt");
	if (!f)
		return 0;
	int n = 0;
	char line[64];
	while (n < max && fgets(line, sizeof line, f)) {
		line[strcspn(line, "\r\n")] = 0;
		if (line[0])
			snprintf(names[n++], 16, "%s", line);
	}
	fclose(f);
	return n;
}

int level_view(const Level *lv, int zone)
{
	if (zone < 0 || zone >= lv->nzone)
		return 14 * LV_TILE;
	const LvZone *z = &lv->zone[zone];
	int h = lv->view ? lv->view[zone] * LV_TILE / 2 : 0;
	if (!h)                      // files of earlier versions: what most zones of its height have
		h = z->h < 16 * LV_TILE ? 14 * LV_TILE : 17 * LV_TILE;
	if (h > z->h + LV_TILE / 2)
		h = z->h;
	return h > z->w * 3 / 5 ? z->w * 3 / 5 : h;
}
