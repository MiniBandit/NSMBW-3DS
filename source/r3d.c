#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "r3d.h"
#include "stereo.h"
#include "gxtex.h"
#include "u8arc.h"
#include "layout.h"
#include "r3d_shbin.h"
#include "skin_shbin.h"
#include "demo.h"
#include "gamefiles.h"

#define OBJECT_DIR GAME_FILES "/Object"
#define MAX_TEX 64
#define MAX_POSES 6

typedef struct {
	char name[40];
	bool ok;
	bool ramp, alpha;           // how the picture was recoloured (see recolour)
	uint8_t ramp_rgb[2][3];
	int wrap[2];
	size_t mix;                 // the material it was blended for, 0: a plain picture
	const Brres *br;            // the file it is from
	int refs;                   // models using it
	C3D_Tex tex;
} GpuTex;

// Background models: what a part hangs from, see r3d_backdrop_prepare.
typedef struct {
	int group;                  // ScrollA..F, -1 none
	float turn;                 // Rotate: radians at the edge of the screen, 0 none
	float pivot[3], lo[3], hi[3];
} Hang;

struct R3DModel {
	Brres *br;
	BrModel *m;
	GpuTex *tex[MAX_TEX];       // shared with the other models out of the same file
	int ntex;
	int mat_tex[64];            // per material: index into tex, -1 none
	bool faint[64];             // per material: hardly to be seen (r3d_faint_material)
	bool hidden[64];            // per material: not drawn (r3d_hide_material)
	bool ball;                  // r3d_ball has been here
	bool layers;                // r3d_layers: the pictures over the first ones are drawn too,
	int over_tex[64][2];        // these (index into tex), -1 none
	BrTexAnim *move[2];         // and the pictures move by these
	float move_t;
	bool *part_hidden;          // per part, or NULL (r3d_hide_parts)
	int live, live_head;        // r3d_draw_live: the poses of this frame,
	u32 live_frame;             // and which frame that is
	Hang *hang;                 // per part, or NULL
	BrVert *tmp;                // posed vertices (CPU)
	// GPU copies of posed vertices. The GPU reads them after the whole frame is
	// recorded, so a pose drawn this frame must not be overwritten: instances of
	// one model in different poses each need their own.
	struct {
		BrVert *v;
		C3D_BufInfo bi;
		const BrAnim *a;
		float frame;
		bool keyed;             // holds exactly (a, frame); false: attached to a body
		u32 used;               // last frame number it was drawn in
	} pose[MAX_POSES];
	float lo[3], hi[3];
	struct Skin *skin;          // moved by the GPU (r3d_film_*): no poses, no tmp
};

#define MAX_ANIMS 160
struct R3DAnims {
	Brres *br;
	struct { char name[40]; BrAnim *a; } e[MAX_ANIMS];
	int n;
};

static DVLB_s *g_dvlb;
static shaderProgram_s g_prog;
static DVLB_s *g_skin_dvlb;
static shaderProgram_s g_skin_prog;
static C3D_AttrInfo g_attr;
static int g_uproj, g_utint, g_ulight, g_ushade;   // of the program in use
static struct { int proj, tint, light, shade; } g_u, g_skin_u;
static int g_uenv;                                 // too: the light maps
static int g_uuv;                                  // only in the other one
static int g_uuvm, g_ubones;                       // only in the skinning one
static u32 g_frame = 1;
static C3D_Mtx g_proj;
static C3D_Mtx g_vp;            // perspective view-projection (r3d_begin_world)
static GPU_TESTFUNC g_depthfn = GPU_GEQUAL;
static bool g_ok;
static bool g_film;             // the skinning program is in use: no light maps
static float g_face[2][3];      // which way right and up are for the model being drawn
static float g_right[3], g_up[3];   // and in the world (r3d_begin_world)
static const BrMaterial *g_lit; // whose light maps are set, NULL: none
static void lights_off(void);
static void lights_free(void);
static bool g_scenery;          // drawing scenery: light per material (set_light)
static GpuTex g_white;

// ---------------------------------------------------------------- state

static void blob_init(void);

bool r3d_init(void)
{
	if (g_ok)
		return true;
	g_dvlb = DVLB_ParseFile((u32 *)(void *)r3d_shbin, r3d_shbin_size);
	if (!g_dvlb)
		return false;
	shaderProgramInit(&g_prog);
	if (shaderProgramSetVsh(&g_prog, &g_dvlb->DVLE[0]) < 0) {
		shaderProgramFree(&g_prog);
		DVLB_Free(g_dvlb);
		g_dvlb = NULL;
		return false;
	}
	g_u.proj = shaderInstanceGetUniformLocation(g_prog.vertexShader, "projection");
	g_u.tint = shaderInstanceGetUniformLocation(g_prog.vertexShader, "tint");
	g_u.light = shaderInstanceGetUniformLocation(g_prog.vertexShader, "light");
	g_u.shade = shaderInstanceGetUniformLocation(g_prog.vertexShader, "shade");
	g_uuv = shaderInstanceGetUniformLocation(g_prog.vertexShader, "uvm");
	g_uenv = shaderInstanceGetUniformLocation(g_prog.vertexShader, "env");
	g_skin_dvlb = DVLB_ParseFile((u32 *)(void *)skin_shbin, skin_shbin_size);
	if (g_skin_dvlb) {
		shaderProgramInit(&g_skin_prog);
		shaderProgramSetVsh(&g_skin_prog, &g_skin_dvlb->DVLE[0]);
		shaderInstance_s *v = g_skin_prog.vertexShader;
		g_skin_u.proj = shaderInstanceGetUniformLocation(v, "projection");
		g_skin_u.tint = shaderInstanceGetUniformLocation(v, "tint");
		g_skin_u.light = shaderInstanceGetUniformLocation(v, "light");
		g_skin_u.shade = shaderInstanceGetUniformLocation(v, "shade");
		g_uuvm = shaderInstanceGetUniformLocation(v, "uvm");
		g_ubones = shaderInstanceGetUniformLocation(v, "bones");
	}
	AttrInfo_Init(&g_attr);
	AttrInfo_AddLoader(&g_attr, 0, GPU_FLOAT, 3);
	AttrInfo_AddLoader(&g_attr, 1, GPU_FLOAT, 2);
	AttrInfo_AddLoader(&g_attr, 2, GPU_BYTE, 4);
	AttrInfo_AddLoader(&g_attr, 3, GPU_UNSIGNED_BYTE, 4);
	// a white 8x8 texture for materials without one
	if (C3D_TexInit(&g_white.tex, 8, 8, GPU_RGBA8)) {
		memset(g_white.tex.data, 0xFF, g_white.tex.size);
		GSPGPU_FlushDataCache(g_white.tex.data, g_white.tex.size);
		g_white.ok = true;
	}
	blob_init();
	g_ok = true;
	return true;
}

// ------------------------------------------------------------ round shadow

static C3D_Tex g_blob;
static BrVert *g_blob_v;
static bool g_blob_ok;

static void blob_init(void)
{
	const int N = 32;
	if (!C3D_TexInit(&g_blob, N, N, GPU_A8))
		return;
	u8 *px = g_blob.data;
	for (int y = 0; y < N; y++)
		for (int x = 0; x < N; x++) {
			float dx = (x - 15.5f) / 15.5f, dy = (y - 15.5f) / 15.5f, d = sqrtf(dx * dx + dy * dy);
			float a = d >= 1.0f ? 0.0f : d < 0.55f ? 1.0f : (1.0f - d) / 0.45f;
			int m = 0;                       // texels go in 8x8 blocks, Z order inside
			for (int b = 0; b < 3; b++)
				m |= ((x >> b & 1) << (2 * b)) | ((y >> b & 1) << (2 * b + 1));
			px[(y / 8 * (N / 8) + x / 8) * 64 + m] = (u8)(a * a * (3.0f - 2.0f * a) * 255.0f);
		}
	C3D_TexFlush(&g_blob);
	C3D_TexSetFilter(&g_blob, GPU_LINEAR, GPU_LINEAR);
	g_blob_v = linearAlloc(6 * sizeof(BrVert));
	if (!g_blob_v) {
		C3D_TexDelete(&g_blob);
		return;
	}
	static const s8 q[6][2] = { { -1, -1 }, { -1, 1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { 1, -1 } };
	for (int i = 0; i < 6; i++)
		g_blob_v[i] = (BrVert){ .x = q[i][0], .y = 0, .z = q[i][1], .u = (q[i][0] + 1) * 0.5f, .v = (q[i][1] + 1) * 0.5f,
		                        .n = { 0, 127, 0, 0 }, .c = { 0, 0, 0, 255 } };
	GSPGPU_FlushDataCache(g_blob_v, 6 * sizeof(BrVert));
	g_blob_ok = true;
}

static void blob_exit(void)
{
	if (!g_blob_ok)
		return;
	C3D_TexDelete(&g_blob);
	linearFree(g_blob_v);
	g_blob_ok = false;
}

static void world_mvp(C3D_Mtx *mvp, const float pos[3], float yaw_deg, float scale);

void r3d_draw_blob(const float pos[3], float r, float dark)
{
	if (!g_ok || !g_blob_ok)
		return;
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, 0, r);
	C3D_BufInfo bi;
	BufInfo_Init(&bi);
	BufInfo_Add(&bi, g_blob_v, sizeof(BrVert), 4, 0x3210);
	C3D_SetBufInfo(&bi);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, &mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, 0, 0, 0, dark);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, 1.0f, 0, 0, 0);
	C3D_TexBind(0, &g_blob);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
	C3D_DepthTest(true, g_depthfn, GPU_WRITE_COLOR);
	C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
}

void r3d_exit(void)
{
	if (!g_ok)
		return;
	blob_exit();
	lights_free();
	if (g_white.ok)
		C3D_TexDelete(&g_white.tex);
	g_white.ok = false;
	shaderProgramFree(&g_prog);
	DVLB_Free(g_dvlb);
	g_dvlb = NULL;
	if (g_skin_dvlb) {
		shaderProgramFree(&g_skin_prog);
		DVLB_Free(g_skin_dvlb);
		g_skin_dvlb = NULL;
	}
	g_ok = false;
}

bool r3d_ready(void) { return g_ok; }

void r3d_new_frame(void) { g_frame++; }

void r3d_state_2d(void)
{
	C3D_DepthTest(true, GPU_ALWAYS, GPU_WRITE_COLOR);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
}

// The pictures lie as the vertices say.
static void uv_plain(void)
{
	for (int i = 0; i < 6; i += 2) {
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + i, 1, 0, 0, 0);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + i + 1, 0, 1, 0, 0);
	}
}

// m: as brtexanim_place gives it. Our v runs the other way.
static void uv_set(int unit, const float m[6])
{
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + unit * 2, m[0], -m[1], m[1] + m[2], 0);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + unit * 2 + 1, -m[3], m[4], 1.0f - m[4] - m[5], 0);
}

static bool g_one_side;
void r3d_one_side(bool on) { g_one_side = on; }

static void begin_common(void)
{
	C2D_Flush();
	C3D_BindProgram(&g_prog);
	g_uproj = g_u.proj, g_utint = g_u.tint, g_ulight = g_u.light, g_ushade = g_u.shade;
	g_film = false;
	g_lit = NULL;
	uv_plain();
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uenv, 0, 0, 0, 0);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uenv + 1, 0, 0, 0, 0);
	C3D_SetAttrInfo(&g_attr);
	C3D_CullFace(g_one_side ? GPU_CULL_BACK_CCW : GPU_CULL_NONE);
	C3D_TexEnv *env = C3D_GetTexEnv(0);
	C3D_TexEnvInit(env);
	C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
	C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
	for (int i = 1; i < 6; i++)
		C3D_TexEnvInit(C3D_GetTexEnv(i));
}

