#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "r3d.h"
#include "gxtex.h"
#include "u8arc.h"
#include "layout.h"
#include "r3d_shbin.h"

#define OBJECT_DIR "sdmc:/nsmbw/files/Object"
#define MAX_TEX 64

typedef struct {
	char name[40];
	bool ok;
	C3D_Tex tex;
} GpuTex;

struct R3DModel {
	Brres *br;
	BrModel *m;
	GpuTex tex[MAX_TEX];
	int ntex;
	int mat_tex[64];            // per material: index into tex, -1 none
	bool hidden[64];            // per material: not drawn (r3d_hide_material)
	BrVert *tmp;                // posed vertices (CPU)
	BrVert *vbuf[2];            // GPU copies, alternating per draw
	C3D_BufInfo bi[2];
	int cur;
	float lo[2], hi[2];
	bool posed;                 // vbuf[0] holds the bind pose (r3d_draw_static)
};

struct R3DAnims {
	Brres *br;
	struct { char name[40]; BrAnim *a; } e[24];
	int n;
};

static DVLB_s *g_dvlb;
static shaderProgram_s g_prog;
static C3D_AttrInfo g_attr;
static int g_uproj, g_utint;
static C3D_Mtx g_proj;
static C3D_Mtx g_vp;            // perspective view-projection (r3d_begin_world)
static GPU_TESTFUNC g_depthfn = GPU_GEQUAL;
static bool g_ok;
static GpuTex g_white;

// ---------------------------------------------------------------- state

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
	AttrInfo_Init(&g_attr);
	AttrInfo_AddLoader(&g_attr, 0, GPU_FLOAT, 3);
	AttrInfo_AddLoader(&g_attr, 1, GPU_FLOAT, 2);
	// a white 8x8 texture for materials without one
	if (C3D_TexInit(&g_white.tex, 8, 8, GPU_RGBA8)) {
		memset(g_white.tex.data, 0xFF, g_white.tex.size);
		GSPGPU_FlushDataCache(g_white.tex.data, g_white.tex.size);
		g_white.ok = true;
	}
	g_ok = true;
	return true;
}

void r3d_exit(void)
{
	if (!g_ok)
		return;
	if (g_white.ok)
		C3D_TexDelete(&g_white.tex);
	g_white.ok = false;
	shaderProgramFree(&g_prog);
	DVLB_Free(g_dvlb);
	g_dvlb = NULL;
	g_ok = false;
}

bool r3d_ready(void) { return g_ok; }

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

void r3d_begin(int w, int h)
{
	if (!g_ok)
		return;
	begin_common();
	// the same pixel space the 2D scene uses; z in [-300, 300], nearer is smaller
	Mtx_OrthoTilt(&g_proj, 0.0f, (float)w, (float)h, 0.0f, 300.0f, -300.0f, true);
	g_depthfn = GPU_GEQUAL;
}

void r3d_begin_world(int w, int h, const float eye[3], const float at[3], float fovy_deg,
                     float znear, float zfar)
{
	if (!g_ok)
		return;
	begin_common();
	C3D_Mtx proj, view;
	Mtx_PerspTilt(&proj, C3D_AngleFromDegrees(fovy_deg), (float)w / (float)h, znear, zfar, false);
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
	FILE *f = fopen(path, "rb");
	if (!f)
		return NULL;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *b = n > 0 ? malloc((size_t)n) : NULL;
	if (!b || fread(b, 1, (size_t)n, f) != (size_t)n) {
		free(b);
		fclose(f);
		return NULL;
	}
	fclose(f);
	*size = (unsigned)n;
	return b;
}

// A BRRES inside a U8 arc given by full path (LZ-compressed arcs are handled).
static Brres *open_brres_file(const char *path, const char *brres)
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

