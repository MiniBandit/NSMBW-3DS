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
// Another model out of the file `from` was loaded from, without reading it again.
R3DModel *r3d_load_beside(const R3DModel *from, const char *model);
R3DAnims *r3d_anims_load_path(const char *arc_path, const char *brres);
void r3d_anims_free(R3DAnims *a);
// Cached by name; NULL if absent.
const BrAnim *r3d_anim(R3DAnims *a, const char *name);

// The model's bind-pose bounds in model units (x, y).
// Background models: tiles 720 wide whose parts hang from the bones ScrollA to
// ScrollF. Returns which of them there are (bit 0: ScrollA). Call once after loading.
unsigned r3d_backdrop_prepare(R3DModel *r);

typedef struct {
	const float *x, *y;    // per Scroll part: screen position of the model's origin
	const float *shift;    // per Scroll part: more pixels sideways, for the depth effect
	float scale, step_x;   // pixels per unit, and from one tile to the next
	float dy;              // added to every y
	float haze_near, haze_far;   // model z where the haze starts and is complete; equal: none
	const uint8_t *haze;   // its colour, rgb
	int depth;             // as R3DPlace.backdrop
} R3DBackdrop;
// Draws the model as often as it takes to fill the width of the screen.
void r3d_backdrop(R3DModel *r, const R3DBackdrop *p);

void r3d_bounds(const R3DModel *m, float lo[2], float hi[2]);

typedef struct {
	float x, y;        // where model-space origin lands, screen pixels (y down)
	float scale;       // pixels per model unit
	float yaw;         // degrees about the vertical axis (90 faces right)
	float tint[4];     // rgba multiplier
	bool flip_y;       // false: model +y is up on screen
	float yscale;      // extra vertical scale (squashing), 0 means 1
	float roll;        // radians, clockwise on screen, about (x, y)
	float dx, dy;      // pixels from (x, y) to the model origin, before the roll
	bool lit;          // shade by the normals (characters, objects)
	int backdrop;      // 1 far, 2 near: sorted in its own depth range behind everything else
} R3DPlace;

// Once per frame, after C3D_FrameBegin: poses drawn last frame may be reused.
void r3d_new_frame(void);
// Start a 3D pass on the current target (w x h pixels), end it before more 2D.
void r3d_behind(float px);         // the r3d_begin passes from here on are this much further back
void r3d_begin(int w, int h);
void r3d_end(void);
// 2D state with depth writes off, so 3D depth stays clean (call after each
// C2D_Prepare / at the start of a 2D scene).
void r3d_state_2d(void);

// Pose and draw (a NULL: bind pose). Poses are kept, so drawing the same frame
// of an animation again, or a still model, costs no CPU time. `head` (optional) is a second model attached to bone
// `attach` of the first (the player's head on face_1).
void r3d_draw(R3DModel *m, const BrAnim *a, float frame, const R3DPlace *p);
void r3d_draw_attached(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a,
                       float frame, const R3DPlace *p);
// The same for a body whose pose carries over from frame to frame: w is the share of
// the way it goes to the animation now. Call it once per eye; it poses on the first.
void r3d_draw_live(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a, float frame,
                   BrLive *live, float w, const R3DPlace *p);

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
// Hide the parts drawn with a material (any whose name starts with `material`)
// when hide() says yes to the bone they hang from.
void r3d_hide_parts(R3DModel *r, const char *material, bool (*hide)(const char *bone));
void r3d_hide_material(R3DModel *m, int i, bool hide);
// a soft round shadow lying flat at pos, r across; dark 0..1
void r3d_draw_blob(const float pos[3], float r, float dark);
void r3d_hide_named(R3DModel *m, const char *material, bool hide);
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