static float g_behind;

void r3d_behind(float px) { g_behind = px; }

void r3d_begin(int w, int h)
{
	if (!g_ok)
		return;
	begin_common();
	// the same pixel space the 2D scene uses; z in [-600, 600], nearer is smaller
	float sh = stereo_shift() / stereo_zoomed(), fw = (float)w / stereo_zoomed(), fh = (float)h / stereo_zoomed();
	Mtx_OrthoTilt(&g_proj, -sh, fw - sh, fh, 0.0f, -600.0f - g_behind, 600.0f - g_behind, true);
	g_depthfn = GPU_GEQUAL;
}

void r3d_begin_world(int w, int h, const float eye[3], const float at[3], float fovy_deg,
                     float znear, float zfar)
{
	if (!g_ok)
		return;
	begin_common();
	C3D_Mtx proj, view;
	if (stereo_side() != 0.0f) {      // an eye each, both looking at the plane `at` is on
		float dx = eye[0] - at[0], dy = eye[1] - at[1], dz = eye[2] - at[2];
		float dist = sqrtf(dx * dx + dy * dy + dz * dz);
		Mtx_PerspStereoTilt(&proj, C3D_AngleFromDegrees(fovy_deg), (float)w / (float)h, znear, zfar,
		                    stereo_side() * dist * 0.03f, dist, false);
	} else {
		Mtx_PerspTilt(&proj, C3D_AngleFromDegrees(fovy_deg), (float)w / (float)h, znear, zfar, false);
	}
	Mtx_LookAt(&view, FVec3_New(eye[0], eye[1], eye[2]), FVec3_New(at[0], at[1], at[2]),
	           FVec3_New(0, 1, 0), false);
	Mtx_Multiply(&g_vp, &proj, &view);
	for (int i = 0; i < 3; i++) {
		g_right[i] = i == 0 ? view.r[0].x : i == 1 ? view.r[0].y : view.r[0].z;
		g_up[i] = i == 0 ? view.r[1].x : i == 1 ? view.r[1].y : view.r[1].z;
	}
	g_proj = g_vp;
	g_depthfn = GPU_GREATER;
}

void r3d_end(void)
{
	if (!g_ok)
		return;
	C2D_Prepare();
	r3d_state_2d();
}

// ---------------------------------------------------------------- loading

