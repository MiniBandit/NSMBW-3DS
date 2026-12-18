// NSMBW-3DS - runtime 3D model drawing: reads the game's BRRES models from
// the disc dump on the SD card and draws them with the 3DS GPU (citro3d),
// in the course's pixel space (orthographic, y down) so they sit between
// the 2D tile layers.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include <citro3d.h>
#include "brres.h"

typedef struct R3DModel R3DModel;
typedef struct R3DAnims R3DAnims;

bool r3d_init(void);
void r3d_exit(void);
bool r3d_ready(void);

// Load model `model` from <Object dir>/<arc>.arc, file `brres` inside it.
// Returns NULL if the arc, file or model is missing.
R3DModel *r3d_load(const char *arc, const char *brres, const char *model);
// Same, from an arc given by full path (e.g. sdmc:/nsmbw/files/WorldMap/CS_W1.arc).
R3DModel *r3d_load_path(const char *arc_path, const char *brres, const char *model);
void r3d_free(R3DModel *m);
// Switch the colour variant of the player textures ("player_body.0" ->
// ".1" for fire): replaces the last character of names ending in ".<c>".
void r3d_set_variant(R3DModel *m, char variant, const char *prefix);

// Animations: every AnmChr of one BRRES (e.g. P_rcha.arc / model.brres).
R3DAnims *r3d_anims_load(const char *arc, const char *brres);
void r3d_anims_free(R3DAnims *a);
// Cached by name; NULL if absent.
const BrAnim *r3d_anim(R3DAnims *a, const char *name);

// The model's bind-pose bounds in model units (x, y).
void r3d_bounds(const R3DModel *m, float lo[2], float hi[2]);

typedef struct {
	float x, y;        // where model-space origin lands, screen pixels (y down)
	float scale;       // pixels per model unit
	float yaw;         // degrees about the vertical axis (90 faces right)
	float tint[4];     // rgba multiplier
	bool flip_y;       // false: model +y is up on screen
	float yscale;      // extra vertical scale (squashing), 0 means 1
	bool flat;         // draw without depth test or write (backdrops, painter order)
} R3DPlace;

// Start a 3D pass on the current target (w x h pixels), end it before more 2D.
void r3d_begin(int w, int h);
void r3d_end(void);
// 2D state with depth writes off, so 3D depth stays clean (call after each
// C2D_Prepare / at the start of a 2D scene).
void r3d_state_2d(void);

// Pose and draw. `head` (optional) is a second model attached to bone
// `attach` of the first (the player's head on face_1).
void r3d_draw(R3DModel *m, const BrAnim *a, float frame, const R3DPlace *p);
void r3d_draw_attached(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a,
                       float frame, const R3DPlace *p);

// --- perspective drawing in world space (the world map). Units are the model's own.
// Starts a 3D pass looking from `eye` at `at` (y up); end it with r3d_end().
void r3d_begin_world(int w, int h, const float eye[3], const float at[3], float fovy_deg,
                     float znear, float zfar);
// Draw the model's bind pose where it was authored. The posed vertices are kept
// on the GPU side after the first call, so big static scenery is cheap.
void r3d_draw_static(R3DModel *m, const float tint[4]);
// Materials by index (the map hides the roads that are not open yet).
int r3d_material_count(const R3DModel *m);
const char *r3d_material_name(const R3DModel *m, int i);
void r3d_hide_material(R3DModel *m, int i, bool hide);
// Pose and draw a (skinned) model at a world position, turned `yaw` degrees
// about the vertical axis.
void r3d_draw_world(R3DModel *m, const BrAnim *a, float frame, const float pos[3], float yaw_deg,
                    float scale, const float tint[4]);
void r3d_draw_world_attached(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a,
                             float frame, const float pos[3], float yaw_deg, float scale,
                             const float tint[4]);
// World position of a bone in the bind pose (false if the model has no such bone).
bool r3d_bone_pos(const R3DModel *m, const char *bone, float out[3]);
int r3d_bone_count(const R3DModel *m);
const char *r3d_bone_name(const R3DModel *m, int i);
