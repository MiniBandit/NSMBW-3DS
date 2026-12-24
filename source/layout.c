// Layout drawing with citro2d. Parsing lives in lytcore.c. See layout.h.
#include <3ds.h>
#include <citro2d.h>
#include <dirent.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "layout.h"
#include "u8arc.h"
#include "gxtex.h"
#include "gamefiles.h"

#define MAX_ANIMS 48
#define MAX_BAKED 8
#define MAX_FONTS 6
#define MAX_SHEETS 8

typedef struct {
	C3D_Tex tex;
	int w, h, tw, th;       // image size and (power of two) texture size
	bool ok;
	bool resampled;         // stretched to a power of two (repeat wrap)
} LTex;

typedef struct {
	LTex t;
	int src;                // layout texture index
	u8 black[3], white[3];
	u32 stamp;
} Baked;

typedef struct {
	char name[64];
	bool tried, ok;
	u8 *file;
	LytFont f;
	LTex sheet[MAX_SHEETS];
	LTex inv[MAX_SHEETS];        // light and dark swapped, for text whose outline has the colour
} FontRes;

struct Layout {
	U8Arc arc;
	Lyt *lyt;
	LTex tex[LYT_MAX_TEXS];
	bool want_repeat[LYT_MAX_TEXS];
	LytAnim *anim[MAX_ANIMS];
	char anim_name[MAX_ANIMS][48];
	int nanim;
	Baked baked[MAX_BAKED];
	u32 stamp;
	FontRes *font[LYT_MAX_FONTS];
};

static char g_err[96];
const char *layout_error(void) { return g_err; }

static FontRes g_fonts[MAX_FONTS];
static int g_nfonts;

// ------------------------------------------------------------ textures

static int pow2(int v)
{
	int p = 8;
	while (p < v && p < 1024)
		p <<= 1;
	return p;
}

// Upload RGBA8 pixels (w x h, may be resampled to a power of two first).
static bool upload(LTex *t, u32 *lin, int w, int h, bool stretch)
{
	while (w > 1024 || h > 1024) {   // box-halve oversized images
		int nw = (w + 1) / 2, nh = (h + 1) / 2;
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++)
				lin[y * nw + x] = lin[(y * 2) * w + x * 2];
		w = nw;
		h = nh;
	}
	int tw = pow2(w), th = pow2(h);
	u32 *src = lin;
	u32 *tmp = NULL;
	if (stretch && (tw != w || th != h)) {   // repeat wrap needs the image to fill its texture
		tmp = malloc((size_t)tw * th * 4);
		if (tmp) {
			for (int y = 0; y < th; y++)
				for (int x = 0; x < tw; x++)
					tmp[y * tw + x] = lin[(y * h / th) * w + (x * w / tw)];
			src = tmp;
			w = tw;
			h = th;
			t->resampled = true;
		}
	}
	int iw = w, ih = h;
	if (!tmp && (tw > w || th > h)) {        // the edge goes on for a pixel, or it would fade into nothing
		iw = tw > w ? w + 1 : w;
		ih = th > h ? h + 1 : h;
		tmp = malloc((size_t)iw * ih * 4);
		if (tmp) {
			for (int y = 0; y < ih; y++)
				for (int x = 0; x < iw; x++)
					tmp[y * iw + x] = lin[(y < h ? y : h - 1) * w + (x < w ? x : w - 1)];
			src = tmp;
		} else {
			iw = w, ih = h;
		}
	}
	if (!C3D_TexInit(&t->tex, tw, th, GPU_RGBA8)) {
		free(tmp);
		return false;
	}
	c3d_swizzle_rgba8(src, tmp && !t->resampled ? iw : w, tmp && !t->resampled ? ih : h, (u32 *)t->tex.data, tw, th);
	free(tmp);
	GSPGPU_FlushDataCache(t->tex.data, t->tex.size);
	C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
	t->w = w;
	t->h = h;
	t->tw = tw;
	t->th = th;
	t->ok = true;
	return true;
}

static void free_tex(LTex *t)
{
	if (t->ok)
		C3D_TexDelete(&t->tex);
	memset(t, 0, sizeof *t);
}

static u32 *decode_tpl(const Layout *l, const char *name, int *w, int *h)
{
	char path[96];
	snprintf(path, sizeof path, "arc/timg/%s", name);
	unsigned size;
	const u8 *d = u8_find(&l->arc, path, &size);
	if (!d)
		d = u8_find_name(&l->arc, name, &size);
	int fmt;
	const u8 *px;
	if (!d || !tpl_image(d, size, 0, &fmt, w, h, &px))
		return NULL;
	u32 *lin = malloc((size_t)*w * *h * 4);
	if (!lin)
		return NULL;
	if (!gx_decode(fmt, px, *w, *h, lin)) {
		free(lin);
		return NULL;
	}
	return lin;
}

static bool load_tex(Layout *l, int i)
{
	int w, h;
	u32 *lin = decode_tpl(l, l->lyt->tex_name[i], &w, &h);
	if (!lin)
		return false;
	if (!strncmp(l->lyt->tex_name[i], "im_wipe", 7)) {   // full-screen masks: half size is plenty here
		for (int y = 0; y < h / 2; y++)
			for (int x = 0; x < w / 2; x++)
				lin[y * (w / 2) + x] = lin[y * 2 * w + x * 2];
		w /= 2;
		h /= 2;
	}
	bool ok = upload(&l->tex[i], lin, w, h, l->want_repeat[i]);
	free(lin);
	return ok;
}

