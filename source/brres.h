// NSMBW-3DS - NW4R BRRES reader: MDL0 (v9-11) models, TEX0 textures and
// CHR0 skeletal animations. A C port of tools/brres.py, which was checked
// against the game's own models. Portable (no 3DS headers) so the host tests
// can run it against the Python reader.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Brres Brres;

// n: the normal, about 127 long (skinned like the position; not exactly unit)
// c: the material's or vertex's own colour (RGBA), white where it is not used
typedef struct { float x, y, z, u, v; int8_t n[4]; uint8_t c[4]; } BrVert;

// Another picture of a material, laid over the first (water, lava): the result is
// multiplied with it or it is added, recoloured from rgb[0] to rgb[1].
typedef struct {
	char tex[40], pal[40];
	int layer, wrap_s, wrap_t, uvset;
	bool mul;
	uint8_t rgb[2][3];
	float tsrt[5];
	float fit[6];             // first picture's coordinates (the vertices') -> this one's, before tsrt
} BrOver;

typedef struct {
	char name[40];
	char tex[40];             // the picture: the first layer that is not a light map or mask, "" if none
	char pal[40];             // its palette, "" if none
	int wrap_s, wrap_t;       // GX: 0 clamp, 1 repeat, 2 mirror
	bool has_alpha_cmp;
	int acomp0, aref0, acomp1, aref1, aop;   // GX alpha compare
	uint8_t color[4];         // the material's own colour (RGBA), already in the vertices' c
	// what the material's shader (GX TEV) does, boiled down to one pass:
	bool ramp;                // colour = ramp[0] + (ramp[1] - ramp[0]) * texture (skies, water)
	uint8_t ramp_rgb[2][3];
	uint8_t flat[3];          // colour of a material without a picture (white otherwise)
	bool grad;                // no picture: the vertices' colour picks from between three (skies)
	uint8_t grad_rgb[3][3];
	bool on_screen;           // the pictures lie on the screen, not on the shape
	float vtx_gain[3];        // the vertices' colour is taken this many times (0: once)
	bool tex_alpha;           // the texture's alpha counts
	size_t mix;               // not 0: several pictures are blended, brres_mix makes the result
	unsigned mixed;           // which layers those are, a bit each
	// the game's light maps, 1 + which (see r3d.c), 0 none: the light itself and the shine
	uint8_t lm, lm2;
	uint8_t lm_how;           // 0: light times picture, 1: light plus colour, times picture
	bool lm_over;             // the shine goes towards the colour instead of being added
	bool lm_tint;             // the shine is times the colour too
	uint8_t lm_gain, lm_add[3];   // how much of the shine, and what is added everywhere
	bool soft_light;          // shaded by light maps in the game
	char light;               // whose: o(bjects) p(layers) e(nemies) b(osses) i(tems), 0: the scenery's
	bool has_blend, blend;    // blend mode from the file; bsrc, bdst: GX factors
	int bsrc, bdst;
	bool zwrite;
	bool fog;                 // takes the scene's haze (fog 1)
	int uvset;                // UV set the picture uses
	int layer;                // which layer it is
	BrOver over[2]; int nover;
	uint8_t see;              // how solid the shader makes it (ice): 255 all of it
	bool vtx_rgb, vtx_a;      // c comes from the vertices, not color
	bool add_rgb;             // c is added to the picture instead of multiplied
	bool use_rgb, use_a, darken;   // how c is filled: colour, alpha, blob shadow
	float tsrt[5];            // texture matrix 0: scale u,v, rotation (deg), translate u,v (the face eye is scaled 2x in u with mirrored wrap, which makes the second eye)
} BrMaterial;

// One draw: a run of triangles (3 vertices each) sharing a material.
// bone: the bone it hangs from.
typedef struct { int mat; bool xlu; int first, count, bone; } BrPart;

typedef struct {
	char name[40];
	int parent;               // index into bones, -1 for a root
	float s[3], r[3], t[3];   // bind-pose scale, rotation (degrees), translation
	float inv[12];            // inverse bind matrix (3x4, row-major)
	bool own_place;           // stays as far from the bone above as in its own model, whatever the animation says
	float way;                // not 0: moves this many times as far as the animation says
	bool own_size;            // the stretch of the bone it hangs from isn't passed on to it
	unsigned char aimed;              // 1 + which of r holds whatever the animation says (r3d_aim), 0 none
} BrBone;

