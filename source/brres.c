#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "brres.h"
#include "gxtex.h"

struct Brres {
	uint8_t *d;
	size_t n;
	int shares;               // owners besides the first (brres_share)
};

// ---- bounds-checked big-endian reads (out of range reads give 0)

static uint32_t u32(const Brres *b, size_t o)
{
	if (o + 4 > b->n || o + 4 < o) return 0;
	const uint8_t *p = b->d + o;
	return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
}
static int32_t s32(const Brres *b, size_t o) { return (int32_t)u32(b, o); }
static uint32_t u16(const Brres *b, size_t o)
{
	if (o + 2 > b->n || o + 2 < o) return 0;
	return b->d[o] << 8 | b->d[o + 1];
}
static int s16(const Brres *b, size_t o) { return (int16_t)u16(b, o); }
static unsigned u8(const Brres *b, size_t o) { return o < b->n ? b->d[o] : 0; }
static float f32(const Brres *b, size_t o)
{
	uint32_t v = u32(b, o);
	float f;
	memcpy(&f, &v, 4);
	return isfinite(f) ? f : 0.0f;
}

static void name_at(const Brres *b, size_t o, char *out, size_t n)
{
	size_t i = 0;
	while (i + 1 < n && o + i < b->n && b->d[o + i])
		out[i] = (char)b->d[o + i], i++;
	out[i] = 0;
}

// ---- resource groups

#define GROUP_MAX 4096

static unsigned group_count(const Brres *b, size_t off)
{
	unsigned n = u32(b, off + 4);
	return n > GROUP_MAX ? GROUP_MAX : n;
}
// entry i (0-based): name into name[], returns the data offset (absolute)
static size_t group_entry(const Brres *b, size_t off, unsigned i, char *name, size_t nn)
{
	size_t e = off + 8 + 16 * (size_t)(i + 1);
	name_at(b, off + u32(b, e + 8), name, nn);
	return off + u32(b, e + 12);
}
static size_t group_find(const Brres *b, size_t off, const char *want)
{
	unsigned n = group_count(b, off);
	char name[64];
	for (unsigned i = 0; i < n; i++) {
		size_t o = group_entry(b, off, i, name, sizeof name);
		if (!strcmp(name, want))
			return o;
	}
	return 0;
}
static size_t root_group(const Brres *b, const char *kind)
{
	size_t root = u16(b, 0x0C);
	size_t g = root + 8;
	return group_find(b, g, kind);
}

Brres *brres_open(uint8_t *data, size_t size)
{
	if (!data || size < 0x20 || memcmp(data, "bres", 4)) {
		free(data);
		return NULL;
	}
	Brres *b = calloc(1, sizeof *b);
	if (!b) { free(data); return NULL; }
	b->d = data;
	b->n = size;
	return b;
}

Brres *brres_share(Brres *b)
{
	if (b)
		b->shares++;
	return b;
}

bool brres_is_shared(const Brres *b) { return b && b->shares > 0; }

void brres_free(Brres *b)
{
	if (!b || b->shares-- > 0)
		return;
	free(b->d);
	free(b);
}

int brres_count(const Brres *b, const char *kind)
{
	size_t g = root_group(b, kind);
	return g ? (int)group_count(b, g) : 0;
}

const char *brres_nth(const Brres *b, const char *kind, int i, char *out, size_t n)
{
	size_t g = root_group(b, kind);
	if (!g || i < 0 || (unsigned)i >= group_count(b, g))
		return NULL;
	group_entry(b, g, (unsigned)i, out, n);
	return out;
}

// ---- TEX0

bool brres_texture(const Brres *b, const char *name, int *fmt, int *w, int *h, const uint8_t **px)
{
	size_t g = root_group(b, "Textures(NW4R)");
	size_t o = g ? group_find(b, g, name) : 0;
	if (!o)
		return false;
	size_t src = o + (size_t)s32(b, o + 0x10);
	*w = (int)u16(b, o + 0x1C);
	*h = (int)u16(b, o + 0x1E);
	*fmt = (int)u32(b, o + 0x20);
	if (*w <= 0 || *h <= 0 || src >= b->n)
		return false;
	*px = b->d + src;
	return true;
}

bool brres_palette(const Brres *b, const char *name, int *fmt, int *n, const uint8_t **px)
{
	size_t g = root_group(b, "Palettes(NW4R)");
	size_t o = g ? group_find(b, g, name) : 0;
	if (!o)
		return false;
	size_t src = o + u32(b, o + 0x10);
	*fmt = (int)u32(b, o + 0x18);
	*n = (int)u16(b, o + 0x1C);
	if (*n <= 0 || src + (size_t)*n * 2 > b->n)
		return false;
	*px = b->d + src;
	return true;
}

// ---- 3x4 matrices (row-major, affine)

typedef struct { float m[12]; } M34;

static M34 m34_ident(void)
{
	M34 r = {{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0}};
	return r;
}
static M34 m34_mul(const M34 *a, const M34 *b)
{
	M34 r;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++)
			r.m[i * 4 + j] = a->m[i * 4] * b->m[j] + a->m[i * 4 + 1] * b->m[4 + j] + a->m[i * 4 + 2] * b->m[8 + j];
		r.m[i * 4 + 3] = a->m[i * 4] * b->m[3] + a->m[i * 4 + 1] * b->m[7] + a->m[i * 4 + 2] * b->m[11] + a->m[i * 4 + 3];
	}
	return r;
}
// Most bones turn about one axis or two: no need to work out the others.
static void cos_sin(float rad, float *c, float *s)
{
	*c = rad == 0.0f ? 1.0f : cosf(rad);
	*s = rad == 0.0f ? 0.0f : sinf(rad);
}

static M34 m34_srt(const float *s, const float *r_deg, const float *t)
{
	const float k = 0.017453292519943295f;
	float cx, sx, cy, sy, cz, sz;
	cos_sin(r_deg[0] * k, &cx, &sx);
	cos_sin(r_deg[1] * k, &cy, &sy);
	cos_sin(r_deg[2] * k, &cz, &sz);
	// R = Rz * Ry * Rx
	float R[3][3] = {
		{ cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx },
		{ sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx },
		{ -sy,     cy * sx,                cy * cx },
	};
	M34 m;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++)
			m.m[i * 4 + j] = R[i][j] * s[j];
		m.m[i * 4 + 3] = t[i];
	}
	return m;
}
static M34 m34_read(const Brres *b, size_t o)
{
	M34 m;
	for (int i = 0; i < 12; i++)
		m.m[i] = f32(b, o + 4 * i);
	return m;
}

// ---- model

typedef struct { size_t off; int index; int mtx_id; size_t parent_off; char name[64]; } RawBone;

static int cmp_raw(const void *a, const void *b)
{
	return ((const RawBone *)a)->index - ((const RawBone *)b)->index;
}

typedef struct {
	size_t off;
	int comp, fmt, div, stride, count, ncomp;
} Arr;

static void arr_read(const Brres *b, size_t o, int kind, Arr *a)
{
	a->off = o + u32(b, o + 8);
	int comp = (int)u32(b, o + 0x14);
	a->fmt = (int)u32(b, o + 0x18);
	a->div = (int)u8(b, o + 0x1C);
	a->stride = (int)u8(b, o + 0x1D);
	a->count = (int)u16(b, o + 0x1E);
	a->comp = comp;
	if (kind == 0) a->ncomp = comp == 1 ? 3 : 2;      // position
	else if (kind == 1) a->ncomp = 3;                  // normal
	else a->ncomp = comp == 1 ? 2 : 1;                 // uv
}

static float arr_get(const Brres *b, const Arr *a, int i, int c)
{
	if (i < 0 || i >= a->count || c >= a->ncomp)
		return 0.0f;
	static const int sz[5] = { 1, 1, 2, 2, 4 };
	if (a->fmt < 0 || a->fmt > 4)
		return 0.0f;
	size_t o = a->off + (size_t)i * a->stride + (size_t)c * sz[a->fmt];
	float v;
	switch (a->fmt) {
	case 0: v = (float)u8(b, o); break;
	case 1: v = (float)(int8_t)u8(b, o); break;
	case 2: v = (float)u16(b, o); break;
	case 3: v = (float)s16(b, o); break;
	default: return f32(b, o);
	}
	return v / (float)(1u << (a->div & 31));
}

typedef struct { int pos, uv, nvert; } Dummy;

// ---- material shaders

typedef struct { int32_t bp[256]; int16_t reg[4][4], k[4][4]; int texsrc[8]; bool have41, have40; } GxState;

// Reads the BP and XF writes in a display list.
static void gx_scan(const Brres *b, size_t p, size_t end, GxState *g)
{
	uint32_t mask = 0xFFFFFF;
	if (end > b->n) end = b->n;
	while (p + 5 <= end) {
		unsigned op = u8(b, p);
		if (op == 0x61) {
			unsigned r = u8(b, p + 1);
			uint32_t v = u32(b, p + 1) & 0xFFFFFF;
			p += 5;
			if (r == 0xFE) { mask = v; continue; }
			v = ((uint32_t)g->bp[r] & ~mask) | (v & mask);
			mask = 0xFFFFFF;
			g->bp[r] = (int32_t)v;
			if (r == 0x41) g->have41 = true;
			if (r == 0x40) g->have40 = true;
			if (r >= 0xE0 && r <= 0xE7) {     // colour registers; bit 23: a constant
				int16_t *c = (v >> 23) & 1 ? g->k[(r - 0xE0) / 2] : g->reg[(r - 0xE0) / 2];
				int lo = (int)(v & 0x7FF), hi = (int)((v >> 12) & 0x7FF);
				if (lo & 0x400) lo -= 0x800;
				if (hi & 0x400) hi -= 0x800;
				if (r & 1) c[2] = (int16_t)lo, c[1] = (int16_t)hi;
				else c[0] = (int16_t)lo, c[3] = (int16_t)hi;
			}
		} else if (op == 0x10) {
			unsigned n = (unsigned)u16(b, p + 1) + 1, a = (unsigned)u16(b, p + 3);
			for (unsigned i = 0; i < n && i < 16; i++)
				if (a + i >= 0x1040 && a + i < 0x1048)
					g->texsrc[a + i - 0x1040] = (int)((u32(b, p + 5 + 4 * i) >> 7) & 31);
			p += 5 + 4 * (size_t)n;
		} else if (op == 0x08) {
			p += 6;
		} else if (op == 0) {
			p++;
		} else {
			break;
		}
	}
}

static float konst(const GxState *g, int sel, int ch)
{
	if (sel < 8) return (float)(8 - sel) / 8.0f;
	if (sel >= 12 && sel < 16) return (float)g->k[sel - 12][ch] / 255.0f;
	if (sel >= 16) return (float)g->k[(sel - 16) & 3][(sel - 16) >> 2] / 255.0f;
	return 1.0f;
}

// One colour stage's result in channel ch for texture value t, with the
// vertex colour taken as white (it is multiplied in later).
static bool layer_name(const Brres *b, size_t mo, int i, char *out, size_t n)
{
	size_t t = mo + (size_t)s32(b, mo + 0x30) + 0x34 * (size_t)i;
	name_at(b, t + (size_t)s32(b, t), out, n);
	return strncmp(out, "lm_", 3) && strncmp(out, "texMask", 7) &&
	       (!strstr(out, "env") || !strcmp(out, "turara_envb"));      // (that one lies on the faces of an ice block)
}

// The light map that counts as full on: lm_01 (lm_02 and up are the highlights),
// whichever of them the shader reads first.
static int main_light(const Brres *b, size_t mo, int ntex)
{
	int best = -1;
	char nm[40], least[40] = "";
	for (int i = 0; i < ntex && i < 8; i++) {
		layer_name(b, mo, i, nm, sizeof nm);
		if (!strncmp(nm, "lm_", 3) && (best < 0 || strcmp(nm, least) < 0)) {
			best = i;
			memcpy(least, nm, sizeof least);
		}
	}
	return best;
}

// One colour channel of the stage that draws the picture, with the picture at t.
static float tev_rgb(const GxState *g, uint32_t env, int kc, int ch, float t)
{
	float v[4];
	for (int i = 0; i < 4; i++) {
		int s = (int)(env >> (12 - 4 * i)) & 15;
		switch (s) {
		case 0: v[i] = i == 3 ? 0.0f : 1.0f; break;            // the stage before
		case 2: case 4: case 6: v[i] = (float)g->reg[s / 2][ch] / 255.0f; break;
		case 3: case 5: case 7: v[i] = (float)g->reg[s / 2][3] / 255.0f; break;
		case 8: v[i] = t; break;
		case 10: v[i] = i == 3 ? 0.0f : 1.0f; break;           // added by the one who draws
		case 13: v[i] = 0.5f; break;
		case 14: v[i] = konst(g, kc, ch); break;
		case 15: v[i] = 0.0f; break;
		default: v[i] = 1.0f; break;
		}
	}
	static const float scale[4] = { 1.0f, 2.0f, 4.0f, 0.5f };
	float r = (v[3] + v[0] * (1.0f - v[2]) + v[1] * v[2]) * scale[(env >> 20) & 3];
	return r < 0 ? 0 : r > 1 ? 1 : r;
}