static unsigned char *read_whole(const char *path, unsigned *size)
{
	FILE *f = game_fopen(path);
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *b = n > 0 ? malloc((size_t)n) : NULL;
	if (!b || vault_read(f, b, (size_t)n) != (size_t)n) {
		free(b);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*size = (unsigned)n;
	return b;
}

// Files that are open: models out of the same one share it.
#define MAX_FILES 64
static struct { char key[200]; Brres *b; } g_files[MAX_FILES];

static void close_brres(Brres *b)
{
	for (int i = 0; b && !brres_is_shared(b) && i < MAX_FILES; i++)
		if (g_files[i].b == b)
			g_files[i].b = NULL;
	brres_free(b);
}

static Brres *read_brres_file(const char *path, const char *brres);

// A BRRES inside a U8 arc given by full path (LZ-compressed arcs are handled).
static Brres *open_brres_file(const char *path, const char *brres)
{
	char key[200];
	int len = snprintf(key, sizeof key, "%s|%s", path, brres), slot = -1;
	for (int i = 0; i < MAX_FILES; i++)
		if (g_files[i].b && !strcmp(g_files[i].key, key))
			return brres_share(g_files[i].b);
		else if (!g_files[i].b)
			slot = i;
	Brres *b = read_brres_file(path, brres);
	if (b && slot >= 0 && len < (int)sizeof key) {
		memcpy(g_files[slot].key, key, sizeof key);
		g_files[slot].b = b;
	}
	return b;
}

static Brres *read_brres_file(const char *path, const char *brres)
{
	unsigned size = 0;
	unsigned char *data;
	PROF(1, "read", data = read_whole(path, &size));
	if (!data)
		return NULL;
	PROF(2, "unlz", data = layout_unlz(data, &size));
	U8Arc a;
	if (!u8_open_mem(&a, data, size)) {
		free(data);
		return NULL;
	}
	unsigned bsize = 0;
	const unsigned char *b = u8_find_name(&a, brres, &bsize);
	Brres *out = NULL;
	if (b) {
		unsigned char *copy = malloc(bsize);
		if (copy) {
			memcpy(copy, b, bsize);
			PROF(3, "parse", out = brres_open(copy, bsize));
		}
	}
	free(data);   // the arc buffer is not needed once the BRRES is copied out
	return out;
}

// <Object dir>/<arc>.arc, falling back to a search under the game files.
static Brres *open_brres(const char *arc, const char *brres)
{
	char path[256];
	snprintf(path, sizeof path, "%s/%s.arc", OBJECT_DIR, arc);
	Brres *b = open_brres_file(path, brres);
	if (!b && layout_find_arc(arc, path, sizeof path))
		b = open_brres_file(path, brres);
	return b;
}

static int pow2(int v)
{
	int p = 8;
	while (p < v && p < 1024)
		p <<= 1;
	return p;
}

// Apply the material's colour ramp, drop alpha it does not use, and give clear
// pixels their neighbours' colour: they are stored black, and filtering would
// draw that as a dark seam around every see-through picture.
static void recolour(uint32_t *px, int w, int h, const BrMaterial *mt)
{
	int n = w * h;
	bool clear = false;
	uint8_t ramp[3][256];
	for (int k = 0; mt->ramp && k < 3; k++)
		for (int t = 0; t < 256; t++)
			ramp[k][t] = (uint8_t)(mt->ramp_rgb[0][k] + (mt->ramp_rgb[1][k] - mt->ramp_rgb[0][k]) * t / 255);
	for (int i = 0; i < n; i++) {
		uint32_t c = px[i];
		if (mt->ramp)
			c = (uint32_t)ramp[0][c >> 24] << 24 | (uint32_t)ramp[1][(c >> 16) & 255] << 16 |
			    (uint32_t)ramp[2][(c >> 8) & 255] << 8 | (c & 255);
		if (!mt->tex_alpha)
			c |= 255;
		clear |= !(c & 255);
		px[i] = c;
	}
	if (!clear)
		return;
	unsigned long long s[3] = { 0 }, a = 0;
	for (int y = 0; y < h; y++) {
		const uint32_t *p = px + y * w;
		uint32_t row[3] = { 0 }, ra = 0;         // a row is short enough for 32 bits
		for (int x = 0; x < w; x++) {
			uint32_t c = p[x], v = c & 255;
			if (!v)
				continue;
			ra += v;
			row[0] += (c >> 24) * v;
			row[1] += ((c >> 16) & 255) * v;
			row[2] += ((c >> 8) & 255) * v;
		}
		a += ra;
		for (int k = 0; k < 3; k++)
			s[k] += row[k];
	}
	uint32_t mean = a ? (uint32_t)(s[0] / a) << 24 | (uint32_t)(s[1] / a) << 16 | (uint32_t)(s[2] / a) << 8 : 0xFFFFFF00u;
	for (int y = 0; y < h; y++) {
		uint32_t *p = px + y * w;
		for (int x = 0; x < w; x++) {
			if (p[x] & 255)
				continue;
			uint32_t c = x > 0 ? p[x - 1] : 0;
			if (!(c & 255) && x + 1 < w)
				c = p[x + 1];
			if (!(c & 255) && y > 0)
				c = p[x - w];
			if (!(c & 255) && y + 1 < h)
				c = p[x + w];
			p[x] = c & 255 ? c & ~255u : mean;
		}
	}
}

static bool g_smaller;             // loading a scene on an old 3DS

// Half-size image in place; colours weighted by alpha so clear pixels don't bleed.
static void halve(uint32_t *px, int w, int h)
{
	for (int y = 0; y < h / 2; y++)
		for (int x = 0; x < w / 2; x++) {
			const uint32_t *p = &px[y * 2 * w + x * 2], *q = p + w;
			if (!(((p[0] ^ p[1]) | (p[0] ^ q[0]) | (p[0] ^ q[1])) & 255)) {     // one alpha: a plain mean
				const uint32_t M = 0x00FF00FF;
				uint32_t lo = (p[0] & M) + (p[1] & M) + (q[0] & M) + (q[1] & M);
				uint32_t hi = (p[0] >> 8 & M) + (p[1] >> 8 & M) + (q[0] >> 8 & M) + (q[1] >> 8 & M);
				px[y * (w / 2) + x] = p[0] & 255 ? (lo >> 2 & M) | (hi >> 2 & M) << 8 : p[0];
				continue;
			}
			unsigned r = 0, g = 0, b = 0, a = 0;
			for (int k = 0; k < 4; k++) {
				uint32_t c = px[(y * 2 + (k >> 1)) * w + x * 2 + (k & 1)];
				unsigned ca = c & 255;
				r += (c >> 24) * ca;
				g += ((c >> 16) & 255) * ca;
				b += ((c >> 8) & 255) * ca;
				a += ca;
			}
			px[y * (w / 2) + x] = a ? (r / a) << 24 | (g / a) << 16 | (b / a) << 8 | (a + 2) / 4
			                       : px[y * 2 * w + x * 2];
		}
}

// Which edges of a picture are clear all along: 1 left, 2 right, 4 top, 8 bottom.
static int clear_edges(const uint32_t *px, int w, int h)
{
	int e = 15;
	for (int y = 0; y < h; y++)
		e &= ~((px[y * w] & 255 ? 1 : 0) | (px[y * w + w - 1] & 255 ? 2 : 0));
	for (int x = 0; x < w; x++)
		e &= ~((px[x] & 255 ? 4 : 0) | (px[(h - 1) * w + x] & 255 ? 8 : 0));
	return e;
}

// Keeps them clear in a smaller size: a picture that ends there would draw them out in streaks.
static void keep_edges(uint32_t *px, int w, int h, int e)
{
	for (int y = 0; y < h; y++) {
		if (e & 1) px[y * w] &= ~255u;
		if (e & 2) px[y * w + w - 1] &= ~255u;
	}
	for (int x = 0; x < w; x++) {
		if (e & 4) px[x] &= ~255u;
		if (e & 8) px[(h - 1) * w + x] &= ~255u;
	}
}

static bool upload_tex(GpuTex *t, const char *name, const Brres *br, const BrMaterial *mt)
{
	int wrap_s = mt->wrap_s, wrap_t = mt->wrap_t;
	int fmt, w, h;
	const uint8_t *px;
	uint32_t *lin;
	PROF(4, "mix", lin = mt->mix ? brres_mix(br, mt, &w, &h) : NULL);
	if (!lin) {
		if (!brres_texture(br, name, &fmt, &w, &h, &px) || w > 4096 || h > 4096)
			return false;
		lin = malloc((size_t)w * h * 4);
		if (!lin)
			return false;
		int pf, pn;
		const uint8_t *pal;
		bool dec;
		PROF(5, "decode", dec = fmt == GX_C4 || fmt == GX_C8
		         ? brres_palette(br, mt->pal[0] ? mt->pal : name, &pf, &pn, &pal) && gx_decode_pal(fmt, px, w, h, pf, pal, pn, lin)
		         : gx_decode(fmt, px, w, h, lin));
		if (!dec) {
			free(lin);
			return false;
		}
	}
	PROF(6, "recolour", recolour(lin, w, h, mt));
	int tw = pow2(w), th = pow2(h);
	uint32_t *src = lin;
	// resample to the texture's power-of-two size so repeat/clamp behave
	if (w != tw || h != th) {
		src = malloc((size_t)tw * th * 4);
		if (!src) {
			free(lin);
			return false;
		}
		for (int y = 0; y < th; y++)
			for (int x = 0; x < tw; x++)
				src[y * tw + x] = lin[(y * h / th) * w + (x * w / tw)];
	}
	int edges = clear_edges(src, tw, th) & ((wrap_s ? 0 : 3) | (wrap_t ? 0 : 12));
	// an old 3DS has no room for a whole scene's pictures: the big ones a size smaller
	if (g_smaller && (tw >= 128 || th >= 128) && tw > 8 && th > 8) {
		halve(src, tw, th);
		tw >>= 1;
		th >>= 1;
		keep_edges(src, tw, th, edges);
	}
	// with mipmaps: map and background textures are drawn far below their size
	// and shimmer without
	bool ok = C3D_TexInitMipmap(&t->tex, tw, th, GPU_RGBA8);
	if (ok) {
		int lw = tw, lh = th;
		for (int l = 0; l <= t->tex.maxLevel; l++) {
			if (l > 0) {
				PROF(7, "halve", halve(src, lw, lh));
				lw >>= 1;
				lh >>= 1;
				keep_edges(src, lw, lh, edges);
			}
			PROF(8, "swizzle", c3d_swizzle_rgba8(src, lw, lh, (u32 *)C3D_Tex2DGetImagePtr(&t->tex, l, NULL), lw, lh));
		}
		C3D_TexFlush(&t->tex);
		C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
		C3D_TexSetFilterMipmap(&t->tex, GPU_LINEAR);
		static const GPU_TEXTURE_WRAP_PARAM wraps[3] = { GPU_CLAMP_TO_EDGE, GPU_REPEAT, GPU_MIRRORED_REPEAT };
		C3D_TexSetWrap(&t->tex, wraps[wrap_s < 3 ? wrap_s : 0], wraps[wrap_t < 3 ? wrap_t : 0]);
	}
	if (src != lin)
		free(src);
	free(lin);
	snprintf(t->name, sizeof t->name, "%s", name);
	t->ramp = mt->ramp;
	t->alpha = mt->tex_alpha;
	t->mix = mt->mix;
	memcpy(t->ramp_rgb, mt->ramp_rgb, sizeof t->ramp_rgb);
	t->wrap[0] = wrap_s;
	t->wrap[1] = wrap_t;
	t->ok = ok;
	return ok;
}

#define MAX_SHARED_TEX 512
static GpuTex *g_tex[MAX_SHARED_TEX];

static void release_textures(R3DModel *r)
{
	for (int i = 0; i < r->ntex; i++) {
		GpuTex *t = r->tex[i];
		if (--t->refs > 0)
			continue;
		for (int k = 0; k < MAX_SHARED_TEX; k++)
			if (g_tex[k] == t)
				g_tex[k] = NULL;
		C3D_TexDelete(&t->tex);
		free(t);
	}
	r->ntex = 0;
}

static bool same_look(const GpuTex *t, const char *name, const BrMaterial *mt)
{
	return !strcmp(t->name, name) && t->mix == mt->mix && t->ramp == mt->ramp && t->alpha == mt->tex_alpha &&
	       t->wrap[0] == mt->wrap_s && t->wrap[1] == mt->wrap_t &&
	       (!mt->ramp || !memcmp(t->ramp_rgb, mt->ramp_rgb, sizeof t->ramp_rgb));
}

// The picture for a material: one that is loaded already, or a new one.
static GpuTex *get_texture(const Brres *br, const char *name, const BrMaterial *mt)
{
	int slot = -1;
	for (int k = 0; k < MAX_SHARED_TEX; k++)
		if (g_tex[k] && g_tex[k]->br == br && same_look(g_tex[k], name, mt)) {
			g_tex[k]->refs++;
			return g_tex[k];
		} else if (!g_tex[k]) {
			slot = k;
		}
	GpuTex *t = calloc(1, sizeof *t);
	if (!t || !upload_tex(t, name, br, mt)) {
		free(t);
		return NULL;
	}
	t->br = br;
	t->refs = 1;
	if (slot >= 0)
		g_tex[slot] = t;
	return t;
}

static void load_textures(R3DModel *r, const char *variant_name_fn, char variant, const char *prefix)
{
	(void)variant_name_fn;
	BrModel *m = r->m;
	release_textures(r);
	for (int i = 0; i < m->nmats && i < 64; i++) {
		r->mat_tex[i] = -1;
		char name[40];
		snprintf(name, sizeof name, "%s", m->mats[i].tex);
		if (!name[0])
			continue;
		size_t n = strlen(name);
		const char *eq = prefix && *prefix == ',' ? strchr(prefix, '=') : NULL;     // ",panel=1": those get their own
		if (n < 2 || name[n - 2] != '.' || !variant || !prefix)
			;
		else if (eq)
			name[n - 1] = !strncmp(name, prefix + 1, (size_t)(eq - prefix - 1)) ? eq[1] : variant;
		else if (!strncmp(name, prefix, strlen(prefix)))
			name[n - 1] = variant;
		int found = -1;
		for (int k = 0; k < r->ntex; k++)
			if (same_look(r->tex[k], name, &m->mats[i]))
				found = k;
		if (found < 0 && r->ntex < MAX_TEX) {
			GpuTex *t = get_texture(r->br, name, &m->mats[i]);
			if (t) {
				found = r->ntex++;
				r->tex[found] = t;
			}
		}
		r->mat_tex[i] = found;
	}
}

void r3d_layers(R3DModel *r)
{
	if (!r)
		return;
	r->layers = true;
	char nm[48];
	for (int k = 0; k < 2; k++) {
		snprintf(nm, sizeof nm, "%s%s", r->m->name, k ? "sound" : "");
		r->move[k] = brtexanim_load(r->br, nm);
	}
	for (int i = 0; i < r->m->nmats && i < 64; i++)
		for (int k = 0; k < 2; k++) {
			r->over_tex[i][k] = -1;
			const BrOver *o = &r->m->mats[i].over[k];
			if (k >= r->m->mats[i].nover)
				continue;
			BrMaterial mt = r->m->mats[i];         // looks like the material, but for the picture
			memcpy(mt.pal, o->pal, sizeof mt.pal);
			mt.wrap_s = o->wrap_s;
			mt.wrap_t = o->wrap_t;
			mt.ramp = true;
			memcpy(mt.ramp_rgb, o->rgb, sizeof mt.ramp_rgb);
			mt.tex_alpha = false;
			mt.mix = 0;
			for (int t = 0; t < r->ntex && r->over_tex[i][k] < 0; t++)
				if (same_look(r->tex[t], o->tex, &mt))
					r->over_tex[i][k] = t;
			if (r->over_tex[i][k] < 0 && r->ntex < MAX_TEX && (r->tex[r->ntex] = get_texture(r->br, o->tex, &mt)))
				r->over_tex[i][k] = r->ntex++;
		}
}

void r3d_layers_at(R3DModel *r, float frame)
{
	if (r)
		r->move_t = frame;
}

static bool alloc_pose(R3DModel *r, int i)
{
	r->pose[i].v = linearAlloc((size_t)r->m->nverts * sizeof(BrVert));
	if (!r->pose[i].v)
		return false;
	BufInfo_Init(&r->pose[i].bi);
	BufInfo_Add(&r->pose[i].bi, r->pose[i].v, sizeof(BrVert), 4, 0x3210);
	return true;
}

static void upload_pose(R3DModel *r, BrVert *dst);

static bool skin_make(R3DModel *r);
static void skin_free(R3DModel *r);

static R3DModel *load_as(Brres *br, const char *model, bool film)
{
	if (!br)
		return NULL;
	BrModel *m = brmodel_load(br, model);
	if (!m || m->nverts <= 0) {
		brmodel_free(m);
		close_brres(br);
		return NULL;
	}
	R3DModel *r = calloc(1, sizeof *r);
	if (!r) {
		brmodel_free(m);
		close_brres(br);
		return NULL;
	}
	r->br = br;
	r->m = m;
	if (!film)
		r->tmp = malloc((size_t)m->nverts * sizeof(BrVert));
	if (film ? !skin_make(r) : !r->tmp || !alloc_pose(r, 0)) {
		r3d_free(r);
		return NULL;
	}
	load_textures(r, NULL, 0, NULL);
	if (film)
		return r;
	// bind-pose bounds
	brmodel_pose(m, NULL, 0, r->tmp);
	for (int k = 0; k < 3; k++) {
		r->lo[k] = 1e30f;
		r->hi[k] = -1e30f;
	}
	for (int i = 0; i < m->nverts; i++) {
		const float v[3] = { r->tmp[i].x, r->tmp[i].y, r->tmp[i].z };
		for (int k = 0; k < 3; k++) {
			r->lo[k] = fminf(r->lo[k], v[k]);
			r->hi[k] = fmaxf(r->hi[k], v[k]);
		}
	}
	// that pose is the one standing models are drawn in: keep it
	upload_pose(r, r->pose[0].v);
	r->pose[0].a = NULL;
	r->pose[0].frame = 0;
	r->pose[0].keyed = true;
	r->pose[0].used = 0;
	return r;
}

static R3DModel *load_from(Brres *br, const char *model) { return load_as(br, model, false); }

R3DModel *r3d_load(const char *arc, const char *brres, const char *model)
{
	if (!g_ok)
		return NULL;
	R3DModel *r = load_from(open_brres(arc, brres), model);
	demo_log("model %s/%s %s", arc, model, r ? "ok" : "MISSING");
	return r;
}

R3DModel *r3d_load_path(const char *arc_path, const char *brres, const char *model)
{
	if (!g_ok)
		return NULL;
	return load_from(open_brres_file(arc_path, brres), model);
}

void r3d_free(R3DModel *r)
{
	if (!r)
		return;
	release_textures(r);
	for (int i = 0; i < MAX_POSES; i++)
		if (r->pose[i].v)
			linearFree(r->pose[i].v);
	skin_free(r);
	brtexanim_free(r->move[0]);
	brtexanim_free(r->move[1]);
	free(r->tmp);
	free(r->part_hidden);
	free(r->hang);
	brmodel_free(r->m);
	close_brres(r->br);
	free(r);
}

void r3d_set_variant(R3DModel *r, char variant, const char *prefix)
{
	if (r)
		load_textures(r, NULL, variant, prefix);
}

void r3d_turn(R3DModel *r, const char *bone, int axis, float deg)
{
	for (int i = 0; r && i < r->m->nbones; i++)
		if (!strcmp(r->m->bones[i].name, bone) && r->m->bones[i].r[axis] != deg) {
			r->m->bones[i].r[axis] = deg;
			r->m->bones[i].aimed = (u8)(axis + 1);
			for (int k = 0; k < MAX_POSES; k++)       // the poses kept are not it any more
				r->pose[k].keyed = false;
		}
}

void r3d_aim(R3DModel *r, const char *bone, float deg) { r3d_turn(r, bone, 2, deg); }

void r3d_ball(R3DModel *r, const char *tex)
{
	if (!r || r->ball || !r->tmp || !r->m->uv)
		return;
	r->ball = true;
	BrModel *m = r->m;
	float lo[2], hi[2];
	brmodel_pose(m, NULL, 0, r->tmp);
	r3d_bounds(r, lo, hi);
	float w = fmaxf(hi[0] - lo[0], 1e-3f), h = fmaxf(hi[1] - lo[1], 1e-3f);
	for (int i = 0; i < m->nverts; i++) {
		m->uv[i * 2] = (r->tmp[i].x - lo[0]) / w;
		m->uv[i * 2 + 1] = (hi[1] - r->tmp[i].y) / h;
	}
	for (int i = 0; i < m->nmats; i++) {
		BrMaterial *mt = &m->mats[i];
		snprintf(mt->tex, sizeof mt->tex, "%s", tex);
		mt->mix = 0;
		mt->ramp = mt->has_alpha_cmp = mt->use_rgb = mt->add_rgb = false;
		mt->tex_alpha = mt->has_blend = mt->blend = true;
		mt->bsrc = 4;                      // GX: source alpha, one minus that
		mt->bdst = 5;
		mt->zwrite = false;
		mt->wrap_s = mt->wrap_t = 0;
		mt->nover = 0;
		mt->see = 255;
		memcpy(mt->tsrt, (const float[5]){ 1, 1, 0, 0, 0 }, sizeof mt->tsrt);
	}
	for (int i = 0; i < m->nparts; i++)
		m->parts[i].xlu = true;
	load_textures(r, NULL, 0, NULL);
	for (int k = 0; k < MAX_POSES; k++)
		r->pose[k].keyed = false;
}

void r3d_own_bones(R3DModel *r)
{
	for (int i = 0; r && i < r->m->nbones; i++)
		r->m->bones[i].own_place = r->m->bones[i].parent > 0;      // not the hips, which carry the motion
}

void r3d_fit_bones(R3DModel *r, float hips)
{
	r3d_own_bones(r);
	for (int i = 0; r && i < r->m->nbones; i++)
		if (!strcmp(r->m->bones[i].name, "skl_root"))
			r->m->bones[i].way = hips;
}

float r3d_bone_height(const R3DModel *r, const BrAnim *a, float frame, const char *bone)
{
	float w[12];
	return r && brmodel_bone_world(r->m, a, frame, bone, w) ? w[7] : 0;
}

void r3d_black(R3DModel *r, const char *material)
{
	for (int i = 0; r && i < r->m->nmats; i++)
		if (!strcmp(r->m->mats[i].name, material)) {
			r->m->mats[i].ramp = true;
			memset(r->m->mats[i].ramp_rgb, 0, sizeof r->m->mats[i].ramp_rgb);
		}
	if (r)
		load_textures(r, NULL, '0', "player_");
}

void r3d_bounds(const R3DModel *r, float lo[2], float hi[2])
{
	lo[0] = r->lo[0]; lo[1] = r->lo[1];
	hi[0] = r->hi[0]; hi[1] = r->hi[1];
}

R3DModel *r3d_load_beside(const R3DModel *from, const char *model)
{
	return g_ok && from ? load_from(brres_share(from->br), model) : NULL;
}

static R3DAnims *anims_from(Brres *br)
{
	if (!br)
		return NULL;
	R3DAnims *a = calloc(1, sizeof *a);
	if (!a) {
		close_brres(br);
		return NULL;
	}
	a->br = br;
	return a;
}

R3DAnims *r3d_anims_load(const char *arc, const char *brres) { return anims_from(open_brres(arc, brres)); }

R3DAnims *r3d_anims_load_path(const char *arc_path, const char *brres)
{
	return anims_from(open_brres_file(arc_path, brres));
}

void r3d_anims_free(R3DAnims *a)
{
	if (!a)
		return;
	for (int i = 0; i < a->n; i++)
		branim_free(a->e[i].a);
	close_brres(a->br);
	free(a);
}

const BrAnim *r3d_anim(R3DAnims *a, const char *name)
{
	if (!a)
		return NULL;
	for (int i = 0; i < a->n; i++)
		if (!strcmp(a->e[i].name, name))
			return a->e[i].a;
	if (a->n >= MAX_ANIMS)
		return NULL;
	snprintf(a->e[a->n].name, sizeof a->e[a->n].name, "%s", name);
	a->e[a->n].a = branim_load(a->br, name);
	return a->e[a->n++].a;
}

// ---------------------------------------------------------------- drawing

static float g_pitch, g_pitch_mid;
void r3d_tumble(float pitch, float mid) { g_pitch = pitch; g_pitch_mid = mid; }

static void build_model_matrix(C3D_Mtx *mv, const R3DModel *r, const R3DPlace *p)
{
	// model (x right, y up, z toward the viewer) -> screen pixels (y down,
	// smaller z is nearer): yaw about y, scale, flip y and z, roll, translate
	float c = cosf(p->yaw * 0.017453292f), s = sinf(p->yaw * 0.017453292f);
	float cr = cosf(p->roll), sr = sinf(p->roll);
	float k = p->scale;
	float fy = (p->flip_y ? 1.0f : -1.0f) * (p->yscale > 0 ? p->yscale : 1.0f);
	Mtx_Identity(mv);
	// before the roll: x' = k*(c*x + s*z) + dx ; y' = fy*k*y + dy
	mv->r[0].x = cr * k * c;  mv->r[0].y = -sr * fy * k;  mv->r[0].z = cr * k * s;
	mv->r[0].w = p->x + cr * p->dx - sr * p->dy;
	mv->r[1].x = sr * k * c;  mv->r[1].y = cr * fy * k;   mv->r[1].z = sr * k * s;
	mv->r[1].w = p->y + sr * p->dx + cr * p->dy;
	mv->r[2].x = k * s;       mv->r[2].y = 0;             mv->r[2].z = -k * c;     mv->r[2].w = 0;
	if (g_pitch != 0) {
		float pc = cosf(g_pitch), ps = sinf(g_pitch), h = g_pitch_mid / k;
		for (int i = 0; i < 3; i++) {
			float y = mv->r[i].y, z = mv->r[i].z, ny = y * pc + z * ps;
			mv->r[i].w += (y - ny) * h;
			mv->r[i].y = ny;
			mv->r[i].z = z * pc - y * ps;
		}
	}
	if (p->backdrop) {
		// scenery is far deeper than the pass's z range: fit it in, or it is cut off
		float mid = (r->lo[2] + r->hi[2]) * 0.5f, half = (r->hi[2] - r->lo[2]) * 0.5f;
		float kz = 280.0f / (half > 1.0f ? half : 1.0f);
		mv->r[2].x = 0;
		mv->r[2].z = -kz;
		mv->r[2].w = kz * mid;
	}
}

// Light for models turned by yaw (degrees) and roll (radians): over the
// viewer's left shoulder, the same as tools/render.py so models match the
// pre-rendered sprites.
static void set_light(bool lit, float yaw_deg, float roll)
{
	static const float plain[2][3] = { { 1, 0, 0 }, { 0, 1, 0 } };
	memcpy(g_face, plain, sizeof g_face);
	g_lit = NULL;
	g_scenery = !lit;
	if (!lit) {
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ulight, -0.451f, 0.551f, 0.702f, 0);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, 1.0f, 0, 0, 0);
		return;
	}
	const float L[3] = { -0.451f, 0.551f, 0.702f };
	float cr = cosf(roll), sr = sinf(roll);
	float x = L[0] * cr - L[1] * sr, y = L[0] * sr + L[1] * cr, z = L[2];
	float c = cosf(yaw_deg * 0.017453292f), s = sinf(yaw_deg * 0.017453292f);
	float lz = s * x + c * z, pc = cosf(g_pitch), ps = sinf(g_pitch);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ulight, c * x - s * z, y * pc + lz * ps, lz * pc - y * ps, 0);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, 0.62f, 0.48f, 0, 0);
}