static bool upload_tex(GpuTex *t, const char *name, const Brres *br, int wrap_s, int wrap_t)
{
	int fmt, w, h;
	const uint8_t *px;
	if (!brres_texture(br, name, &fmt, &w, &h, &px) || w > 4096 || h > 4096)
		return false;
	uint32_t *lin = malloc((size_t)w * h * 4);
	if (!lin)
		return false;
	if (!gx_decode(fmt, px, w, h, lin)) {
		free(lin);
		return false;
	}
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
	bool ok = C3D_TexInit(&t->tex, tw, th, GPU_RGBA8);
	if (ok) {
		c3d_swizzle_rgba8(src, tw, th, (u32 *)t->tex.data, tw, th);
		GSPGPU_FlushDataCache(t->tex.data, t->tex.size);
		C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
		static const GPU_TEXTURE_WRAP_PARAM wraps[3] = { GPU_CLAMP_TO_EDGE, GPU_REPEAT, GPU_MIRRORED_REPEAT };
		C3D_TexSetWrap(&t->tex, wraps[wrap_s < 3 ? wrap_s : 0], wraps[wrap_t < 3 ? wrap_t : 0]);
	}
	if (src != lin)
		free(src);
	free(lin);
	snprintf(t->name, sizeof t->name, "%s", name);
	t->ok = ok;
	return ok;
}

static void load_textures(R3DModel *r, const char *variant_name_fn, char variant, const char *prefix)
{
	(void)variant_name_fn;
	BrModel *m = r->m;
	for (int i = 0; i < r->ntex; i++)
		if (r->tex[i].ok)
			C3D_TexDelete(&r->tex[i].tex);
	r->ntex = 0;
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
			if (!strcmp(r->tex[k].name, name))
				found = k;
		if (found < 0 && r->ntex < MAX_TEX) {
			GpuTex *t = &r->tex[r->ntex];
			memset(t, 0, sizeof *t);
			if (upload_tex(t, name, r->br, m->mats[i].wrap_s, m->mats[i].wrap_t))
				found = r->ntex++;
			else
				t->ok = false;
		}
		r->mat_tex[i] = found;
	}
}

static R3DModel *load_from(Brres *br, const char *model)
{
	if (!br)
		return NULL;
	BrModel *m = brmodel_load(br, model);
	if (!m || m->nverts <= 0) {
		brmodel_free(m);
		brres_free(br);
		return NULL;
	}
	R3DModel *r = calloc(1, sizeof *r);
	if (!r) {
		brmodel_free(m);
		brres_free(br);
		return NULL;
	}
	r->br = br;
	r->m = m;
	r->tmp = malloc((size_t)m->nverts * sizeof(BrVert));
	for (int i = 0; i < 2; i++) {
		r->vbuf[i] = linearAlloc((size_t)m->nverts * sizeof(BrVert));
		if (r->vbuf[i]) {
			BufInfo_Init(&r->bi[i]);
			BufInfo_Add(&r->bi[i], r->vbuf[i], sizeof(BrVert), 2, 0x10);
		}
	}
	if (!r->tmp || !r->vbuf[0] || !r->vbuf[1]) {
		r3d_free(r);
		return NULL;
	}
	load_textures(r, NULL, 0, NULL);
	// bind-pose bounds
	brmodel_pose(m, NULL, 0, r->tmp);
	r->lo[0] = r->lo[1] = 1e30f;
	r->hi[0] = r->hi[1] = -1e30f;
	for (int i = 0; i < m->nverts; i++) {
		if (r->tmp[i].x < r->lo[0]) r->lo[0] = r->tmp[i].x;
		if (r->tmp[i].y < r->lo[1]) r->lo[1] = r->tmp[i].y;
		if (r->tmp[i].x > r->hi[0]) r->hi[0] = r->tmp[i].x;
		if (r->tmp[i].y > r->hi[1]) r->hi[1] = r->tmp[i].y;
	}
	return r;
}