// Icicles get all their colour from the shine on them; this is its average.
#define ICE_SHINE 0.25f

// One colour channel of what the material's shader makes: run every stage with
// the picture (layer `pic`) at t. The first light map and the masks count as full
// on, everything else a texture adds (highlights, reflections) as off.
static float tev_run(const Brres *b, size_t mo, int ntex, const GxState *g, int ns, int pic, int ch, float t)
{
	float cr[4], ar[4];                       // previous, C0, C1, C2 and their alphas
	int light = main_light(b, mo, ntex);
	bool see = ch == 3;                       // asked for the alpha
	cr[0] = ar[0] = 0.0f;
	for (int i = 1; i < 4; i++) {
		cr[i] = (float)g->reg[i][see ? 0 : ch] / 255.0f;
		ar[i] = (float)g->reg[i][3] / 255.0f;
	}
	static const float scale[4] = { 1.0f, 2.0f, 4.0f, 0.5f };
	for (int s = 0; s < ns; s++) {
		uint32_t ce = (uint32_t)g->bp[0xC0 + 2 * s], ae = (uint32_t)g->bp[0xC1 + 2 * s];
		uint32_t od = (uint32_t)g->bp[0x28 + s / 2] >> (12 * (s & 1));
		uint32_t ks = (uint32_t)g->bp[0xF6 + s / 2] >> (4 + 10 * (s & 1));
		int map = (od >> 6) & 1 ? (int)(od & 7) : -1;
		float tex = 0.0f, ta = 1.0f;
		if (map >= 0 && map == pic) {
			tex = t;
		} else if (map >= 0 && map < ntex) {
			char nm[40];
			if (layer_name(b, mo, map, nm, sizeof nm)) {
				if (see)
					ta = 0.4f;            // a shine that covers a part of it
			} else {
				if (!strncmp(nm, "lm_", 3)) {
					tex = map == light ? 1.0f : 0.0f;
				} else if (!strncmp(nm, "texMask", 7)) {
					tex = 1.0f;
				} else if (!strncmp(nm, "turara_env", 10)) {
					tex = ICE_SHINE;
				}
			}
		}
		float v[4], a[4];
		for (int i = 0; i < 4; i++) {
			int c = (int)(ce >> (12 - 4 * i)) & 15;
			v[i] = c < 8 ? (c & 1 ? ar[c >> 1] : cr[c >> 1]) : c == 8 ? tex : c == 9 ? ta : c == 13 ? 0.5f
			     : c == 14 ? konst(g, (int)(ks & 31), see ? 0 : ch) : c == 15 ? 0.0f : 1.0f;
			c = (int)(ae >> (13 - 3 * i)) & 7;
			a[i] = c < 4 ? ar[c] : c == 4 ? ta : c == 6 ? konst(g, (int)((ks >> 5) & 31), 3) : c == 7 ? 0.0f : 1.0f;
		}
		for (int k = 0; k < 2; k++) {
			uint32_t e = k ? ae : ce;
			const float *q = k ? a : v;
			int bias = (int)(e >> 16) & 3;
			float mix = q[0] * (1.0f - q[2]) + q[1] * q[2], r;
			if (bias == 3)                    // a comparison: not modelled, keep d
				r = q[3];
			else
				r = (q[3] + ((e >> 18) & 1 ? -mix : mix) + (bias == 1 ? 0.5f : bias == 2 ? -0.5f : 0.0f)) * scale[(e >> 20) & 3];
			if ((e >> 19) & 1)
				r = r < 0 ? 0 : r > 1 ? 1 : r;
			(k ? ar : cr)[(e >> 22) & 3] = r;
		}
	}
	float r = see ? ar[0] : cr[0];
	return r < 0 ? 0 : r > 1 ? 1 : r;
}

static BrOver *add_over(const Brres *b, size_t mo, const GxState *g, int map, int coord, const char *nm, bool mul, BrMaterial *mt)
{
	BrOver *o = &mt->over[mt->nover++];
	size_t t = mo + (size_t)s32(b, mo + 0x30) + 0x34 * (size_t)map, srt = mo + 0x1B0 + 0x14 * (size_t)map;
	snprintf(o->tex, sizeof o->tex, "%s", nm);
	if (s32(b, t + 4))
		name_at(b, t + (size_t)s32(b, t + 4), o->pal, sizeof o->pal);
	o->layer = map;
	o->wrap_s = (int)u32(b, t + 0x18);
	o->wrap_t = (int)u32(b, t + 0x1C);
	o->uvset = g->texsrc[coord] >= 5 ? g->texsrc[coord] - 5 : 0;
	o->mul = mul;
	for (int k = 0; k < 5; k++)
		o->tsrt[k] = f32(b, srt + (size_t)k * 4);
	return o;
}

// Further pictures over the first one, stage by stage, as water and lava have them:
// either recoloured, kept aside and multiplied with, or added. Stops at anything else.
static void read_overs(const Brres *b, size_t mo, int ntex, const GxState *g, int ns, int first, BrMaterial *mt)
{
	for (int s = first + 1; s < ns && mt->nover < 2; s++) {
		uint32_t c = (uint32_t)g->bp[0xC0 + 2 * s], od = (uint32_t)g->bp[0x28 + s / 2] >> (12 * (s & 1));
		uint32_t ks = (uint32_t)g->bp[0xF6 + s / 2] >> (4 + 10 * (s & 1));
		int map = (od >> 6) & 1 ? (int)(od & 7) : -1, in[4], dst = (int)(c >> 22) & 3;
		for (int i = 0; i < 4; i++)
			in[i] = (int)(c >> (12 - 4 * i)) & 15;
		char nm[40];
		if (map < 0 || map >= ntex || !layer_name(b, mo, map, nm, sizeof nm) || (in[2] != 8 && in[1] != 8))
			return;
		// a glow is simply times the next one (World 9's northern lights)
		bool direct = mt->blend && mt->bdst == 1 && (c & 0xFFFF) == 0xF80F && !dst, mul = direct;
		if (dst && in[3] == 15 && s + 1 < ns) {
			uint32_t n = (uint32_t)g->bp[0xC0 + 2 * (s + 1)];
			mul = (n >> 12 & 15) == 15 && (n >> 8 & 15) == (uint32_t)dst * 2 && (n >> 4 & 15) == 0 && (n & 15) == 15;
		}
		if (in[2] != 8 && !mul)
			return;
		if (!mul && (dst || in[3] != 0))
			return;
		for (int i = 0; i < 2 && in[2] == 8; i++) // plain colours only
			if (!(in[i] == 15 || in[i] == 14 || in[i] == 2 || in[i] == 4 || in[i] == 6))
				return;
		BrOver *o = add_over(b, mo, g, map, (int)(od >> 3) & 7, nm, mul, mt);
		for (int ch = 0; ch < 3; ch++) {
			float lo = tev_rgb(g, c, (int)(ks & 31), ch, 0), hi = tev_rgb(g, c, (int)(ks & 31), ch, 1);
			if (!mul)                             // what it adds everywhere is in the first one's colours
				hi = hi > lo ? hi - lo : 0, lo = 0;
			o->rgb[0][ch] = (uint8_t)(lo * 255.0f + 0.5f);
			o->rgb[1][ch] = (uint8_t)(hi * 255.0f + 0.5f);
		}
		s += mul && !direct;
	}
}

// World 9's sky: from C0 to C1 by the vertices' colour c, plus clouds * c, plus the
// stars. The same as (clouds + C1 - C0) * c + (C0 + stars), so two pictures will do.
static bool read_space(const Brres *b, size_t mo, int ntex, const GxState *g, BrMaterial *mt)
{
	uint32_t od = (uint32_t)g->bp[0x28];
	int stars = (int)(od & 7), clouds = (int)(od >> 12) & 7;
	char nm[40];
	if (stars >= ntex || clouds >= ntex || stars == clouds || !layer_name(b, mo, clouds, nm, sizeof nm) ||
	    !layer_name(b, mo, stars, nm, sizeof nm))
		return false;
	mt->ramp = true;
	for (int ch = 0; ch < 3; ch++) {
		float base = (float)g->reg[1][ch] / 255.0f, d = fmaxf((float)g->reg[2][ch] / 255.0f - base, 0);
		mt->vtx_gain[ch] = 1 + d;
		mt->ramp_rgb[0][ch] = (uint8_t)(d / (1 + d) * 255.0f + 0.5f);
		mt->ramp_rgb[1][ch] = 255;
	}
	mt->on_screen = true;
	mt->uvset = g->texsrc[(od >> 15) & 7] >= 5 ? g->texsrc[(od >> 15) & 7] - 5 : 0;
	mt->layer = clouds;
	add_over(b, mo, g, stars, (int)(od >> 3) & 7, nm, false, mt);
	for (int ch = 0; ch < 3; ch++) {
		mt->over[0].rgb[0][ch] = (uint8_t)g->reg[1][ch];
		mt->over[0].rgb[1][ch] = 255;
	}
	return true;
}

// Can the layers the shader reads be blended ahead of time? They must be
// pictures on one UV set, unturned and unshifted.
static bool can_mix(const Brres *b, size_t mo, int ntex, const GxState *g, int ns, const int same_uv[8], unsigned *used)
{
	int pics = 0, uv = -1;
	unsigned seen = 0;
	for (int s = 0; s < ns; s++) {
		uint32_t t = (uint32_t)g->bp[0x28 + s / 2] >> (12 * (s & 1));
		int map = (t >> 6) & 1 ? (int)(t & 7) : -1;
		char nm[40];
		if (map < 0 || map >= ntex || (seen >> map & 1) || !layer_name(b, mo, map, nm, sizeof nm))
			continue;
		seen |= 1u << map;
		size_t srt = mo + 0x1B0 + 0x14 * (size_t)map;
		if (f32(b, srt) <= 0 || f32(b, srt + 4) <= 0 || f32(b, srt + 8) != 0 || f32(b, srt + 12) != 0 || f32(b, srt + 16) != 0)
			return false;
		int src = g->texsrc[(t >> 3) & 7];
		if (src >= 5 && src < 13)
			src = 5 + same_uv[src - 5];
		if (uv >= 0 && src != uv)
			return false;
		uv = src;
		pics++;
	}
	*used = seen;
	return pics > 1;
}

// Which light map a layer is (tools/lightmaps.py: NAMES), 1 up; 0: none.
static int light_map(const char *nm)
{
	static const char *const N[] = { "01m", "02m", "01mo", "02mo", "03mo", "04mo", "01p", "02p", "01e", "02e",
	                                 "03e", "04e", "05e", "06e", "01b", "02b", "03b", "04b", "01i", "02i" };
	for (unsigned i = 0; !strncmp(nm, "lm_", 3) && i < sizeof N / sizeof *N; i++)
		if (!strcmp(nm + 3, N[i]))
			return (int)i + 1;
	return 0;
}

// How the shader uses its light maps. Three ways are in the game's files: light * colour
// * picture and then the shine towards the colour; picture * light + shine; (light +
// colour) * picture + shine.
static void read_lights(const Brres *b, size_t mo, int ntex, const GxState *g, int ns, BrMaterial *mt)
{
	for (int s = 0; s < ns; s++) {
		uint32_t c = (uint32_t)g->bp[0xC0 + 2 * s], od = (uint32_t)g->bp[0x28 + s / 2] >> (12 * (s & 1));
		uint32_t ks = (uint32_t)g->bp[0xF6 + s / 2] >> (4 + 10 * (s & 1));
		int map = (od >> 6) & 1 ? (int)(od & 7) : -1, in[4];
		for (int i = 0; i < 4; i++)
			in[i] = (int)(c >> (12 - 4 * i)) & 15;
		char nm[40];
		if (map < 0 || map >= ntex || layer_name(b, mo, map, nm, sizeof nm))
			continue;
		int l = light_map(nm);
		if (!l)
			continue;
		bool shine = (nm[4] - '0') % 2 == 0;
		if (!shine && in[1] == 8 && !mt->lm) {
			mt->lm = (uint8_t)l;
			mt->lm_how = in[2] == 12 && in[3] == 10;
		} else if (shine && !mt->lm2) {
			mt->lm_over = in[0] == 0 && in[1] == 10 && in[2] == 8;
			if (!mt->lm_over && in[1] != 8)
				continue;
			mt->lm2 = (uint8_t)l;
			mt->lm_tint = !mt->lm_over && in[2] == 10;
			float k = mt->lm_over || in[2] == 12 || in[2] == 10 ? 1.0f : in[2] == 14 ? konst(g, (int)(ks & 31), 0)
			        : in[2] < 8 ? (float)g->reg[in[2] / 2][in[2] & 1 ? 3 : 0] / 255.0f : 1.0f;
			mt->lm_gain = (uint8_t)(fminf(fmaxf(k, 0), 1) * 255.0f + 0.5f);
			for (int ch = 0; ch < 3 && in[3] == 14; ch++)
				mt->lm_add[ch] = (uint8_t)(fminf(fmaxf(konst(g, (int)(ks & 31), ch), 0), 1) * 255.0f + 0.5f);
		}
	}
	if (!mt->lm)
		mt->lm2 = 0;
}