static GPU_TESTFUNC gx_to_gpu(int c)
{
	static const GPU_TESTFUNC t[8] = { GPU_NEVER, GPU_LESS, GPU_EQUAL, GPU_LEQUAL,
	                                   GPU_GREATER, GPU_NOTEQUAL, GPU_GEQUAL, GPU_ALWAYS };
	return t[c & 7];
}

static GPU_BLENDFACTOR gx_factor(int f, bool src)
{
	switch (f) {
	case 0: return GPU_ZERO;
	case 1: return GPU_ONE;
	case 2: return src ? GPU_DST_COLOR : GPU_SRC_COLOR;
	case 3: return src ? GPU_ONE_MINUS_DST_COLOR : GPU_ONE_MINUS_SRC_COLOR;
	case 4: return GPU_SRC_ALPHA;
	case 5: return GPU_ONE_MINUS_SRC_ALPHA;
	case 6: return GPU_DST_ALPHA;
	default: return GPU_ONE_MINUS_DST_ALPHA;
	}
}

// What an area's light makes of the actors in it (tools/arealight.py).
#define AREAS 32
static float g_area_light[AREAS][5][3] = { { { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 }, { 1, 1, 1 } } };
static int g_area, g_nareas;
static int g_lscene;             // whose light maps

void r3d_area_light(int theme)
{
	if (!g_nareas) {
		g_nareas = 1;
		for (int i = 0; i < 15; i++)
			g_area_light[0][i / 3][i % 3] = 1.0f;
		FILE *f = data_fopen("romfs:/lv/light.bin");
		u16 n[2];
		if (f && fread(n, sizeof n, 1, f) == 1 && n[0] <= AREAS && n[1] == 5 &&
		    fread(g_area_light, sizeof g_area_light[0], n[0], f) == n[0])
			g_nareas = n[0];
		if (f)
			fclose(f);
	}
	g_area = theme > 0 && theme < g_nareas ? theme : 0;
	g_lscene = theme > 0 && theme < 23 ? theme : 0;
}

void r3d_world_light(int world)
{
	r3d_area_light(0);
	if (world >= 1 && world <= 9)
		g_lscene = 22 + world;
}

// ---- light maps
//
// The game lights nearly everything with small pictures of a lit ball (Env/*.arc), laid
// over the model by where each face looks: one for the light, one for the shine.
// tools/lightmaps.py makes them; a build from before that has none, and gets plain ones
// with the same main light. Scenes: a course's theme, then the maps of worlds 1 to 9.
#define LM_SIZE 32
#define LM_MAPS 20
#define LM_COURSES 23
static struct { int scene, map; u32 used; C3D_Tex tex; } g_lm[40];
static int g_nlm;
static FILE *g_lm_file;
static bool g_lm_looked;

static void lights_free(void)
{
	for (int i = 0; i < g_nlm; i++)
		C3D_TexDelete(&g_lm[i].tex);
	g_nlm = 0;
	if (g_lm_file)
		fclose(g_lm_file);
	g_lm_file = NULL;
	g_lm_looked = false;
}

