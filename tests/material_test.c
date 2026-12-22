// Host tests for what the model reader makes of a material's shader, and for
// palette textures. Includes brres.c to reach its private functions; the
// shader bytes are written here, not taken from the game.
#include <assert.h>
#include "../source/brres.c"
#include "../source/gxtex.h"

static uint8_t f[0x1000];
static size_t at;

static void w32(size_t o, uint32_t v) { for (int i = 0; i < 4; i++) f[o + i] = (uint8_t)(v >> (24 - 8 * i)); }
static void bp(unsigned r, uint32_t v) { f[at] = 0x61; w32(at + 1, r << 24 | (v & 0xFFFFFF)); at += 5; }
static uint32_t col(int a, int b, int c, int d) { return (uint32_t)(a << 12 | b << 8 | c << 4 | d); }
static uint32_t alp(int a, int b, int c, int d) { return (uint32_t)(a << 13 | b << 10 | c << 7 | d << 4); }

enum { MO = 0x10, SH = 0x800, DL = 0x600, LAYERS = 0x480, NAMES = 0xC00 };

static void start(int stages, int ntex, const char *const *names)
{
	memset(f, 0, sizeof f);
	w32(MO, 0x500);
	f[MO + 0x16] = (uint8_t)stages;
	w32(MO + 0x28, SH - MO);
	w32(MO + 0x2C, (uint32_t)ntex);
	w32(MO + 0x30, LAYERS - MO);
	w32(MO + 0x3C, DL - MO);
	w32(SH, 0x200);
	for (int i = 0; i < ntex; i++) {
		size_t t = LAYERS + 0x34 * (size_t)i, n = NAMES + 32 * (size_t)i;
		strcpy((char *)f + n, names[i]);
		w32(t, (uint32_t)(n - t));
	}
	at = SH + 0x20;
}

static const int SAME_UV[8] = { 0, 1, 2, 3, 4, 5, 6, 7 };

static int run(BrMaterial *mt)
{
	Brres b = { 0 };
	b.d = f;
	b.n = sizeof f;
	memset(mt, 0, sizeof *mt);
	return read_shader(&b, MO, 0x500, mt, SAME_UV);
}

int main(void)
{
	BrMaterial m;
	enum { P = 0, C0 = 2, C1 = 4, T = 8, R = 10, RA = 11, ONE = 12, Z = 15 };
	enum { AP = 0, AT = 4, AR = 5, AZ = 7 };

	// a sky: two colours blended by a grey picture
	const char *sky[] = { "sky" };
	start(1, 1, sky);
	bp(0xC0, col(C1, C0, T, Z)); bp(0xC1, alp(AZ, AZ, AZ, AR)); bp(0x28, 0x40);
	at = DL;
	bp(0x41, 0x34A0); bp(0xE2, 100); bp(0xE3, 200 << 12 | 255); bp(0xE4, 10); bp(0xE5, 20 << 12 | 30);
	assert(run(&m) == 0 && m.ramp && !m.tex_alpha && m.use_a && !m.use_rgb && m.has_blend && !m.blend);
	assert(m.ramp_rgb[0][0] == 10 && m.ramp_rgb[0][1] == 20 && m.ramp_rgb[0][2] == 30);
	assert(m.ramp_rgb[1][0] == 100 && m.ramp_rgb[1][1] == 200 && m.ramp_rgb[1][2] == 255);

	// light map first, then the picture (second layer, second UV set) by vertex colour
	const char *road[] = { "texMaskOpaque", "road", "lm_01m" };
	start(2, 3, road);
	bp(0xC0, col(Z, T, R, Z)); bp(0xC1, alp(AZ, AZ, AZ, AR));
	bp(0xC2, col(Z, T, P, Z)); bp(0xC3, alp(AZ, AP, AT, AZ));
	bp(0x28, (0x40 | 2 << 3 | 2) | (0x40 | 1 << 3 | 1) << 12);
	at = DL;
	bp(0x41, 0x34A1); bp(0x40, 0x17);
	assert(run(&m) == 1 && m.uvset == 1 && !m.ramp && m.soft_light && m.tex_alpha && m.use_rgb && m.use_a);
	assert(m.blend && m.bsrc == 4 && m.bdst == 5 && m.zwrite && !m.darken);

	// blob shadow: no picture, darkens what is below
	start(1, 0, NULL);
	bp(0xC0, col(ONE, R, RA, Z)); bp(0xC1, alp(AZ, AZ, AZ, AZ));
	at = DL;
	bp(0x41, 0x3201);
	assert(run(&m) == -2 && m.darken && m.bsrc == 2 && m.bdst == 0);

	// only light maps over a plain colour: that colour, not the light map
	const char *cloud[] = { "lm_01m" };
	start(2, 1, cloud);
	bp(0xC0, col(C0, T, R, Z)); bp(0xC1, alp(AZ, AZ, AZ, AR));
	bp(0xC2, col(Z, C1, P, Z)); bp(0x28, 0x40);
	at = DL;
	bp(0xE4, 255); bp(0xE5, 128 << 12 | 64);
	assert(run(&m) == -2 && m.flat[0] == 255 && m.flat[1] == 128 && m.flat[2] == 64);

	// ice: a later stage turns the grey picture into blue to white
	const char *ice[] = { "ice", "lm_01m" };
	start(3, 2, ice);
	bp(0xC0, 8 << 16 | col(Z, T, ONE, R)); bp(0xC1, alp(AZ, AZ, AZ, AR));
	bp(0xC2, 8 << 16 | col(Z, T, P, Z)); bp(0xC3, alp(AZ, AZ, AZ, AP));
	bp(0xC4, 8 << 16 | col(C0, C1, P, Z)); bp(0xC5, alp(AZ, AZ, AZ, AP));
	bp(0x28, (0x40 | 1 << 3 | 1) | 0x40 << 12);
	at = DL;
	bp(0xE2, 0); bp(0xE3, 157 << 12 | 255); bp(0xE4, 255); bp(0xE5, 255 << 12 | 255);
	assert(run(&m) == 0 && m.ramp && m.ramp_rgb[0][0] == 0 && m.ramp_rgb[0][1] == 157 && m.ramp_rgb[0][2] == 255);
	assert(m.ramp_rgb[1][0] == 255 && m.ramp_rgb[1][1] == 255 && m.ramp_rgb[1][2] == 255);

	// too short to hold a shader: left to the old rules
	Brres b = { 0 };
	b.d = f; b.n = 0x40;
	assert(read_shader(&b, MO, 0x100, &m, SAME_UV) == -1 && m.tex_alpha);

	// palette textures
	uint8_t px[64] = { 0 };
	const uint8_t pal[6] = { 0xF8, 0x00, 0x07, 0xE0, 0x00, 0x1F };   // red, green, blue
	uint32_t out[64];
	px[1] = 1; px[8] = 2; px[32] = 1;
	assert(gx_decode_pal(GX_C8, px, 8, 8, 1, pal, 3, out));
	assert(out[0] == 0xFF0000FF && out[1] == 0x00FF00FF && out[8] == 0x0000FFFF && out[32] == 0x00FF00FF);
	memset(px, 0, sizeof px);
	px[0] = 0x01; px[4] = 0x20;
	assert(gx_decode_pal(GX_C4, px, 8, 8, 1, pal, 3, out));
	assert(out[0] == 0xFF0000FF && out[1] == 0x00FF00FF && out[8] == 0x0000FFFF && !gx_decode_pal(GX_I8, px, 8, 8, 1, pal, 3, out));
	puts("materials ok");
	return 0;
}