// Fills the shading fields of mt and returns the texture layer to draw, -1
// when the material has no shader to read (or none of its layers is a picture).
static int read_shader(const Brres *b, size_t mo, size_t lim, BrMaterial *mt, const int same_uv[8])
{
	mt->tex_alpha = true;
	mt->see = 255;
	memset(mt->flat, 255, sizeof mt->flat);
	mt->use_rgb = mt->use_a = true;
	size_t so = mo + (size_t)s32(b, mo + 0x28), dl = mo + (size_t)s32(b, mo + 0x3C);
	int ns = (int)u8(b, mo + 0x16), ntex = (int)u32(b, mo + 0x2C);
	if (lim < 0x400 || so == mo || so + 0x20 > b->n || ns < 1 || ns > 16)
		return -1;
	GxState g;
	memset(&g, 0, sizeof g);
	for (int i = 0; i < 8; i++) g.texsrc[i] = 5 + i;
	gx_scan(b, so + 0x20, so + u32(b, so), &g);
	if (dl != mo)
		gx_scan(b, dl, dl + 0x180, &g);
	if (g.have41) {
		mt->has_blend = true;
		mt->blend = g.bp[0x41] & 1;
		mt->bsrc = (g.bp[0x41] >> 8) & 7;
		mt->bdst = (g.bp[0x41] >> 5) & 7;
	}
	mt->fog = b->d[mo + 0x1E] == 1;
	mt->zwrite = !g.have40 || (g.bp[0x40] & 16);
	read_lights(b, mo, ntex, &g, ns, mt);

	int stage = -1, layer = -1;
	bool shiny = false;
	mt->use_rgb = mt->use_a = mt->tex_alpha = false;
	for (int s = 0; s < ns; s++) {
		uint32_t c = (uint32_t)g.bp[0xC0 + 2 * s], a = (uint32_t)g.bp[0xC1 + 2 * s];
		uint32_t t = (uint32_t)g.bp[0x28 + s / 2] >> (12 * (s & 1));
		int map = (t >> 6) & 1 ? (int)(t & 7) : -1;
		char nm[40];
		bool pic = map >= 0 && map < ntex && layer_name(b, mo, map, nm, sizeof nm);
		if (map >= 0 && map < ntex && !strncmp(nm, "lm_", 3))
			mt->soft_light = true;
		if (map >= 0 && map < ntex && !strncmp(nm, "lm_01", 5))
			mt->light = !strcmp(nm + 5, "mo") ? 'o' : nm[5] && strchr("pebi", nm[5]) && !nm[6] ? nm[5] : 0;
		shiny |= map >= 0 && map < ntex && !strncmp(nm, "turara_env", 10);
		if (pic && stage < 0) {
			stage = s;
			layer = map;
			mt->uvset = g.texsrc[(t >> 3) & 7] >= 5 ? g.texsrc[(t >> 3) & 7] - 5 : 0;
		}
		for (int i = 0; i < 4; i++) {
			int cs = (int)(c >> (4 * i)) & 15, as = (int)(a >> (4 + 3 * i)) & 7;
			mt->use_rgb |= cs == 10;
			mt->use_a |= as == 5;
		}
		// the picture's alpha, unless what it is multiplied with is nothing:
		// alpha = d + (a, b mixed by c)
		int aa = (int)(a >> 13) & 7, ab = (int)(a >> 10) & 7, ac = (int)(a >> 7) & 7, ad = (int)(a >> 4) & 7;
		mt->tex_alpha |= pic && map == layer && (ad == 4 || aa == 4 || (ab == 4 && ac != 7) || (ac == 4 && aa != ab));
	}
	// "1 darkened towards the vertex colour by its alpha": blob shadows
	mt->darken = ((uint32_t)g.bp[0xC0] >> 4 & 0xFFF) == 0xCAB;
	uint32_t first = (uint32_t)g.bp[0xC0] & 0xFFFF, second = (uint32_t)g.bp[0xC2] & 0xFFFF;
	if (stage < 0 && ns == 2 && first == 0x24AF && second == 0x60BF) {
		// World 7's sky: from C0 to C1 by the vertices' colour, and to C2 by their alpha
		mt->grad = true;
		for (int i = 0; i < 9; i++)
			mt->grad_rgb[i / 3][i % 3] = (uint8_t)g.reg[1 + i / 3][i % 3];
		return -2;
	}
	if (ns == 2 && first == 0x24AF && second == 0x18A0 && read_space(b, mo, ntex, &g, mt))
		return mt->layer;
	if (stage < 0) {
		// no picture, only light maps over plain colours (clouds)
		for (int ch = 0; ch < 3; ch++)
			mt->flat[ch] = (uint8_t)(tev_run(b, mo, ntex, &g, ns, -1, ch, 0) * 255.0f + 0.5f);
		if (mt->flat[0] + mt->flat[1] + mt->flat[2] == 0)       // set by the game, or not modelled
			memset(mt->flat, 255, sizeof mt->flat);
		return -2;
	}
	if (can_mix(b, mo, ntex, &g, ns, same_uv, &mt->mixed)) {
		mt->mix = mo;
		mt->tex_alpha = true;
		return layer;
	}
	uint32_t env = (uint32_t)g.bp[0xC0 + 2 * stage];
	mt->add_rgb = (env & 15) == 10;
	uint32_t ks = (uint32_t)g.bp[0xF6 + stage / 2] >> (4 + 10 * (stage & 1));
	for (int ch = 0; ch < 3; ch++)
		for (int e = 0; e < 2; e++) {
			mt->ramp_rgb[e][ch] = (uint8_t)(tev_rgb(&g, env, (int)(ks & 31), ch, (float)e) * 255.0f + 0.5f);
			mt->ramp |= mt->ramp_rgb[e][ch] != (e ? 255 : 0);
		}
	if (shiny) {
		for (int ch = 0; ch < 3; ch++)
			for (int e = 0; e < 2; e++)
				mt->ramp_rgb[e][ch] = (uint8_t)(tev_run(b, mo, ntex, &g, ns, layer, ch, (float)e) * 255.0f + 0.5f);
		mt->ramp = true;
	} else if (!mt->ramp) {
		// a later stage may colour it (ice, rock walls). Only believed when it leaves
		// the picture's bright end alone: elsewhere it is lighting we do not model
		uint8_t late[2][3];
		bool white = true, tinted = false;
		for (int ch = 0; ch < 3; ch++) {
			for (int e = 0; e < 2; e++)
				late[e][ch] = (uint8_t)(tev_run(b, mo, ntex, &g, ns, layer, ch, (float)e) * 255.0f + 0.5f);
			white &= late[1][ch] == 255;
			tinted |= late[0][ch] != 0;
		}
		if (white && tinted && late[0][0] + late[0][1] + late[0][2] < 3 * 255) {
			memcpy(mt->ramp_rgb, late, sizeof late);
			mt->ramp = true;
			if (mt->blend && !mt->tex_alpha && !mt->zwrite)
				mt->see = (uint8_t)(tev_run(b, mo, ntex, &g, ns, layer, 3, 1) * 255.0f + 0.5f);
		}
	}
	// one stage whose alpha is the picture's times a register: a veil that is never solid
	if (ns == 1 && mt->blend && !mt->zwrite && mt->tex_alpha && mt->see == 255) {
		uint32_t al = (uint32_t)g.bp[0xC1];
		int c = (int)(al >> 7) & 7;
		if (((al >> 13) & 7) == 7 && ((al >> 10) & 7) == 4 && c >= 1 && c <= 3 && ((al >> 4) & 7) == 7) {
			float k = tev_run(b, mo, ntex, &g, ns, layer, 3, 1);
			if (k > 0 && k < 1)
				mt->see = (uint8_t)(k * 255.0f + 0.5f);
		}
	}
	read_overs(b, mo, ntex, &g, ns, stage, mt);
	return layer;
}