R3DModel *r3d_load(const char *arc, const char *brres, const char *model)
{
	if (!g_ok)
		return NULL;
	return load_from(open_brres(arc, brres), model);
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
	for (int i = 0; i < r->ntex; i++)
		if (r->tex[i].ok)
			C3D_TexDelete(&r->tex[i].tex);
	for (int i = 0; i < 2; i++)
		if (r->vbuf[i])
			linearFree(r->vbuf[i]);
	free(r->tmp);
	brmodel_free(r->m);
	brres_free(r->br);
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

R3DAnims *r3d_anims_load(const char *arc, const char *brres)
{
	Brres *br = open_brres(arc, brres);
	if (!br)
		return NULL;
	R3DAnims *a = calloc(1, sizeof *a);
	if (!a) {
		brres_free(br);
		return NULL;
	}
	a->br = br;
	return a;
}

void r3d_anims_free(R3DAnims *a)
{
	if (!a)
		return;
	for (int i = 0; i < a->n; i++)
		branim_free(a->e[i].a);
	brres_free(a->br);
	free(a);
}

const BrAnim *r3d_anim(R3DAnims *a, const char *name)
{
	if (!a)
		return NULL;
	for (int i = 0; i < a->n; i++)
		if (!strcmp(a->e[i].name, name))
			return a->e[i].a;
	if (a->n >= 24)
		return NULL;
	snprintf(a->e[a->n].name, sizeof a->e[a->n].name, "%s", name);
	a->e[a->n].a = branim_load(a->br, name);
	return a->e[a->n++].a;
}

// ---------------------------------------------------------------- drawing

static void build_model_matrix(C3D_Mtx *mv, const R3DPlace *p)
{
	// model (x right, y up, z toward the viewer) -> screen pixels (y down,
	// smaller z is nearer): yaw about y, scale, flip y and z, translate
	float c = cosf(p->yaw * 0.017453292f), s = sinf(p->yaw * 0.017453292f);
	float k = p->scale;
	float fy = (p->flip_y ? 1.0f : -1.0f) * (p->yscale > 0 ? p->yscale : 1.0f);
	Mtx_Identity(mv);
	// rows: x' = k*(c*x + s*z) + X ; y' = fy*k*y + Y ; z' = -k*(-s*x + c*z)
	mv->r[0].x = k * c;       mv->r[0].y = 0;        mv->r[0].z = k * s;      mv->r[0].w = p->x;
	mv->r[1].x = 0;           mv->r[1].y = fy * k;   mv->r[1].z = 0;          mv->r[1].w = p->y;
	mv->r[2].x = k * s;       mv->r[2].y = 0;        mv->r[2].z = -k * c;     mv->r[2].w = 0;
}

static GPU_TESTFUNC gx_to_gpu(int c)
{
	static const GPU_TESTFUNC t[8] = { GPU_NEVER, GPU_LESS, GPU_EQUAL, GPU_LEQUAL,
	                                   GPU_GREATER, GPU_NOTEQUAL, GPU_GEQUAL, GPU_ALWAYS };
	return t[c & 7];
}

static void draw_parts_mvp(R3DModel *r, const C3D_Mtx *mvp, const float tint[4], bool flat, int buf)
{
	BrModel *m = r->m;
	C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, g_uproj, mvp);
	C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0], tint[1], tint[2], tint[3]);
	C3D_SetBufInfo(&r->bi[buf]);
	for (int i = 0; i < m->nparts; i++) {
		const BrPart *pt = &m->parts[i];
		const BrMaterial *mt = &m->mats[pt->mat];
		if (pt->mat < 64 && r->hidden[pt->mat])
			continue;
		int ti = pt->mat < 64 ? r->mat_tex[pt->mat] : -1;
		C3D_Tex *tex = ti >= 0 ? &r->tex[ti].tex : (g_white.ok ? &g_white.tex : NULL);
		if (!tex)
			continue;
		// "mtKage..." are the map's blob shadows: no texture, so a dark see-through
		// tint instead of the white an untextured material would draw
		bool shadow = ti < 0 && !strncmp(mt->name, "mtKage", 6);
		// the material's own colour (the sky plane is blue; most others are white)
		bool coloured = !shadow && (mt->color[0] & mt->color[1] & mt->color[2] & mt->color[3]) != 255;
		if (coloured)
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0] * mt->color[0] / 255.0f, tint[1] * mt->color[1] / 255.0f,
			              tint[2] * mt->color[2] / 255.0f, tint[3] * mt->color[3] / 255.0f);
		if (shadow)
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, 0.0f, 0.0f, 0.0f, 0.3f * tint[3]);
		C3D_TexBind(0, tex);
		if (mt->has_alpha_cmp && (mt->acomp0 == 4 || mt->acomp0 == 6) && mt->aref0 > 0)
			C3D_AlphaTest(true, gx_to_gpu(mt->acomp0), mt->aref0);
		else
			C3D_AlphaTest(false, GPU_ALWAYS, 0);
		if (flat)
			C3D_DepthTest(true, GPU_ALWAYS, GPU_WRITE_COLOR);
		else
			C3D_DepthTest(true, g_depthfn, pt->xlu ? GPU_WRITE_COLOR : GPU_WRITE_ALL);
		if (shadow)
			C3D_DepthTest(true, g_depthfn, GPU_WRITE_COLOR);
		C3D_DrawArrays(GPU_TRIANGLES, pt->first, pt->count);
		if (shadow || coloured)
			C3D_FVUnifSet(GPU_VERTEX_SHADER, g_utint, tint[0], tint[1], tint[2], tint[3]);
	}
	C3D_AlphaTest(false, GPU_ALWAYS, 0);
}

