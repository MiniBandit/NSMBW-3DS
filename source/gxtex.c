// GX (Wii) texture decoding and 3DS swizzling, so the game's own textures
// can be read from the disc dump at runtime.
#include <string.h>
#include "gxtex.h"

static unsigned be16(const uint8_t *p) { return p[0] << 8 | p[1]; }
static unsigned be32(const uint8_t *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static void block_dims(int fmt, int *bw, int *bh, int *bbytes)
{
	switch (fmt) {
	case GX_I4:     *bw = 8; *bh = 8; *bbytes = 32; break;
	case GX_I8:     *bw = 8; *bh = 4; *bbytes = 32; break;
	case GX_IA4:    *bw = 8; *bh = 4; *bbytes = 32; break;
	case GX_CMPR:   *bw = 8; *bh = 8; *bbytes = 32; break;
	case GX_RGBA8:  *bw = 4; *bh = 4; *bbytes = 64; break;
	default:        *bw = 4; *bh = 4; *bbytes = 32; break;   // IA8, 565, 5A3
	}
}

unsigned gx_size(int fmt, int w, int h)
{
	int bw, bh, bb;
	block_dims(fmt, &bw, &bh, &bb);
	return (unsigned)(((w + bw - 1) / bw) * ((h + bh - 1) / bh) * bb);
}

static inline uint32_t rgba(unsigned r, unsigned g, unsigned b, unsigned a)
{
	return r << 24 | g << 16 | b << 8 | a;
}

static uint32_t c565(unsigned v)
{
	unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
	return rgba(r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2, 255);
}

static uint32_t c5a3(unsigned v)
{
	if (v & 0x8000) {
		unsigned r = (v >> 10) & 31, g = (v >> 5) & 31, b = v & 31;
		return rgba(r << 3 | r >> 2, g << 3 | g >> 2, b << 3 | b >> 2, 255);
	}
	unsigned a = (v >> 12) & 7, r = (v >> 8) & 15, g = (v >> 4) & 15, b = v & 15;
	return rgba(r * 17, g * 17, b * 17, a << 5 | a << 2 | a >> 1);
}

// One block of the picture, bw x bh dots, to its place; what lies past the edges is dropped.
static inline void place(uint32_t *dst, int w, int h, int bx, int by, int bw, int bh, const uint32_t *t)
{
	int n = w - bx < bw ? w - bx : bw, rows = h - by < bh ? h - by : bh;
	uint32_t *d = dst + by * w + bx;
	for (int y = 0; y < rows; y++, d += w, t += bw)
		for (int x = 0; x < n; x++)
			d[x] = t[x];
}

bool gx_decode(int fmt, const uint8_t *s, int w, int h, uint32_t *dst)
{
	int bw, bh, bb;
	block_dims(fmt, &bw, &bh, &bb);
	if (fmt != GX_I4 && fmt != GX_I8 && fmt != GX_IA4 && fmt != GX_IA8 &&
	    fmt != GX_RGB565 && fmt != GX_RGB5A3 && fmt != GX_RGBA8 && fmt != GX_CMPR)
		return false;
	for (int by = 0; by < h; by += bh)
	for (int bx = 0; bx < w; bx += bw) {
		const uint8_t *b = s;
		uint32_t t[64];
		s += bb;
		switch (fmt) {
		case GX_I4:
			for (int i = 0; i < 64; i++) {
				unsigned v = (b[i >> 1] >> ((i & 1) ? 0 : 4)) & 15;
				v *= 17;
				t[i] = rgba(v, v, v, v);
			}
			break;
		case GX_I8:
			for (int i = 0; i < 32; i++)
				t[i] = rgba(b[i], b[i], b[i], b[i]);
			break;
		case GX_IA4:
			for (int i = 0; i < 32; i++) {
				unsigned a = (b[i] >> 4) * 17, v = (b[i] & 15) * 17;
				t[i] = rgba(v, v, v, a);
			}
			break;
		case GX_IA8:
			for (int i = 0; i < 16; i++)
				t[i] = rgba(b[i * 2 + 1], b[i * 2 + 1], b[i * 2 + 1], b[i * 2]);
			break;
		case GX_RGB565:
			for (int i = 0; i < 16; i++)
				t[i] = c565(be16(b + i * 2));
			break;
		case GX_RGB5A3:
			for (int i = 0; i < 16; i++)
				t[i] = c5a3(be16(b + i * 2));
			break;
		case GX_RGBA8:   // 32 bytes of AR pairs, then 32 bytes of GB pairs
			for (int i = 0; i < 16; i++)
				t[i] = rgba(b[i * 2 + 1], b[32 + i * 2], b[32 + i * 2 + 1], b[i * 2]);
			break;
		case GX_CMPR:    // 2x2 DXT1 sub-blocks, big-endian colours
			for (int sb = 0; sb < 4; sb++) {
				const uint8_t *d = b + sb * 8;
				unsigned c0 = be16(d), c1 = be16(d + 2);
				uint32_t p[4];
				p[0] = c565(c0);
				p[1] = c565(c1);
				unsigned r0 = p[0] >> 24, g0 = (p[0] >> 16) & 255, b0 = (p[0] >> 8) & 255;
				unsigned r1 = p[1] >> 24, g1 = (p[1] >> 16) & 255, b1 = (p[1] >> 8) & 255;
				if (c0 > c1) {
					p[2] = rgba((2 * r0 + r1) / 3, (2 * g0 + g1) / 3, (2 * b0 + b1) / 3, 255);
					p[3] = rgba((r0 + 2 * r1) / 3, (g0 + 2 * g1) / 3, (b0 + 2 * b1) / 3, 255);
				} else {
					p[2] = rgba((r0 + r1) / 2, (g0 + g1) / 2, (b0 + b1) / 2, 255);
					p[3] = 0;
				}
				uint32_t *o = t + (sb & 1) * 4 + (sb >> 1) * 32;
				for (int y = 0; y < 4; y++, o += 8) {
					unsigned k = d[4 + y];
					o[0] = p[k >> 6];
					o[1] = p[k >> 4 & 3];
					o[2] = p[k >> 2 & 3];
					o[3] = p[k & 3];
				}
			}
			break;
		}
		place(dst, w, h, bx, by, bw, bh, t);
	}
	return true;
}

bool tpl_image(const uint8_t *t, unsigned size, int index,
               int *fmt, int *w, int *h, const uint8_t **data)
{
	if (size < 12 || be32(t) != 0x0020AF30)
		return false;
	unsigned n = be32(t + 4), tab = be32(t + 8);
	if ((unsigned)index >= n || tab + n * 8 > size)
		return false;
	unsigned ih = be32(t + tab + index * 8);
	if (ih + 12 > size)
		return false;
	*h = (int)be16(t + ih);
	*w = (int)be16(t + ih + 2);
	*fmt = (int)be32(t + ih + 4);
	unsigned off = be32(t + ih + 8);
	if (off + gx_size(*fmt, *w, *h) > size)
		return false;
	*data = t + off;
	return true;
}

// Morton order inside an 8x8 tile
static inline unsigned morton(unsigned x, unsigned y)
{
	static const uint8_t m[8] = { 0, 1, 4, 5, 16, 17, 20, 21 };
	return m[x] | m[y] << 1;
}

void c3d_swizzle_rgba8(const uint32_t *src, int w, int h, uint32_t *dst, int tw, int th)
{
	int src_w = w;
	// Row 0 of the texture memory is the top of the image: citro2d sub-texture
	// v = 1 - y / th is image row y (checked against the game's title logo in Azahar).
	// GPU_RGBA8 stores A,B,G,R in memory = 0xRRGGBBAA little-endian
	if (w < tw || h < th)
		memset(dst, 0, (size_t)tw * th * 4);
	w = w < tw ? w : tw;
	h = h < th ? h : th;
	for (int y = 0; y < h; y++) {
		const uint32_t *s = src + y * src_w;
		uint32_t *d = dst + (y >> 3) * (tw >> 3) * 64 + (morton(0, y & 7));
		int x = 0;
		for (; x + 8 <= w; x += 8, s += 8, d += 64) {
			d[0] = s[0], d[1] = s[1], d[4] = s[2], d[5] = s[3];
			d[16] = s[4], d[17] = s[5], d[20] = s[6], d[21] = s[7];
		}
		for (int k = 0; x < w; x++, k++)
			d[morton((unsigned)k, 0)] = s[k];
	}
}

bool gx_decode_pal(int fmt, const uint8_t *s, int w, int h, int palfmt, const uint8_t *pal, int n,
                   uint32_t *dst)
{
	if ((fmt != GX_C4 && fmt != GX_C8) || palfmt < 0 || palfmt > 2)
		return false;
	uint32_t c[256] = { 0 };
	for (int i = 0; i < n && i < 256; i++) {
		unsigned v = (unsigned)pal[i * 2] << 8 | pal[i * 2 + 1], r, g, b, a = 255;
		if (palfmt == 0) {
			r = g = b = v & 255;
			a = v >> 8;
		} else if (palfmt == 1) {
			r = (v >> 11) * 255 / 31; g = ((v >> 5) & 63) * 255 / 63; b = (v & 31) * 255 / 31;
		} else if (v & 0x8000) {
			r = ((v >> 10) & 31) * 255 / 31; g = ((v >> 5) & 31) * 255 / 31; b = (v & 31) * 255 / 31;
		} else {
			r = ((v >> 8) & 15) * 17; g = ((v >> 4) & 15) * 17; b = (v & 15) * 17; a = (v >> 12) * 255 / 7;
		}
		c[i] = (uint32_t)r << 24 | g << 16 | b << 8 | a;
	}
	int bh = fmt == GX_C4 ? 8 : 4;             // blocks are 32 bytes: 8x8 or 8x4
	for (int by = 0; by < h; by += bh)
		for (int bx = 0; bx < w; bx += 8, s += 32) {
			uint32_t t[64];
			if (fmt == GX_C8)
				for (int i = 0; i < 32; i++)
					t[i] = c[s[i]];
			else
				for (int i = 0; i < 32; i++)
					t[2 * i] = c[s[i] >> 4], t[2 * i + 1] = c[s[i] & 15];
			place(dst, w, h, bx, by, 8, bh, t);
		}
	return true;
}
