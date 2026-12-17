// BRLYT reader and drawer. See layout.h.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "layout.h"
#include "u8arc.h"
#include "gxtex.h"

#define MAX_PANES 256
#define MAX_TEX   64
#define MAX_MAT   128

typedef struct {
	char name[17];
	int kind;               // 0 pane, 1 picture, 2 text, 3 window, 4 bounding
	int parent;
	bool visible;
	int origin;
	float alpha;
	float tx, ty, rz, sx, sy, w, h;
	int mat;                // picture/window material, -1 if none
	u8 vcol_a[4];           // vertex alphas (TL, TR, BL, BR)
} Pane;

typedef struct {
	int tex;                // index into Layout.tex, -1 if none
} Mat;

typedef struct {
	C3D_Tex tex;
	Tex3DS_SubTexture sub;
	bool ok;
} LTex;

struct Layout {
	U8Arc arc;
	float width, height;
	Pane pane[MAX_PANES];
	int npane;
	Mat mat[MAX_MAT];
	int nmat;
	LTex tex[MAX_TEX];
	int ntex;
};

static char g_err[96];
const char *layout_error(void) { return g_err; }

static unsigned be16(const u8 *p) { return p[0] << 8 | p[1]; }
static unsigned be32(const u8 *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static float bef(const u8 *p) { union { u32 u; float f; } v; v.u = be32(p); return v.f; }

static int pow2(int v)
{
	int p = 8;
	while (p < v && p < 1024)
		p <<= 1;
	return p;
}

// Load one TPL from arc/timg/ into a GPU texture (halved until it fits 1024).
static bool load_tex(Layout *l, LTex *t, const char *name)
{
	char path[96];
	snprintf(path, sizeof path, "arc/timg/%s", name);
	unsigned size;
	const u8 *d = u8_find(&l->arc, path, &size);
	int fmt, w, h;
	const u8 *px;
	if (!d || !tpl_image(d, size, 0, &fmt, &w, &h, &px))
		return false;
	u32 *lin = malloc((size_t)w * h * 4);
	if (!lin)
		return false;
	if (!gx_decode(fmt, px, w, h, lin)) {
		free(lin);
		return false;
	}
	while (w > 1024 || h > 1024) {   // box-halve oversized images
		int nw = (w + 1) / 2, nh = (h + 1) / 2;
		for (int y = 0; y < nh; y++)
			for (int x = 0; x < nw; x++)
				lin[y * nw + x] = lin[(y * 2) * w + x * 2];
		w = nw;
		h = nh;
	}
	int tw = pow2(w), th = pow2(h);
	if (!C3D_TexInit(&t->tex, tw, th, GPU_RGBA8)) {
		free(lin);
		return false;
	}
	c3d_swizzle_rgba8(lin, w, h, (u32 *)t->tex.data, tw, th);
	free(lin);
	GSPGPU_FlushDataCache(t->tex.data, t->tex.size);
	C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
	t->sub.width = w;
	t->sub.height = h;
	t->sub.left = 0.0f;
	t->sub.top = 1.0f;
	t->sub.right = (float)w / tw;
	t->sub.bottom = 1.0f - (float)h / th;
	t->ok = true;
	return true;
}

static void first_blyt(const char *path, const unsigned char *d, unsigned s, void *ud)
{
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
	if (!f || size < 16 || memcmp(f, "RLYT", 4) != 0) {
		snprintf(g_err, sizeof g_err, "no layout in %s", arc_path);
		layout_free(l);
		return NULL;
	}

	char texnames[MAX_TEX][64];
	int stack[32], sp = 0, last = -1;
	unsigned off = be16(f + 12);
	int nsec = be16(f + 14);
	for (int s = 0; s < nsec && off + 8 <= size; s++) {
		const u8 *sec = f + off;
		unsigned ssize = be32(sec + 4);
		if (ssize < 8 || off + ssize > size)
			break;
		if (!memcmp(sec, "lyt1", 4)) {
			l->width = bef(sec + 12);
			l->height = bef(sec + 16);
		} else if (!memcmp(sec, "txl1", 4)) {
			int n = be16(sec + 8);
			const u8 *tab = sec + 12;
			for (int i = 0; i < n && i < MAX_TEX; i++) {
				const char *nm = (const char *)(tab + be32(tab + i * 8));
				snprintf(texnames[i], 64, "%s", nm);
				l->ntex = i + 1;
			}
		} else if (!memcmp(sec, "mat1", 4)) {
			int n = be16(sec + 8);
			for (int i = 0; i < n && i < MAX_MAT; i++) {
				const u8 *m = sec + be32(sec + 12 + i * 4);
				unsigned flags = be32(m + 0x3C);
				int ntexmap = flags & 0xF;
				l->mat[i].tex = ntexmap ? (int)be16(m + 0x40) : -1;
				l->nmat = i + 1;
			}
		} else if (!memcmp(sec, "pan1", 4) || !memcmp(sec, "pic1", 4) ||
		           !memcmp(sec, "txt1", 4) || !memcmp(sec, "wnd1", 4) ||
		           !memcmp(sec, "bnd1", 4)) {
			if (l->npane < MAX_PANES) {
				Pane *p = &l->pane[l->npane];
				memset(p, 0, sizeof *p);
				p->kind = !memcmp(sec, "pic1", 4) ? 1 : !memcmp(sec, "txt1", 4) ? 2 :
				          !memcmp(sec, "wnd1", 4) ? 3 : !memcmp(sec, "bnd1", 4) ? 4 : 0;
				p->visible = sec[8] & 1;
				p->origin = sec[9];
				p->alpha = sec[10] / 255.0f;
				memcpy(p->name, sec + 12, 16);
				p->tx = bef(sec + 36);
				p->ty = bef(sec + 40);
				p->rz = bef(sec + 56);
				p->sx = bef(sec + 60);
				p->sy = bef(sec + 64);
				p->w = bef(sec + 68);
				p->h = bef(sec + 72);
				p->parent = sp > 0 ? stack[sp - 1] : -1;
				p->mat = -1;
				for (int k = 0; k < 4; k++)
					p->vcol_a[k] = 255;
				if (p->kind == 1 && ssize >= 96) {
					for (int k = 0; k < 4; k++)
						p->vcol_a[k] = sec[76 + k * 4 + 3];
					p->mat = be16(sec + 92);
				}
				last = l->npane++;
			}
		} else if (!memcmp(sec, "pas1", 4)) {
			if (sp < 32 && last >= 0)
				stack[sp++] = last;
		} else if (!memcmp(sec, "pae1", 4)) {
			if (sp > 0)
				sp--;
		}
		off += ssize;
	}
	for (int i = 0; i < l->ntex; i++)
		load_tex(l, &l->tex[i], texnames[i]);
	return l;
}

void layout_free(Layout *l)
{
	if (!l)
		return;
	for (int i = 0; i < l->ntex; i++)
		if (l->tex[i].ok)
			C3D_TexDelete(&l->tex[i].tex);
	u8_close(&l->arc);
	free(l);
}

bool layout_set_visible(Layout *l, const char *name, bool v)
{
	for (int i = 0; i < l->npane; i++)
		if (strncmp(l->pane[i].name, name, 16) == 0) {
			l->pane[i].visible = v;
			return true;
		}
	return false;
}

// Visible and alpha both inherit down the tree.
static bool pane_shown(const Layout *l, int i, float *alpha)
{
	float a = 1.0f;
	for (int k = i; k >= 0; k = l->pane[k].parent) {
		if (!l->pane[k].visible)
			return false;
		a *= l->pane[k].alpha;
	}
	*alpha = a;
	return a > 0.004f;
}

static void draw_pane(const Layout *l, int i, float alpha)
{
	const Pane *p = &l->pane[i];
	// build this pane's transform: parents first (layout y points up)
	int chain[32], n = 0;
	for (int k = i; k >= 0 && n < 32; k = l->pane[k].parent)
		chain[n++] = k;
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	for (int k = n - 1; k >= 0; k--) {
		const Pane *q = &l->pane[chain[k]];
		C2D_ViewTranslate(q->tx, -q->ty);
		if (q->rz != 0.0f)
			C2D_ViewRotate(-q->rz * (float)M_PI / 180.0f);
		C2D_ViewScale(q->sx, q->sy);
	}
	if (p->mat >= 0 && p->mat < l->nmat) {
		int t = l->mat[p->mat].tex;
		if (t >= 0 && t < l->ntex && l->tex[t].ok) {
			C2D_Image img = { (C3D_Tex *)&l->tex[t].tex, &l->tex[t].sub };
			float ox = (p->origin % 3) * 0.5f * p->w;   // left/centre/right
			float oy = (p->origin / 3) * 0.5f * p->h;   // top/centre/bottom
			C2D_DrawParams dp = {
				{ -ox, -oy, p->w, p->h },
				{ 0, 0 }, 0.0f, 0.0f
			};
			C2D_ImageTint tint;
			for (int c = 0; c < 4; c++) {
				tint.corners[c].color = C2D_Color32(255, 255, 255,
					(u8)(alpha * p->vcol_a[c]));
				tint.corners[c].blend = 0.0f;
			}
			C2D_DrawImage(img, &dp, &tint);
		}
	}
	C2D_ViewRestore(&saved);
}

void layout_draw(Layout *l, float cx, float cy, float w, float h)
{
	if (!l || l->width <= 0 || l->height <= 0)
		return;
	float s = fminf(w / l->width, h / l->height);
	C3D_Mtx saved;
	C2D_ViewSave(&saved);
	C2D_ViewTranslate(cx, cy);
	C2D_ViewScale(s, s);
	for (int i = 0; i < l->npane; i++) {
		float a;
		if (l->pane[i].kind == 1 && pane_shown(l, i, &a))
			draw_pane(l, i, a);
	}
	C2D_ViewRestore(&saved);
}

void layout_info(const Layout *l, char *out, int n)
{
	int pics = 0, shown = 0, tok = 0;
	for (int i = 0; i < l->npane; i++) {
		float a;
		if (l->pane[i].kind == 1) {
			pics++;
			if (pane_shown(l, i, &a))
				shown++;
		}
	}
	for (int i = 0; i < l->ntex; i++)
		tok += l->tex[i].ok;
	snprintf(out, n, "layout %.0fx%.0f: %d panes, %d pics (%d shown), tex %d/%d",
	         l->width, l->height, l->npane, pics, shown, tok, l->ntex);
}
