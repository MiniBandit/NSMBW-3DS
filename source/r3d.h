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

void r3d_aim(R3DModel *m, const char *bone, float deg);     // turns that bone about z from now on
void r3d_turn(R3DModel *r, const char *bone, int axis, float deg);     // the same about x, y or z (0 to 2)
// From now on that picture lies over all of it as seen from the front, see-through where it
// is: one of the skins of a balloon.
void r3d_ball(R3DModel *m, const char *tex);
// Mario's animations fit every body of his (0x800d4d80): each joint stays as far from the
// one above as that body has it, and the hips move `hips` times as far as for the big one.
void r3d_fit_bones(R3DModel *m, float hips);
void r3d_own_bones(R3DModel *r);            // for the animations of someone with longer arms and legs
float r3d_bone_height(const R3DModel *m, const BrAnim *a, float frame, const char *bone);
void r3d_black(R3DModel *m, const char *material);     // all black from now on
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
// What is drawn from here on is turned about its sideways axis (radians, forwards), mid
// pixels above its origin. 0, 0: no more.
void r3d_tumble(float pitch, float mid);
// Start a 3D pass on the current target (w x h pixels), end it before more 2D.
void r3d_one_side(bool on);      // only what faces the viewer, as the Wii draws things you see into (ice)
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
// Him and what he rides: seat (3x4) is his place from the mount's bone `on`.
void r3d_draw_rider(R3DModel *mount, const char *on, const BrAnim *ma, BrLive *ml, const float seat[12],
                    R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a, BrLive *live,
                    float frame, float w, const R3DPlace *p);
void r3d_draw_live(R3DModel *body, R3DModel *head, const char *attach, const BrAnim *a, float frame,
                   BrLive *live, float w, const R3DPlace *p);

// --- the story scenes: everything stands where its own bones put it, seen from the front
// without perspective. Models loaded for them are posed by the GPU and only drawn here.
R3DModel *r3d_film_load(const char *arc_path, const char *brres, const char *model);
// Draw the model with all pictures its materials have (water, lava) and let them move by the
// animation that has the model's name; r3d_layers_at: how far that is, in 1/60 s.
// Draw a model in the world unlit, with rgb added to one of its materials (a course's disc
// on the map: red or blue, or nothing).
void r3d_draw_lamp(R3DModel *r, const char *material, const float rgb[3], const float pos[3], float scale);
void r3d_layers(R3DModel *r);
void r3d_layers_at(R3DModel *r, float frame);

// The animation of the model's pictures by that name (free it with brtexanim_free).
BrTexAnim *r3d_film_pictures(R3DModel *r, const char *name);
// A view `height` units high with (cx, cy) in its middle; end it with r3d_end().
void r3d_begin_film(int w, int h, float cx, float cy, float height);
// Where the models drawn from here on stand (3x4, row-major) and how far that turns them,
// for the light; NULL: where their own bones put them.
void r3d_film_at(const float m[12], float yaw_deg);
// clear: only the see-through parts, else only the solid ones (draw those of every model first).
void r3d_film_draw(R3DModel *r, const BrAnim *a, float frame, const BrTexAnim *pics, bool lit, bool clear);
// Smoke and sparks of a film: triangles in the scene's units, facing the viewer. A run is
// blended from `dark` (where the picture is black) to the vertices' colour (white).
typedef struct { int first, count; uint32_t dark; bool add; } FilmPuffs;
void r3d_film_puffs(C3D_Tex *tex, const BrVert *v, const FilmPuffs *run, int n);

// --- perspective drawing in world space (the world map). Units are the model's own.
// Starts a 3D pass looking from `eye` at `at` (y up); end it with r3d_end().
void r3d_begin_world(int w, int h, const float eye[3], const float at[3], float fovy_deg,
                     float znear, float zfar);
// Draw the model's bind pose where it was authored. The posed vertices are kept
// on the GPU side after the first call, so big static scenery is cheap.
// The theme whose light falls on actors from here on; 0: none in particular.
void r3d_area_light(int theme);
// The light of a world's map, until the next r3d_area_light.
void r3d_world_light(int world);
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
void r3d_faint_material(R3DModel *m, int material, bool faint);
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