static void draw_parts(R3DModel *r, const R3DPlace *p, int buf)
{
	C3D_Mtx mv, mvp;
	build_model_matrix(&mv, p);
	Mtx_Multiply(&mvp, &g_proj, &mv);
	draw_parts_mvp(r, &mvp, p->tint, p->flat, buf);
}

static void upload_pose(R3DModel *r, int buf)
{
	BrModel *m = r->m;
	BrVert *dst = r->vbuf[buf];
	for (int i = 0; i < m->nparts; i++) {
		const BrPart *pt = &m->parts[i];
		for (int k = pt->first; k < pt->first + pt->count; k++) {
			dst[k].x = r->tmp[k].x;
			dst[k].y = r->tmp[k].y;
			dst[k].z = r->tmp[k].z;
			// GX v runs down the image, the GPU's up (see c3d_swizzle_rgba8)
			dst[k].u = r->tmp[k].u;
			dst[k].v = 1.0f - r->tmp[k].v;
		}
	}
	GSPGPU_FlushDataCache(dst, (size_t)m->nverts * sizeof(BrVert));
}

void r3d_draw(R3DModel *r, const BrAnim *a, float frame, const R3DPlace *p)
{
	if (!g_ok || !r)
		return;
	brmodel_pose(r->m, a, frame, r->tmp);
	r->cur ^= 1;
	upload_pose(r, r->cur);
	draw_parts(r, p, r->cur);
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
	if (!brmodel_bone_world(body->m, a, frame, attach, root))
		return;
	brmodel_pose_at(head->m, NULL, 0, root, head->tmp);
	head->cur ^= 1;
	upload_pose(head, head->cur);
	draw_parts(head, p, head->cur);
}

// ---------------------------------------------------------------- world (perspective) drawing

// Fill vbuf[0] with the bind pose once; later calls reuse it.
static void ensure_static(R3DModel *r)
{
	if (r->posed)
		return;
	brmodel_pose(r->m, NULL, 0, r->tmp);
	upload_pose(r, 0);
	r->posed = true;
}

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

void r3d_draw_static(R3DModel *r, const float tint[4])
{
	if (!g_ok || !r)
		return;
	ensure_static(r);
	draw_parts_mvp(r, &g_vp, tint, false, 0);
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
	brmodel_pose(r->m, a, frame, r->tmp);
	r->cur ^= 1;
	upload_pose(r, r->cur);
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, yaw_deg, scale);
	draw_parts_mvp(r, &mvp, tint, false, r->cur);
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
	brmodel_pose_at(head->m, NULL, 0, root, head->tmp);
	head->cur ^= 1;
	upload_pose(head, head->cur);
	C3D_Mtx mvp;
	world_mvp(&mvp, pos, yaw_deg, scale);
	draw_parts_mvp(head, &mvp, tint, false, head->cur);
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