uint32_t *brres_mix(const Brres *b, const BrMaterial *mt, int *ow, int *oh)
{
	typedef struct { uint32_t *px; int w, h; float su, sv; } Layer;
	Layer L[8];
	memset(L, 0, sizeof L);
	size_t mo = mt->mix, so = mo + (size_t)s32(b, mo + 0x28), dl = mo + (size_t)s32(b, mo + 0x3C);
	int ns = (int)u8(b, mo + 0x16), ntex = (int)u32(b, mo + 0x2C);
	GxState g;
	memset(&g, 0, sizeof g);
	gx_scan(b, so + 0x20, so + u32(b, so), &g);
	if (dl != mo)
		gx_scan(b, dl, dl + 0x180, &g);

	// the layers; the result repeats like the one that is stretched the widest
	float base[2] = { 1e9f, 1e9f };
	bool ok = true;
	for (int i = 0; i < ntex && i < 8 && ok; i++) {
		bool used = false;
		for (int s = 0; s < ns; s++) {
			uint32_t t = (uint32_t)g.bp[0x28 + s / 2] >> (12 * (s & 1));
			used |= ((t >> 6) & 1) && (int)(t & 7) == i;
		}
		char nm[40], pal[40] = "";
		if (!used || !layer_name(b, mo, i, nm, sizeof nm))
			continue;
		size_t t = mo + (size_t)s32(b, mo + 0x30) + 0x34 * (size_t)i;
		if (s32(b, t + 4))
			name_at(b, t + (size_t)s32(b, t + 4), pal, sizeof pal);
		int fmt, pf, pn;
		const uint8_t *px, *pd;
		if (!brres_texture(b, nm, &fmt, &L[i].w, &L[i].h, &px) || L[i].w > 1024 || L[i].h > 1024 ||
		    !(L[i].px = malloc((size_t)L[i].w * (size_t)L[i].h * 4))) {
			ok = false;
			break;
		}
		if (fmt == GX_C4 || fmt == GX_C8)
			ok = brres_palette(b, pal[0] ? pal : nm, &pf, &pn, &pd) && gx_decode_pal(fmt, px, L[i].w, L[i].h, pf, pd, pn, L[i].px);
		else
			ok = gx_decode(fmt, px, L[i].w, L[i].h, L[i].px);
		L[i].su = f32(b, mo + 0x1B0 + 0x14 * (size_t)i);
		L[i].sv = f32(b, mo + 0x1B4 + 0x14 * (size_t)i);
		if (L[i].su < base[0]) base[0] = L[i].su;
		if (L[i].sv < base[1]) base[1] = L[i].sv;
	}
	int w = 8, h = 8;
	for (int i = 0; i < 8; i++)
		if (L[i].px) {
			while (w < 512 && (float)w < (float)L[i].w * L[i].su / base[0]) w <<= 1;
			while (h < 512 && (float)h < (float)L[i].h * L[i].sv / base[1]) h <<= 1;
		}
	uint32_t *out = ok ? malloc((size_t)w * (size_t)h * 4) : NULL;

	// the stages, unpacked once: this runs for every pixel
	typedef struct { int c[4], a[4], map, sw[4], bias[2], sub[2], clamp[2], dst[2]; float scale[2], k[4]; } Stage;
	Stage S[16];
	static const float scales[4] = { 1.0f, 2.0f, 4.0f, 0.5f };
	int light = main_light(b, mo, ntex);
	for (int s = 0; s < ns && s < 16; s++) {
		uint32_t e[2] = { (uint32_t)g.bp[0xC0 + 2 * s], (uint32_t)g.bp[0xC1 + 2 * s] };
		uint32_t od = (uint32_t)g.bp[0x28 + s / 2] >> (12 * (s & 1));
		uint32_t ks = (uint32_t)g.bp[0xF6 + s / 2] >> (4 + 10 * (s & 1));
		Stage *q = &S[s];
		q->map = (od >> 6) & 1 ? (int)(od & 7) : -1;
		if (q->map >= 0 && !L[q->map].px) {      // -2: full on, -3: off (as in tev_run)
			char nm[40] = "";
			if (q->map < ntex)
				layer_name(b, mo, q->map, nm, sizeof nm);
			q->map = !strncmp(nm, "lm_", 3) ? (q->map == light ? -2 : -3) : !strncmp(nm, "texMask", 7) ? -2 : -3;
		}
		for (int i = 0; i < 4; i++) {
			q->c[i] = (int)(e[0] >> (12 - 4 * i)) & 15;
			q->a[i] = (int)(e[1] >> (13 - 3 * i)) & 7;
			q->k[i] = konst(&g, i < 3 ? (int)(ks & 31) : (int)((ks >> 5) & 31), i);
		}
		uint32_t tab = (e[1] >> 2) & 3, lo = (uint32_t)g.bp[0xF6 + 2 * tab], hi = (uint32_t)g.bp[0xF7 + 2 * tab];
		q->sw[0] = lo & 3; q->sw[1] = (lo >> 2) & 3; q->sw[2] = hi & 3; q->sw[3] = (hi >> 2) & 3;
		for (int k = 0; k < 2; k++) {
			q->bias[k] = (int)(e[k] >> 16) & 3;
			q->sub[k] = (int)(e[k] >> 18) & 1;
			q->clamp[k] = (int)(e[k] >> 19) & 1;
			q->scale[k] = scales[(e[k] >> 20) & 3];
			q->dst[k] = (int)(e[k] >> 22) & 3;
		}
	}
	// A row at a time: what each stage reads is looked up once for all of it, and what
	// is left is one short sum. (A pixel at a time took seconds for a world map.)
	typedef float Row[512];
	enum { REG = 0, TEX = 16, RES = 48, ONE = 52, ZERO, HALF, K0, ROWS = K0 + 4 };
	Row *R = out ? malloc(ROWS * sizeof(Row)) : NULL;
	int *col = R ? malloc(8 * 512 * sizeof(int)) : NULL;
	if (!col) {
		free(out);
		out = NULL;
	}
	float byte[256];
	for (int i = 0; i < 256; i++)
		byte[i] = (float)i / 255.0f;
	for (int i = 0; col && i < 8; i++)
		for (int x = 0; L[i].px && x < w; x++)
			col[i * 512 + x] = (int)(((float)x + 0.5f) / (float)w * L[i].su / base[0] * (float)L[i].w) % L[i].w;
	for (int x = 0; col && x < w; x++)
		R[ONE][x] = 1.0f, R[ZERO][x] = 0.0f, R[HALF][x] = 0.5f;
	for (int y = 0; col && y < h; y++) {
		for (int i = 0; i < 4; i++)
			for (int c = 0; c < 4; c++) {
				float v = i ? (float)g.reg[i][c] / 255.0f : 0.0f;
				for (int x = 0; x < w; x++)
					R[REG + 4 * i + c][x] = v;
			}
		for (int i = 0; i < 8; i++) {
			if (!L[i].px)
				continue;
			int py = (int)(((float)y + 0.5f) / (float)h * L[i].sv / base[1] * (float)L[i].h) % L[i].h;
			const uint32_t *src = L[i].px + py * L[i].w;
			float *t0 = R[TEX + 4 * i], *t1 = R[TEX + 4 * i + 1], *t2 = R[TEX + 4 * i + 2], *t3 = R[TEX + 4 * i + 3];
			for (int x = 0; x < w; x++) {
				uint32_t c = src[col[i * 512 + x]];
				t0[x] = byte[c >> 24];
				t1[x] = byte[(c >> 16) & 255];
				t2[x] = byte[(c >> 8) & 255];
				t3[x] = byte[c & 255];
			}
		}
		for (int s = 0; s < ns && s < 16; s++) {
			const Stage *q = &S[s];
			const float *t[4];
			for (int k = 0; k < 4; k++) {
				t[k] = q->map >= 0 ? R[TEX + 4 * q->map + q->sw[k]] : q->map == -3 && k < 3 ? R[ZERO] : R[ONE];
				for (int x = 0; x < w; x++)
					R[K0 + k][x] = q->k[k];
			}
			for (int ch = 0; ch < 4; ch++) {
				const float *v[4];
				for (int i = 0; i < 4; i++) {
					int c = ch < 3 ? q->c[i] : q->a[i];
					if (ch < 3)
						v[i] = c < 8 ? R[REG + 4 * (c >> 1) + (c & 1 ? 3 : ch)] : c == 8 ? t[ch] : c == 9 ? t[3]
						     : c == 13 ? R[HALF] : c == 14 ? R[K0 + ch] : c == 15 ? R[ZERO] : R[ONE];
					else
						v[i] = c < 4 ? R[REG + 4 * c + 3] : c == 4 ? t[3] : c == 6 ? R[K0 + 3] : c == 7 ? R[ZERO] : R[ONE];
				}
				int k = ch == 3;
				float bias = q->bias[k] == 1 ? 0.5f : q->bias[k] == 2 ? -0.5f : 0.0f, scale = q->scale[k];
				float sign = q->sub[k] ? -1.0f : 1.0f, lo = q->clamp[k] ? 0.0f : -1e9f, hi = q->clamp[k] ? 1.0f : 1e9f;
				const float *va = v[0], *vb = v[1], *vc = v[2], *vd = v[3];
				float *res = R[RES + ch];
				if (q->bias[k] == 3 || (va == vb && va == R[ZERO] && bias == 0 && scale == 1.0f))
					for (int x = 0; x < w; x++) {
						float o = vd[x];
						res[x] = o < lo ? lo : o > hi ? hi : o;
					}
				else
					for (int x = 0; x < w; x++) {
						float o = (vd[x] + sign * (va[x] * (1.0f - vc[x]) + vb[x] * vc[x]) + bias) * scale;
						res[x] = o < lo ? lo : o > hi ? hi : o;
					}
			}
			for (int ch = 0; ch < 4; ch++)
				memcpy(R[REG + 4 * q->dst[ch == 3] + ch], R[RES + ch], (size_t)w * sizeof(float));
		}
		for (int x = 0; x < w; x++) {
			uint32_t c = 0;
			for (int k = 0; k < 4; k++) {
				float v = R[REG + k][x];
				c = c << 8 | (uint32_t)((v < 0 ? 0 : v > 1 ? 1 : v) * 255.0f + 0.5f);
			}
			out[y * w + x] = c;
		}
	}
	free(col);
	free(R);
	for (int i = 0; i < 8; i++)
		free(L[i].px);
	*ow = w;
	*oh = h;
	return out;
}

static void set_normal(int8_t out[3], const float v[3])
{
	float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
	for (int c = 0; c < 3; c++)
		out[c] = l > 1e-6f ? (int8_t)lrintf(v[c] / l * 127.0f) : c == 2 ? 127 : 0;
}

// Colour i of the colour array at co (0: none) as this material uses it.
static void vert_color(const Brres *b, const BrMaterial *mt, size_t co, int i, uint8_t out[4])
{
	uint8_t c[4];
	memcpy(c, mt->color, 4);
	if (co && i >= 0 && i < (int)u16(b, co + 0x1E)) {
		uint32_t fmt = u32(b, co + 0x18);
		size_t p = co + u32(b, co + 8) + (size_t)i * u8(b, co + 0x1C);
		uint8_t v[4] = { 255, 255, 255, 255 };
		uint32_t w;
		switch (fmt) {
		case 0:
			w = (uint32_t)u16(b, p);
			v[0] = (uint8_t)((w >> 11) * 255 / 31); v[1] = (uint8_t)(((w >> 5) & 63) * 255 / 63); v[2] = (uint8_t)((w & 31) * 255 / 31);
			break;
		case 3:
			w = (uint32_t)u16(b, p);
			for (int k = 0; k < 4; k++) v[k] = (uint8_t)(((w >> (12 - 4 * k)) & 15) * 17);
			break;
		case 4:
			w = u32(b, p) >> 8;
			for (int k = 0; k < 4; k++) v[k] = (uint8_t)(((w >> (18 - 6 * k)) & 63) * 255 / 63);
			break;
		default:       // 1 RGB, 2 RGBX, 5 RGBA
			for (int k = 0; k < (fmt == 5 ? 4 : 3); k++) v[k] = (uint8_t)u8(b, p + (size_t)k);
		}
		if (mt->vtx_rgb) memcpy(c, v, 3);
		if (mt->vtx_a) c[3] = v[3];
	}
	if (mt->grad) {
		for (int k = 0; k < 3; k++) {
			int near = mt->grad_rgb[0][k] + (mt->grad_rgb[1][k] - mt->grad_rgb[0][k]) * c[k] / 255;
			out[k] = (uint8_t)(mt->grad_rgb[2][k] + (near - mt->grad_rgb[2][k]) * c[3] / 255);
		}
		out[3] = 255;
		return;
	}
	for (int k = 0; k < 3; k++)
		if (mt->vtx_gain[k] > 0)
			c[k] = (uint8_t)fminf((float)c[k] * mt->vtx_gain[k], 255);
	if (mt->darken) {
		for (int k = 0; k < 3; k++) c[k] = (uint8_t)(255 - (255 - c[k]) * c[3] / 255);
		c[3] = 255;
	}
	if (!mt->use_rgb) c[0] = c[1] = c[2] = 255;
	if (!mt->use_a) c[3] = 255;
	c[3] = (uint8_t)(c[3] * mt->see / 255);
	if (!mt->darken)
		for (int k = 0; k < 3; k++) c[k] = (uint8_t)(c[k] * mt->flat[k] / 255);
	memcpy(out, c, 4);
}

// A bigger block in place of *p. False: no memory, and *p stays as it was.
static bool grow(void *p, size_t size)
{
	void **at = p, *q = realloc(*at, size);
	if (q)
		*at = q;
	return q != NULL;
}

// How many triangle vertices a display list makes; stride: bytes for one of its vertices.
static size_t list_verts(const Brres *b, size_t p, size_t end, size_t stride)
{
	size_t n = 0;
	while (p < end) {
		unsigned op = u8(b, p), prim = op & 0xF8;
		if (op == 0x00) {
			p++;
		} else if (op == 0x20 || op == 0x28 || op == 0x30 || op == 0x38) {
			p += 5;
		} else if (prim == 0x80 || prim == 0x90 || prim == 0x98 || prim == 0xA0) {
			size_t cnt = u16(b, p + 1);
			p += 3 + cnt * stride;
			n += prim == 0x80 ? cnt / 4 * 6 : prim == 0x90 ? cnt / 3 * 3 : cnt > 2 ? (cnt - 2) * 3 : 0;
		} else {
			break;
		}
	}
	return n;
}

// NULL as well when there is no memory for it.
// How one UV set follows from another: least squares over the vertices that have both.
typedef struct { double a[3][3], y[3][2], yy; int n; } Fit;

static bool fit_solve(const Fit *f, float out[6])
{
	const double (*a)[3] = f->a;
	double inv[3][3], det = 0;
	for (int r = 0; r < 3; r++)
		for (int c = 0; c < 3; c++)
			inv[c][r] = a[(r + 1) % 3][(c + 1) % 3] * a[(r + 2) % 3][(c + 2) % 3] -
			            a[(r + 1) % 3][(c + 2) % 3] * a[(r + 2) % 3][(c + 1) % 3];
	for (int c = 0; c < 3; c++)
		det += a[0][c] * inv[c][0];
	if (f->n < 3 || fabs(det) < 1e-12 * a[0][0] * a[1][1] * a[2][2] || det == 0)
		return false;
	double left = f->yy;
	for (int c = 0; c < 2; c++)
		for (int r = 0; r < 3; r++) {
			double v = 0;
			for (int k = 0; k < 3; k++)
				v += inv[r][k] / det * f->y[k][c];
			out[c * 3 + r] = (float)v;
			left -= v * f->y[r][c];
		}
	return left < 0.002 * f->n;                   // about a thirtieth of the picture off, at most
}