static bool read_light(int scene, int map, u8 *rgb)
{
	const size_t n = LM_SIZE * LM_SIZE * 3;
	if (!g_lm_looked) {
		g_lm_looked = true;
		g_lm_file = data_fopen("romfs:/lv/lmap.bin");
		struct { char id[4]; u16 n[3]; } h;
		if (g_lm_file && (fread(&h, 1, 10, g_lm_file) != 10 || memcmp(h.id, "LMAP", 4) || h.n[0] != LM_COURSES + 9 ||
		                  h.n[1] != LM_MAPS || h.n[2] != LM_SIZE)) {
			fclose(g_lm_file);
			g_lm_file = NULL;
		}
		demo_log("light maps: %s", g_lm_file ? "the game's" : "plain");
	}
	return g_lm_file && !fseek(g_lm_file, (long)(10 + (size_t)(scene * LM_MAPS + map) * n), SEEK_SET) &&
	       fread(rgb, 1, n, g_lm_file) == n;
}

// base + key * how far a face looks along d
typedef struct { float base[3], key[3], d[3]; } PlainLight;

static void plain_light(int scene, int map, u8 *rgb)
{
	static const PlainLight course[3][2] = {
		{ { { .46f, .46f, .46f }, { .40f, .40f, .40f }, { .45f, .60f, .66f } },
		  { { .20f, .22f, .21f }, { -.27f, -.29f, -.29f }, { -.15f, 0, .99f } } },
		{ { { .48f, .48f, .48f }, { .55f, .55f, .55f }, { -.45f, .45f, .77f } },
		  { { .06f, .06f, .06f }, { .16f, .16f, .16f }, { -.60f, .60f, .53f } } },
		{ { { .50f, .54f, .55f }, { .41f, .54f, .53f }, { .30f, .60f, .74f } },
		  { { .02f, .02f, .01f }, { .21f, .21f, .22f }, { .75f, .60f, .28f } } } };
	static const PlainLight world[3][2] = {
		{ { { .61f, .60f, .62f }, { .45f, .44f, .37f }, { .45f, .45f, .77f } },
		  { { .07f, .08f, .08f }, { .60f, .57f, .48f }, { .75f, .60f, .28f } } },
		{ { { .68f, .65f, .69f }, { .37f, .38f, .32f }, { .60f, 0, .80f } },
		  { { .10f, .11f, .11f }, { .58f, .56f, .48f }, { .90f, .30f, .32f } } },
		{ { { .51f, .51f, .70f }, { .46f, .46f, .36f }, { .30f, .30f, .91f } },
		  { { .06f, .06f, .06f }, { .16f, .16f, .16f }, { .60f, .60f, .53f } } } };
	int kind = map < 2 ? 0 : map < 6 ? 1 : 2;
	const PlainLight *l = scene < LM_COURSES ? &course[kind][map & 1] : &world[kind][map & 1];
	static const float hot[3] = { 1, .62f, .55f }, even[3] = { 1, 1, 1 };
	const float *c = scene == LM_COURSES + 7 && !(map & 1) ? hot : even;
	if (scene < g_nareas && kind)            // the area's own colour, which every build has
		c = g_area_light[scene][kind == 1 ? 0 : map < 8 ? 1 : map < 14 ? 2 : map < 18 ? 3 : 4];
	for (int i = 0; i < LM_SIZE * LM_SIZE; i++) {
		float x = ((float)(i % LM_SIZE) + 0.5f) * 2 / LM_SIZE - 1, y = 1 - ((float)(i / LM_SIZE) + 0.5f) * 2 / LM_SIZE;
		float q = fmaxf(sqrtf(x * x + y * y), 1);
		x /= q, y /= q;
		float k = fmaxf(x * l->d[0] + y * l->d[1] + sqrtf(fmaxf(1 - x * x - y * y, 0)) * l->d[2], 0);
		if (map & 1)
			k *= k, k *= k;                  // a highlight is smaller than the light
		for (int ch = 0; ch < 3; ch++)
			rgb[i * 3 + ch] = (u8)(fminf(fmaxf((l->base[ch] + l->key[ch] * k) * c[ch], 0), 1) * 255.0f + 0.5f);
	}
}

static C3D_Tex *light_tex(int map)
{
	int old = -1;
	for (int i = 0; i < g_nlm; i++) {
		if (g_lm[i].scene == g_lscene && g_lm[i].map == map) {
			g_lm[i].used = g_frame;
			return &g_lm[i].tex;
		}
		if (g_lm[i].used + 2 < g_frame && (old < 0 || g_lm[i].used < g_lm[old].used))
			old = i;            // (the GPU may still be at the frame before)
	}
	if (g_nlm < (int)(sizeof g_lm / sizeof *g_lm) && C3D_TexInit(&g_lm[g_nlm].tex, LM_SIZE, LM_SIZE, GPU_RGB8)) {
		old = g_nlm++;
		C3D_TexSetFilter(&g_lm[old].tex, GPU_LINEAR, GPU_LINEAR);
		C3D_TexSetWrap(&g_lm[old].tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
	}
	if (old < 0)
		return NULL;
	static u8 rgb[LM_SIZE * LM_SIZE * 3];
	if (!read_light(g_lscene, map, rgb))
		plain_light(g_lscene, map, rgb);
	u8 *px = g_lm[old].tex.data;
	for (int i = 0; i < LM_SIZE * LM_SIZE; i++) {
		int x = i % LM_SIZE, y = i / LM_SIZE, m = 0;     // 8x8 blocks, Z order inside
		for (int b = 0; b < 3; b++)
			m |= ((x >> b & 1) << (2 * b)) | ((y >> b & 1) << (2 * b + 1));
		u8 *q = px + ((y / 8 * (LM_SIZE / 8) + x / 8) * 64 + m) * 3;
		q[0] = rgb[i * 3 + 2], q[1] = rgb[i * 3 + 1], q[2] = rgb[i * 3];
	}
	C3D_TexFlush(&g_lm[old].tex);
	g_lm[old].scene = g_lscene;
	g_lm[old].map = map;
	g_lm[old].used = g_frame;
	return &g_lm[old].tex;
}

// Right and up of the picture in the model's own directions.
static void light_faces(const float right[3], const float up[3])
{
	for (int k = 0; k < 2; k++) {
		const float *v = k ? up : right;
		float n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
		for (int i = 0; i < 3; i++)
			g_face[k][i] = n > 1e-6f ? v[i] / n : 0;
	}
	g_lit = NULL;
}

static void lights_off(void)
{
	for (int i = 1; i < 4; i++)
		C3D_TexEnvInit(C3D_GetTexEnv(i));
	C3D_TexEnv *env = C3D_GetTexEnv(0);
	C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
	C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uenv, 0, 0, 0, 0);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uenv + 1, 0, 0, 0, 0);
	for (int i = 2; i < 6; i += 2) {
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + i, 1, 0, 0, 0);
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + i + 1, 0, 1, 0, 0);
	}
	g_lit = NULL;
}

static bool same_light(const BrMaterial *a, const BrMaterial *b)
{
	return a->lm == b->lm && a->lm2 == b->lm2 && a->lm_how == b->lm_how && a->lm_over == b->lm_over &&
	       a->lm_gain == b->lm_gain && a->lm_tint == b->lm_tint && !memcmp(a->lm_add, b->lm_add, 3) && a->add_rgb == b->add_rgb;
}

// Lays a material's light maps over it, as its shader does.
static bool lights_on(const BrMaterial *mt)
{
	if (g_film || !mt->lm || mt->nover)
		return false;
	bool shine = mt->lm2 && (mt->lm_over || mt->lm_gain);
	C3D_Tex *a = light_tex(mt->lm - 1), *b = shine ? light_tex(mt->lm2 - 1) : NULL;
	if (!a)
		return false;
	C3D_TexBind(1, a);
	if (b)
		C3D_TexBind(2, b);
	else if (g_white.ok)
		C3D_TexBind(2, &g_white.tex);
	if (g_lit && same_light(g_lit, mt))
		return true;
	lights_off();
	g_lit = mt;
	for (int i = 2; i < 6; i++)
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuv + i, 0, 0, 0, 0);
	// a little inside the edge, where the ball's picture ends
	const float k = 0.5f - 0.5f / LM_SIZE;
	for (int i = 0; i < 2; i++)
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uenv + i, g_face[i][0] * k, g_face[i][1] * k, g_face[i][2] * k, 0.5f);
	C3D_TexEnv *env = C3D_GetTexEnv(0);
	if (mt->lm_how && !mt->add_rgb) {
		C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE1, GPU_PRIMARY_COLOR, GPU_TEXTURE0);
		C3D_TexEnvFunc(env, C3D_RGB, GPU_ADD_MULTIPLY);
	} else {
		if (mt->add_rgb)
			C3D_TexEnvFunc(env, C3D_RGB, GPU_ADD);
		env = C3D_GetTexEnv(1);
		C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, GPU_TEXTURE1, 0);
		C3D_TexEnvFunc(env, C3D_RGB, GPU_MODULATE);
	}
	if (b) {
		env = C3D_GetTexEnv(2);
		if (mt->lm_over) {
			C3D_TexEnvSrc(env, C3D_RGB, GPU_PRIMARY_COLOR, GPU_PREVIOUS, GPU_TEXTURE2);
			C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
		} else {
			C3D_TexEnvSrc(env, C3D_RGB, GPU_TEXTURE2, mt->lm_tint ? GPU_PRIMARY_COLOR : GPU_CONSTANT, GPU_PREVIOUS);
			C3D_TexEnvFunc(env, C3D_RGB, GPU_MULTIPLY_ADD);
			C3D_TexEnvColor(env, 0xFF000000u | (u32)mt->lm_gain * 0x010101u);
		}
	}
	if (mt->lm_add[0] | mt->lm_add[1] | mt->lm_add[2]) {
		env = C3D_GetTexEnv(3);
		C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, GPU_CONSTANT, 0);
		C3D_TexEnvFunc(env, C3D_RGB, GPU_ADD);
		C3D_TexEnvColor(env, 0xFF000000u | (u32)mt->lm_add[2] << 16 | (u32)mt->lm_add[1] << 8 | mt->lm_add[0]);
	}
	return true;
}

#define FAINT 0.25f          // a road that is not open yet

// Texture, blending and depth for a part; false if it is not drawn at all.
// pic: another picture than the material's own (index into tex), or -1.
static bool part_state_pic(R3DModel *r, int i, const float tint[4], bool *adding, int pic)
{
	const BrModel *m = r->m;
	const BrPart *pt = &m->parts[i];
	const BrMaterial *mt = &m->mats[pt->mat];
	if ((pt->mat < 64 && r->hidden[pt->mat]) || (r->part_hidden && r->part_hidden[i]))
		return false;
	int ti = pic >= 0 ? pic : pt->mat < 64 ? r->mat_tex[pt->mat] : -1;
	C3D_Tex *tex = ti >= 0 ? &r->tex[ti]->tex : (g_white.ok ? &g_white.tex : NULL);
	if (!tex)
		return false;
	bool maps = lights_on(mt);
	if (!maps && g_lit)
		lights_off(), *adding = false;
	const float *c = g_area_light[0][0];
	if (maps || (!g_film && !mt->lm)) {      // the maps do it all, and without any the game leaves it as it is
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, 1.0f, 0, 0, 0);
	} else {
		if (g_scenery)
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, mt->soft_light ? 0.76f : 1.0f, mt->soft_light ? 0.32f : 0.0f, 0, 0);
		else
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, 0.62f, 0.48f, 0, 0);
		static const char kinds[] = "opebi";
		const char *k = mt->light ? strchr(kinds, mt->light) : NULL;
		if (k && g_nareas)
			c = g_area_light[g_area][k - kinds];
	}
	float solid = tint[3] * (pt->mat < 64 && r->faint[pt->mat] ? FAINT : 1.0f);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0] * c[0], tint[1] * c[1], tint[2] * c[2], solid);
	C3D_TexBind(0, tex);
	// GX joins two compares; one of them is "always" (7) in practice
	int cmp = mt->acomp0 != 7 ? mt->acomp0 : mt->acomp1, ref = mt->acomp0 != 7 ? mt->aref0 : mt->aref1;
	if (mt->has_alpha_cmp && (cmp == 4 || (cmp == 6 && ref > 0)))
		C3D_AlphaTest(true, gx_to_gpu(cmp), ref);
	else
		C3D_AlphaTest(false, GPU_ALWAYS, 0);
	// solid materials ignore the texture's alpha, as on the Wii; blending them
	// lets what is behind show through
	bool own = mt->has_blend ? mt->blend : pt->xlu;
	bool blend = own || tint[3] < 1.0f;
	GPU_BLENDFACTOR src = blend ? GPU_SRC_ALPHA : GPU_ONE, dst = blend ? GPU_ONE_MINUS_SRC_ALPHA : GPU_ZERO;
	if (own && mt->has_blend)
		src = gx_factor(mt->bsrc, true), dst = gx_factor(mt->bdst, false);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, src, dst, GPU_ONE, GPU_ZERO);
	C3D_DepthTest(true, g_depthfn, !blend || (own && mt->has_blend && mt->zwrite) ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
	if (maps) {
		*adding = mt->add_rgb;
	} else if (mt->add_rgb != *adding) {
		*adding = mt->add_rgb;
		C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_RGB, *adding ? GPU_ADD : GPU_MODULATE);
	}
	return true;
}

