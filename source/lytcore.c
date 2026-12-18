// Layout core: see lytcore.h. Field offsets follow the retail NW4R files
// (checked against the Mario Kart Wii layout reader in the MKW-3DS repo).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lytcore.h"

static unsigned be16(const uint8_t *p) { return (unsigned)p[0] << 8 | p[1]; }
static unsigned be32(const uint8_t *p)
{
	return (unsigned)p[0] << 24 | (unsigned)p[1] << 16 | (unsigned)p[2] << 8 | p[3];
}
static float bef(const uint8_t *p)
{
	union { uint32_t u; float f; } v;
	v.u = be32(p);
	return v.f;
}
static int16_t bes16(const uint8_t *p) { return (int16_t)be16(p); }

static void copy_name(char *dst, size_t n, const uint8_t *src, size_t max)
{
	size_t i = 0;
	while (i + 1 < n && i < max && src[i])
		dst[i] = (char)src[i], i++;
	dst[i] = 0;
}

// ---------------------------------------------------------------- BRLYT

static void parse_material(LytMat *m, const uint8_t *d, unsigned size, unsigned o, unsigned end)
{
	memset(m, 0, sizeof *m);
	m->white[0] = m->white[1] = m->white[2] = m->white[3] = 255;
	m->blend_op = 1; m->blend_src = 4; m->blend_dst = 5;     // normal alpha blend
	if (o + 64 > size)
		return;
	copy_name(m->name, sizeof m->name, d + o, 20);
	for (int i = 0; i < 4; i++) {
		m->black[i] = bes16(d + o + 20 + i * 2);
		m->white[i] = bes16(d + o + 28 + i * 2);
		m->reg3[i] = bes16(d + o + 36 + i * 2);
	}
	memcpy(m->konst, d + o + 44, 16);
	unsigned flags = be32(d + o + 60);
	unsigned off = o + 64;
	int ntm = flags & 15, nsrt = (flags >> 4) & 15, ngen = (flags >> 8) & 15;
	if (off + ntm * 4 > end || off + ntm * 4 > size)
		return;
	for (int i = 0; i < ntm && i < 3; i++) {
		m->tm[i].tex = (uint16_t)be16(d + off + i * 4);
		m->tm[i].wrap_s = d[off + i * 4 + 2] & 3;
		m->tm[i].wrap_t = d[off + i * 4 + 3] & 3;
	}
	m->ntexmap = ntm < 3 ? ntm : 3;
	off += ntm * 4;
	for (int i = 0; i < nsrt && i < 3 && off + (i + 1) * 20 <= size; i++) {
		m->srt[i].tx = bef(d + off + i * 20);
		m->srt[i].ty = bef(d + off + i * 20 + 4);
		m->srt[i].rot = bef(d + off + i * 20 + 8);
		m->srt[i].sx = bef(d + off + i * 20 + 12);
		m->srt[i].sy = bef(d + off + i * 20 + 16);
	}
	m->nsrt = nsrt < 3 ? nsrt : 3;
	for (int i = m->nsrt; i < 3; i++)
		m->srt[i].sx = m->srt[i].sy = 1.0f;
	off += nsrt * 20 + ngen * 4;
	m->ngen = ngen;
	if (flags & (1u << 25)) off += 4;      // channel control
	if (flags & (1u << 27)) off += 4;      // material colour
	if (flags & (1u << 12)) off += 4;      // tev swap
	off += ((flags >> 13) & 3) * 20 + ((flags >> 15) & 7) * 4;   // indirect
	off += ((flags >> 18) & 31) * 16;      // tev stages
	if (flags & (1u << 23)) off += 4;      // alpha compare
	if ((flags & (1u << 24)) && off + 4 <= size) {
		m->has_blend = true;
		m->blend_op = d[off];
		m->blend_src = d[off + 1];
		m->blend_dst = d[off + 2];
	}
}

static void set_vcol(LytPane *p, const uint8_t *c)
{
	for (int k = 0; k < 4; k++)
		for (int j = 0; j < 4; j++)
			p->vcol[k][j] = c[k * 4 + j];
}

