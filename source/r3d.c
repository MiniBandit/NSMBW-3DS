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
	bool hidden[64];            // per material: not drawn (r3d_hide_material)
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
};

#define MAX_ANIMS 160
struct R3DAnims {
	Brres *br;
	struct { char name[40]; BrAnim *a; } e[MAX_ANIMS];
	int n;
};

static DVLB_s *g_dvlb;
static shaderProgram_s g_prog;
static C3D_AttrInfo g_attr;
static int g_uproj, g_utint, g_ulight, g_ushade;
static u32 g_frame = 1;
static C3D_Mtx g_proj;
static C3D_Mtx g_vp;            // perspective view-projection (r3d_begin_world)
static GPU_TESTFUNC g_depthfn = GPU_GEQUAL;
static bool g_ok;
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
	g_uproj = shaderInstanceGetUniformLocation(g_prog.vertexShader, "projection");
	g_utint = shaderInstanceGetUniformLocation(g_prog.vertexShader, "tint");
	g_ulight = shaderInstanceGetUniformLocation(g_prog.vertexShader, "light");
	g_ushade = shaderInstanceGetUniformLocation(g_prog.vertexShader, "shade");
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
	if (g_white.ok)
		C3D_TexDelete(&g_white.tex);
	g_white.ok = false;
	shaderProgramFree(&g_prog);
	DVLB_Free(g_dvlb);
	g_dvlb = NULL;
	g_ok = false;
}

bool r3d_ready(void) { return g_ok; }

void r3d_new_frame(void) { g_frame++; }

void r3d_state_2d(void)
{
	C3D_DepthTest(true, GPU_ALWAYS, GPU_WRITE_COLOR);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
}

static void begin_common(void)
{
	C2D_Flush();
	C3D_BindProgram(&g_prog);
	C3D_SetAttrInfo(&g_attr);
	C3D_CullFace(GPU_CULL_NONE);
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
	float sh = stereo_shift();
	Mtx_OrthoTilt(&g_proj, -sh, (float)w - sh, (float)h, 0.0f, -600.0f - g_behind, 600.0f - g_behind, true);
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
	setvbuf(f, NULL, _IONBF, 0);     // read straight into b, not through a small buffer
	if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) {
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
	unsigned char *data = read_whole(path, &size);
	if (!data)
		return NULL;
	data = layout_unlz(data, &size);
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
			out = brres_open(copy, bsize);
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
	for (int i = 0; i < n; i++) {
		uint32_t c = px[i];
		if (mt->ramp) {
			uint32_t o = c & 255;
			for (int k = 0; k < 3; k++) {
				int t = (int)(c >> (24 - 8 * k)) & 255, a = mt->ramp_rgb[0][k], b = mt->ramp_rgb[1][k];
				o |= (uint32_t)(a + (b - a) * t / 255) << (24 - 8 * k);
			}
			c = o;
		}
		if (!mt->tex_alpha)
			c |= 255;
		clear |= !(c & 255);
		px[i] = c;
	}
	if (!clear)
		return;
	unsigned long long s[3] = { 0 }, a = 0;
	for (int i = 0; i < n; i++) {
		a += px[i] & 255;
		for (int k = 0; k < 3; k++)
			s[k] += (unsigned long long)((px[i] >> (24 - 8 * k)) & 255) * (px[i] & 255);
	}
	uint32_t mean = a ? (uint32_t)(s[0] / a) << 24 | (uint32_t)(s[1] / a) << 16 | (uint32_t)(s[2] / a) << 8 : 0xFFFFFF00u;
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) {
			if (px[y * w + x] & 255)
				continue;
			static const int dx[4] = { -1, 1, 0, 0 }, dy[4] = { 0, 0, -1, 1 };
			uint32_t c = mean;
			for (int k = 0; k < 4; k++) {
				int nx = x + dx[k], ny = y + dy[k];
				if (nx >= 0 && nx < w && ny >= 0 && ny < h && (px[ny * w + nx] & 255)) {
					c = px[ny * w + nx] & ~255u;
					break;
				}
			}
			px[y * w + x] = c;
		}
}