BrModel *brmodel_load(const Brres *b, const char *name)
{
	size_t g = root_group(b, "3DModels(NW4R)");
	size_t off = g ? group_find(b, g, name) : 0;
	if (!off)
		return NULL;
	uint32_t ver = u32(b, off + 8);
	int nsec = ver == 9 || ver == 10 ? 11 : ver == 11 ? 14 : 0;
	if (!nsec)
		return NULL;
	int32_t secs[14];
	for (int i = 0; i < nsec; i++)
		secs[i] = s32(b, off + 0x10 + 4 * i);
	size_t hdr = off + 0x10 + 4 * (size_t)nsec + 4;
	size_t mtx_tab = hdr + u32(b, hdr + 0x24);

	BrModel *m = calloc(1, sizeof *m);
	if (!m)
		return NULL;
	typedef struct { int mat, obj, bone; bool xlu; } Draw;
	Draw *draws = NULL;
	Arr *nrms = NULL, *vtx = NULL, *uvs = NULL;
	RawBone *raw = NULL;
	Fit *fits = NULL;
	int (*vx)[5] = NULL, (*tri)[3] = NULL;       // a primitive's vertices (place, picture, normal, matrix, colour), its triangles
	m->br = b;
	snprintf(m->name, sizeof m->name, "%s", name);

	// matrix id -> node
	int n = (int)u32(b, mtx_tab);
	if (n < 0 || n > 4096) n = 0;
	m->nmtx = n;
	m->mtx_to_node = calloc(n ? n : 1, sizeof(int));
	if (!m->mtx_to_node)
		goto fail;
	for (int i = 0; i < n; i++)
		m->mtx_to_node[i] = s32(b, mtx_tab + 4 + 4 * (size_t)i);

	// bones, sorted by index
	size_t bg = secs[1] ? off + secs[1] : 0;
	int nb = bg ? (int)group_count(b, bg) : 0;
	raw = calloc(nb ? nb : 1, sizeof *raw);
	m->bones = calloc(nb ? nb : 1, sizeof *m->bones);
	if (!raw || !m->bones)
		goto fail;
	for (int i = 0; i < nb; i++) {
		char nm[64];
		size_t bo = group_entry(b, bg, (unsigned)i, nm, sizeof nm);
		memcpy(raw[i].name, nm, sizeof nm);
		raw[i].off = bo;
		raw[i].index = (int)u32(b, bo + 0x0C);
		raw[i].mtx_id = (int)u32(b, bo + 0x10);
		int p = s32(b, bo + 0x5C);
		raw[i].parent_off = p ? bo + p : 0;
	}
	qsort(raw, (size_t)nb, sizeof *raw, cmp_raw);
	m->nbones = nb;
	for (int i = 0; i < nb; i++) {
		BrBone *bn = &m->bones[i];
		size_t bo = raw[i].off;
		snprintf(bn->name, sizeof bn->name, "%.39s", raw[i].name);
		for (int k = 0; k < 3; k++) {
			bn->s[k] = f32(b, bo + 0x20 + 4 * k);
			bn->r[k] = f32(b, bo + 0x2C + 4 * k);
			bn->t[k] = f32(b, bo + 0x38 + 4 * k);
		}
		bn->own_size = u32(b, bo + 0x14) & 0x20;
		M34 inv = m34_read(b, bo + 0xA0);
		memcpy(bn->inv, inv.m, sizeof bn->inv);
		bn->parent = -1;
		for (int k = 0; k < nb; k++)
			if (raw[i].parent_off && raw[k].off == raw[i].parent_off) {
				bn->parent = k;
				break;
			}
		if (bn->parent >= i)       // parents must come first
			bn->parent = -1;
	}
	free(raw);
	raw = NULL;

	// definitions: NodeMix (envelopes) and the draw lists
	size_t dg = secs[0] ? off + secs[0] : 0;
	size_t nodemix = dg ? group_find(b, dg, "NodeMix") : 0;
	int cap_mid = 4096;   // matrix ids: bones first, then one per envelope
	m->nmid = cap_mid;
	m->env_first = calloc(cap_mid, sizeof(int));
	m->env_n = calloc(cap_mid, sizeof(int));
	int ecap = 64, en = 0;
	m->env_node = malloc(ecap * sizeof(int));
	m->env_w = malloc(ecap * sizeof(float));
	if (!m->env_first || !m->env_n || !m->env_node || !m->env_w)
		goto fail;
	if (nodemix) {
		size_t p = nodemix;
		for (int guard = 0; guard < 8192; guard++) {
			unsigned op = u8(b, p);
			if (op == 0x01)
				break;
			if (op == 0x03) {
				int mid = (int)u16(b, p + 1);
				int cnt = (int)u8(b, p + 3);
				size_t q = p + 4;
				if (mid >= 0 && mid < cap_mid) {
					m->env_first[mid] = en;
					m->env_n[mid] = cnt;
				}
				for (int k = 0; k < cnt; k++, q += 6) {
					if (en >= ecap) {
						ecap *= 2;
						if (!grow(&m->env_node, ecap * sizeof(int)) || !grow(&m->env_w, ecap * sizeof(float)))
							goto fail;
					}
					m->env_node[en] = (int)u16(b, q);
					m->env_w[en] = f32(b, q + 2);
					en++;
				}
				p = q;
			} else if (op == 0x05) {
				p += 5;
			} else {
				break;   // unknown op: stop with what we have
			}
		}
	}

	// draws
	int ndraw = 0;
	static const char *const dkeys[2] = { "DrawOpa", "DrawXlu" };
	for (int k = 0; k < 2; k++) {
		size_t p = dg ? group_find(b, dg, dkeys[k]) : 0;
		while (p && u8(b, p) == 0x04 && ndraw < 4096) {
			if (!grow(&draws, (size_t)(ndraw + 1) * sizeof *draws))
				goto fail;
			draws[ndraw].mat = (int)u16(b, p + 1);
			draws[ndraw].obj = (int)u16(b, p + 3);
			draws[ndraw].bone = (int)u16(b, p + 5);
			draws[ndraw].xlu = k == 1;
			ndraw++;
			p += 8;
		}
	}

	// vertex arrays
	size_t vg[3] = { secs[2] ? off + secs[2] : 0, secs[3] ? off + secs[3] : 0, secs[5] ? off + secs[5] : 0 };
	int nnrm = vg[1] ? (int)group_count(b, vg[1]) : 0;
	nrms = calloc(nnrm ? nnrm : 1, sizeof(Arr));
	if (!nrms)
		goto fail;
	for (int i = 0; i < nnrm; i++) {
		char nm[64];
		arr_read(b, group_entry(b, vg[1], (unsigned)i, nm, sizeof nm), 1, &nrms[i]);
	}
	size_t cg = secs[4] ? off + secs[4] : 0;
	int nclr = cg ? (int)group_count(b, cg) : 0;
	int nvtx = vg[0] ? (int)group_count(b, vg[0]) : 0;
	int nuv = vg[2] ? (int)group_count(b, vg[2]) : 0;
	vtx = calloc(nvtx ? nvtx : 1, sizeof(Arr));
	uvs = calloc(nuv ? nuv : 1, sizeof(Arr));
	if (!vtx || !uvs)
		goto fail;
	for (int i = 0; i < nvtx; i++) {
		char nm[64];
		arr_read(b, group_entry(b, vg[0], (unsigned)i, nm, sizeof nm), 0, &vtx[i]);
	}
	for (int i = 0; i < nuv; i++) {
		char nm[64];
		arr_read(b, group_entry(b, vg[2], (unsigned)i, nm, sizeof nm), 2, &uvs[i]);
	}

	// materials and objects
	size_t mg = secs[8] ? off + secs[8] : 0;
	size_t og = secs[10] ? off + secs[10] : 0;
	m->nmats = mg ? (int)group_count(b, mg) : 0;
	int nobj = og ? (int)group_count(b, og) : 0;
	m->mats = calloc(m->nmats ? m->nmats : 1, sizeof *m->mats);
	if (!m->mats)
		goto fail;
	for (int i = 0; i < m->nmats; i++) {
		BrMaterial *mt = &m->mats[i];
		size_t mo = group_entry(b, mg, (unsigned)i, mt->name, sizeof mt->name);
		uint32_t ntex = u32(b, mo + 0x2C);
		int32_t lo = s32(b, mo + 0x30);
		size_t lim = u32(b, mo);
		// UV sets that are the same coordinates in everything drawn with this
		int same_uv[8];
		for (int t = 0; t < 8; t++) {
			same_uv[t] = t;
			for (int f = 0; f < t && same_uv[t] == t; f++) {
				bool same = true;
				for (int di = 0; di < ndraw && same; di++) {
					if (draws[di].mat != i || draws[di].obj < 0 || draws[di].obj >= nobj)
						continue;
					char nm[64];
					size_t o = group_entry(b, og, (unsigned)draws[di].obj, nm, sizeof nm);
					same = s16(b, o + 0x50 + 2 * (size_t)t) == s16(b, o + 0x50 + 2 * (size_t)f);
				}
				if (same)
					same_uv[t] = f;
			}
		}
		int layer = read_shader(b, mo, lim, mt, same_uv);
		if (ntex && lo && layer != -2) {
			size_t t = mo + lo + 0x34 * (size_t)(layer > 0 ? layer : 0);
			name_at(b, t + (size_t)s32(b, t), mt->tex, sizeof mt->tex);
			// Map roads put an alpha mask ("texMask...") in layer 0 and the real
			// picture in layer 1; the mask alone would draw the road white.
			if (layer < 0 && !strncmp(mt->tex, "texMask", 7) && ntex > 1) {
				t += 0x34;
				name_at(b, t + (size_t)s32(b, t), mt->tex, sizeof mt->tex);
			}
			if (s32(b, t + 4))
				name_at(b, t + (size_t)s32(b, t + 4), mt->pal, sizeof mt->pal);
			mt->wrap_s = (int)u32(b, t + 0x18);
			mt->wrap_t = (int)u32(b, t + 0x1C);
		}
		size_t srt = mo + 0x1B0 + 0x14 * (size_t)(layer > 0 ? layer : 0);
		mt->layer = layer > 0 ? layer : 0;
		mt->color[0] = mt->color[1] = mt->color[2] = mt->color[3] = 255;
		mt->tsrt[0] = mt->tsrt[1] = 1.0f; mt->tsrt[2] = mt->tsrt[3] = mt->tsrt[4] = 0.0f;
		if (lim >= 0x1C4 && mo + 0x1C4 <= b->n)
			for (int k = 0; k < 5; k++) mt->tsrt[k] = f32(b, srt + (size_t)k * 4);
		if (mt->mix)                   // brres_mix lays it out like the layer stretched the widest
			for (int l = 0; l < (int)ntex && l < 8; l++) {
				float su = f32(b, mo + 0x1B0 + 0x14 * (size_t)l), sv = f32(b, mo + 0x1B4 + 0x14 * (size_t)l);
				size_t t = mo + (size_t)lo + 0x34 * (size_t)l;
				if (!(mt->mixed >> l & 1))
					continue;
				if (su < mt->tsrt[0]) {
					mt->tsrt[0] = su;
					mt->wrap_s = (int)u32(b, t + 0x18);
				}
				if (sv < mt->tsrt[1]) {
					mt->tsrt[1] = sv;
					mt->wrap_t = (int)u32(b, t + 0x1C);
				}
			}
		if (lim >= 0x3F8 && mo + 0x3F8 <= b->n)
			memcpy(mt->color, b->d + mo + 0x3F4, 4);
		// light channel: does the colour come from the vertices?
		if (lim >= 0x404 && mo + 0x404 <= b->n) {
			mt->vtx_rgb = u32(b, mo + 0x3FC) & 1;
			mt->vtx_a = u32(b, mo + 0x400) & 1;
		}
		if (lim > 0x2000) lim = 0x2000;
		for (size_t k = 0; k + 5 <= lim && mo + k + 5 <= b->n; k++) {
			if (b->d[mo + k] == 0x61 && b->d[mo + k + 1] == 0xF3) {
				uint32_t v = (uint32_t)b->d[mo + k + 2] << 16 | b->d[mo + k + 3] << 8 | b->d[mo + k + 4];
				mt->has_alpha_cmp = true;
				mt->acomp0 = (v >> 16) & 7;
				mt->aref0 = v & 255;
				mt->acomp1 = (v >> 19) & 7;
				mt->aref1 = (v >> 8) & 255;
				mt->aop = (v >> 22) & 3;
				break;
			}
		}
		// neither blended nor tested: the picture's alpha does nothing
		if (mt->has_blend && !mt->blend && (!mt->has_alpha_cmp || (mt->acomp0 == 7 && mt->acomp1 == 7)))
			mt->tex_alpha = false;
	}

	// decode every draw's display list into triangles. They are counted first: the meshes
	// are big, and one that grows needs room for its old and its new self at once.
	size_t most = 0, vn = 0;
	for (int di = 0; di < ndraw; di++) {
		if (draws[di].obj < 0 || draws[di].obj >= nobj || draws[di].mat < 0 || draws[di].mat >= m->nmats)
			continue;
		char nm[64];
		size_t o = group_entry(b, og, (unsigned)draws[di].obj, nm, sizeof nm), stride = 0;
		uint32_t lo = u32(b, o + 0x0C), hi = u32(b, o + 0x10);
		for (int k = 0; k < 9; k++)
			stride += lo >> k & 1;
		for (int k = 0; k < 12; k++) {
			unsigned kind = k < 4 ? lo >> (9 + 2 * k) & 3 : hi >> (2 * (k - 4)) & 3;
			stride += kind == 3 ? 2 : kind != 0;
		}
		size_t p = o + 0x24 + (size_t)s32(b, o + 0x2C), end = p + u32(b, o + 0x24);
		most += list_verts(b, p, end > b->n ? b->n : end, stride);
	}
	if (!most)
		most = 1;
	float *src = m->src = malloc(most * 3 * sizeof(float));
	float *uv = m->uv = malloc(most * 2 * sizeof(float));
	int8_t *nrm = m->nrm = malloc(most * 3);
	uint8_t *clr = m->clr = malloc(most * 4);
	int *mix = m->mix = malloc(most * sizeof(int));
	int skin_cap = 16;
	m->skin_id = malloc(skin_cap * sizeof(int));
	m->nskin = 0;
	m->parts = calloc(ndraw ? ndraw : 1, sizeof *m->parts);
	if (!src || !uv || !nrm || !clr || !mix || !m->skin_id || !m->parts)
		goto fail;
	m->nparts = 0;
	int overs = 0;
	for (int i = 0; i < m->nmats; i++)
		overs += m->mats[i].nover;
	if (overs && !(fits = calloc((size_t)m->nmats * 2, sizeof *fits)))
		goto fail;

	for (int di = 0; di < ndraw; di++) {
		if (draws[di].obj < 0 || draws[di].obj >= nobj || draws[di].mat < 0 || draws[di].mat >= m->nmats)
			continue;
		char nm[64];
		size_t o = group_entry(b, og, (unsigned)draws[di].obj, nm, sizeof nm);
		int single = s32(b, o + 8);
		uint32_t vcd_lo = u32(b, o + 0x0C), vcd_hi = u32(b, o + 0x10);
		size_t prim_size = u32(b, o + 0x24);
		size_t prim_off = o + 0x24 + (size_t)s32(b, o + 0x2C);
		int pos_i = s16(b, o + 0x48), nrm_i = s16(b, o + 0x4A);
		const BrMaterial *mt = &m->mats[draws[di].mat];
		int uvset = mt->uvset;
		if (uvset && (uvset > 7 || s16(b, o + 0x50 + 2 * (size_t)uvset) < 0)) uvset = 0;
		int uv_i = s16(b, o + 0x50 + 2 * (size_t)uvset);
		// vertex colours: an array of any GX colour format
		int clr_i = s16(b, o + 0x4C);
		size_t co = clr_i >= 0 && clr_i < nclr ? group_entry(b, cg, (unsigned)clr_i, nm, sizeof nm) : 0;

		enum { A_PNMTX, A_TEXMTX, A_POS, A_NRM, A_CLR, A_UV0, A_OTHER };
		bool vc = false;
		struct { int type, kind, set; } attrs[24];
		memset(attrs, 0, sizeof attrs);
		int na = 0;
		if (vcd_lo & 1) attrs[na].type = A_PNMTX, attrs[na++].kind = 1;
		for (int t = 0; t < 8; t++)
			if (vcd_lo & (1u << (t + 1))) attrs[na].type = A_TEXMTX, attrs[na++].kind = 1;
		static const int shifts[4] = { 9, 11, 13, 15 };
		static const int types[4] = { A_POS, A_NRM, A_CLR, A_OTHER };
		for (int k = 0; k < 4; k++) {
			int kind = (vcd_lo >> shifts[k]) & 3;
			if (kind) attrs[na].type = types[k], attrs[na++].kind = kind;
			if (k == 2 && kind) vc = co != 0;
		}
		for (int t = 0; t < 8; t++) {
			int kind = (vcd_hi >> (2 * t)) & 3;
			if (kind) attrs[na].type = t == uvset ? A_UV0 : A_OTHER, attrs[na].set = t + 1, attrs[na++].kind = kind;
		}

		int slot_mtx[64];
		for (int i = 0; i < 64; i++) slot_mtx[i] = -1;
		int first = (int)vn;

		size_t p = prim_off, end = prim_off + prim_size;
		if (end > b->n) end = b->n;
		while (p < end) {
			unsigned op = u8(b, p);
			if (op == 0x00) { p++; continue; }
			if (op == 0x20 || op == 0x28 || op == 0x30 || op == 0x38) {
				int idx = (int)u16(b, p + 1), addr = (int)u16(b, p + 3);
				if (op == 0x20) {
					int slot = (addr & 0xFFF) / 12;
					if (slot >= 0 && slot < 64)
						slot_mtx[slot] = idx;
				}
				p += 5;
				continue;
			}
			unsigned prim = op & 0xF8;
			if (prim == 0x80 || prim == 0x90 || prim == 0x98 || prim == 0xA0) {
				int cnt = (int)u16(b, p + 1);
				p += 3;
				vx = malloc((size_t)(cnt ? cnt : 1) * sizeof *vx);
				tri = malloc((size_t)(cnt + 2) * sizeof *tri);
				if (!vx || !tri)
					goto fail;
				for (int i = 0; i < cnt; i++) {
					int pn = 0, pi = 0, ni = -1, ui = -1, ci = -1, oi[2] = { -1, -1 };
					bool have_pn = false;
					for (int a = 0; a < na; a++) {
						int val;
						if (attrs[a].kind == 3) { val = (int)u16(b, p); p += 2; }
						else { val = (int)u8(b, p); p += 1; }
						for (int k = 0; k < mt->nover; k++)
							if (attrs[a].set == mt->over[k].uvset + 1) oi[k] = val;
						if (attrs[a].type == A_PNMTX) pn = val, have_pn = true;
						else if (attrs[a].type == A_POS) pi = val;
						else if (attrs[a].type == A_NRM) ni = val;
						else if (attrs[a].type == A_UV0) ui = val;
						else if (attrs[a].type == A_CLR) ci = val;
					}
					int mid = single;
					if (single < 0) {
						int slot = have_pn ? pn / 3 : 0;
						mid = slot >= 0 && slot < 64 ? slot_mtx[slot] : -1;
					}
					vx[i][0] = pi; vx[i][1] = ui; vx[i][2] = ni; vx[i][3] = mid; vx[i][4] = ci;
					for (int k = 0; k < mt->nover; k++) {
						int set = s16(b, o + 0x50 + 2 * (size_t)mt->over[k].uvset);
						if (uv_i < 0 || uv_i >= nuv || ui < 0 || set < 0 || set >= nuv || oi[k] < 0 ||
						    uvs[uv_i].ncomp < 2 || uvs[set].ncomp < 2)
							continue;
						double q[3] = { arr_get(b, &uvs[uv_i], ui, 0) * mt->tsrt[0] + mt->tsrt[3],
						                arr_get(b, &uvs[uv_i], ui, 1) * mt->tsrt[1] + mt->tsrt[4], 1.0 };
						Fit *f = &fits[draws[di].mat * 2 + k];
						for (int r = 0; r < 3; r++)
							for (int c = 0; c < 3; c++)
								f->a[r][c] += q[r] * q[c];
						for (int c = 0; c < 2; c++) {
							double y = arr_get(b, &uvs[set], oi[k], c);
							for (int r = 0; r < 3; r++)
								f->y[r][c] += q[r] * y;
							f->yy += y * y;
						}
						f->n++;
					}
				}
				// triangle index lists
				int ntri = 0;
				if (prim == 0x90) {
					for (int i = 0; i + 2 < cnt; i += 3) { tri[ntri][0] = i; tri[ntri][1] = i + 1; tri[ntri][2] = i + 2; ntri++; }
				} else if (prim == 0x98) {
					for (int i = 0; i + 2 < cnt; i++) {
						if (i & 1) { tri[ntri][0] = i + 1; tri[ntri][1] = i; tri[ntri][2] = i + 2; }
						else { tri[ntri][0] = i; tri[ntri][1] = i + 1; tri[ntri][2] = i + 2; }
						ntri++;
					}
				} else if (prim == 0xA0) {
					for (int i = 1; i + 1 < cnt; i++) { tri[ntri][0] = 0; tri[ntri][1] = i; tri[ntri][2] = i + 1; ntri++; }
				} else {
					for (int i = 0; i + 3 < cnt; i += 4) {
						tri[ntri][0] = i; tri[ntri][1] = i + 1; tri[ntri][2] = i + 2; ntri++;
						tri[ntri][0] = i; tri[ntri][1] = i + 2; tri[ntri][2] = i + 3; ntri++;
					}
				}
				for (int t = 0; t < ntri; t++) {
					for (int k = 0; k < 3; k++) {
						int vi = tri[t][k];
						if (vn >= most)
							break;              // cannot be: it was counted
						float x = 0, y = 0, z = 0, u = 0, v = 0;
						if (pos_i >= 0 && pos_i < nvtx) {
							x = arr_get(b, &vtx[pos_i], vx[vi][0], 0);
							y = arr_get(b, &vtx[pos_i], vx[vi][0], 1);
							z = vtx[pos_i].ncomp > 2 ? arr_get(b, &vtx[pos_i], vx[vi][0], 2) : 0.0f;
						}
						if (uv_i >= 0 && uv_i < nuv && vx[vi][1] >= 0) {
							u = arr_get(b, &uvs[uv_i], vx[vi][1], 0);
							v = uvs[uv_i].ncomp > 1 ? arr_get(b, &uvs[uv_i], vx[vi][1], 1) : 0.0f;
						}
						// the skin matrix slot for this vertex's matrix id
						int mid = vx[vi][3], si = -1;
						for (int s = 0; s < m->nskin; s++)
							if (m->skin_id[s] == mid) { si = s; break; }
						if (si < 0) {
							if (m->nskin >= skin_cap) {
								skin_cap *= 2;
								if (!grow(&m->skin_id, skin_cap * sizeof(int)))
									goto fail;
							}
							si = m->nskin;
							m->skin_id[m->nskin++] = mid;
						}
						src[vn * 3] = x; src[vn * 3 + 1] = y; src[vn * 3 + 2] = z;
						{
							const float *ts = m->mats[draws[di].mat].tsrt;
							if (mt->on_screen) {       // as the map's camera sees it back there, 28 degrees down
								u = x / 1848.0f + 0.5f;
								v = 0.5f - (y * 0.883f - z * 0.469f) / 1109.0f;
							}
							u = u * ts[0] + ts[3]; v = v * ts[1] + ts[4];
						}
						uv[vn * 2] = u; uv[vn * 2 + 1] = v;
						float nv[3] = { 0, 0, 1 };
						if (nrm_i >= 0 && nrm_i < nnrm && vx[vi][2] >= 0)
							for (int c = 0; c < 3; c++)
								nv[c] = arr_get(b, &nrms[nrm_i], vx[vi][2], c);
						set_normal(&nrm[vn * 3], nv);
						vert_color(b, mt, vc ? co : 0, vx[vi][4], &clr[vn * 4]);
						mix[vn] = si;
						vn++;
					}
				}
				free(tri); free(vx);
				tri = NULL; vx = NULL;
				continue;
			}
			break;   // unknown opcode: stop this display list
		}
		if ((int)vn > first) {
			BrPart *pt = &m->parts[m->nparts++];
			pt->mat = draws[di].mat;
			pt->xlu = draws[di].xlu;
			pt->bone = draws[di].bone;
			pt->first = first;
			pt->count = (int)vn - first;
		}
	}
	for (int i = 0; i < m->nmats; i++) {
		BrMaterial *mt = &m->mats[i];
		int keep = 0;
		for (int k = 0; k < mt->nover; k++)
			if (mt->on_screen) {
				memcpy(mt->over[k].fit, (float[6]){ mt->tsrt[0] > 0 ? 1 / mt->tsrt[0] : 1, 0, 0, 0, mt->tsrt[1] > 0 ? 1 / mt->tsrt[1] : 1, 0 }, sizeof mt->over[k].fit);
				keep = k + 1;
			} else if (fit_solve(&fits[i * 2 + k], mt->over[k].fit))
				mt->over[keep++] = mt->over[k];
		mt->nover = keep;
	}
	free(draws); free(vtx); free(nrms); free(uvs); free(fits);
	m->nverts = (int)vn;
	return m;
fail:
	free(draws); free(vtx); free(nrms); free(uvs); free(raw); free(vx); free(tri); free(fits);
	brmodel_free(m);
	return NULL;
}

