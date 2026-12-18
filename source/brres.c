#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "brres.h"

struct Brres {
	uint8_t *d;
	size_t n;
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

void brres_free(Brres *b)
{
	if (!b) return;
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
static M34 m34_srt(const float *s, const float *r_deg, const float *t)
{
	const float k = 0.017453292519943295f;
	float cx = cosf(r_deg[0] * k), sx = sinf(r_deg[0] * k);
	float cy = cosf(r_deg[1] * k), sy = sinf(r_deg[1] * k);
	float cz = cosf(r_deg[2] * k), sz = sinf(r_deg[2] * k);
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
	m->br = b;
	snprintf(m->name, sizeof m->name, "%s", name);

	// matrix id -> node
	int n = (int)u32(b, mtx_tab);
	if (n < 0 || n > 4096) n = 0;
	m->nmtx = n;
	m->mtx_to_node = calloc(n ? n : 1, sizeof(int));
	for (int i = 0; i < n; i++)
		m->mtx_to_node[i] = s32(b, mtx_tab + 4 + 4 * (size_t)i);

	// bones, sorted by index
	size_t bg = secs[1] ? off + secs[1] : 0;
	int nb = bg ? (int)group_count(b, bg) : 0;
	RawBone *raw = calloc(nb ? nb : 1, sizeof *raw);
	m->bones = calloc(nb ? nb : 1, sizeof *m->bones);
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
						m->env_node = realloc(m->env_node, ecap * sizeof(int));
						m->env_w = realloc(m->env_w, ecap * sizeof(float));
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
	typedef struct { int mat, obj, bone; bool xlu; } Draw;
	Draw *draws = NULL;
	int ndraw = 0;
	static const char *const dkeys[2] = { "DrawOpa", "DrawXlu" };
	for (int k = 0; k < 2; k++) {
		size_t p = dg ? group_find(b, dg, dkeys[k]) : 0;
		while (p && u8(b, p) == 0x04 && ndraw < 4096) {
			draws = realloc(draws, (size_t)(ndraw + 1) * sizeof *draws);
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
	int nvtx = vg[0] ? (int)group_count(b, vg[0]) : 0;
	int nuv = vg[2] ? (int)group_count(b, vg[2]) : 0;
	Arr *vtx = calloc(nvtx ? nvtx : 1, sizeof(Arr));
	Arr *uvs = calloc(nuv ? nuv : 1, sizeof(Arr));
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
	for (int i = 0; i < m->nmats; i++) {
		BrMaterial *mt = &m->mats[i];
		size_t mo = group_entry(b, mg, (unsigned)i, mt->name, sizeof mt->name);
		uint32_t ntex = u32(b, mo + 0x2C);
		int32_t lo = s32(b, mo + 0x30);
		if (ntex && lo) {
			size_t t = mo + lo;
			name_at(b, t + (size_t)s32(b, t), mt->tex, sizeof mt->tex);
			// Map roads put an alpha mask ("texMask...") in layer 0 and the real
			// picture in layer 1; the mask alone would draw the road white.
			if (!strncmp(mt->tex, "texMask", 7) && ntex > 1) {
				t += 0x34;
				name_at(b, t + (size_t)s32(b, t), mt->tex, sizeof mt->tex);
			}
			mt->wrap_s = (int)u32(b, t + 0x18);
			mt->wrap_t = (int)u32(b, t + 0x1C);
		}
		size_t lim = u32(b, mo);
		mt->color[0] = mt->color[1] = mt->color[2] = mt->color[3] = 255;
		mt->tsrt[0] = mt->tsrt[1] = 1.0f; mt->tsrt[2] = mt->tsrt[3] = mt->tsrt[4] = 0.0f;
		if (lim >= 0x1C4 && mo + 0x1C4 <= b->n)
			for (int k = 0; k < 5; k++) mt->tsrt[k] = f32(b, mo + 0x1B0 + (size_t)k * 4);
		if (lim >= 0x3F8 && mo + 0x3F8 <= b->n)
			memcpy(mt->color, b->d + mo + 0x3F4, 4);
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
	}

	// decode every draw's display list into triangles
	size_t vcap = 1024, vn = 0;
	float *src = malloc(vcap * 3 * sizeof(float));
	float *uv = malloc(vcap * 2 * sizeof(float));
	int *mix = malloc(vcap * sizeof(int));
	int skin_cap = 16;
	m->skin_id = malloc(skin_cap * sizeof(int));
	m->nskin = 0;
	m->parts = calloc(ndraw ? ndraw : 1, sizeof *m->parts);
	m->nparts = 0;

	for (int di = 0; di < ndraw; di++) {
		if (draws[di].obj < 0 || draws[di].obj >= nobj || draws[di].mat < 0 || draws[di].mat >= m->nmats)
			continue;
		char nm[64];
		size_t o = group_entry(b, og, (unsigned)draws[di].obj, nm, sizeof nm);
		int single = s32(b, o + 8);
		uint32_t vcd_lo = u32(b, o + 0x0C), vcd_hi = u32(b, o + 0x10);
		size_t prim_size = u32(b, o + 0x24);
		size_t prim_off = o + 0x24 + (size_t)s32(b, o + 0x2C);
		int pos_i = s16(b, o + 0x48), uv_i = s16(b, o + 0x50);

		enum { A_PNMTX, A_TEXMTX, A_POS, A_NRM, A_CLR, A_UV0, A_OTHER };
		struct { int type, kind; } attrs[24];
		int na = 0;
		if (vcd_lo & 1) attrs[na].type = A_PNMTX, attrs[na++].kind = 1;
		for (int t = 0; t < 8; t++)
			if (vcd_lo & (1u << (t + 1))) attrs[na].type = A_TEXMTX, attrs[na++].kind = 1;
		static const int shifts[4] = { 9, 11, 13, 15 };
		static const int types[4] = { A_POS, A_NRM, A_CLR, A_CLR };
		for (int k = 0; k < 4; k++) {
			int kind = (vcd_lo >> shifts[k]) & 3;
			if (kind) attrs[na].type = types[k], attrs[na++].kind = kind;
		}
		for (int t = 0; t < 8; t++) {
			int kind = (vcd_hi >> (2 * t)) & 3;
			if (kind) attrs[na].type = t == 0 ? A_UV0 : A_OTHER, attrs[na++].kind = kind;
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
				int *vpos = malloc((size_t)(cnt ? cnt : 1) * sizeof(int));
				int *vuv = malloc((size_t)(cnt ? cnt : 1) * sizeof(int));
				int *vmx = malloc((size_t)(cnt ? cnt : 1) * sizeof(int));
				for (int i = 0; i < cnt; i++) {
					int pn = 0, pi = 0, ui = -1;
					bool have_pn = false;
					for (int a = 0; a < na; a++) {
						int val;
						if (attrs[a].kind == 3) { val = (int)u16(b, p); p += 2; }
						else { val = (int)u8(b, p); p += 1; }
						if (attrs[a].type == A_PNMTX) pn = val, have_pn = true;
						else if (attrs[a].type == A_POS) pi = val;
						else if (attrs[a].type == A_UV0) ui = val;
					}
					int mid = single;
					if (single < 0) {
						int slot = have_pn ? pn / 3 : 0;
						mid = slot >= 0 && slot < 64 ? slot_mtx[slot] : -1;
					}
					vpos[i] = pi; vuv[i] = ui; vmx[i] = mid;
				}
				// triangle index lists
				int ntri = 0;
				int (*tri)[3] = malloc((size_t)(cnt + 2) * sizeof *tri);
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
						if (vn >= vcap) {
							vcap *= 2;
							src = realloc(src, vcap * 3 * sizeof(float));
							uv = realloc(uv, vcap * 2 * sizeof(float));
							mix = realloc(mix, vcap * sizeof(int));
						}
						float x = 0, y = 0, z = 0, u = 0, v = 0;
						if (pos_i >= 0 && pos_i < nvtx) {
							x = arr_get(b, &vtx[pos_i], vpos[vi], 0);
							y = arr_get(b, &vtx[pos_i], vpos[vi], 1);
							z = vtx[pos_i].ncomp > 2 ? arr_get(b, &vtx[pos_i], vpos[vi], 2) : 0.0f;
						}
						if (uv_i >= 0 && uv_i < nuv && vuv[vi] >= 0) {
							u = arr_get(b, &uvs[uv_i], vuv[vi], 0);
							v = uvs[uv_i].ncomp > 1 ? arr_get(b, &uvs[uv_i], vuv[vi], 1) : 0.0f;
						}
						// the skin matrix slot for this vertex's matrix id
						int mid = vmx[vi], si = -1;
						for (int s = 0; s < m->nskin; s++)
							if (m->skin_id[s] == mid) { si = s; break; }
						if (si < 0) {
							if (m->nskin >= skin_cap) {
								skin_cap *= 2;
								m->skin_id = realloc(m->skin_id, skin_cap * sizeof(int));
							}
							si = m->nskin;
							m->skin_id[m->nskin++] = mid;
						}
						src[vn * 3] = x; src[vn * 3 + 1] = y; src[vn * 3 + 2] = z;
						{
							const float *ts = m->mats[draws[di].mat].tsrt;
							u = u * ts[0] + ts[3]; v = v * ts[1] + ts[4];
						}
						uv[vn * 2] = u; uv[vn * 2 + 1] = v;
						mix[vn] = si;
						vn++;
					}
				}
				free(tri); free(vpos); free(vuv); free(vmx);
				continue;
			}
			break;   // unknown opcode: stop this display list
		}
		if ((int)vn > first) {
			BrPart *pt = &m->parts[m->nparts++];
			pt->mat = draws[di].mat;
			pt->xlu = draws[di].xlu;
			pt->first = first;
			pt->count = (int)vn - first;
		}
	}
	free(draws); free(vtx); free(uvs);
	m->nverts = (int)vn;
	m->src = src; m->uv = uv; m->mix = mix;
	return m;
}

void brmodel_free(BrModel *m)
{
	if (!m) return;
	free(m->bones); free(m->mats); free(m->parts);
	free(m->src); free(m->uv); free(m->mix); free(m->skin_id);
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
		for (int i = 0; i < nt; i++) t->v[i] = f32(b, p + 4 * (size_t)i);
		return true;
	}
	int cnt = (int)u16(b, p);
	if (cnt <= 0 || cnt > 100000) return false;
	t->table = false; t->n = cnt;
	t->v = malloc((size_t)cnt * 3 * sizeof(float));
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
	a->frames = (int)u16(b, o + 0x20);
	a->loop = u32(b, o + 0x24) != 0;
	size_t bg = o + u32(b, o + 0x10);
	int nb = (int)group_count(b, bg);
	a->bones = calloc(nb ? nb : 1, sizeof *a->bones);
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

// ---- posing

#define MAX_BONES 512

static void local_for(const BrBone *bn, const BrAnim *a, float f, M34 *out)
{
	const AnimBone *ab = NULL;
	if (a)
		for (int i = 0; i < a->nbones; i++)
			if (!strcmp(a->bones[i].name, bn->name)) { ab = &a->bones[i]; break; }
	if (!ab) {
		*out = m34_srt(bn->s, bn->r, bn->t);
		return;
	}
	uint32_t code = ab->code;
	float s[3], r[3], t[3];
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
	*out = m34_srt(s, r, t);
}

static int world_mats(const BrModel *m, const BrAnim *a, float frame, const float *root34, M34 *W)
{
	int nb = m->nbones < MAX_BONES ? m->nbones : MAX_BONES;
	for (int i = 0; i < nb; i++) {
		M34 L;
		local_for(&m->bones[i], a, frame, &L);
		int par = m->bones[i].parent;
		if (i == 0 && root34)
			memcpy(W[0].m, root34, sizeof W[0].m);
		else
			W[i] = par >= 0 && par < i ? m34_mul(&W[par], &L) : L;
	}
	return nb;
}

bool brmodel_bone_world(const BrModel *m, const BrAnim *a, float frame, const char *bone, float out34[12])
{
	M34 W[MAX_BONES];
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

void brmodel_pose_at(const BrModel *m, const BrAnim *a, float frame, const float *root34, BrVert *out)
{
	M34 W[MAX_BONES];
	int nb = world_mats(m, a, frame, root34, W);
	// skin matrices
	M34 *sk = malloc((size_t)(m->nskin ? m->nskin : 1) * sizeof(M34));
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
	for (int i = 0; i < m->nverts; i++) {
		const M34 *k = &sk[m->mix[i]];
		float x = m->src[i * 3], y = m->src[i * 3 + 1], z = m->src[i * 3 + 2];
		out[i].x = k->m[0] * x + k->m[1] * y + k->m[2] * z + k->m[3];
		out[i].y = k->m[4] * x + k->m[5] * y + k->m[6] * z + k->m[7];
		out[i].z = k->m[8] * x + k->m[9] * y + k->m[10] * z + k->m[11];
		out[i].u = m->uv[i * 2];
		out[i].v = m->uv[i * 2 + 1];
	}
	free(sk);
}