bool layout_swap_texture(Layout *l, const char *mat, const char *arc_path, const char *tpl)
{
	int i = l->lyt->ntex;
	U8Arc own = l->arc;
	if (i >= LYT_MAX_TEXS || !u8_open_file(&l->arc, arc_path)) {
		l->arc = own;
		return false;
	}
	snprintf(l->lyt->tex_name[i], sizeof l->lyt->tex_name[i], "%s", tpl);
	bool ok = load_tex(l, i);
	u8_close(&l->arc);
	l->arc = own;
	if (!ok)
		return false;
	l->lyt->ntex++;
	for (int m = 0; m < l->lyt->nmat; m++)
		if (!strncmp(l->lyt->mat[m].name, mat, strlen(mat)) && l->lyt->mat[m].ntexmap > 0)
			l->lyt->mat[m].tm[0].tex = l->lyt->base_mat[m].tm[0].tex = i;
	return true;
}

// ------------------------------------------------------------ files

static bool find_file(const char *dir, const char *name, int depth, char *out, size_t n)
{
	DIR *d = opendir(dir);
	if (!d)
		return false;
	struct dirent *e;
	bool found = false;
	while (!found && (e = readdir(d))) {
		if (e->d_name[0] == '.')
			continue;
		char path[256];
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		if (strcasecmp(e->d_name, name) == 0) {
			snprintf(out, n, "%s", path);
			found = true;
		} else if (depth > 0 && e->d_type == DT_DIR) {
			found = find_file(path, name, depth - 1, out, n);
		}
	}
	closedir(d);
	return found;
}

// On the card first, then inside the app.
static bool find_game_file(const char *name, char *out, size_t n)
{
	return find_file(GAME_FILES, name, 4, out, n) || find_file(GAME_FILES_INSIDE, name, 4, out, n) ||
	       find_file(GAME_FILES_COPIED, name, 4, out, n);
}

bool layout_find_arc(const char *name, char *out, size_t n)
{
	char file[96];
	snprintf(file, sizeof file, "%s.arc", name);
	return find_game_file(file, out, n);
}