static bool part_state(R3DModel *r, int i, const float tint[4], bool *adding)
{
	return part_state_pic(r, i, tint, adding, -1);
}

static void parts_done(bool adding)
{
	if (g_lit)
		lights_off();
	if (adding)
		C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_RGB, GPU_MODULATE);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
	               GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

// The further pictures of a material and how they all lie now; mat -1: none any more.
static void layers_on(R3DModel *r, int mat)
{
	const BrMaterial *mt = mat >= 0 && mat < 64 ? &r->m->mats[mat] : NULL;
	float u[6] = { 1, 0, 0, 0, 1, 0 };
	const BrTexAnim *mv = NULL;
	float f[2] = { 0, 0 };
	for (int k = 0; k < 2; k++) {
		int n = brtexanim_frames(r->move[k]);
		f[k] = n > 0 ? fmodf(r->move_t, (float)n) : 0;
		if (mt && !mv && brtexanim_place(r->move[k], mt, f[k], u))
			mv = r->move[k];
	}
	uv_set(0, u);
	for (int k = 0; k < 2; k++) {
		C3D_TexEnv *env = C3D_GetTexEnv(1 + k);
		C3D_TexEnvInit(env);
		int t = mt && k < mt->nover ? r->over_tex[mat][k] : -1;
		if (t >= 0 || g_white.ok)              // never none: citro3d looks into it
			C3D_TexBind(1 + k, t >= 0 ? &r->tex[t]->tex : &g_white.tex);
		if (t < 0)
			continue;
		brtexanim_over(mv, mt, k, mv == r->move[1] ? f[1] : f[0], u);
		uv_set(1 + k, u);
		C3D_TexEnvSrc(env, C3D_RGB, GPU_PREVIOUS, k ? GPU_TEXTURE2 : GPU_TEXTURE1, 0);
		C3D_TexEnvFunc(env, C3D_RGB, mt->over[k].mul ? GPU_MODULATE : GPU_ADD);
	}
}

static void draw_parts_mvp(R3DModel *r, const C3D_Mtx *mvp, const float tint[4], int buf)
{
	const BrModel *m = r->m;
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0], tint[1], tint[2], tint[3]);
	C3D_SetBufInfo(&r->pose[buf].bi);
	bool adding = false;
	int mat = -1;
	for (int i = 0; i < m->nparts; i++) {
		if (r->layers && m->parts[i].mat != mat) {
			if (g_lit)
				lights_off(), adding = false;
			layers_on(r, mat = m->parts[i].mat);
		}
		if (part_state(r, i, tint, &adding))
			C3D_DrawArrays(GPU_TRIANGLES, m->parts[i].first, m->parts[i].count);
	}
	parts_done(adding);
	if (r->layers)
		layers_on(r, -1);
}

static void draw_parts(R3DModel *r, const R3DPlace *p, int buf)
{
	C3D_Mtx mv, mvp;
	build_model_matrix(&mv, r, p);
	Mtx_Multiply(&mvp, &g_proj, &mv);
	set_light(p->lit, p->yaw, p->roll);
	light_faces((const float[3]){ mv.r[0].x, mv.r[0].y, mv.r[0].z }, (const float[3]){ -mv.r[1].x, -mv.r[1].y, -mv.r[1].z });
	// depth is 0 far .. 1 near; the backdrops take the far fifth, so their own
	// parts sort properly and characters are always in front
	if (p->backdrop)
		C3D_DepthMap(true, -0.1f, p->backdrop == 1 ? 0.0f : 0.1f);
	draw_parts_mvp(r, &mvp, p->tint, buf);
	if (p->backdrop)
		C3D_DepthMap(true, -1.0f, 0.0f);
}

static void upload_pose(R3DModel *r, BrVert *dst)
{
	BrModel *m = r->m;
	for (int i = 0; i < m->nparts; i++) {
		const BrPart *pt = &m->parts[i];
		for (int k = pt->first; k < pt->first + pt->count; k++) {
			dst[k].x = r->tmp[k].x;
			dst[k].y = r->tmp[k].y;
			dst[k].z = r->tmp[k].z;
			// GX v runs down the image, the GPU's up (see c3d_swizzle_rgba8)
			dst[k].u = r->tmp[k].u;
			dst[k].v = 1.0f - r->tmp[k].v;
			memcpy(dst[k].n, r->tmp[k].n, sizeof dst[k].n);
			memcpy(dst[k].c, r->tmp[k].c, sizeof dst[k].c);
		}
	}
	GSPGPU_FlushDataCache(dst, (size_t)m->nverts * sizeof(BrVert));
}

// The buffer holding this pose, posing it if needed. root: see brmodel_pose_at.
static int free_pose(R3DModel *r)
{
	int old = -1;
	for (int i = 0; i < MAX_POSES; i++) {
		if (!r->pose[i].v) {
			if (alloc_pose(r, i))
				return i;
			break;
		}
		if (r->pose[i].used != g_frame && (old < 0 || r->pose[i].used < r->pose[old].used))
			old = i;
	}
	return old >= 0 ? old : 0;
}

static int pose_for(R3DModel *r, const BrAnim *a, float frame, const float *root)
{
	if (!a)
		frame = 0;
	int free_i = -1, empty = -1, near_i = 0;
	float near_d = 1e30f;
	for (int i = 0; i < MAX_POSES; i++) {
		if (!r->pose[i].v) {
			if (empty < 0)
				empty = i;
			continue;
		}
		if (!root && r->pose[i].keyed && r->pose[i].a == a) {
			float d = fabsf(r->pose[i].frame - frame);
			if (d < 0.01f) {
				r->pose[i].used = g_frame;
				return i;
			}
			if (d < near_d) {
				near_d = d;
				near_i = i;
			}
		}
		if (r->pose[i].used != g_frame && (free_i < 0 || r->pose[i].used < r->pose[free_i].used))
			free_i = i;
	}
	int i = free_i;
	if (i < 0 && empty >= 0 && alloc_pose(r, empty))
		i = empty;
	if (i < 0)          // all in use this frame: share the closest pose
		return near_i;
	if (root)
		brmodel_pose_at(r->m, a, frame, root, r->tmp);
	else
		brmodel_pose(r->m, a, frame, r->tmp);
	upload_pose(r, r->pose[i].v);
	r->pose[i].a = a;
	r->pose[i].frame = frame;
	r->pose[i].keyed = !root;
	r->pose[i].used = g_frame;
	return i;
}

void r3d_draw(R3DModel *r, const BrAnim *a, float frame, const R3DPlace *p)
{
	if (!g_ok || !r)
		return;
	draw_parts(r, p, pose_for(r, a, frame, NULL));
}

void r3d_draw_live(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a, float frame,
                   BrLive *live, float w, const R3DPlace *p)
{
	if (!g_ok || !body)
		return;
	if (body->live_frame != g_frame || !body->live_frame) {
		float root[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
		body->live = free_pose(body);
		brmodel_pose_live(body->m, a, frame, live, w, attach, root, body->tmp);
		upload_pose(body, body->pose[body->live].v);
		body->pose[body->live].keyed = false;
		body->live_frame = g_frame;
		body->live_head = head ? pose_for(head, NULL, 0, root) : 0;
	}
	body->pose[body->live].used = g_frame;
	draw_parts(body, p, body->live);
	if (head)
		draw_parts(head, p, body->live_head);
}

void r3d_draw_rider(R3DModel *mount, const char *on, const BrAnim *ma, BrLive *ml, const float seat[12],
                    R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a, BrLive *live,
                    float frame, float w, const R3DPlace *p)
{
	if (!g_ok || !mount || !body)
		return;
	static float base[12];
	if (mount->live_frame != g_frame || !mount->live_frame) {
		float b[12] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0 };
		mount->live = free_pose(mount);
		brmodel_pose_live(mount->m, ma, frame, ml, w, on, b, mount->tmp);
		upload_pose(mount, mount->pose[mount->live].v);
		mount->pose[mount->live].keyed = false;
		mount->live_frame = g_frame;
		for (int r = 0; r < 3; r++)
			for (int c = 0; c < 4; c++)
				base[r * 4 + c] = b[r * 4] * seat[c] + b[r * 4 + 1] * seat[c + 4] + b[r * 4 + 2] * seat[c + 8] + (c == 3 ? b[r * 4 + 3] : 0);
	}
	mount->pose[mount->live].used = g_frame;
	draw_parts(mount, p, mount->live);
	live->base = base;
	r3d_draw_live(body, head, attach, a, frame, live, w, p);
	live->base = NULL;
}

void r3d_draw_attached(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a,
                       float frame, const R3DPlace *p)
{
	if (!g_ok || !body)
		return;
	r3d_draw(body, a, frame, p);
	if (!head)
		return;
	float root[12];
	if (brmodel_bone_world(body->m, a, frame, attach, root))
		draw_parts(head, p, pose_for(head, NULL, 0, root));
}

// ---------------------------------------------------------------- world (perspective) drawing

int r3d_material_count(const R3DModel *r) { return r && r->m ? r->m->nmats : 0; }

const char *r3d_material_name(const R3DModel *r, int i)
{
	return r && r->m && i >= 0 && i < r->m->nmats ? r->m->mats[i].name : "";
}

void r3d_hide_material(R3DModel *r, int i, bool hide)
{
	if (r && i >= 0 && i < 64)
		r->hidden[i] = hide;
}

void r3d_faint_material(R3DModel *r, int i, bool faint)
{
	if (r && i >= 0 && i < 64)
		r->faint[i] = faint;
}

void r3d_hide_named(R3DModel *r, const char *material, bool hide)
{
	for (int i = 0; r && i < r->m->nmats; i++)
		if (!strcmp(r->m->mats[i].name, material))
			r3d_hide_material(r, i, hide);
}