bool lyt_parse(Lyt *l, const uint8_t *d, unsigned size)
{
	memset(l, 0, sizeof *l);
	if (size < 16 || memcmp(d, "RLYT", 4) != 0)
		return false;
	unsigned off = be16(d + 12);
	int stack[32], sp = 0, last = -1;
	for (; off + 8 <= size; ) {
		const uint8_t *sec = d + off;
		unsigned ssize = be32(sec + 4);
		if (ssize < 8 || off + ssize > size)
			break;
		const uint8_t *b = sec + 8;   // body
		unsigned send = off + ssize;
		if (!memcmp(sec, "lyt1", 4) && ssize >= 20) {
			l->width = bef(sec + 12);
			l->height = bef(sec + 16);
		} else if (!memcmp(sec, "txl1", 4) || !memcmp(sec, "fnl1", 4)) {
			bool tex = sec[0] == 't';
			int n = (int)be16(b);
			const uint8_t *tab = b + 4;
			for (int i = 0; i < n; i++) {
				if (tab + i * 8 + 4 > d + send)
					break;
				const uint8_t *nm = tab + be32(tab + i * 8);
				if (nm >= d + send)
					break;
				if (tex && i < LYT_MAX_TEXS) {
					copy_name(l->tex_name[i], 64, nm, 63);
					l->ntex = i + 1;
				} else if (!tex && i < LYT_MAX_FONTS) {
					copy_name(l->font_name[i], 64, nm, 63);
					l->nfont = i + 1;
				}
			}
		} else if (!memcmp(sec, "mat1", 4)) {
			int n = (int)be16(b);
			for (int i = 0; i < n && i < LYT_MAX_MATS; i++) {
				unsigned mo = off + be32(b + 4 + i * 4);
				unsigned next = i + 1 < n ? off + be32(b + 4 + (i + 1) * 4) : send;
				parse_material(&l->mat[i], d, size, mo, next);
				l->nmat = i + 1;
			}
		} else if (!memcmp(sec, "pan1", 4) || !memcmp(sec, "pic1", 4) ||
		           !memcmp(sec, "txt1", 4) || !memcmp(sec, "wnd1", 4) ||
		           !memcmp(sec, "bnd1", 4)) {
			if (l->npane < LYT_MAX_PANES && ssize >= 0x4C) {
				LytPane *p = &l->pane[l->npane];
				memset(p, 0, sizeof *p);
				p->kind = !memcmp(sec, "pic1", 4) ? LYT_PICTURE : !memcmp(sec, "txt1", 4) ? LYT_TEXT :
				          !memcmp(sec, "wnd1", 4) ? LYT_WINDOW : !memcmp(sec, "bnd1", 4) ? LYT_BOUNDING : LYT_PANE;
				p->visible = b[0] & 1;
				p->influence_alpha = (b[0] & 2) != 0;
				p->origin = b[1] > 8 ? 0 : b[1];
				p->alpha = b[2] / 255.0f;
				copy_name(p->name, sizeof p->name, b + 4, 16);
				float *v[10] = { &p->tx, &p->ty, &p->tz, &p->rx, &p->ry, &p->rz,
				                 &p->sx, &p->sy, &p->w, &p->h };
				for (int k = 0; k < 10; k++)
					*v[k] = bef(b + 28 + k * 4);
				p->parent = sp > 0 ? stack[sp - 1] : -1;
				p->mat = -1;
				p->content_mat = -1;
				for (int k = 0; k < 4; k++)
					for (int j = 0; j < 4; j++)
						p->vcol[k][j] = 255.0f;
				p->tc[1][0] = p->tc[3][0] = 1.0f;
				p->tc[2][1] = p->tc[3][1] = 1.0f;
				if (p->kind == LYT_PICTURE && ssize >= 0x60) {
					set_vcol(p, b + 68);
					p->mat = (int)be16(b + 84);
					if (b[86] && ssize >= 0x60 + 32) {
						for (int k = 0; k < 4; k++) {
							p->tc[k][0] = bef(b + 88 + k * 8);
							p->tc[k][1] = bef(b + 92 + k * 8);
						}
					}
				} else if (p->kind == LYT_TEXT && ssize >= 0x74) {
					int buflen = (int)be16(b + 68), slen = (int)be16(b + 70);
					p->mat = (int)be16(b + 72);
					p->font = (int)be16(b + 74);
					p->text_pos = b[76] > 8 ? 0 : b[76];
					int al = b[77];
					p->text_align = al == 0 ? p->text_pos % 3 : al - 1;
					unsigned to = be32(b + 80);
					uint8_t col[16];
					memcpy(col, b + 84, 4);
					memcpy(col + 4, b + 84, 4);
					memcpy(col + 8, b + 88, 4);
					memcpy(col + 12, b + 88, 4);
					set_vcol(p, col);
					p->fsx = bef(b + 92);
					p->fsy = bef(b + 96);
					p->cspace = bef(b + 100);
					p->lspace = bef(b + 104);
					int n = slen / 2;
					if (n <= 0 || n > buflen / 2)
						n = buflen / 2;
					// text lives at an offset from the section start
					unsigned ts = off + to;
					int len = 0;
					while (len < n && len < LYT_TEXT_MAX - 1 && ts + len * 2 + 2 <= send) {
						unsigned c = be16(d + ts + len * 2);
						if (!c)
							break;
						p->text[len++] = (uint16_t)c;
					}
					p->text_len = len;
				} else if (p->kind == LYT_WINDOW && ssize >= 0x68) {
					for (int k = 0; k < 4; k++)
						p->inflate[k] = bef(b + 68 + k * 4);
					int nf = b[84];
					unsigned co = be32(b + 88), fo = be32(b + 92);
					if (co + 20 <= ssize) {
						const uint8_t *c = sec + co;
						set_vcol(p, c);
						p->content_mat = (int)be16(c + 16);
						if (c[18] && co + 20 + 32 <= ssize) {
							for (int k = 0; k < 4; k++) {
								p->tc[k][0] = bef(c + 20 + k * 8);
								p->tc[k][1] = bef(c + 24 + k * 8);
							}
						}
					}
					p->nframes = nf > 8 ? 8 : nf;
					for (int k = 0; k < p->nframes; k++) {
						if (fo + k * 4 + 4 > ssize)
							break;
						unsigned eo = be32(sec + fo + k * 4);
						if (eo + 4 > ssize)
							break;
						p->frame[k].mat = (uint16_t)be16(sec + eo);
						p->frame[k].flip = sec[eo + 2];
					}
				}
				last = l->npane++;
			}
		} else if (!memcmp(sec, "grp1", 4) && ssize >= 0x1C) {
			if (l->ngroup < LYT_MAX_GROUPS) {
				LytGroup *g = &l->group[l->ngroup++];
				memcpy(g->name, sec + 8, 16);
				g->name[16] = 0;
				int cnt = be16(sec + 0x18);
				g->n = 0;
				for (int k = 0; k < cnt && 0x1C + (k + 1) * 16 <= (int)ssize; k++) {
					char nm[17];
					memcpy(nm, sec + 0x1C + k * 16, 16);
					nm[16] = 0;
					int pi = lyt_find_pane(l, nm);
					if (pi >= 0 && g->n < LYT_GROUP_PANES)
						g->pane[g->n++] = pi;
				}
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
	memcpy(l->base_pane, l->pane, sizeof l->pane);
	memcpy(l->base_mat, l->mat, sizeof l->mat);
	return true;
}

void lyt_reset(Lyt *l)
{
	for (int i = 0; i < l->npane; i++) {
		// keep text replaced by the program, restore everything else
		LytPane *p = &l->pane[i];
		uint16_t text[LYT_TEXT_MAX];
		int tl = p->text_len;
		memcpy(text, p->text, sizeof text);
		*p = l->base_pane[i];
		memcpy(p->text, text, sizeof text);
		p->text_len = tl;
	}
	memcpy(l->mat, l->base_mat, sizeof l->mat[0] * (size_t)l->nmat);
}

static int find_named(const char *names, size_t stride, int n, const char *name, size_t cmp)
{
	for (int i = 0; i < n; i++)
		if (strncmp(names + i * stride, name, cmp) == 0)
			return i;
	return -1;
}

int lyt_find_pane(const Lyt *l, const char *name)
{
	return find_named(l->pane[0].name, sizeof(LytPane), l->npane, name, 16);
}

int lyt_find_mat(const Lyt *l, const char *name)
{
	return find_named(l->mat[0].name, sizeof(LytMat), l->nmat, name, 20);
}

int lyt_find_tex(const Lyt *l, const char *name)
{
	return find_named(l->tex_name[0], sizeof l->tex_name[0], l->ntex, name, 63);
}

void lyt_set_text(Lyt *l, int pane, const char *s)
{
	if (pane < 0 || pane >= l->npane)
		return;
	LytPane *p = &l->pane[pane];
	int n = 0;
	for (; s[n] && n < LYT_TEXT_MAX - 1; n++)
		p->text[n] = (uint8_t)s[n];
	p->text_len = n;
}

bool lyt_pane_shown(const Lyt *l, int pane, float *alpha)
{
	float a = 1.0f;
	bool influence = true;   // the pane itself always uses its own alpha
	for (int k = pane, depth = 0; k >= 0 && depth < 40; k = l->pane[k].parent, depth++) {
		if (!l->pane[k].visible)
			return false;
		if (influence)
			a *= l->pane[k].alpha;
		influence = l->pane[k].influence_alpha;
	}
	*alpha = a;
	return a > 0.004f;
}

// ---------------------------------------------------------------- BRLAN

static float hermite(const LytKey *k0, const LytKey *k1, float f)
{
	float span = k1->frame - k0->frame;
	if (span <= 0.0f)
		return k0->value;
	float t = (f - k0->frame) / span, t2 = t * t, t3 = t2 * t;
	return (2 * t3 - 3 * t2 + 1) * k0->value + (t3 - 2 * t2 + t) * k0->slope * span +
	       (-2 * t3 + 3 * t2) * k1->value + (t3 - t2) * k1->slope * span;
}

static float curve_value(const LytAnim *a, const LytCurve *c, float f)
{
	const LytKey *k = a->key + c->key0;
	int n = c->nkeys;
	if (n <= 0)
		return 0.0f;
	if (f <= k[0].frame)
		return k[0].value;
	if (c->step) {
		float v = k[0].value;
		for (int i = 0; i < n && k[i].frame <= f; i++)
			v = k[i].value;
		return v;
	}
	for (int i = 1; i < n; i++)
		if (f < k[i].frame)
			return hermite(&k[i - 1], &k[i], f);
	return k[n - 1].value;
}

void lytanim_free(LytAnim *a)
{
	free(a->entry);
	free(a->curve);
	free(a->key);
	memset(a, 0, sizeof *a);
}

// Walk every curve of a pai1 section; with a == NULL only counts.
static bool walk_pai(const uint8_t *d, unsigned size, unsigned sec, unsigned ssize,
                     LytAnim *a, int *ne, int *nc, int *nk)
{
	const uint8_t *b = d + sec + 8;
	int entries = (int)be16(b + 6);
	unsigned table = be32(b + 8);
	int e_i = 0, c_i = 0, k_i = 0;
	for (int i = 0; i < entries; i++) {
		// the offset table sits at sec + table; each element is relative to sec
		if (sec + table + i * 4 + 4 > sec + ssize)
			return false;
		unsigned bind = sec + be32(d + sec + table + i * 4);
		if (bind + 24 > size)
			return false;
		int ntag = d[bind + 20];
		bool is_mat = d[bind + 21] != 0;
		LytAnimEntry *e = NULL;
		if (a) {
			e = &a->entry[e_i];
			memset(e, 0, sizeof *e);
			copy_name(e->name, sizeof e->name, d + bind, 20);
			e->is_mat = is_mat;
			e->target = -1;
			e->curve0 = c_i;
		}
		int cstart = c_i;
		for (int t = 0; t < ntag; t++) {
			if (bind + 24 + t * 4 + 4 > size)
				return false;
			unsigned tag = bind + be32(d + bind + 24 + t * 4);
			if (tag + 8 > size)
				return false;
			char kind = 0;
			if (!memcmp(d + tag, "RLPA", 4)) kind = 'P';
			else if (!memcmp(d + tag, "RLVI", 4)) kind = 'V';
			else if (!memcmp(d + tag, "RLVC", 4)) kind = 'C';
			else if (!memcmp(d + tag, "RLMC", 4)) kind = 'M';
			else if (!memcmp(d + tag, "RLTS", 4)) kind = 'S';
			else if (!memcmp(d + tag, "RLTP", 4)) kind = 'T';
			int nt = d[tag + 4];
			for (int k = 0; k < nt; k++) {
				if (tag + 8 + k * 4 + 4 > size)
					return false;
				unsigned tr = tag + be32(d + tag + 8 + k * 4);
				if (tr + 12 > size)
					return false;
				int curve = d[tr + 2], cnt = (int)be16(d + tr + 4);
				unsigned ko = tr + be32(d + tr + 8);
				int stride = curve == 2 ? 12 : 8;
				if (!kind || (curve != 1 && curve != 2) || ko + (unsigned)cnt * stride > size)
					continue;
				if (a) {
					if (c_i >= *nc || k_i + cnt > *nk)
						return false;
					LytCurve *c = &a->curve[c_i];
					c->kind = (uint8_t)kind;
					c->id = d[tr];
					c->target = d[tr + 1];
					c->step = curve == 1;
					c->nkeys = (uint16_t)cnt;
					c->key0 = (uint16_t)k_i;
					for (int q = 0; q < cnt; q++) {
						const uint8_t *kp = d + ko + q * stride;
						LytKey *key = &a->key[k_i + q];
						key->frame = bef(kp);
						if (curve == 2) {
							key->value = bef(kp + 4);
							key->slope = bef(kp + 8);
						} else {
							key->value = (float)be16(kp + 4);
							key->slope = 0.0f;
						}
					}
				}
				c_i++;
				k_i += cnt;
			}
		}
		if (a)
			e->ncurve = c_i - cstart;
		e_i++;
	}
	*ne = e_i; *nc = c_i; *nk = k_i;
	return true;
}

bool lytanim_parse(LytAnim *a, const uint8_t *d, unsigned size)
{
	memset(a, 0, sizeof *a);
	if (size < 16 || memcmp(d, "RLAN", 4) != 0)
		return false;
	unsigned off = be16(d + 12);
	int nsec = (int)be16(d + 14);
	for (int s = 0; s < nsec && off + 8 <= size; s++) {
		unsigned ssize = be32(d + off + 4);
		if (ssize < 8 || off + ssize > size)
			return false;
		if (!memcmp(d + off, "pai1", 4) && ssize >= 0x14) {
			const uint8_t *b = d + off + 8;
			a->frames = (int)be16(b);
			a->loop = b[2] != 0;
			int nfiles = (int)be16(b + 4);
			unsigned ftab = off + 0x14;
			for (int i = 0; i < nfiles && i < LYT_ANIM_MAX_FILES; i++) {
				if (ftab + i * 4 + 4 > size)
					break;
				unsigned no = ftab + be32(d + ftab + i * 4);
				if (no >= size)
					break;
				copy_name(a->file[i], sizeof a->file[i], d + no, 47);
				a->nfiles = i + 1;
			}
			int ne = 0, nc = 0, nk = 0;
			if (!walk_pai(d, size, off, ssize, NULL, &ne, &nc, &nk))
				return false;
			a->entry = calloc((size_t)ne + 1, sizeof *a->entry);
			a->curve = calloc((size_t)nc + 1, sizeof *a->curve);
			a->key = calloc((size_t)nk + 1, sizeof *a->key);
			if (!a->entry || !a->curve || !a->key) {
				lytanim_free(a);
				return false;
			}
			int ne2 = 0, nc2 = nc, nk2 = nk;
			if (!walk_pai(d, size, off, ssize, a, &ne2, &nc2, &nk2)) {
				lytanim_free(a);
				return false;
			}
			a->nentry = ne2;
			a->ncurve = nc2;
			a->nkey = nk2;
			for (int i = 0; i < LYT_ANIM_MAX_FILES; i++)
				a->file_tex[i] = -1;
			return true;
		}
		off += ssize;
	}
	return false;
}

void lytanim_bind(LytAnim *a, const Lyt *l)
{
	for (int i = 0; i < a->nentry; i++) {
		LytAnimEntry *e = &a->entry[i];
		e->target = e->is_mat ? lyt_find_mat(l, e->name) : lyt_find_pane(l, e->name);
	}
	for (int i = 0; i < a->nfiles; i++)
		a->file_tex[i] = lyt_find_tex(l, a->file[i]);
}

static void apply_pane(const LytAnim *a, const LytCurve *c, LytPane *p, float f)
{
	float v = curve_value(a, c, f);
	switch (c->kind) {
	case 'P': {
		float *t[10] = { &p->tx, &p->ty, &p->tz, &p->rx, &p->ry, &p->rz,
		                 &p->sx, &p->sy, &p->w, &p->h };
		if (c->target < 10)
			*t[c->target] = v;
		break;
	}
	case 'V':
		p->visible = v > 0.5f;
		break;
	case 'C':
		if (c->target < 16)
			p->vcol[c->target >> 2][c->target & 3] = v;
		else if (c->target == 16)
			p->alpha = v / 255.0f;
		break;
	}
}

static void apply_mat(const LytAnim *a, const LytCurve *c, LytMat *m, float f)
{
	float v = curve_value(a, c, f);
	switch (c->kind) {
	case 'M': {
		int t = c->target;
		if (t >= 4 && t < 8)
			m->black[t - 4] = (int16_t)lroundf(v);
		else if (t >= 8 && t < 12)
			m->white[t - 8] = (int16_t)lroundf(v);
		else if (t >= 12 && t < 16)
			m->reg3[t - 12] = (int16_t)lroundf(v);
		else if (t >= 16 && t < 32) {
			float cl = v < 0 ? 0 : v > 255 ? 255 : v;
			m->konst[(t - 16) >> 2][(t - 16) & 3] = (uint8_t)lroundf(cl);
		}
		break;
	}
	case 'S':
		if (c->id < 3) {
			LytSRT *s = &m->srt[c->id];
			float *t[5] = { &s->tx, &s->ty, &s->rot, &s->sx, &s->sy };
			if (c->target < 5)
				*t[c->target] = v;
			if (m->nsrt <= c->id)
				m->nsrt = c->id + 1;
		}
		break;
	case 'T':
		if (c->id < 3) {
			int fi = (int)lroundf(v);
			if (fi >= 0 && fi < a->nfiles && a->file_tex[fi] >= 0) {
				m->tm[c->id].tex = (uint16_t)a->file_tex[fi];
				if (m->ntexmap <= c->id)
					m->ntexmap = c->id + 1;
			}
		}
		break;
	}
}

int lyt_find_group(const Lyt *l, const char *name)
{
	for (int i = 0; i < l->ngroup; i++)
		if (!strcmp(l->group[i].name, name))
			return i;
	return -1;
}

static bool in_group(const Lyt *l, int group, bool is_mat, int target)
{
	const LytGroup *g = &l->group[group];
	for (int k = 0; k < g->n; k++)
		if (is_mat ? l->pane[g->pane[k]].mat == target : g->pane[k] == target)
			return true;
	return false;
}

void lytanim_apply_group(const LytAnim *a, Lyt *l, float frame, int group)
{
	if (group < 0 || group >= l->ngroup) {
		lytanim_apply(a, l, frame);
		return;
	}
	for (int i = 0; i < a->nentry; i++) {
		const LytAnimEntry *e = &a->entry[i];
		if (e->target < 0 || !in_group(l, group, e->is_mat, e->target))
			continue;
		for (int k = 0; k < e->ncurve; k++) {
			const LytCurve *c = &a->curve[e->curve0 + k];
			if (e->is_mat)
				apply_mat(a, c, &l->mat[e->target], frame);
			else
				apply_pane(a, c, &l->pane[e->target], frame);
		}
	}
}

void lytanim_apply(const LytAnim *a, Lyt *l, float frame)
{
	for (int i = 0; i < a->nentry; i++) {
		const LytAnimEntry *e = &a->entry[i];
		if (e->target < 0)
			continue;
		for (int k = 0; k < e->ncurve; k++) {
			const LytCurve *c = &a->curve[e->curve0 + k];
			if (e->is_mat)
				apply_mat(a, c, &l->mat[e->target], frame);
			else
				apply_pane(a, c, &l->pane[e->target], frame);
		}
	}
}

// ---------------------------------------------------------------- BRFNT

bool lytfont_parse(LytFont *f, const uint8_t *d, unsigned size)
{
	memset(f, 0, sizeof *f);
	if (size < 0x20 || memcmp(d, "RFNT", 4) != 0)
		return false;
	f->d = d;
	f->size = size;
	unsigned off = be16(d + 12);
	int nsec = (int)be16(d + 14);
	bool have_tglp = false;
	for (int s = 0; s < nsec && off + 8 <= size; s++) {
		unsigned ssize = be32(d + off + 4);
		if (ssize < 8 || off + ssize > size)
			break;
		const uint8_t *b = d + off + 8;
		if (!memcmp(d + off, "FINF", 4) && ssize >= 0x20) {
			f->leading = (int8_t)b[1];
			f->alter = (int)be16(b + 2);
			f->def_left = (int8_t)b[4];
			f->def_glyph = b[5];
			f->def_char = (int8_t)b[6];
			f->height = b[0x14];
			f->width = b[0x15];
			f->ascent = b[0x16];
		} else if (!memcmp(d + off, "TGLP", 4) && ssize >= 0x20) {
			f->cell_w = b[0];
			f->cell_h = b[1];
			f->baseline = (int8_t)b[2];
			f->sheet_size = be32(b + 4);
			f->nsheets = (int)be16(b + 8);
			f->sheet_fmt = (int)be16(b + 10);
			f->cols = (int)be16(b + 12);
			f->rows = (int)be16(b + 14);
			f->sheet_w = (int)be16(b + 16);
			f->sheet_h = (int)be16(b + 18);
			f->sheet_off = be32(b + 20);
			have_tglp = true;
		} else if (!memcmp(d + off, "CWDH", 4) && f->ncwdh < 16) {
			f->cwdh[f->ncwdh++] = off + 8;
		} else if (!memcmp(d + off, "CMAP", 4) && f->ncmap < 16) {
			f->cmap[f->ncmap++] = off + 8;
		}
		off += ssize;
	}
	if (!have_tglp || f->cols <= 0 || f->rows <= 0 || f->nsheets <= 0 ||
	    f->sheet_off + (unsigned)f->nsheets * f->sheet_size > size)
		return false;
	if (!f->width)
		f->width = f->cell_w;
	if (!f->height)
		f->height = f->cell_h;
	return true;
}

static int map_char(const LytFont *f, unsigned ch)
{
	for (int i = 0; i < f->ncmap; i++) {
		const uint8_t *b = f->d + f->cmap[i];
		unsigned first = be16(b), last = be16(b + 2), kind = be16(b + 4);
		if (ch < first || ch > last)
			continue;
		if (kind == 0)
			return (int)(be16(b + 12) + (ch - first));
		if (kind == 1)
			return (int)be16(b + 12 + 2 * (ch - first));
		unsigned n = be16(b + 12);
		for (unsigned k = 0; k < n; k++)
			if (be16(b + 14 + k * 4) == ch)
				return (int)be16(b + 16 + k * 4);
	}
	return -1;
}

bool lytfont_glyph(const LytFont *f, unsigned ch, LytGlyph *g)
{
	int idx = map_char(f, ch);
	if (idx < 0)
		idx = f->alter;
	int per = f->cols * f->rows;
	if (idx < 0 || idx >= per * f->nsheets)
		return false;
	g->sheet = idx / per;
	int cell = idx % per;
	g->x = (cell % f->cols) * (f->cell_w + 1);
	g->y = (cell / f->cols) * (f->cell_h + 1);
	g->h = f->cell_h;
	g->left = f->def_left;
	g->glyph_w = f->def_glyph;
	g->char_w = f->def_char;
	for (int i = 0; i < f->ncwdh; i++) {
		const uint8_t *b = f->d + f->cwdh[i];
		int first = (int)be16(b), last = (int)be16(b + 2);
		if (idx >= first && idx <= last) {
			const uint8_t *e = b + 8 + (idx - first) * 3;
			if (e + 3 <= f->d + f->size) {
				g->left = (int8_t)e[0];
				g->glyph_w = e[1];
				g->char_w = (int8_t)e[2];
			}
			break;
		}
	}
	if (g->glyph_w > f->cell_w)
		g->glyph_w = f->cell_w;
	g->w = g->glyph_w;
	return true;
}

const uint8_t *lytfont_sheet(const LytFont *f, int sheet)
{
	if (sheet < 0 || sheet >= f->nsheets)
		return NULL;
	return f->d + f->sheet_off + (unsigned)sheet * f->sheet_size;
}

// ---------------------------------------------------------------- text

#define MAX_LINES 24

typedef struct { int start, len; float width; } Line;

int lyt_text_quads(const LytFont *f, const LytPane *p, LytQuad *out, int max)
{
	if (!f || p->text_len <= 0 || f->width <= 0 || f->height <= 0)
		return 0;
	float sx = p->fsx > 0 ? p->fsx / (float)f->width : 1.0f;
	float sy = p->fsy > 0 ? p->fsy / (float)f->height : 1.0f;
	float step = (f->leading > 0 ? (float)f->leading : (float)f->height) * sy + p->lspace;
	// split into lines and measure them
	Line lines[MAX_LINES];
	int nl = 0;
	lines[0] = (Line){ 0, 0, 0 };
	for (int i = 0; i < p->text_len; i++) {
		unsigned c = p->text[i];
		if (c == '\n' || c == '\r') {
			if (nl + 1 < MAX_LINES)
				lines[++nl] = (Line){ i + 1, 0, 0 };
			continue;
		}
		LytGlyph g;
		if (c < 32 || !lytfont_glyph(f, c, &g))
			continue;
		Line *ln = &lines[nl];
		ln->width += g.char_w * sx + p->cspace;
		ln->len = i + 1 - ln->start;
	}
	nl++;
	float blockw = 0;
	for (int i = 0; i < nl; i++) {
		if (lines[i].width > 0)
			lines[i].width -= p->cspace;
		if (lines[i].width > blockw)
			blockw = lines[i].width;
	}
	float blockh = step * (nl - 1) + f->height * sy;
	float bx = (p->text_pos % 3) * 0.5f * (p->w - blockw);
	float by = (p->text_pos / 3) * 0.5f * (p->h - blockh);
	int n = 0;
	for (int i = 0; i < nl; i++) {
		float x = bx + p->text_align * 0.5f * (blockw - lines[i].width);
		float y = by + step * i;
		for (int k = lines[i].start; k < lines[i].start + lines[i].len; k++) {
			unsigned c = p->text[k];
			LytGlyph g;
			if (c < 32 || !lytfont_glyph(f, c, &g))
				continue;
			if (g.w > 0 && n < max) {
				out[n].x = x + g.left * sx;
				out[n].y = y;
				out[n].w = g.w * sx;
				out[n].h = f->cell_h * sy;
				out[n].sheet = g.sheet;
				out[n].sx = g.x;
				out[n].sy = g.y;
				out[n].sw = g.w;
				out[n].sh = f->cell_h;
				n++;
			}
			x += g.char_w * sx + p->cspace;
		}
	}
	return n;
}