void brmodel_free(BrModel *m)
{
	if (!m) return;
	free(m->bones); free(m->mats); free(m->parts);
	free(m->src); free(m->uv); free(m->nrm); free(m->clr); free(m->mix); free(m->skin_id);
	free(m->env_first); free(m->env_n); free(m->env_node); free(m->env_w);
	free(m->mtx_to_node);
	free(m);
}

// ---- CHR0

typedef struct {
	int n;            // table entries, or key count
	bool table;
	float *v;         // table: n floats; keys: n * (frame, value, tangent)
} Track;

typedef struct {
	char name[40];
	uint32_t code;
	Track tr[9];      // sx sy sz rx ry rz tx ty tz
	bool has[9];
} AnimBone;

struct BrAnim {
	int frames;
	bool loop;
	AnimBone *bones; int nbones;
};

static float hermite(float f0, float v0, float t0, float f1, float v1, float t1, float f)
{
	float span = f1 - f0;
	if (span <= 0) return v0;
	float t = (f - f0) / span, t2 = t * t, t3 = t2 * t;
	return v0 * (2 * t3 - 3 * t2 + 1) + v1 * (-2 * t3 + 3 * t2)
	     + t0 * span * (t3 - 2 * t2 + t) + t1 * span * (t3 - t2);
}

static float track_at(const Track *t, float f)
{
	if (f < 0) f = 0;
	if (t->table) {
		int i = (int)f;
		if (i >= t->n - 1) return t->v[t->n - 1];
		float a = f - (float)i;
		return t->v[i] * (1 - a) + t->v[i + 1] * a;
	}
	const float *k = t->v;
	if (t->n <= 0) return 0.0f;
	if (f <= k[0]) return k[1];
	if (f >= k[(t->n - 1) * 3]) return k[(t->n - 1) * 3 + 1];
	for (int i = 0; i + 1 < t->n; i++)
		if (k[i * 3] <= f && f <= k[(i + 1) * 3])
			return hermite(k[i * 3], k[i * 3 + 1], k[i * 3 + 2],
			               k[(i + 1) * 3], k[(i + 1) * 3 + 1], k[(i + 1) * 3 + 2], f);
	return k[(t->n - 1) * 3 + 1];
}