void r3d_hide_parts(R3DModel *r, const char *material, bool (*hide)(const char *bone))
{
	if (!r)
		return;
	if (!r->part_hidden)
		r->part_hidden = calloc((size_t)r->m->nparts + 1, sizeof *r->part_hidden);
	for (int i = 0; r->part_hidden && i < r->m->nparts; i++) {
		const BrPart *p = &r->m->parts[i];
		if (p->bone >= 0 && p->bone < r->m->nbones && !strncmp(r->m->mats[p->mat].name, material, strlen(material)))
			r->part_hidden[i] = hide(r->m->bones[p->bone].name);
	}
}

void r3d_draw_static(R3DModel *r, const float tint[4])
{
	if (!g_ok || !r)
		return;
	set_light(false, 0, 0);
	light_faces(g_right, g_up);
	draw_parts_mvp(r, &g_vp, tint, pose_for(r, NULL, 0, NULL));
}

static void world_mvp(C3D_Mtx *mvp, const float pos[3], float yaw_deg, float scale)
{
	float c = cosf(yaw_deg * 0.017453292f), sn = sinf(yaw_deg * 0.017453292f);
	C3D_Mtx mv;
	Mtx_Identity(&mv);
	// model -> world: scale, turn about the vertical axis, then move
	mv.r[0].x = scale * c;   mv.r[0].y = 0;      mv.r[0].z = scale * sn;  mv.r[0].w = pos[0];
	mv.r[1].x = 0;           mv.r[1].y = scale;  mv.r[1].z = 0;           mv.r[1].w = pos[1];
	mv.r[2].x = -scale * sn; mv.r[2].y = 0;      mv.r[2].z = scale * c;   mv.r[2].w = pos[2];
	Mtx_Multiply(mvp, &g_vp, &mv);
}

// The same for a model turned about the vertical axis in the world.
static void world_faces(float yaw_deg)
{
	float c = cosf(yaw_deg * 0.017453292f), s = sinf(yaw_deg * 0.017453292f);
	float v[2][3];
	for (int i = 0; i < 2; i++) {
		const float *w = i ? g_up : g_right;
		v[i][0] = c * w[0] - s * w[2];
		v[i][1] = w[1];
		v[i][2] = s * w[0] + c * w[2];
	}
	light_faces(v[0], v[1]);
}

void r3d_draw_world(R3DModel *r, const BrAnim *a, float frame, const float pos[3], float yaw_deg,
                    float scale, const float tint[4])
{
	if (!g_ok || !r)
		return;
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, yaw_deg, scale);
	set_light(true, yaw_deg, 0);
	world_faces(yaw_deg);
	draw_parts_mvp(r, &mvp, tint, pose_for(r, a, frame, NULL));
}

void r3d_draw_lamp(R3DModel *r, const char *material, const float rgb[3], const float pos[3], float scale)
{
	if (!g_ok || !r)
		return;
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, 0, scale);
	set_light(false, 0, 0);
	light_faces(g_right, g_up);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, &mvp);
	C3D_SetBufInfo(&r->pose[pose_for(r, NULL, 0, NULL)].bi);
	bool adding = false;
	for (int i = 0; i < r->m->nparts; i++) {
		BrMaterial *mt = &r->m->mats[r->m->parts[i].mat];
		bool lamp = !strcmp(mt->name, material);
		mt->add_rgb |= lamp;
		const float tint[4] = { lamp ? rgb[0] : 1, lamp ? rgb[1] : 1, lamp ? rgb[2] : 1, 1 };
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0], tint[1], tint[2], tint[3]);
		if (part_state(r, i, tint, &adding))
			C3D_DrawArrays(GPU_TRIANGLES, r->m->parts[i].first, r->m->parts[i].count);
	}
	parts_done(adding);
}

void r3d_draw_world_attached(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a,
                             float frame, const float pos[3], float yaw_deg, float scale,
                             const float tint[4])
{
	if (!g_ok || !body)
		return;
	r3d_draw_world(body, a, frame, pos, yaw_deg, scale, tint);
	if (!head)
		return;
	float root[12];
	if (!brmodel_bone_world(body->m, a, frame, attach, root))
		return;
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, yaw_deg, scale);
	set_light(true, yaw_deg, 0);
	world_faces(yaw_deg);
	draw_parts_mvp(head, &mvp, tint, pose_for(head, NULL, 0, root));
}

bool r3d_bone_pos(const R3DModel *r, const char *bone, float out[3])
{
	float m[12];
	if (!r || !brmodel_bone_world(r->m, NULL, 0, bone, m))
		return false;
	out[0] = m[3];
	out[1] = m[7];
	out[2] = m[11];
	return true;
}

int r3d_bone_count(const R3DModel *r) { return r ? r->m->nbones : 0; }

const char *r3d_bone_name(const R3DModel *r, int i)
{
	return r && i >= 0 && i < r->m->nbones ? r->m->bones[i].name : "";
}

// ---------------------------------------------------------------- backgrounds

// Where a bone is in the bind pose: the inverse of its inverse bind matrix.
static void bone_origin(const float m[12], float out[3])
{
	float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
	float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
	float x = -m[3], y = -m[7], z = -m[11];
	if (fabsf(det) < 1e-9f)
		det = 1.0f;
	out[0] = (x * (e * i - f * h) - b * (y * i - f * z) + c * (y * h - e * z)) / det;
	out[1] = (a * (y * i - f * z) - x * (d * i - f * g) + c * (d * z - y * g)) / det;
	out[2] = (a * (e * z - y * h) - b * (d * z - y * g) + x * (d * h - e * g)) / det;
}

unsigned r3d_backdrop_prepare(R3DModel *r)
{
	if (!r)
		return 0;
	const BrModel *m = r->m;
	const float half = 360.0f;           // some stick out by a unit and would overlap
	brmodel_pose(m, NULL, 0, r->tmp);
	for (int i = 0; i < m->nverts; i++)
		if (fabsf(r->tmp[i].x) < half + 2.0f)
			r->tmp[i].x = fmaxf(-half, fminf(half, r->tmp[i].x));
	upload_pose(r, r->pose[0].v);
	free(r->hang);
	r->hang = calloc(m->nparts ? (size_t)m->nparts : 1, sizeof *r->hang);
	unsigned groups = 0;
	for (int i = 0; r->hang && i < m->nparts; i++) {
		const BrPart *pt = &m->parts[i];
		Hang *h = &r->hang[i];
		h->group = -1;
		for (int k = 0; k < 3; k++) {
			h->lo[k] = 1e9f;
			h->hi[k] = -1e9f;
		}
		for (int k = pt->first; k < pt->first + pt->count; k++) {
			const float v[3] = { r->tmp[k].x, r->tmp[k].y, r->tmp[k].z };
			for (int c = 0; c < 3; c++) {
				h->lo[c] = fminf(h->lo[c], v[c]);
				h->hi[c] = fmaxf(h->hi[c], v[c]);
			}
		}
		for (int b = pt->bone, guard = 0; b >= 0 && b < m->nbones && guard < 32; b = m->bones[b].parent, guard++) {
			const char *n = m->bones[b].name;
			if (h->group < 0 && !strncmp(n, "Scroll", 6) && n[6] >= 'A' && n[6] <= 'F')
				h->group = n[6] - 'A';
			// Rotate0..9: turned as it crosses the screen, by 11 to 60 degrees at its edge
			if (h->turn == 0 && !strncmp(n, "Rotate", 6)) {
				int k = n[6] >= '0' && n[6] <= '9' ? n[6] - '0' : 3;
				h->turn = (float)(k + 2) * 1000.0f * 6.2831853f / 65536.0f;
				bone_origin(m->bones[b].inv, h->pivot);
			}
		}
		if (h->group >= 0)
			groups |= 1u << h->group;
	}
	return groups;
}

// The haze over far scenery: the colour drawn is mixed with one of the scene's, more of
// it the further back a part is (the Wii's linear fog; a part is close to flat).
static void haze_on(bool on, const R3DBackdrop *p, float z)
{
	C3D_TexEnv *env = C3D_GetTexEnv(4);      // after the light maps
	C3D_TexEnvInit(env);
	if (!on || p->haze_near == p->haze_far)
		return;
	float k = fminf(fmaxf((p->haze_near - z) / (p->haze_near - p->haze_far), 0.0f), 1.0f);
	C3D_TexEnvSrc(env, C3D_RGB, GPU_CONSTANT, GPU_PREVIOUS, GPU_CONSTANT);
	C3D_TexEnvOpRgb(env, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA);
	C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
	C3D_TexEnvColor(env, (u32)p->haze[0] | (u32)p->haze[1] << 8 | (u32)p->haze[2] << 16 | (u32)(k * 255.0f + 0.5f) << 24);
}

void r3d_backdrop(R3DModel *r, const R3DBackdrop *p)
{
	if (!g_ok || !r || !r->hang)
		return;
	const BrModel *m = r->m;
	const float white[4] = { 1, 1, 1, 1 };
	set_light(false, 0, 0);
	C3D_DepthMap(true, -0.1f, p->depth == 1 ? 0.0f : 0.1f);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, 1, 1, 1, 1);
	C3D_SetBufInfo(&r->pose[pose_for(r, NULL, 0, NULL)].bi);
	// scenery is far deeper than the pass's z range: fit it in, or it is cut off
	float mid = (r->lo[2] + r->hi[2]) * 0.5f, deep = fmaxf(r->hi[2] - mid, 1.0f), kz = 260.0f / deep;
	float edge = fabsf(stereo_shift()) + 12.0f;
	bool adding = false;
	for (int i = 0; i < m->nparts; i++) {
		const Hang *h = &r->hang[i];
		int g = h->group >= 0 ? h->group : 0;
		float y = p->y[g] + p->dy, s = p->scale;
		if (y - h->lo[1] * s < 0 || y - h->hi[1] * s > 240.0f)
			continue;
		float slack = h->turn != 0 ? h->hi[2] - h->lo[2] : 0;
		float lo = (h->lo[0] - slack) * s, hi = (h->hi[0] + slack) * s;
		float x = p->x[g] + p->shift[g];
		x -= floorf((x + hi + edge) / p->step_x) * p->step_x;     // the leftmost tile in view
		bool set = false;
		for (; x + lo < 400.0f + edge; x += p->step_x) {
			if (!set && !part_state(r, i, white, &adding))
				break;
			set = true;
			haze_on(m->mats[m->parts[i].mat].fog, p, (h->lo[2] + h->hi[2]) * 0.5f);
			float c = 1, sn = 0;
			if (h->turn != 0) {
				float a = (x + h->pivot[0] * s - 200.0f) / 200.0f * h->turn;
				c = cosf(a);
				sn = sinf(a);
			}
			float px = h->pivot[0], pz = h->pivot[2];
			C3D_Mtx mv, mvp;
			Mtx_Identity(&mv);
			mv.r[0].x = s * c;    mv.r[0].z = s * sn;   mv.r[0].w = x + s * (px - c * px - sn * pz);
			mv.r[1].y = -s;       mv.r[1].w = y;
			mv.r[2].x = kz * sn;  mv.r[2].y = 0;        mv.r[2].z = -kz * c;
			mv.r[2].w = -kz * (pz + sn * px - c * pz - mid);
			Mtx_Multiply(&mvp, &g_proj, &mv);
			C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, &mvp);
			C3D_DrawArrays(GPU_TRIANGLES, m->parts[i].first, m->parts[i].count);
		}
	}
	haze_on(false, p, 0);
	parts_done(adding);
	C3D_DepthMap(true, -1.0f, 0.0f);
}