// Half-size image in place; colours weighted by alpha so clear pixels don't bleed.
static void halve(uint32_t *px, int w, int h)
{
	for (int y = 0; y < h / 2; y++)
		for (int x = 0; x < w / 2; x++) {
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

static bool upload_tex(GpuTex *t, const char *name, const Brres *br, const BrMaterial *mt)
{
	int wrap_s = mt->wrap_s, wrap_t = mt->wrap_t;
	int fmt, w, h;
	const uint8_t *px;
	uint32_t *lin = mt->mix ? brres_mix(br, mt, &w, &h) : NULL;
	if (!lin) {
		if (!brres_texture(br, name, &fmt, &w, &h, &px) || w > 4096 || h > 4096)
			return false;
		lin = malloc((size_t)w * h * 4);
		if (!lin)
			return false;
		int pf, pn;
		const uint8_t *pal;
		bool dec = fmt == GX_C4 || fmt == GX_C8
		         ? brres_palette(br, mt->pal[0] ? mt->pal : name, &pf, &pn, &pal) && gx_decode_pal(fmt, px, w, h, pf, pal, pn, lin)
		         : gx_decode(fmt, px, w, h, lin);
		if (!dec) {
			free(lin);
			return false;
		}
	}
	recolour(lin, w, h, mt);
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
	// with mipmaps: map and background textures are drawn far below their size
	// and shimmer without
	bool ok = C3D_TexInitMipmap(&t->tex, tw, th, GPU_RGBA8);
	if (ok) {
		int lw = tw, lh = th;
		for (int l = 0; l <= t->tex.maxLevel; l++) {
			if (l > 0) {
				halve(src, lw, lh);
				lw >>= 1;
				lh >>= 1;
			}
			c3d_swizzle_rgba8(src, lw, lh, (u32 *)C3D_Tex2DGetImagePtr(&t->tex, l, NULL), lw, lh);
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
		if (variant && prefix && !strncmp(name, prefix, strlen(prefix)) && n >= 2 && name[n - 2] == '.')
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

static R3DModel *load_from(Brres *br, const char *model)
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
	r->tmp = malloc((size_t)m->nverts * sizeof(BrVert));
	if (!r->tmp || !alloc_pose(r, 0)) {
		r3d_free(r);
		return NULL;
	}
	load_textures(r, NULL, 0, NULL);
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
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ulight, c * x - s * z, y, s * x + c * z, 0);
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

// Texture, blending and depth for a part; false if it is not drawn at all.
static bool part_state(R3DModel *r, int i, const float tint[4], bool *adding)
{
	const BrModel *m = r->m;
	const BrPart *pt = &m->parts[i];
	const BrMaterial *mt = &m->mats[pt->mat];
	if ((pt->mat < 64 && r->hidden[pt->mat]) || (r->part_hidden && r->part_hidden[i]))
		return false;
	int ti = pt->mat < 64 ? r->mat_tex[pt->mat] : -1;
	C3D_Tex *tex = ti >= 0 ? &r->tex[ti]->tex : (g_white.ok ? &g_white.tex : NULL);
	if (!tex)
		return false;
	if (g_scenery)      // only what the game lights with light maps
		C3D_FVUnifSet(GPU_VERTEX_SHADER, g_ushade, mt->soft_light ? 0.76f : 1.0f, mt->soft_light ? 0.32f : 0.0f, 0, 0);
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
	if (mt->add_rgb != *adding) {
		*adding = mt->add_rgb;
		C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_RGB, *adding ? GPU_ADD : GPU_MODULATE);
	}
	return true;
}

static void parts_done(bool adding)
{
	if (adding)
		C3D_TexEnvFunc(C3D_GetTexEnv(0), C3D_RGB, GPU_MODULATE);
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
	C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA,
	               GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
}

static void draw_parts_mvp(R3DModel *r, const C3D_Mtx *mvp, const float tint[4], int buf)
{
	const BrModel *m = r->m;
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0], tint[1], tint[2], tint[3]);
	C3D_SetBufInfo(&r->pose[buf].bi);
	bool adding = false;
	for (int i = 0; i < m->nparts; i++)
		if (part_state(r, i, tint, &adding))
			C3D_DrawArrays(GPU_TRIANGLES, m->parts[i].first, m->parts[i].count);
	parts_done(adding);
}

static void draw_parts(R3DModel *r, const R3DPlace *p, int buf)
{
	C3D_Mtx mv, mvp;
	build_model_matrix(&mv, r, p);
	Mtx_Multiply(&mvp, &g_proj, &mv);
	set_light(p->lit, p->yaw, p->roll);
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

void r3d_draw_world(R3DModel *r, const BrAnim *a, float frame, const float pos[3], float yaw_deg,
                    float scale, const float tint[4])
{
	if (!g_ok || !r)
		return;
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, yaw_deg, scale);
	set_light(true, yaw_deg, 0);
	draw_parts_mvp(r, &mvp, tint, pose_for(r, a, frame, NULL));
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
	C3D_TexEnv *env = C3D_GetTexEnv(1);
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
