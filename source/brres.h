// NSMBW-3DS - NW4R BRRES reader: MDL0 (v9-11) models, TEX0 textures and
// CHR0 skeletal animations. A C port of tools/brres.py, which was checked
// against the game's own models. Portable (no 3DS headers) so the host tests
// can run it against the Python reader.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct Brres Brres;

typedef struct { float x, y, z, u, v; } BrVert;

typedef struct {
	char name[40];
	char tex[40];             // first texture layer, "" if none
	int wrap_s, wrap_t;       // GX: 0 clamp, 1 repeat, 2 mirror
	bool has_alpha_cmp;
	int acomp0, aref0, acomp1, aref1, aop;   // GX alpha compare
	uint8_t color[4];         // the material's own colour (RGBA, white for most; the sky plane is blue)
	float tsrt[5];            // texture matrix 0: scale u,v, rotation (deg), translate u,v (the face eye is scaled 2x in u with mirrored wrap, which makes the second eye)
} BrMaterial;

// One draw: a run of triangles (3 vertices each) sharing a material.
typedef struct { int mat; bool xlu; int first, count; } BrPart;

typedef struct {
	char name[40];
	int parent;               // index into bones, -1 for a root
	float s[3], r[3], t[3];   // bind-pose scale, rotation (degrees), translation
	float inv[12];            // inverse bind matrix (3x4, row-major)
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
void brres_free(Brres *b);

int brres_count(const Brres *b, const char *kind);   // "3DModels(NW4R)", "Textures(NW4R)", "AnmChr(NW4R)"
const char *brres_nth(const Brres *b, const char *kind, int i, char *out, size_t n);

BrModel *brmodel_load(const Brres *b, const char *name);
void brmodel_free(BrModel *m);

BrAnim *branim_load(const Brres *b, const char *name);
void branim_free(BrAnim *a);
int branim_frames(const BrAnim *a);
bool branim_loops(const BrAnim *a);

// Pose the model (anim may be NULL for the bind pose) and write nverts
// skinned vertices into out.
void brmodel_pose(const BrModel *m, const BrAnim *a, float frame, BrVert *out);

// Like brmodel_pose, with bone 0 placed at root34 (3x4, row-major) instead of
// its own pose: how a head model sits on a body bone.
void brmodel_pose_at(const BrModel *m, const BrAnim *a, float frame, const float *root34, BrVert *out);
// World matrix (3x4, row-major) of the named bone; false if the model has none.
bool brmodel_bone_world(const BrModel *m, const BrAnim *a, float frame, const char *bone, float out34[12]);

// A TEX0 by name; px points into the BRRES data (GX format, see gxtex.h).
bool brres_texture(const Brres *b, const char *name, int *fmt, int *w, int *h, const uint8_t **px);