static bool read_track(const Brres *b, size_t p, int fmt, int frames, bool is_rot, Track *t)
{
	int nt = frames + 1;
	if (nt < 1 || nt > 100000) return false;
	if (is_rot && (fmt == 4 || fmt == 5 || fmt == 6)) {
		t->table = true; t->n = nt;
		t->v = malloc((size_t)nt * sizeof(float));
		if (!t->v)
			return false;
		if (fmt == 6) {
			for (int i = 0; i < nt; i++) t->v[i] = f32(b, p + 4 * (size_t)i);
		} else {
			float step = f32(b, p), base = f32(b, p + 4);
			size_t q = p + 8;
			for (int i = 0; i < nt; i++)
				t->v[i] = base + step * (fmt == 4 ? (float)u8(b, q + (size_t)i) : (float)u16(b, q + 2 * (size_t)i));
		}
		return true;
	}
	if (!is_rot && fmt == 4) {
		t->table = true; t->n = nt;
		t->v = malloc((size_t)nt * sizeof(float));
		if (!t->v)
			return false;
		for (int i = 0; i < nt; i++) t->v[i] = f32(b, p + 4 * (size_t)i);
		return true;
	}
	int cnt = (int)u16(b, p);
	if (cnt <= 0 || cnt > 100000) return false;
	t->table = false; t->n = cnt;
	t->v = malloc((size_t)cnt * 3 * sizeof(float));
	if (!t->v)
		return false;
	if (fmt == 3) {
		size_t q = p + 8;
		for (int i = 0; i < cnt; i++, q += 12) {
			t->v[i * 3] = f32(b, q); t->v[i * 3 + 1] = f32(b, q + 4); t->v[i * 3 + 2] = f32(b, q + 8);
		}
	} else if (fmt == 1) {
		float step = f32(b, p + 8), base = f32(b, p + 12);
		size_t q = p + 16;
		for (int i = 0; i < cnt; i++, q += 4) {
			uint32_t v = u32(b, q);
			int tan = (int)(v & 0xFFF);
			if (tan & 0x800) tan -= 0x1000;
			t->v[i * 3] = (float)(v >> 24);
			t->v[i * 3 + 1] = base + step * (float)((v >> 12) & 0xFFF);
			t->v[i * 3 + 2] = (float)tan / 32.0f;
		}
	} else if (fmt == 2) {
		float step = f32(b, p + 8), base = f32(b, p + 12);
		size_t q = p + 16;
		for (int i = 0; i < cnt; i++, q += 6) {
			t->v[i * 3] = (float)u16(b, q) / 32.0f;
			t->v[i * 3 + 1] = base + step * (float)u16(b, q + 2);
			t->v[i * 3 + 2] = (float)s16(b, q + 4) / 256.0f;
		}
	} else {
		free(t->v); t->v = NULL; t->n = 0;
		return false;
	}
	return true;
}

BrAnim *branim_load(const Brres *b, const char *name)
{
	size_t g = root_group(b, "AnmChr(NW4R)");
	size_t o = g ? group_find(b, g, name) : 0;
	if (!o)
		return NULL;
	BrAnim *a = calloc(1, sizeof *a);
	if (!a)
		return NULL;
	a->frames = (int)u16(b, o + 0x20);
	a->loop = u32(b, o + 0x24) != 0;
	size_t bg = o + u32(b, o + 0x10);
	int nb = (int)group_count(b, bg);
	a->bones = calloc(nb ? nb : 1, sizeof *a->bones);
	if (!a->bones) {
		free(a);
		return NULL;
	}
	a->nbones = nb;
	for (int i = 0; i < nb; i++) {
		AnimBone *ab = &a->bones[i];
		size_t e = group_entry(b, bg, (unsigned)i, ab->name, sizeof ab->name);
		uint32_t code = u32(b, e + 4);
		ab->code = code;
		size_t p = e + 8;
		int sfmt = (code >> 25) & 3, rfmt = (code >> 27) & 7, tfmt = (code >> 30) & 3;
		bool iso = (code & (1u << 4)) != 0;
		struct { int base, axes, exists, fixed0, fmt; bool rot; } comps[3] = {
			{ 0, iso ? 1 : 3, 22, 13, sfmt, false },
			{ 3, 3, 23, 16, rfmt, true },
			{ 6, 3, 24, 19, tfmt, false },
		};
		for (int c = 0; c < 3; c++) {
			if (!(code & (1u << comps[c].exists)))
				continue;
			for (int ax = 0; ax < comps[c].axes; ax++, p += 4) {
				Track *t = &ab->tr[comps[c].base + ax];
				if (code & (1u << (comps[c].fixed0 + ax))) {
					t->table = true; t->n = 1;
					t->v = malloc(sizeof(float));
					if (!t->v)
						continue;
					t->v[0] = f32(b, p);
					ab->has[comps[c].base + ax] = true;
				} else {
					ab->has[comps[c].base + ax] =
						read_track(b, e + (size_t)s32(b, p), comps[c].fmt, a->frames, comps[c].rot, t);
				}
			}
		}
		if (iso && ab->has[0]) {
			// share the one scale track: y and z read the x track
			ab->has[1] = ab->has[2] = true;
		}
	}
	return a;
}

void branim_free(BrAnim *a)
{
	if (!a) return;
	for (int i = 0; i < a->nbones; i++)
		for (int k = 0; k < 9; k++)
			free(a->bones[i].tr[k].v);
	free(a->bones);
	free(a);
}

int branim_frames(const BrAnim *a) { return a ? a->frames : 0; }
bool branim_loops(const BrAnim *a) { return a && a->loop; }

// ---- PAT0 (which picture) and SRT0 (how it lies)

typedef struct { float frame; int pic; } PicKey;

typedef struct {
	char name[40];
	PicKey *keys; int nkeys;   // of a picture animation, or
	bool place;                // of a position one:
	int layer;                 // of which of the material's pictures
	Track tr[5];               // scale u, v; turn in degrees; move u, v
	float fixed[5];            // what a track without keys stays at
} TexTrack;

struct BrTexAnim {
	TexTrack *mats; int nmats;
	int frames;
	char (*pics)[40]; int npics;
};

static void load_pictures(const Brres *b, size_t o, BrTexAnim *a)
{
	size_t names = o + u32(b, o + 0x14), g = o + u32(b, o + 0x10);
	a->npics = (int)u16(b, o + 0x34);
	a->pics = calloc(a->npics ? (size_t)a->npics : 1, sizeof *a->pics);
	if (!a->pics)
		a->npics = 0;
	for (int i = 0; i < a->npics; i++)
		name_at(b, names + u32(b, names + 4 * (size_t)i), a->pics[i], sizeof a->pics[i]);
	int n = (int)group_count(b, g);
	for (int i = 0; i < n; i++) {
		TexTrack *t = &a->mats[a->nmats];
		size_t e = group_entry(b, g, (unsigned)i, t->name, sizeof t->name);
		uint32_t flags = u32(b, e + 4);
		if (!e || !(flags & 1) || !(flags & 4))    // only the first layer's picture is shown
			continue;
		if (flags & 2) {                           // the same one throughout
			t->nkeys = 1;
			t->keys = calloc(1, sizeof *t->keys);
			if (!t->keys)
				continue;
			t->keys[0].pic = (int)u16(b, e + 8);
		} else {
			size_t k = e + u32(b, e + 8);
			t->nkeys = (int)u16(b, k);
			t->keys = calloc(t->nkeys ? (size_t)t->nkeys : 1, sizeof *t->keys);
			if (!t->keys)
				continue;
			for (int j = 0; j < t->nkeys; j++)
				t->keys[j] = (PicKey){ f32(b, k + 8 + 8 * (size_t)j), (int)u16(b, k + 12 + 8 * (size_t)j) };
		}
		a->nmats++;
	}
}

static void load_places(const Brres *b, size_t o, BrTexAnim *a)
{
	size_t g = o + u32(b, o + 0x10);
	int n = (int)group_count(b, g), frames = a->frames = (int)u16(b, o + 0x20);
	for (int i = 0; i < n * 8; i++) {
		TexTrack *t = &a->mats[a->nmats];
		size_t e = group_entry(b, g, (unsigned)i / 8, t->name, sizeof t->name);
		uint32_t on = e ? u32(b, e + 4) : 0;
		if (!(on >> (i & 7) & 1))
			continue;
		int nth = 0;                               // only the layers that move have an entry
		for (int k = 0; k < (i & 7); k++)
			nth += on >> k & 1;
		t->layer = i & 7;
		size_t q = e + u32(b, e + 12 + 4 * (size_t)nth), p = q + 4;
		uint32_t c = u32(b, q);
		if (!(c & 1))
			continue;
		t->place = true;
		t->fixed[0] = t->fixed[1] = 1.0f;
		// bits: 1 no scale, 2 no turn, 3 no move, 4 one scale for both; 5-9 these stay the same
		bool there[5] = { !(c & 2), !(c & 2) && !(c & 16), !(c & 4), !(c & 8), !(c & 8) };
		for (int k = 0; k < 5; k++) {
			if (!there[k])
				continue;
			if (c & (32u << k))
				t->fixed[k] = f32(b, p);
			else
				read_track(b, p + u32(b, p), 3, frames, false, &t->tr[k]);
			p += 4;
		}
		if (there[0] && !there[1]) {
			t->fixed[1] = t->fixed[0];
			if (t->tr[0].v)
				read_track(b, (q + 4) + u32(b, q + 4), 3, frames, false, &t->tr[1]);
		}
		a->nmats++;
	}
}

BrTexAnim *brtexanim_load(const Brres *b, const char *name)
{
	size_t gp = root_group(b, "AnmTexPat(NW4R)"), gs = root_group(b, "AnmTexSrt(NW4R)");
	size_t pat = gp ? group_find(b, gp, name) : 0, srt = gs ? group_find(b, gs, name) : 0;
	if (pat && u32(b, pat + 8) != 4) pat = 0;     // only the layouts this game has
	if (srt && u32(b, srt + 8) != 5) srt = 0;
	if (!pat && !srt)
		return NULL;
	BrTexAnim *a = calloc(1, sizeof *a);
	if (!a)
		return NULL;
	size_t n = (pat ? group_count(b, pat + u32(b, pat + 0x10)) : 0) + (srt ? 8 * group_count(b, srt + u32(b, srt + 0x10)) : 0);
	a->mats = calloc(n ? n : 1, sizeof *a->mats);
	if (!a->mats) {
		free(a);
		return NULL;
	}
	if (pat) load_pictures(b, pat, a);
	if (srt) load_places(b, srt, a);
	return a;
}

void brtexanim_free(BrTexAnim *a)
{
	if (!a) return;
	for (int i = 0; i < a->nmats; i++) {
		free(a->mats[i].keys);
		for (int k = 0; k < 5; k++)
			free(a->mats[i].tr[k].v);
	}
	free(a->mats);
	free(a->pics);
	free(a);
}

int brtexanim_pictures(const BrTexAnim *a) { return a ? a->npics : 0; }
const char *brtexanim_picture(const BrTexAnim *a, int i) { return a && i >= 0 && i < a->npics ? a->pics[i] : ""; }

static const TexTrack *tex_track(const BrTexAnim *a, const char *material, bool place, int layer)
{
	for (int i = 0; a && i < a->nmats; i++)
		if (a->mats[i].place == place && a->mats[i].layer == layer && !strcmp(a->mats[i].name, material))
			return &a->mats[i];
	return NULL;
}

const char *brtexanim_tex(const BrTexAnim *a, const char *material, float frame)
{
	const TexTrack *t = tex_track(a, material, false, 0);
	if (!t || t->nkeys <= 0)
		return NULL;
	int k = 0;
	while (k + 1 < t->nkeys && t->keys[k + 1].frame <= frame)
		k++;
	return t->keys[k].pic < a->npics ? a->pics[t->keys[k].pic] : NULL;
}

static void track_place(const TexTrack *t, float frame, float v[5])
{
	for (int k = 0; k < 5; k++)
		v[k] = t->tr[k].v ? track_at(&t->tr[k], frame) : t->fixed[k];
}

// v: scale u, v; turn in degrees; move u, v. The turn is about the picture's middle and
// the move goes against u, as in the program the pictures were made with (Maya).
static void place_matrix(const float v[5], float A[6])
{
	float c = cosf(v[2] * 0.017453292519943295f), s = sinf(v[2] * 0.017453292519943295f);
	A[0] = v[0] * c;
	A[1] = v[0] * s;
	A[2] = v[0] * (-0.5f * c - 0.5f * s + 0.5f - v[3]);
	A[3] = -v[1] * s;
	A[4] = v[1] * c;
	A[5] = v[1] * (-0.5f * c + 0.5f * s - 0.5f + v[4]) + 1.0f;
}

int brtexanim_frames(const BrTexAnim *a) { return a ? a->frames : 0; }

void brtexanim_over(const BrTexAnim *a, const BrMaterial *mt, int k, float frame, float m[6])
{
	const BrOver *o = &mt->over[k];
	const TexTrack *t = tex_track(a, mt->name, true, o->layer);
	float v[5], A[6];
	if (t)
		track_place(t, frame, v);
	else
		memcpy(v, o->tsrt, sizeof v);
	place_matrix(v, A);
	for (int r = 0; r < 2; r++)
		for (int c = 0; c < 3; c++)
			m[r * 3 + c] = A[r * 3] * o->fit[c] + A[r * 3 + 1] * o->fit[3 + c] + (c == 2 ? A[r * 3 + 2] : 0);
}