// ---------------------------------------------------------------- the story scenes

// A model whose vertices stay as they are in the file while the vertex shader moves them.
// The shader has room for so many matrices at a time; a part that needs more is drawn in
// several runs of triangles.
#define RUN_MATS 27

typedef struct {
	int part, first, count, n;
	uint8_t mat[RUN_MATS];
} Run;

struct Skin {
	BrVert *v;
	C3D_BufInfo bi;
	Run *run;
	int nruns, room;
	float (*mats)[12];          // of the pose worked out last
	const BrAnim *a;
	float frame;
	bool posed;
};

// How many matrices the run would have to take in for triangle k; -1: it has no room.
static int run_lacks(const Run *q, const int *mix, int k, int slot[3])
{
	int more = 0;
	for (int c = 0; c < 3; c++) {
		slot[c] = -1;
		for (int i = 0; i < q->n && slot[c] < 0; i++)
			if (q->mat[i] == mix[k + c])
				slot[c] = i;
		for (int e = 0; e < c && slot[c] < 0; e++)
			if (mix[k + e] == mix[k + c])
				slot[c] = slot[e];
		if (slot[c] < 0)
			slot[c] = q->n + more++;
	}
	return q->n + more <= RUN_MATS ? more : -1;
}

static bool skin_make(R3DModel *r)
{
	BrModel *m = r->m;
	struct Skin *s = r->skin = calloc(1, sizeof *s);
	int ntri = m->nverts / 3;
	int *own = malloc((size_t)(ntri ? ntri : 1) * sizeof *own);
	if (s) {
		s->v = linearAlloc((size_t)m->nverts * sizeof(BrVert));
		s->mats = malloc((size_t)(m->nskin ? m->nskin : 1) * sizeof *s->mats);
	}
	if (!s || !own || !s->v || !s->mats || m->nskin > 256) {
		free(own);
		return false;
	}
	int at = 0;
	for (int p = 0; p < m->nparts; p++) {
		const BrPart *pt = &m->parts[p];
		int base = s->nruns, slot[3];
		for (int k = pt->first; k + 2 < pt->first + pt->count; k += 3) {
			int best = -1, least = RUN_MATS + 1;
			for (int i = base; i < s->nruns && least; i++) {
				int more = run_lacks(&s->run[i], m->mix, k, slot);
				if (more >= 0 && more < least)
					best = i, least = more;
			}
			if (best < 0) {
				if (s->nruns == s->room) {
					s->room = s->room * 2 + 8;
					Run *bigger = realloc(s->run, (size_t)s->room * sizeof *bigger);
					if (!bigger) {
						free(own);
						return false;
					}
					s->run = bigger;
				}
				best = s->nruns++;
				s->run[best] = (Run){ .part = p };
			}
			Run *q = &s->run[best];
			run_lacks(q, m->mix, k, slot);
			for (int c = 0; c < 3; c++)
				if (slot[c] >= q->n) {
					q->mat[slot[c]] = (uint8_t)m->mix[k + c];
					q->n = slot[c] + 1;
				}
			own[k / 3] = best;
			q->count += 3;
		}
		for (int i = base; i < s->nruns; i++) {
			s->run[i].first = at;
			at += s->run[i].count;
			s->run[i].count = 0;
		}
		for (int k = pt->first; k + 2 < pt->first + pt->count; k += 3) {
			Run *q = &s->run[own[k / 3]];
			run_lacks(q, m->mix, k, slot);
			for (int c = 0; c < 3; c++) {
				BrVert *d = &s->v[q->first + q->count++];
				int i = k + c;
				*d = (BrVert){ .x = m->src[i * 3], .y = m->src[i * 3 + 1], .z = m->src[i * 3 + 2],
				               .u = m->uv[i * 2], .v = 1.0f - m->uv[i * 2 + 1] };
				memcpy(d->n, &m->nrm[i * 3], 3);
				d->n[3] = (int8_t)(slot[c] * 3);
				memcpy(d->c, &m->clr[i * 4], 4);
			}
		}
	}
	free(own);
	GSPGPU_FlushDataCache(s->v, (size_t)m->nverts * sizeof(BrVert));
	BufInfo_Init(&s->bi);
	BufInfo_Add(&s->bi, s->v, sizeof(BrVert), 4, 0x3210);
	brmodel_drop_mesh(m);
	return true;
}

static void skin_free(R3DModel *r)
{
	if (!r->skin)
		return;
	if (r->skin->v)
		linearFree(r->skin->v);
	free(r->skin->run);
	free(r->skin->mats);
	free(r->skin);
	r->skin = NULL;
}

R3DModel *r3d_film_load(const char *arc_path, const char *brres, const char *model)
{
	if (!g_ok || !g_skin_dvlb)
		return NULL;
	g_smaller = envGetLinearHeapSize() < 50u << 20;
	R3DModel *r = load_as(open_brres_file(arc_path, brres), model, true);
	g_smaller = false;
	return r;
}

static BrTexAnim *film_pictures(R3DModel *r, const char *name);

BrTexAnim *r3d_film_pictures(R3DModel *r, const char *name)
{
	g_smaller = envGetLinearHeapSize() < 50u << 20;
	BrTexAnim *a = film_pictures(r, name);
	g_smaller = false;
	return a;
}

static BrTexAnim *film_pictures(R3DModel *r, const char *name)
{
	BrTexAnim *a = r ? brtexanim_load(r->br, name) : NULL;
	for (int i = 0; a && i < r->m->nmats; i++) {
		const BrMaterial *mt = &r->m->mats[i];
		if (!brtexanim_tex(a, mt->name, 0))
			continue;
		for (int k = 0; k < brtexanim_pictures(a) && r->ntex < MAX_TEX; k++) {
			bool there = false;
			for (int t = 0; t < r->ntex; t++)
				there |= same_look(r->tex[t], brtexanim_picture(a, k), mt);
			GpuTex *t = there ? NULL : get_texture(r->br, brtexanim_picture(a, k), mt);
			if (t)
				r->tex[r->ntex++] = t;
		}
	}
	return a;
}

void r3d_begin_film(int w, int h, float cx, float cy, float height)
{
	if (!g_ok || !g_skin_dvlb)
		return;
	begin_common();
	C3D_BindProgram(&g_skin_prog);
	g_film = true;
	g_uproj = g_skin_u.proj, g_utint = g_skin_u.tint, g_ulight = g_skin_u.light, g_ushade = g_skin_u.shade;
	float hw = height * 0.5f * (float)w / (float)h, hh = height * 0.5f;
	Mtx_OrthoTilt(&g_vp, cx - hw, cx + hw, cy - hh, cy + hh, -2500.0f, 6000.0f, false);
	g_depthfn = GPU_GEQUAL;
}

static float g_film_at[12], g_film_yaw;
static bool g_film_placed;

void r3d_film_at(const float m[12], float yaw_deg)
{
	g_film_placed = m != NULL;
	g_film_yaw = m ? yaw_deg : 0;
	if (m)
		memcpy(g_film_at, m, sizeof g_film_at);
}

void r3d_film_draw(R3DModel *r, const BrAnim *a, float frame, const BrTexAnim *pics, bool lit, bool clear)
{
	if (!g_ok || !r || !r->skin)
		return;
	const BrModel *m = r->m;
	struct Skin *s = r->skin;
	const float white[4] = { 1, 1, 1, 1 };
	if (!s->posed || s->a != a || s->frame != frame) {
		brmodel_matrices(m, a, frame, s->mats);
		s->a = a;
		s->frame = frame;
		s->posed = true;
	}
	set_light(lit, g_film_yaw, 0);
	C3D_Mtx eye;
	Mtx_Identity(&eye);
	for (int i = 0; g_film_placed && i < 3; i++)
		eye.r[i] = FVec4_New(g_film_at[i * 4], g_film_at[i * 4 + 1], g_film_at[i * 4 + 2], g_film_at[i * 4 + 3]);
	eye.r[0].w += stereo_shift();         // in the scene's units
	C3D_Mtx mvp;
	Mtx_Multiply(&mvp, &g_vp, &eye);
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, &mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, 1, 1, 1, 1);
	C3D_SetBufInfo(&s->bi);
	bool adding = false;
	int mat = -1, pic = -1;
	const Run *up = NULL;                 // whose matrices the shader has
	for (int i = 0; i < s->nruns; i++) {
		const Run *q = &s->run[i];
		const BrPart *pt = &m->parts[q->part];
		if (pt->xlu != clear)
			continue;
		if (pt->mat != mat) {
			const BrMaterial *mt = &m->mats[pt->mat];
			mat = pt->mat;
			pic = -1;
			const char *name = brtexanim_tex(pics, mt->name, frame);
			for (int t = 0; name && t < r->ntex && pic < 0; t++)
				if (same_look(r->tex[t], name, mt))
					pic = t;
			float u[6] = { 1, 0, 0, 0, 1, 0 };
			brtexanim_place(pics, mt, frame, u);
			// our v runs the other way
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuvm, u[0], -u[1], u[1] + u[2], 0);
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_uuvm + 1, -u[3], u[4], 1.0f - u[4] - u[5], 0);
		}
		if (!part_state_pic(r, q->part, white, &adding, pic))
			continue;
		if (!up || up->n < q->n || memcmp(up->mat, q->mat, (size_t)q->n)) {
			C3D_FVec *b = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, g_ubones, q->n * 3);
			for (int k = 0; k < q->n; k++) {
				const float *e = s->mats[q->mat[k]];
				for (int c = 0; c < 3; c++, e += 4)
					*b++ = FVec4_New(e[0], e[1], e[2], e[3]);
			}
			up = q;
		}
		C3D_DrawArrays(GPU_TRIANGLES, q->first, q->count);
	}
	parts_done(adding);
}

void r3d_film_puffs(C3D_Tex *tex, const BrVert *v, const FilmPuffs *run, int n)
{
	if (!g_ok || n <= 0)
		return;
	C3D_BindProgram(&g_prog);
	C3D_Mtx eye, mvp;
	Mtx_Identity(&eye);
	eye.r[0].w = stereo_shift();
	Mtx_Multiply(&mvp, &g_vp, &eye);
	uv_plain();
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_u.proj, &mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_u.tint, 1, 1, 1, 1);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_u.light, 0, 1, 0, 0);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_u.shade, 1, 0, 0, 0);
	C3D_BufInfo bi;
	BufInfo_Init(&bi);
	BufInfo_Add(&bi, v, sizeof(BrVert), 4, 0x3210);
	C3D_SetBufInfo(&bi);
	C3D_TexBind(0, tex);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
	C3D_DepthTest(true, g_depthfn, GPU_WRITE_COLOR);
	for (int i = 0; i < n; i++) {
		C3D_TexEnv *env = C3D_GetTexEnv(0);
		C3D_TexEnvInit(env);
		C3D_TexEnvSrc(env, C3D_RGB, GPU_PRIMARY_COLOR, GPU_CONSTANT, GPU_TEXTURE0);
		C3D_TexEnvFunc(env, C3D_RGB, GPU_INTERPOLATE);
		C3D_TexEnvSrc(env, C3D_Alpha, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
		C3D_TexEnvFunc(env, C3D_Alpha, GPU_MODULATE);
		C3D_TexEnvColor(env, run[i].dark);
		C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, run[i].add ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
		C3D_DrawArrays(GPU_TRIANGLES, run[i].first, run[i].count);
	}
	parts_done(false);        // citro2d does not set the blending again by itself
}
