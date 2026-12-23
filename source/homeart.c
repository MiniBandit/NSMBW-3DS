// See homeart.h.
#include "homeart.h"
#include <stdlib.h>
#include <string.h>
#include "vault.h"

#define SPLASH_W 256
#define SPLASH_H 128
#define SPLASH_AT 0x1580               // the picture in bannertool's model
#define SPLASH_MODEL 0x11580           // that model's size

static uint32_t le(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t be(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static size_t pad(size_t n) { return (n + 63) & ~(size_t)63; }

typedef struct { int x0, y0, x1, y1; } Box;

static Box drawn_part(const uint32_t *p, int w, int h)
{
	Box b = { w, h, 0, 0 };
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++)
			if (p[y * w + x] & 0xFF) {
				b.x0 = x < b.x0 ? x : b.x0;
				b.y0 = y < b.y0 ? y : b.y0;
				b.x1 = x + 1 > b.x1 ? x + 1 : b.x1;
				b.y1 = y + 1 > b.y1 ? y + 1 : b.y1;
			}
	return b;
}

// The logo as large as fits in fw x fh, in the middle of W x H, over what is in out
// (r, g, b, a from 0 to 1). Each new dot is the average of all it covers.
static void draw(const uint32_t *p, int w, Box b, float *out, int W, int H, int fw, int fh)
{
	float bw = (float)(b.x1 - b.x0), bh = (float)(b.y1 - b.y0);
	float s = fw / bw < fh / bh ? fw / bw : fh / bh;
	int nw = (int)(bw * s + 0.5f), nh = (int)(bh * s + 0.5f);
	nw = nw < 1 ? 1 : nw;
	nh = nh < 1 ? 1 : nh;
	for (int y = 0; y < nh; y++)
		for (int x = 0; x < nw; x++) {
			float u0 = b.x0 + x * bw / nw, u1 = b.x0 + (x + 1) * bw / nw;
			float v0 = b.y0 + y * bh / nh, v1 = b.y0 + (y + 1) * bh / nh;
			float sum[4] = { 0 }, all = 0;
			for (int v = (int)v0; v < b.y1 && v < v1; v++)
				for (int u = (int)u0; u < b.x1 && u < u1; u++) {
					float cx = (u + 1 < u1 ? u + 1 : u1) - (u > u0 ? u : u0);
					float cy = (v + 1 < v1 ? v + 1 : v1) - (v > v0 ? v : v0);
					uint32_t c = p[v * w + u];
					float a = (c & 0xFF) / 255.0f * cx * cy;
					sum[0] += (c >> 24) / 255.0f * a;
					sum[1] += (c >> 16 & 0xFF) / 255.0f * a;
					sum[2] += (c >> 8 & 0xFF) / 255.0f * a;
					sum[3] += a;
					all += cx * cy;
				}
			if (all <= 0 || sum[3] <= 0)
				continue;
			float *q = &out[4 * ((y + (H - nh) / 2) * W + x + (W - nw) / 2)], a = sum[3] / all;
			float na = a + q[3] * (1 - a);
			for (int k = 0; k < 3; k++)
				q[k] = (sum[k] / sum[3] * a + q[k] * q[3] * (1 - a)) / na;
			q[3] = na;
		}
}

// Where dot number i of a picture in 8x8 tiles is.
static void tiled(int i, int W, int *x, int *y)
{
	int t = i / 64, k = i % 64;
	*x = t % (W / 8) * 8 + ((k & 1) | (k >> 1 & 2) | (k >> 2 & 4));
	*y = t / (W / 8) * 8 + ((k >> 1 & 1) | (k >> 2 & 2) | (k >> 3 & 4));
}

static int part(float v, int most) { return (int)(v * most + 0.5f); }

static bool icon(uint8_t *at, int size, const uint32_t *logo, int w, Box b)
{
	static const float SKY[2][3] = { { 58, 150, 235 }, { 176, 226, 255 } };      // as tools/discart.py
	float *px = malloc((size_t)(size * size) * 4 * sizeof *px);       // the 3DS's stack is only 32 KB
	if (!px)
		return false;
	for (int y = 0; y < size; y++)
		for (int x = 0; x < size; x++) {
			float *q = &px[4 * (y * size + x)];
			for (int k = 0; k < 3; k++)
				q[k] = (SKY[0][k] + (SKY[1][k] - SKY[0][k]) * y / (size - 1)) / 255.0f;
			q[3] = 1;
		}
	int fit = size * 46 / 48;
	draw(logo, w, b, px, size, size, fit, fit);
	for (int i = 0; i < size * size; i++) {
		int x, y;
		tiled(i, size, &x, &y);
		const float *q = &px[4 * (y * size + x)];
		int c = part(q[0], 31) << 11 | part(q[1], 63) << 5 | part(q[2], 31);
		at[2 * i] = (uint8_t)c;
		at[2 * i + 1] = (uint8_t)(c >> 8);
	}
	free(px);
	return true;
}

static bool icons(uint8_t *smdh, size_t size, const uint32_t *logo, int w, Box b)
{
	if (size < 0x36C0 || memcmp(smdh, "SMDH", 4))
		return false;
	return icon(smdh + 0x2040, 24, logo, w, b) && icon(smdh + 0x24C0, 48, logo, w, b);
}

// The model in the banner is packed (LZ11), but openbanner.py left every byte as it is:
// eight of them after each byte of flags, which are all 0.
static bool splash(uint8_t *bnr, size_t size, const uint32_t *logo, int w, Box b)
{
	if (size < 0x88 || memcmp(bnr, "CBMD", 4) || le(bnr + 8) >= size)
		return false;
	uint8_t *z = bnr + le(bnr + 8);
	if (size - le(bnr + 8) < 4 + SPLASH_MODEL + SPLASH_MODEL / 8 || z[0] != 0x11 || le(z) >> 8 != SPLASH_MODEL)
		return false;
	for (int i = 0; i < SPLASH_MODEL / 8; i++)
		if (z[4 + 9 * i])
			return false;
	float *px = calloc(SPLASH_W * SPLASH_H, 4 * sizeof *px);
	if (!px)
		return false;
	draw(logo, w, b, px, SPLASH_W, SPLASH_H, 240, 116);
	for (int i = 0; i < SPLASH_W * SPLASH_H; i++) {
		int x, y;
		tiled(i, SPLASH_W, &x, &y);
		const float *q = &px[4 * (y * SPLASH_W + x)];
		uint8_t c[2] = { (uint8_t)(part(q[2], 15) << 4 | part(q[3], 15)), (uint8_t)(part(q[0], 15) << 4 | part(q[1], 15)) };
		for (int k = 0; k < 2; k++) {
			size_t p = SPLASH_AT + 2 * (size_t)i + (size_t)k;
			z[4 + p + p / 8 + 1] = c[k];
		}
	}
	free(px);
	return true;
}

bool homeart_put(uint8_t *cia, size_t size, const uint32_t *logo, int w, int h)
{
	Box b = drawn_part(logo, w, h);
	if (b.x1 <= b.x0 || size < 0x2020 || le(cia) != 0x2020)
		return false;
	size_t tmd = pad(0x2020) + pad(le(cia + 8)) + pad(le(cia + 12)), tmd_size = le(cia + 16);
	size_t body = le(cia + 24), at = tmd + pad(tmd_size), meta = at + pad(body), meta_size = le(cia + 20);
	const size_t INFO = 0x140 + 0xC4, CHUNK = INFO + 64 * 36;
	if (tmd > size || tmd_size < CHUNK + 48 || at > size || body > size - at || body < 0x400 ||
	    be(cia + tmd) != 0x10004 || (be(cia + tmd + 0x140 + 0x9C) & 0xFFFF) != 1 || cia[tmd + CHUNK + 7] & 1)
		return false;
	uint8_t *n = cia + at;
	size_t ex = (size_t)le(n + 0x1A0) * 512, ex_size = (size_t)le(n + 0x1A4) * 512, top = (size_t)le(n + 0x1A8) * 512;
	if (memcmp(n + 0x100, "NCCH", 4) || !(n[0x18F] & 4) || ex > body || ex_size > body - ex || ex_size < 0x200 || top > ex_size)
		return false;
	uint8_t *e = n + ex;
	int done = 0;
	for (int i = 0; i < 8; i++) {
		size_t o = le(e + 16 * i + 8), s = le(e + 16 * i + 12);
		bool is_icon = !memcmp(e + 16 * i, "icon\0\0\0", 8);
		if (!is_icon && memcmp(e + 16 * i, "banner\0", 8))
			continue;
		if (o > ex_size - 0x200 || s > ex_size - 0x200 - o)
			return false;
		uint8_t *f = e + 0x200 + o;
		if (!(is_icon ? icons(f, s, logo, w, b) : splash(f, s, logo, w, b)))
			return false;
		vault_sha256(f, s, e + 0x200 - 32 * (i + 1));
		done |= is_icon ? 1 : 2;
	}
	if (done != 3)
		return false;
	if (meta_size >= 0x400 + 0x36C0 && meta <= size && meta_size <= size - meta &&
	    !icons(cia + meta + 0x400, meta_size - 0x400, logo, w, b))
		return false;
	// from the inside out
	uint8_t *t = cia + tmd;
	vault_sha256(e, top, n + 0x1C0);
	vault_sha256(n, body, t + CHUNK + 16);
	vault_sha256(t + CHUNK, 48, t + INFO + 4);
	vault_sha256(t + INFO, 64 * 36, t + 0x140 + 0xA4);
	return true;
}