bool brtexanim_place(const BrTexAnim *a, const BrMaterial *mt, float frame, float m[6])
{
	const TexTrack *t = tex_track(a, mt->name, true, mt->layer);
	if (!t)
		return false;
	float v[5], A[6];
	track_place(t, frame, v);
	place_matrix(v, A);
	// take the material's own position back out: it is in the coordinates already
	float su = mt->tsrt[0] != 0 ? mt->tsrt[0] : 1.0f, sv = mt->tsrt[1] != 0 ? mt->tsrt[1] : 1.0f;
	for (int r = 0; r < 2; r++) {
		float *R = &A[r * 3];
		m[r * 3] = R[0] / su;
		m[r * 3 + 1] = R[1] / sv;
		m[r * 3 + 2] = R[2] - R[0] / su * mt->tsrt[3] - R[1] / sv * mt->tsrt[4];
	}
	return true;
}

// ---- posing

#define MAX_BONES 512

// true: the bone keeps its own size when the one it hangs from is stretched
static bool srt_for(const BrBone *bn, const BrAnim *a, float f, float s[3], float r[3], float t[3])
{
	const AnimBone *ab = NULL;
	static int next;                       // they are asked for in order: most often it is the one after the last
	if (a)
		for (int n = 0, i = next < a->nbones ? next : 0; n < a->nbones; n++, i = i + 1 < a->nbones ? i + 1 : 0)
			if (!strcmp(a->bones[i].name, bn->name)) { ab = &a->bones[i]; next = i + 1; break; }
	if (!ab) {
		memcpy(s, bn->s, sizeof(float) * 3);
		memcpy(r, bn->r, sizeof(float) * 3);
		memcpy(t, bn->t, sizeof(float) * 3);
		return bn->own_size;
	}
	uint32_t code = ab->code;
	bool iso = (code & (1u << 4)) != 0;
	for (int i = 0; i < 3; i++) {
		int si = (iso && ab->has[0]) ? 0 : i;
		s[i] = ab->has[si] ? track_at(&ab->tr[si], f) : (code & (1u << 7) ? bn->s[i] : 1.0f);
		r[i] = ab->has[3 + i] ? track_at(&ab->tr[3 + i], f) : (code & (1u << 8) ? bn->r[i] : 0.0f);
		t[i] = ab->has[6 + i] ? track_at(&ab->tr[6 + i], f) : (code & (1u << 9) ? bn->t[i] : 0.0f);
	}
	if (code & (1u << 3)) s[0] = s[1] = s[2] = 1.0f;
	if (code & (1u << 5)) r[0] = r[1] = r[2] = 0.0f;
	if (code & (1u << 6)) t[0] = t[1] = t[2] = 0.0f;
	if (bn->own_place) memcpy(t, bn->t, sizeof(float) * 3);
	if (bn->way != 0) { t[0] *= bn->way; t[1] *= bn->way; t[2] *= bn->way; }
	if (bn->aimed) r[bn->aimed - 1] = bn->r[bn->aimed - 1];
	return code & (1u << 10);
}

// How much each bone is stretched itself, for the bones that hang from it.
static float g_size[MAX_BONES][3];

// Takes the stretch of the bone above out again, but not out of where this one is.
static void keep_size(M34 *m, const float up[3])
{
	for (int i = 0; i < 3; i++)
		if (fabsf(up[i]) > 1e-6f)
			for (int j = 0; j < 3; j++)
				m->m[i * 4 + j] /= up[i];
}

// Turned about x, then y, then z, as m34_srt does.
static void quat_of(const float r_deg[3], float q[4])
{
	const float k = 0.017453292519943295f * 0.5f;
	float cx, sx, cy, sy, cz, sz;
	cos_sin(r_deg[0] * k, &cx, &sx);
	cos_sin(r_deg[1] * k, &cy, &sy);
	cos_sin(r_deg[2] * k, &cz, &sz);
	q[0] = cx * cy * cz + sx * sy * sz;
	q[1] = sx * cy * cz - cx * sy * sz;
	q[2] = cx * sy * cz + sx * cy * sz;
	q[3] = cx * cy * sz - sx * sy * cz;
}

static M34 m34_live(const float b[10])
{
	const float *s = b, *q = b + 3, *t = b + 7;
	float w = q[0], x = q[1], y = q[2], z = q[3];
	const float R[3][3] = {
		{ 1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y) },
		{ 2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x) },
		{ 2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y) },
	};
	M34 m;
	for (int i = 0; i < 3; i++) {
		for (int j = 0; j < 3; j++)
			m.m[i * 4 + j] = R[i][j] * s[j];
		m.m[i * 4 + 3] = t[i];
	}
	return m;
}

void brlive_free(BrLive *l)
{
	free(l->bone);
	*l = (BrLive){ 0 };
}

static M34 live_local(BrLive *l, int i, const BrBone *bn, const BrAnim *a, float f, float w, bool *own)
{
	float s[3], r[3], t[3], q[4], *b = l->bone[i];
	*own = srt_for(bn, a, f, s, r, t);
	quat_of(r, q);
	float dot = b[3] * q[0] + b[4] * q[1] + b[5] * q[2] + b[6] * q[3], len = 0;
	for (int c = 0; c < 3; c++) {
		b[c] += (s[c] - b[c]) * w;
		b[7 + c] += (t[c] - b[7 + c]) * w;
	}
	for (int c = 0; c < 4; c++) {          // the short way round
		b[3 + c] += ((dot < 0 && w < 1.0f ? -q[c] : q[c]) - b[3 + c]) * w;
		len += b[3 + c] * b[3 + c];
	}
	len = len > 1e-12f ? 1.0f / sqrtf(len) : 1.0f;
	for (int c = 0; c < 4; c++)
		b[3 + c] *= len;
	return m34_live(b);
}

static int world_mats(const BrModel *m, const BrAnim *a, float frame, const float *root34, M34 *W)
{
	int nb = m->nbones < MAX_BONES ? m->nbones : MAX_BONES;
	for (int i = 0; i < nb; i++) {
		float s[3], r[3], t[3];
		bool own = srt_for(&m->bones[i], a, frame, s, r, t);
		M34 L = m34_srt(s, r, t);
		int par = m->bones[i].parent;
		memcpy(g_size[i], s, sizeof s);
		if (own && par >= 0)
			keep_size(&L, g_size[par]);
		if (i == 0 && root34) {
			memcpy(W[0].m, root34, sizeof W[0].m);
			g_size[0][0] = g_size[0][1] = g_size[0][2] = 1.0f;
		} else
			W[i] = par >= 0 && par < i ? m34_mul(&W[par], &L) : L;
	}
	return nb;
}

// Where the functions below work out a model's bones. 24 KB: far too much for the stack of a
// 3DS. None of them calls another one while it still needs it.
static M34 g_bones[MAX_BONES];

bool brmodel_bone_world(const BrModel *m, const BrAnim *a, float frame, const char *bone, float out34[12])
{
	M34 *W = g_bones;
	int nb = world_mats(m, a, frame, NULL, W);
	for (int i = 0; i < nb; i++)
		if (!strcmp(m->bones[i].name, bone)) {
			memcpy(out34, W[i].m, sizeof W[i].m);
			return true;
		}
	return false;
}

void brmodel_pose(const BrModel *m, const BrAnim *a, float frame, BrVert *out)
{
	brmodel_pose_at(m, a, frame, NULL, out);
}

static void skin_mats(const BrModel *m, const M34 *W, int nb, M34 *sk)
{
	for (int s = 0; s < m->nskin; s++) {
		int mid = m->skin_id[s];
		M34 r = m34_ident();
		if (mid >= 0 && mid < m->nmid && m->env_n[mid] > 0) {
			memset(&r, 0, sizeof r);
			for (int k = 0; k < m->env_n[mid]; k++) {
				int nid = m->env_node[m->env_first[mid] + k];
				float w = m->env_w[m->env_first[mid] + k];
				int bi = nid >= 0 && nid < m->nmtx ? m->mtx_to_node[nid] : -1;
				if (bi < 0 || bi >= nb) continue;
				M34 inv; memcpy(inv.m, m->bones[bi].inv, sizeof inv.m);
				M34 t = m34_mul(&W[bi], &inv);
				for (int e = 0; e < 12; e++) r.m[e] += w * t.m[e];
			}
		} else if (mid >= 0 && mid < m->nmtx) {
			int bi = m->mtx_to_node[mid];
			if (bi >= 0 && bi < nb) r = W[bi];
		}
		sk[s] = r;
	}
}

void brmodel_matrices(const BrModel *m, const BrAnim *a, float frame, float (*out)[12])
{
	M34 *W = g_bones;
	int nb = world_mats(m, a, frame, NULL, W);
	skin_mats(m, W, nb, (M34 *)out);
}

void brmodel_drop_mesh(BrModel *m)
{
	free(m->src);
	free(m->uv);
	free(m->clr);
	free(m->nrm);
	free(m->mix);
	m->src = m->uv = NULL;
	m->clr = NULL;
	m->nrm = NULL;
	m->mix = NULL;
}

static void skin(const BrModel *m, const M34 *W, int nb, BrVert *out)
{
	M34 *sk = malloc((size_t)(m->nskin ? m->nskin : 1) * sizeof(M34));
	// normals turn with the bones; undo each matrix's size so they still fit a byte
	float *ns = malloc((size_t)(m->nskin ? m->nskin : 1) * sizeof(float));
	if (!sk || !ns) {                      // no memory: nothing to see
		free(sk);
		free(ns);
		memset(out, 0, (size_t)m->nverts * sizeof *out);
		return;
	}
	skin_mats(m, W, nb, sk);
	for (int s = 0; s < m->nskin; s++) {
		const float *e = sk[s].m;
		float big = 0;
		for (int c = 0; c < 3; c++)
			big = fmaxf(big, e[c] * e[c] + e[c + 4] * e[c + 4] + e[c + 8] * e[c + 8]);
		ns[s] = big > 1e-12f ? 1.0f / sqrtf(big) : 0.0f;
	}
	const float *src = m->src, *uv = m->uv;
	const int8_t *n = m->nrm;
	const uint8_t *clr = m->clr;
	for (int i = 0; i < m->nverts;) {              // the vertices of one bone mostly follow each other
		int bone = m->mix[i], end = i + 1;
		while (end < m->nverts && m->mix[end] == bone)
			end++;
		const float *k = sk[bone].m, q = ns[bone];
		const float a0 = k[0], a1 = k[1], a2 = k[2], a3 = k[3], b0 = k[4], b1 = k[5], b2 = k[6], b3 = k[7];
		const float c0 = k[8], c1 = k[9], c2 = k[10], c3 = k[11];
		const float e[9] = { a0 * q, a1 * q, a2 * q, b0 * q, b1 * q, b2 * q, c0 * q, c1 * q, c2 * q };
		for (; i < end; i++, src += 3, uv += 2, n += 3, clr += 4) {
			BrVert *o = &out[i];
			float x = src[0], y = src[1], z = src[2];
			o->x = a0 * x + a1 * y + a2 * z + a3;
			o->y = b0 * x + b1 * y + b2 * z + b3;
			o->z = c0 * x + c1 * y + c2 * z + c3;
			o->u = uv[0];
			o->v = uv[1];
			float nx = n[0], ny = n[1], nz = n[2];
			for (int r = 0; r < 3; r++) {
				int v = (int)(e[r * 3] * nx + e[r * 3 + 1] * ny + e[r * 3 + 2] * nz);
				o->n[r] = (int8_t)(v > 127 ? 127 : v < -127 ? -127 : v);
			}
			o->n[3] = 0;
			memcpy(o->c, clr, 4);
		}
	}
	free(ns);
	free(sk);
}

void brmodel_pose_at(const BrModel *m, const BrAnim *a, float frame, const float *root34, BrVert *out)
{
	M34 *W = g_bones;
	skin(m, W, world_mats(m, a, frame, root34, W), out);
}

void brmodel_pose_live(const BrModel *m, const BrAnim *a, float frame, BrLive *l, float w,
                       const char *attach, float root34[12], BrVert *out)
{
	M34 *W = g_bones;
	int nb = m->nbones < MAX_BONES ? m->nbones : MAX_BONES;
	if (l->n != nb) {
		brlive_free(l);
		l->bone = calloc((size_t)(nb ? nb : 1), sizeof *l->bone);
		if (!l->bone) {
			brmodel_pose_at(m, a, frame, NULL, out);
			return;
		}
		l->n = nb;
		w = 1.0f;
	}
	static bool up[MAX_BONES];
	for (int i = 0; i < nb; i++) {
		bool own;
		int par = m->bones[i].parent;
		up[i] = l->over && ((par >= 0 && par < i && up[par]) || !strcmp(m->bones[i].name, l->over_from));
		M34 L = live_local(l, i, &m->bones[i], up[i] ? l->over : a, up[i] ? l->over_frame : frame, w, &own);
		memcpy(g_size[i], l->bone[i], sizeof g_size[i]);
		if (own && par >= 0)
			keep_size(&L, g_size[par]);
		W[i] = par >= 0 && par < i ? m34_mul(&W[par], &L) : l->base ? m34_mul((const M34 *)l->base, &L) : L;
		if (attach && !strcmp(m->bones[i].name, attach))
			memcpy(root34, W[i].m, sizeof W[i].m);
	}
	skin(m, W, nb, out);
}