typedef struct {
	const Brres *br;
	char name[40];
	BrBone *bones; int nbones;
	BrMaterial *mats; int nmats;
	BrPart *parts; int nparts;
	int nverts;               // triangle vertices over all parts
	// private: the decoded mesh, kept in model space with its skin matrix id
	float *src;               // nverts * 3 (x, y, z)
	float *uv;                // nverts * 2
	uint8_t *clr;             // nverts * 4
	int8_t *nrm;              // nverts * 3, scaled to 127; (0, 0, 127) where the file has none
	int *mix;                 // nverts: index into the skin matrix list
	int nskin;                // distinct skin matrices
	int *skin_id;             // per skin matrix: matrix id
	int *env_first, *env_n;   // per matrix id: influences (env_n 0: rigid)
	int nmid;
	int *env_node; float *env_w;   // influence lists, node = matrix id of the bone
	int *mtx_to_node; int nmtx;
} BrModel;

typedef struct BrAnim BrAnim;

// Takes ownership of `data` (malloc'd); freed by brres_free.
Brres *brres_open(uint8_t *data, size_t size);
bool brres_is_shared(const Brres *b);   // more than one owner
void brres_free(Brres *b);
Brres *brres_share(Brres *b);      // one more owner: takes one more brres_free

int brres_count(const Brres *b, const char *kind);   // "3DModels(NW4R)", "Textures(NW4R)", "AnmChr(NW4R)"
const char *brres_nth(const Brres *b, const char *kind, int i, char *out, size_t n);

// The picture a material with several layers shows (mt->mix), as gx_decode would
// give it; malloc'd, NULL if it cannot be made.
uint32_t *brres_mix(const Brres *b, const BrMaterial *mt, int *w, int *h);

BrModel *brmodel_load(const Brres *b, const char *name);
void brmodel_free(BrModel *m);

BrAnim *branim_load(const Brres *b, const char *name);
void branim_free(BrAnim *a);
int branim_frames(const BrAnim *a);
bool branim_loops(const BrAnim *a);

// Pose the model (anim may be NULL for the bind pose) and write nverts
// skinned vertices into out.
void brmodel_pose(const BrModel *m, const BrAnim *a, float frame, BrVert *out);

// The pose as matrices (3x4, row-major), one per entry of skin_id: vertex i is src[i]
// moved by number mix[i]. For posing on the GPU.
void brmodel_matrices(const BrModel *m, const BrAnim *a, float frame, float (*out)[12]);
// Give back the memory of the mesh (src, uv, clr, nrm, mix); posing is off after it.
void brmodel_drop_mesh(BrModel *m);

// Like brmodel_pose, with bone 0 placed at root34 (3x4, row-major) instead of
// its own pose: how a head model sits on a body bone.
void brmodel_pose_at(const BrModel *m, const BrAnim *a, float frame, const float *root34, BrVert *out);
// World matrix (3x4, row-major) of the named bone; false if the model has none.
bool brmodel_bone_world(const BrModel *m, const BrAnim *a, float frame, const char *bone, float out34[12]);

// A pose that carries over: each bone's scale, turn (quaternion) and place as last
// shown. Posing moves them the share w (0 to 1) of the way to the animation and
// shows the result, which is how the game changes from one animation to the next.
typedef struct {
	float (*bone)[10];
	int n;
	const float *base;       // 3x4: where the whole of it is, NULL as it is
	const BrAnim *over;      // the bone over_from and all it carries are in this one instead
	float over_frame;
	const char *over_from;
} BrLive;
void brlive_free(BrLive *l);
// As brmodel_pose; also gives the world matrix of the bone `attach` in root34 (left
// alone if there is none).
void brmodel_pose_live(const BrModel *m, const BrAnim *a, float frame, BrLive *l, float w,
                       const char *attach, float root34[12], BrVert *out);

// Animated pictures and picture positions of a model's materials.
typedef struct BrTexAnim BrTexAnim;
BrTexAnim *brtexanim_load(const Brres *b, const char *name);   // pictures and positions of that name; NULL: neither
void brtexanim_free(BrTexAnim *a);
int brtexanim_pictures(const BrTexAnim *a);                    // how many different ones, and their names
const char *brtexanim_picture(const BrTexAnim *a, int i);
// The picture a material shows at a frame; NULL if this doesn't change it.
const char *brtexanim_tex(const BrTexAnim *a, const char *material, float frame);
// How its picture lies: u' = m[0] u + m[1] v + m[2], v' = m[3] u + m[4] v + m[5], on top
// of coordinates that have the material's own position in them. False if not animated.
int brtexanim_frames(const BrTexAnim *a);
// The same for mt->over[k], from the vertices' coordinates; a may be NULL (at rest).
void brtexanim_over(const BrTexAnim *a, const BrMaterial *mt, int k, float frame, float m[6]);
bool brtexanim_place(const BrTexAnim *a, const BrMaterial *mt, float frame, float m[6]);

// A TEX0 by name; px points into the BRRES data (GX format, see gxtex.h).
bool brres_texture(const Brres *b, const char *name, int *fmt, int *w, int *h, const uint8_t **px);
// A PLT0 by name: entry format (see gx_decode_pal) and count.
bool brres_palette(const Brres *b, const char *name, int *fmt, int *n, const uint8_t **px);