static u8 *read_file(const char *path, unsigned *size)
{
	FILE *f = game_fopen(path);
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	u8 *b = n > 0 ? malloc((size_t)n) : NULL;
	if (!b || vault_read(f, b, (size_t)n) != (size_t)n) {
		free(b);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*size = (unsigned)n;
	return b;
}

// LZ77 types 0x10 and 0x11 (the game also stores some files raw).
static u8 *unlz(u8 *in, unsigned *size)
{
	if (*size < 8 || (in[0] != 0x10 && in[0] != 0x11))
		return in;
	unsigned out_n = in[1] | in[2] << 8 | in[3] << 16, p = 4;
	if (!out_n) {
		out_n = in[4] | in[5] << 8 | in[6] << 16 | (unsigned)in[7] << 24;
		p = 8;
	}
	if (out_n > (8u << 20))
		return in;
	u8 *out = malloc(out_n);
	if (!out)
		return in;
	unsigned o = 0;
	while (o < out_n && p < *size) {
		u8 flags = in[p++];
		for (int i = 0; i < 8 && o < out_n && p < *size; i++) {
			if (!(flags & (0x80 >> i))) {
				out[o++] = in[p++];
				continue;
			}
			unsigned len, pos;
			if (in[0] == 0x10) {
				if (p + 2 > *size) break;
				len = (in[p] >> 4) + 3;
				pos = (((in[p] & 15) << 8) | in[p + 1]) + 1;
				p += 2;
			} else {
				unsigned a = in[p];
				if (a >> 4 == 0) {
					if (p + 3 > *size) break;
					len = (((a & 15) << 4) | (in[p + 1] >> 4)) + 17;
					pos = (((in[p + 1] & 15) << 8) | in[p + 2]) + 1;
					p += 3;
				} else if (a >> 4 == 1) {
					if (p + 4 > *size) break;
					len = (((a & 15) << 12) | (in[p + 1] << 4) | (in[p + 2] >> 4)) + 273;
					pos = (((in[p + 2] & 15) << 8) | in[p + 3]) + 1;
					p += 4;
				} else {
					if (p + 2 > *size) break;
					len = (a >> 4) + 1;
					pos = (((a & 15) << 8) | in[p + 1]) + 1;
					p += 2;
				}
			}
			if (pos > o)
				goto done;
			for (unsigned k = 0; k < len && o < out_n; k++, o++)
				out[o] = out[o - pos];
		}
	}
done:
	free(in);
	*size = out_n;
	return out;
}

unsigned char *layout_unlz(unsigned char *in, unsigned *size) { return unlz(in, size); }

// ------------------------------------------------------------ fonts

// The sheet with light and dark swapped, made the first time a text needs it.
static LTex *inverted_sheet(FontRes *fr, int s)
{
	LTex *t = &fr->inv[s];
	if (t->ok)
		return t;
	const u8 *px = lytfont_sheet(&fr->f, s);
	u32 *lin = malloc((size_t)fr->f.sheet_w * fr->f.sheet_h * 4);
	if (lin && px && gx_decode(fr->f.sheet_fmt, px, fr->f.sheet_w, fr->f.sheet_h, lin)) {
		for (int i = 0; i < fr->f.sheet_w * fr->f.sheet_h; i++)
			lin[i] ^= 0xFFFFFF00u;       // alpha stays
		upload(t, lin, fr->f.sheet_w, fr->f.sheet_h, false);
	}
	free(lin);
	return t->ok ? t : &fr->sheet[s];
}

static FontRes *get_font(Layout *l, const char *name)
{
	for (int i = 0; i < g_nfonts; i++)
		if (strcmp(g_fonts[i].name, name) == 0)
			return g_fonts[i].ok ? &g_fonts[i] : NULL;
	if (g_nfonts >= MAX_FONTS)
		return NULL;
	FontRes *fr = &g_fonts[g_nfonts++];
	memset(fr, 0, sizeof *fr);
	snprintf(fr->name, sizeof fr->name, "%s", name);
	unsigned size = 0;
	u8 *data = NULL;
	char path[96];
	snprintf(path, sizeof path, "arc/font/%s", name);
	const u8 *inarc = u8_find(&l->arc, path, &size);
	if (inarc && (data = malloc(size)))
		memcpy(data, inarc, size);
	if (!data) {
		char found[256];
		if (find_game_file(name, found, sizeof found))
			data = read_file(found, &size);
	}
	if (!data)
		return NULL;
	data = unlz(data, &size);
	if (!lytfont_parse(&fr->f, data, size)) {
		free(data);
		return NULL;
	}
	fr->file = data;
	for (int s = 0; s < fr->f.nsheets && s < MAX_SHEETS; s++) {
		const u8 *px = lytfont_sheet(&fr->f, s);
		u32 *lin = malloc((size_t)fr->f.sheet_w * fr->f.sheet_h * 4);
		if (!lin || !px || !gx_decode(fr->f.sheet_fmt, px, fr->f.sheet_w, fr->f.sheet_h, lin) ||
		    !upload(&fr->sheet[s], lin, fr->f.sheet_w, fr->f.sheet_h, false)) {
			free(lin);
			continue;
		}
		free(lin);
	}
	fr->ok = true;
	return fr;
}

void layout_shutdown(void)
{
	for (int i = 0; i < g_nfonts; i++) {
		for (int s = 0; s < MAX_SHEETS; s++) {
			free_tex(&g_fonts[i].sheet[s]);
			free_tex(&g_fonts[i].inv[s]);
		}
		free(g_fonts[i].file);
	}
	memset(g_fonts, 0, sizeof g_fonts);
	g_nfonts = 0;
}

// ------------------------------------------------------------ loading

static void first_blyt(const char *path, const unsigned char *d, unsigned s, void *ud)
{
	(void)d; (void)s;
	char *out = ud;
	size_t n = strlen(path);
	if (!out[0] && n > 6 && strcmp(path + n - 6, ".brlyt") == 0)
		snprintf(out, 128, "%s", path);
}

Layout *layout_load(const char *arc_path, const char *blyt)
{
	g_err[0] = 0;
	Layout *l = calloc(1, sizeof *l);
	if (!l)
		return NULL;
	if (!u8_open_file(&l->arc, arc_path)) {
		snprintf(g_err, sizeof g_err, "can't open %s", arc_path);
		free(l);
		return NULL;
	}
	char path[128] = { 0 };
	if (blyt)
		snprintf(path, sizeof path, "arc/blyt/%s", blyt);
	else
		u8_each(&l->arc, "arc/blyt/", first_blyt, path);
	unsigned size;
	const u8 *f = path[0] ? u8_find(&l->arc, path, &size) : NULL;
	l->lyt = f ? calloc(1, sizeof *l->lyt) : NULL;
	if (!l->lyt || !lyt_parse(l->lyt, f, size)) {
		snprintf(g_err, sizeof g_err, "no layout in %s", arc_path);
		layout_free(l);
		return NULL;
	}
	// textures whose materials repeat or mirror need to fill a power-of-two texture
	for (int m = 0; m < l->lyt->nmat; m++)
		for (int k = 0; k < l->lyt->mat[m].ntexmap; k++) {
			const LytTexMap *tm = &l->lyt->mat[m].tm[k];
			if ((tm->wrap_s || tm->wrap_t) && tm->tex < LYT_MAX_TEXS)
				l->want_repeat[tm->tex] = true;
		}
	for (int i = 0; i < l->lyt->ntex; i++)
		load_tex(l, i);
	for (int i = 0; i < l->lyt->nfont && i < LYT_MAX_FONTS; i++)
		l->font[i] = get_font(l, l->lyt->font_name[i]);
	return l;
}

void layout_free(Layout *l)
{
	if (!l)
		return;
	for (int i = 0; i < LYT_MAX_TEXS; i++)
		free_tex(&l->tex[i]);
	for (int i = 0; i < MAX_BAKED; i++)
		free_tex(&l->baked[i].t);
	for (int i = 0; i < l->nanim; i++) {
		if (l->anim[i]) {
			lytanim_free(l->anim[i]);
			free(l->anim[i]);
		}
	}
	u8_close(&l->arc);
	free(l->lyt);
	free(l);
}

Lyt *layout_data(Layout *l) { return l->lyt; }

// ------------------------------------------------------------ panes

int layout_pane(Layout *l, const char *name) { return lyt_find_pane(l->lyt, name); }

bool layout_image(Layout *l, const char *tex, C2D_Image *out, Tex3DS_SubTexture *sub)
{
	int i = lyt_find_tex(l->lyt, tex);
	if (i < 0 || !l->tex[i].ok)
		return false;
	LTex *t = &l->tex[i];
	*sub = (Tex3DS_SubTexture){ (u16)t->w, (u16)t->h, 0.0f, 1.0f, (float)t->w / t->tw, 1.0f - (float)t->h / t->th };
	*out = (C2D_Image){ &t->tex, sub };
	return true;
}

bool layout_set_visible(Layout *l, const char *name, bool v)
{
	int i = lyt_find_pane(l->lyt, name);
	if (i < 0)
		return false;
	l->lyt->pane[i].visible = l->lyt->base_pane[i].visible = v;
	return true;
}

bool layout_set_text(Layout *l, const char *name, const char *text)
{
	int i = lyt_find_pane(l->lyt, name);
	if (i < 0)
		return false;
	lyt_set_text(l->lyt, i, text);
	memcpy(l->lyt->base_pane[i].text, l->lyt->pane[i].text, sizeof l->lyt->pane[i].text);
	l->lyt->base_pane[i].text_len = l->lyt->pane[i].text_len;
	return true;
}

bool layout_set_alpha(Layout *l, const char *name, float a)
{
	int i = lyt_find_pane(l->lyt, name);
	if (i < 0)
		return false;
	l->lyt->pane[i].alpha = l->lyt->base_pane[i].alpha = a;
	return true;
}

bool layout_nudge(Layout *l, const char *name, float dx, float dy)
{
	int i = lyt_find_pane(l->lyt, name);
	if (i < 0)
		return false;
	l->lyt->base_pane[i].tx += dx;
	l->lyt->base_pane[i].ty += dy;
	l->lyt->pane[i].tx += dx;
	l->lyt->pane[i].ty += dy;
	return true;
}

bool layout_place(Layout *l, const char *name, float x, float y)
{
	int i = lyt_find_pane(l->lyt, name);
	if (i < 0)
		return false;
	l->lyt->base_pane[i].tx = l->lyt->pane[i].tx = x;
	l->lyt->base_pane[i].ty = l->lyt->pane[i].ty = y;
	return true;
}

// ------------------------------------------------------------ animations

typedef struct { Layout *l; const char *part; int found; } AnimSearch;

static void find_anim(const char *path, const unsigned char *d, unsigned size, void *ud)
{
	AnimSearch *s = ud;
	(void)d; (void)size;
	if (s->found >= 0 || !strstr(path, s->part))
		return;
	Layout *l = s->l;
	if (l->nanim >= MAX_ANIMS)
		return;
	LytAnim *a = calloc(1, sizeof *a);
	if (!a)
		return;
	if (!lytanim_parse(a, d, size)) {
		free(a);
		return;
	}
	lytanim_bind(a, l->lyt);
	const char *base = strrchr(path, '/');
	snprintf(l->anim_name[l->nanim], sizeof l->anim_name[0], "%s", base ? base + 1 : path);
	l->anim[l->nanim] = a;
	s->found = l->nanim++;
}

int layout_anim(Layout *l, const char *part)
{
	for (int i = 0; i < l->nanim; i++)
		if (strstr(l->anim_name[i], part))
			return i;
	AnimSearch s = { l, part, -1 };
	u8_each(&l->arc, "arc/anim/", find_anim, &s);
	return s.found;
}

int layout_anim_frames(Layout *l, int a)
{
	return a >= 0 && a < l->nanim ? l->anim[a]->frames : 0;
}

const char *layout_anim_name(Layout *l, int a)
{
	return a >= 0 && a < l->nanim ? l->anim_name[a] : "";
}

void layout_pose(Layout *l, int n, const int *anims, const float *frames)
{
	lyt_reset(l->lyt);
	for (int i = 0; i < n; i++)
		if (anims[i] >= 0 && anims[i] < l->nanim)
			lytanim_apply(l->anim[anims[i]], l->lyt, frames[i]);
}

int layout_group(Layout *l, const char *name) { return lyt_find_group(l->lyt, name); }

void layout_pose_groups(Layout *l, int n, const int *anims, const float *frames, const int *groups)
{
	lyt_reset(l->lyt);
	for (int i = 0; i < n; i++)
		if (anims[i] >= 0 && anims[i] < l->nanim)
			lytanim_apply_group(l->anim[anims[i]], l->lyt, frames[i], groups[i]);
}

void layout_pose1(Layout *l, int anim, float frame)
{
	layout_pose(l, 1, &anim, &frame);
}

// ------------------------------------------------------------ drawing

static inline u8 b8(float v)
{
	return (u8)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
}

static inline float clamp255(float v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// A texture with the material's black colour baked in: black + (white - black) * texel.
static LTex *baked_tex(Layout *l, int tex, const LytMat *m)
{
	u8 bl[3], wh[3];
	for (int c = 0; c < 3; c++) {
		bl[c] = b8(m->black[c]) & 0xF8;
		wh[c] = b8(m->white[c]) & 0xF8;
	}
	Baked *oldest = &l->baked[0];
	for (int i = 0; i < MAX_BAKED; i++) {
		Baked *b = &l->baked[i];
		if (b->t.ok && b->src == tex && !memcmp(b->black, bl, 3) && !memcmp(b->white, wh, 3)) {
			b->stamp = ++l->stamp;
			return &b->t;
		}
		if (!b->t.ok || b->stamp < oldest->stamp)
			oldest = b;
	}
	int w, h;
	u32 *lin = decode_tpl(l, l->lyt->tex_name[tex], &w, &h);
	if (!lin)
		return NULL;
	for (int i = 0; i < w * h; i++) {
		u32 p = lin[i];
		unsigned ch[3] = { p >> 24, (p >> 16) & 255, (p >> 8) & 255 };
		for (int c = 0; c < 3; c++)
			ch[c] = (unsigned)(bl[c] + ((int)wh[c] - (int)bl[c]) * (int)ch[c] / 255) & 255;
		lin[i] = ch[0] << 24 | ch[1] << 16 | ch[2] << 8 | (p & 255);
	}
	free_tex(&oldest->t);
	bool ok = upload(&oldest->t, lin, w, h, l->want_repeat[tex]);
	free(lin);
	if (!ok)
		return NULL;
	oldest->src = tex;
	memcpy(oldest->black, bl, 3);
	memcpy(oldest->white, wh, 3);
	oldest->stamp = ++l->stamp;
	return &oldest->t;
}

static bool needs_bake(const LytMat *m)
{
	return m->black[0] > 4 || m->black[1] > 4 || m->black[2] > 4;
}

typedef struct {
	float alpha;          // pane world alpha
	float flip_u, flip_v; // frame flips
} DrawCtx;

static GPU_TEXTURE_WRAP_PARAM wrap_mode(int w)
{
	return w == 1 ? GPU_REPEAT : w == 2 ? GPU_MIRRORED_REPEAT : GPU_CLAMP_TO_EDGE;
}

// Material colour for a corner: white register * vertex colour * alpha.
static u32 corner_color(const LytMat *m, const float *vc, float alpha)
{
	float r = m->white[0] * vc[0] / 255.0f, g = m->white[1] * vc[1] / 255.0f,
	      b = m->white[2] * vc[2] / 255.0f;
	float a = (m->white[3] / 255.0f) * (vc[3] / 255.0f) * alpha * 255.0f;
	return C2D_Color32(b8(clamp255(r)), b8(clamp255(g)), b8(clamp255(b)), b8(clamp255(a)));
}

static void set_blend(const LytMat *m, bool on)
{
	if (!m->has_blend || m->blend_dst != 1)   // only additive blending is special
		return;
	C2D_Flush();
	if (on)
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE,
		               GPU_SRC_ALPHA, GPU_ONE);
	else
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
		               GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

// Draw a rectangle (x, y, w, h in pane units, y down) textured from the
// material's first texture over image-space uv corners TL TR BL BR.
static void draw_rect(Layout *l, const LytMat *m, float x, float y, float w, float h,
                      const float uv[4][2], const float (*vcol)[4], float alpha)
{
	if (w <= 0 || h <= 0)
		return;
	u32 col[4];
	for (int k = 0; k < 4; k++)
		col[k] = corner_color(m, vcol[k], alpha);
	LTex *t = NULL;
	int ti = m->ntexmap > 0 ? m->tm[0].tex : -1;
	if (ti >= 0 && ti < l->lyt->ntex) {
		t = &l->tex[ti];
		if (!t->ok)
			t = NULL;
		else if (needs_bake(m)) {
			LTex *b = baked_tex(l, ti, m);
			if (b)
				t = b;
		}
	}
	set_blend(m, true);
	if (!t) {
		C2D_DrawRectangle(x, y, 0, w, h, col[0], col[1], col[2], col[3]);
	} else {
		// texture SRT (translate and scale; rotation of the texture is rare)
		const LytSRT *s = m->nsrt > 0 ? &m->srt[0] : NULL;
		float u[4], v[4];
		for (int k = 0; k < 4; k++) {
			u[k] = uv[k][0];
			v[k] = uv[k][1];
			if (s) {
				float du = u[k] - 0.5f, dv = v[k] - 0.5f;
				float c = 1.0f, sn = 0.0f;
				if (s->rot != 0.0f) {
					c = cosf(s->rot * (float)M_PI / 180.0f);
					sn = sinf(s->rot * (float)M_PI / 180.0f);
				}
				u[k] = s->sx * c * du - s->sy * sn * dv + s->tx + 0.5f;
				v[k] = s->sx * sn * du + s->sy * c * dv + s->ty + 0.5f;
			}
		}
		Tex3DS_SubTexture sub;
		sub.width = (u16)t->w;
		sub.height = (u16)t->h;
		float fw = (float)t->w / t->tw, fh = (float)t->h / t->th;
		// image space (0 top .. 1 bottom) -> texture space; use TL and BR as the
		// rectangle, flips come from their order
		sub.left = u[0] * fw;
		sub.right = u[3] * fw;
		bool over = v[0] > v[3];       // upside down: citro2d takes that from the height's sign
		sub.top = 1.0f - v[over ? 3 : 0] * fh;
		sub.bottom = 1.0f - v[over ? 0 : 3] * fh;
		C3D_TexSetWrap(&t->tex, wrap_mode(m->tm[0].wrap_s), wrap_mode(m->tm[0].wrap_t));
		C2D_Image img = { &t->tex, &sub };
		C2D_ImageTint tint;
		tint.corners[0].color = col[0]; tint.corners[0].blend = 1.0f;
		tint.corners[1].color = col[1]; tint.corners[1].blend = 1.0f;
		tint.corners[2].color = col[2]; tint.corners[2].blend = 1.0f;
		tint.corners[3].color = col[3]; tint.corners[3].blend = 1.0f;
		C2D_DrawParams dp = { { x, y, w, over ? -h : h }, { 0, 0 }, 0.0f, 0.0f };
		C2D_DrawImage(img, &dp, &tint);
	}
	set_blend(m, false);
}

static void draw_picture(Layout *l, const LytPane *p, float alpha)
{
	if (p->mat < 0 || p->mat >= l->lyt->nmat)
		return;
	float ox = (p->origin % 3) * 0.5f * p->w, oy = (p->origin / 3) * 0.5f * p->h;
	draw_rect(l, &l->lyt->mat[p->mat], -ox, -oy, p->w, p->h, p->tc, (const float (*)[4])p->vcol, alpha);
}

// Texture size of a frame material (for window geometry).
static bool frame_tex_size(Layout *l, int mat, float *w, float *h)
{
	if (mat < 0 || mat >= l->lyt->nmat || l->lyt->mat[mat].ntexmap < 1)
		return false;
	int ti = l->lyt->mat[mat].tm[0].tex;
	if (ti < 0 || ti >= l->lyt->ntex || !l->tex[ti].ok)
		return false;
	*w = (float)l->tex[ti].w;
	*h = (float)l->tex[ti].h;
	return true;
}

static void draw_window(Layout *l, const LytPane *p, float alpha)
{
	float ox = (p->origin % 3) * 0.5f * p->w, oy = (p->origin / 3) * 0.5f * p->h;
	float W = p->w, H = p->h;
	float fw[8] = { 0 }, fh[8] = { 0 };
	bool have[8] = { 0 };
	for (int i = 0; i < p->nframes && i < 8; i++)
		have[i] = frame_tex_size(l, p->frame[i].mat, &fw[i], &fh[i]);
	if (p->nframes == 1 && have[0]) {     // one corner, mirrored to the other three
		for (int i = 1; i < 4; i++)
			have[i] = true, fw[i] = fw[0], fh[i] = fh[0];
	}
	// frame thickness: widest left / right pieces, tallest top / bottom pieces
	float fl = 0, fr = 0, ft = 0, fb = 0;
	if (p->nframes >= 8) {
		fl = have[4] ? fw[4] : 0; fr = have[5] ? fw[5] : 0;
		ft = have[6] ? fh[6] : 0; fb = have[7] ? fh[7] : 0;
	} else if (p->nframes >= 4 || p->nframes == 1) {
		fl = have[0] ? fw[0] : 0; fr = have[1] ? fw[1] : 0;
		ft = have[0] ? fh[0] : 0; fb = have[2] ? fh[2] : 0;
	}
	if (p->content_mat >= 0 && p->content_mat < l->lyt->nmat) {
		float cx0 = fl - p->inflate[0], cy0 = ft - p->inflate[2];
		float cx1 = W - fr + p->inflate[1], cy1 = H - fb + p->inflate[3];
		draw_rect(l, &l->lyt->mat[p->content_mat], -ox + cx0, -oy + cy0, cx1 - cx0, cy1 - cy0,
		          p->tc, (const float (*)[4])p->vcol, alpha);
	}
	// frame pieces: LT RT LB RB L R T B
	static const float white[4][4] = { {255,255,255,255}, {255,255,255,255}, {255,255,255,255}, {255,255,255,255} };
	int pieces = p->nframes == 1 ? 4 : p->nframes;
	for (int i = 0; i < pieces && i < 8; i++) {
		if (!have[i])
			continue;
		float x = 0, y = 0, w = fw[i], h = fh[i];
		switch (i) {
		case 0: break;
		case 1: x = W - fw[i]; break;
		case 2: y = H - fh[i]; break;
		case 3: x = W - fw[i]; y = H - fh[i]; break;
		case 4: y = have[0] ? fh[0] : 0; h = H - y - (have[2] ? fh[2] : 0); break;
		case 5: x = W - fw[i]; y = have[1] ? fh[1] : 0; h = H - y - (have[3] ? fh[3] : 0); break;
		case 6: x = have[0] ? fw[0] : 0; w = W - x - (have[1] ? fw[1] : 0); break;
		case 7: x = have[2] ? fw[2] : 0; y = H - fh[i]; w = W - x - (have[3] ? fw[3] : 0); break;
		}
		float uv[4][2] = { {0, 0}, {1, 0}, {0, 1}, {1, 1} };
		static const u8 MIRROR[4] = { 0, 1, 2, 4 };
		const int src = p->nframes == 1 ? 0 : i;
		int fl_ = p->nframes == 1 ? MIRROR[i] : p->frame[i].flip;
		bool fx = fl_ == 1 || fl_ == 4, fy = fl_ == 2 || fl_ == 4;
		if (fx) { float t0 = uv[0][0]; uv[0][0] = uv[2][0] = uv[1][0]; uv[1][0] = uv[3][0] = t0; }
		if (fy) { float t0 = uv[0][1]; uv[0][1] = uv[1][1] = uv[2][1]; uv[2][1] = uv[3][1] = t0; }
		const LytMat *fm = &l->lyt->mat[p->frame[src].mat];
		draw_rect(l, fm, -ox + x, -oy + y, w, h, uv, white, alpha);
		if (p->nframes >= 8)
			continue;
		// with four corners or one, each also makes the side that follows it: its last
		// row or column of pixels goes on to the next corner
		const int c1[4][2] = { { 1, 3 }, { 2, 3 }, { 0, 1 }, { 0, 2 } };    // the inner side's corners
		const int c0[4][2] = { { 0, 2 }, { 0, 1 }, { 2, 3 }, { 1, 3 } };
		bool across = i == 0 || i == 3;
		float sx = x, sy = y, sw = w, sh = h, half = 0.5f / (across ? w : h);
		if (i == 0) sx = x + w, sw = W - fw[1] - sx;
		else if (i == 1) sy = y + h, sh = H - fh[3] - sy;
		else if (i == 2) sy = fh[0], sh = y - sy;
		else sx = fw[2], sw = x - sx;
		float e[4][2];
		for (int k = 0; k < 4; k++)
			e[k][0] = uv[k][0], e[k][1] = uv[k][1];
		int ax = across ? 0 : 1;
		for (int k = 0; k < 2; k++) {
			float in = uv[c1[i][k]][ax], v = in + (uv[c0[i][k]][ax] - in) * half;
			e[c1[i][k]][ax] = e[c0[i][k]][ax] = v;
		}
		draw_rect(l, fm, -ox + sx, -oy + sy, sw, sh, e, white, alpha);
	}
}

static void draw_text(Layout *l, const LytPane *p, float alpha)
{
	if (p->font < 0 || p->font >= LYT_MAX_FONTS || !l->font[p->font] || p->text_len == 0)
		return;
	if (p->mat < 0 || p->mat >= l->lyt->nmat)
		return;
	FontRes *fr = l->font[p->font];
	const LytMat *m = &l->lyt->mat[p->mat];
	// a glyph runs from the black register (dark) to the white one (light)
	bool swapped = m->black[0] + m->black[1] + m->black[2] > m->white[0] + m->white[1] + m->white[2];
	LytMat sm;
	if (swapped) {
		sm = *m;
		for (int c = 0; c < 3; c++)
			sm.white[c] = m->black[c];
		m = &sm;
	}
	LytQuad q[LYT_TEXT_MAX];
	int n = lyt_text_quads(&fr->f, p, q, LYT_TEXT_MAX);
	float ox = (p->origin % 3) * 0.5f * p->w, oy = (p->origin / 3) * 0.5f * p->h;
	// the top colour applies to the first line's top, the bottom colour to the last line's bottom
	float vtop = 0, vbot = p->h;
	set_blend(m, true);
	for (int i = 0; i < n; i++) {
		LTex *t = swapped ? inverted_sheet(fr, q[i].sheet) : &fr->sheet[q[i].sheet];
		if (!t->ok)
			continue;
		float f0 = (q[i].y - vtop) / (vbot - vtop > 1 ? vbot - vtop : 1);
		float f1 = (q[i].y + q[i].h - vtop) / (vbot - vtop > 1 ? vbot - vtop : 1);
		f0 = f0 < 0 ? 0 : f0 > 1 ? 1 : f0;
		f1 = f1 < 0 ? 0 : f1 > 1 ? 1 : f1;
		float cl[2][4];   // colours at the glyph's top and bottom edges
		for (int c = 0; c < 4; c++) {
			cl[0][c] = p->vcol[0][c] + (p->vcol[2][c] - p->vcol[0][c]) * f0;
			cl[1][c] = p->vcol[0][c] + (p->vcol[2][c] - p->vcol[0][c]) * f1;
		}
		u32 ct = corner_color(m, cl[0], alpha), cb = corner_color(m, cl[1], alpha);
		Tex3DS_SubTexture sub;
		sub.width = (u16)q[i].sw;
		sub.height = (u16)q[i].sh;
		sub.left = (float)q[i].sx / t->tw;
		sub.right = (float)(q[i].sx + q[i].sw) / t->tw;
		sub.top = 1.0f - (float)q[i].sy / t->th;
		sub.bottom = 1.0f - (float)(q[i].sy + q[i].sh) / t->th;
		C2D_Image img = { &t->tex, &sub };
		C2D_ImageTint tint;
		tint.corners[0].color = ct; tint.corners[1].color = ct;
		tint.corners[2].color = cb; tint.corners[3].color = cb;
		for (int k = 0; k < 4; k++)
			tint.corners[k].blend = 1.0f;
		C2D_DrawParams dp = { { -ox + q[i].x, -oy + q[i].y, q[i].w, q[i].h }, { 0, 0 }, 0.0f, 0.0f };
		C2D_DrawImage(img, &dp, &tint);
	}
	set_blend(m, false);
}

// Text in screen pixels with the font of one of this layout's text panes: used for
// the few words the menus draw themselves, so they use the game's font too.
// (x, y): left / centre / right edge and vertical centre of the text; size is the
// glyph height in pixels; rgba is a C2D colour.
void layout_text(Layout *l, const char *pane, const char *s, float x, float y, float size,
                 unsigned rgba, int align)
{
	if (!l || !l->lyt)
		return;
	int idx = lyt_find_pane(l->lyt, pane);
	if (idx < 0)
		return;
	LytPane p = l->lyt->pane[idx];
	if (p.kind != LYT_TEXT || p.font < 0 || p.font >= LYT_MAX_FONTS || !l->font[p.font])
		return;
	int n = 0;
	for (; s[n] && n < LYT_TEXT_MAX - 1; n++)
		p.text[n] = (uint8_t)s[n];
	p.text_len = n;
	const float W = 700.0f;
	p.w = W;
	p.h = size * 1.4f;
	p.origin = 4;
	p.text_pos = 3 + align;    // the text's block is as wide as the text
	p.text_align = align;      // 0 left, 1 centre, 2 right
	p.fsx = p.fsy = size;
	p.cspace = 0;
	float r = (float)(rgba & 255), g = (float)((rgba >> 8) & 255), b = (float)((rgba >> 16) & 255),
	      a = (float)(rgba >> 24);
	for (int k = 0; k < 4; k++) {
		p.vcol[k][0] = r; p.vcol[k][1] = g; p.vcol[k][2] = b; p.vcol[k][3] = a;
	}
	float cx = align == 0 ? x + W / 2 : align == 2 ? x - W / 2 : x;
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	C2D_ViewTranslate(cx, y);
	C2D_SetTintMode(C2D_TintMult);
	// a white, opaque material so only the colour above shows
	LytMat white;
	memset(&white, 0, sizeof white);
	for (int c = 0; c < 4; c++)
		white.white[c] = 255;
	Lyt *y2 = l->lyt;
	LytMat saved_mat = y2->mat[p.mat];
	y2->mat[p.mat] = white;
	draw_text(l, &p, 1.0f);
	y2->mat[p.mat] = saved_mat;
	C2D_SetTintMode(C2D_TintSolid);
	C2D_ViewRestore(&saved);
}

static void draw_pane(Layout *l, int i, float alpha)
{
	const Lyt *y = l->lyt;
	const LytPane *p = &y->pane[i];
	int chain[40], n = 0;
	for (int k = i; k >= 0 && n < 40; k = y->pane[k].parent)
		chain[n++] = k;
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	for (int k = n - 1; k >= 0; k--) {
		const LytPane *q = &y->pane[chain[k]];
		C2D_ViewTranslate(q->tx, -q->ty);
		if (q->rz != 0.0f)
			C2D_ViewRotate(-q->rz * (float)M_PI / 180.0f);
		C2D_ViewScale(q->sx, q->sy);
	}
	switch (p->kind) {
	case LYT_PICTURE: draw_picture(l, p, alpha); break;
	case LYT_WINDOW:  draw_window(l, p, alpha); break;
	case LYT_TEXT:    draw_text(l, p, alpha); break;
	}
	C2D_ViewRestore(&saved);
}

static void draw_all(Layout *l, float cx, float cy, float sx, float sy)
{
	const Lyt *y = l->lyt;
	if (!y || y->width <= 0 || y->height <= 0)
		return;
	C2D_SetTintMode(C2D_TintMult);
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	C2D_ViewTranslate(cx, cy);
	C2D_ViewScale(sx, sy);
	for (int i = 0; i < y->npane; i++) {
		float a;
		int kind = y->pane[i].kind;
		if ((kind == LYT_PICTURE || kind == LYT_WINDOW || kind == LYT_TEXT) &&
		    lyt_pane_shown(y, i, &a))
			draw_pane(l, i, a);
	}
	C2D_ViewRestore(&saved);
	C2D_SetTintMode(C2D_TintSolid);
}

void layout_draw(Layout *l, float cx, float cy, float w, float h)
{
	if (!l || !l->lyt || l->lyt->width <= 0)
		return;
	float s = fminf(w / l->lyt->width, h / l->lyt->height);
	draw_all(l, cx, cy, s, s);
}

void layout_draw_fill(Layout *l, float cx, float cy, float w, float h)
{
	if (!l || !l->lyt || l->lyt->width <= 0)
		return;
	draw_all(l, cx, cy, w / l->lyt->width, h / l->lyt->height);
}

void layout_info(const Layout *l, char *out, int n)
{
	const Lyt *y = l->lyt;
	int pics = 0, texts = 0, wins = 0, tok = 0;
	for (int i = 0; i < y->npane; i++) {
		pics += y->pane[i].kind == LYT_PICTURE;
		texts += y->pane[i].kind == LYT_TEXT;
		wins += y->pane[i].kind == LYT_WINDOW;
	}
	for (int i = 0; i < y->ntex; i++)
		tok += l->tex[i].ok;
	snprintf(out, n, "layout %.0fx%.0f: %d pic %d txt %d wnd, tex %d/%d", y->width, y->height,
	         pics, texts, wins, tok, y->ntex);
}
