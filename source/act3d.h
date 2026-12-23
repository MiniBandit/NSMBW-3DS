// NSMBW-3DS - the game's own character models in the course: Mario with his
// skeletal animations, the Goomba, and the two parallax background layers.
// Everything falls back to the pre-rendered sprites when the models can't be
// read (no disc dump, unknown names), so each call returns whether it drew.
#pragma once
#include <stdbool.h>
#include "player.h"
#include "excfg.h"
#include "level.h"

void act3d_init(void);
void act3d_exit(void);
bool act3d_ok(void);             // models loaded and 3D switched on
void act3d_toggle(void);         // L button: 3D models on / off
const char *act3d_status(void);  // for the bottom screen

// The player's animation: a new start, and one step of the game (threw: a fireball).
void act3d_player_reset(void);
extern bool act3d_headless;         // Mario without his head (lockscreen.h)
const char *act3d_player_pose(void);      // the name of the animation he is in
void act3d_player_step(const Player *p, bool threw);
// Player at world feet (x, y) minus the camera.
void act3d_form_preload(int form);       // FORM_*: reads that suit now, not when it is put on
bool act3d_player(const Player *p, float x, float y);
bool act3d_yoshi(const char *anim, float x, float y, bool left, float frame, bool once);     // on his own
// Goomba; squashed shows the flattened body.
bool act3d_goomba(float x, float y, bool facing_left, int anim, bool squashed);

// Backgrounds of the current zone (bgA near, bgB far); NULL: none. Cheap if unchanged.
void act3d_set_background(const LvBg bg[2]);
// Draws both layers; returns false if there are none. In pixels: from the zone's left
// edge to the middle of the screen, and from its bottom and top to the screen's.
bool act3d_background(float dx, float below, float above);

// Any model by name (cached; a failed load is remembered). Draws at
// screen (x, y) feet, facing left or right, `anim` frames into the named
// animation (empty: bind pose), rotated about the screen normal by roll_deg.
bool act3d_named(const char *arc, const char *brres, const char *model, const char *anim,
                 float x, float y, float scale, bool left, int tick, float roll_deg);

// n copies of a model (file <arc>.brres) as it is on the disc, seen from the front,
// their origins at the screen points at[], each turned by roll (radians, clockwise).
// anim may be NULL; it stops on its last frame. "model#2" picks colour 2 of a model,
// "model#2,panel=1" the same but colour 1 for its pictures starting with "panel".
// Turns the next act3d_copies() round its upright axis (degrees).
void act3d_copies_yaw(float deg);
// One moving thing: at its model's origin, turned by yaw (degrees) and roll (radians,
// clockwise); the animation goes round unless `once`.
// The next enemies: turned this much forwards about their middle, and degrees round.
void act3d_tumble(float pitch, float mid, float yaw);
int act3d_step(const Player *p);     // a foot comes down now: 1 or 2, else 0
// The model's bone from now on turned by so many degrees (counter-clockwise, seen from the front).
void act3d_hide(const char *arc, const char *model, const char *material, bool hide);   // a part of one, from now on
void act3d_aim(const char *arc, const char *model, const char *bone, float deg);
bool act3d_balloon(float x, float y, float scale, int number);
bool act3d_toad(float x, float y, int tick);      // a Toad, waiting
void act3d_stretch(float k);       // the next act3d_actor's or act3d_copies' extra height, 1 as it is
bool act3d_actor(const char *arc, const char *model, const char *anim, float x, float y, float scale,
                 float yaw, float roll, float frame, bool once);
bool act3d_copies(const char *arc, const char *model, const char *anim, const float (*at)[2], int n,
                  float roll, int tick);

// Course objects and items as live models. The names come from
// tools/mksprites.py, which renders the fallback sprites from the same files.
typedef enum {
	A3_COIN, A3_RED_COIN, A3_STAR_COIN, A3_RED_RING, A3_MIDWAY,
	A3_MUSHROOM, A3_1UP, A3_FIRE, A3_STAR, A3_PROPELLER, A3_ICE, A3_PENGUIN, A3_MINI, A3_EGG,
	A3_SHELL, A3_BUZZY_SHELL, A3_DRYBONES_DOWN,
	A3_PIRANHA, A3_CHEEP, A3_CHEEP_SPINY, A3_THWOMP, A3_THWOMP_BIG,
	A3_HAMMERBRO, A3_HAMMERBRO_THROW, A3_HAMMER,
	A3_BULLET, A3_BOO, A3_BOO_SHY, A3_PODOBOO,
	A3_MIDWAY_ON, A3_MIDWAY_SWING,
	A3_GOAL_FLAG, A3_GOAL_SECRET, A3_GOAL_DOWN, A3_GOAL_SECRET_DOWN, A3_GOAL_BASE, A3_GOAL_FORT,
	A3_GOAL_BASE_SECRET, A3_GOAL_FORT_SECRET,
	A3_BLUE_COIN, A3_PSWITCH, A3_PSWITCH_DOWN,
	A3_SIGN,             // tick: which frame, i.e. which way it points
	A3_BOSS,             // + A3_BOSS_POSES * boss + pose
} A3Prop;
enum { A3_WAIT, A3_JUMP, A3_HURT, A3_SPIN, A3_BOSS_POSES };
enum { A3_LARRY, A3_WENDY, A3_IGGY, A3_LEMMY, A3_MORTON, A3_ROY, A3_LUDWIG, A3_BOSSES };
#define A3_COUNT (A3_BOSS + A3_BOSSES * A3_BOSS_POSES)

// Standing at (x, y) screen pixels (feet), tick frames into its animation.
// False if the model isn't there, so the caller draws the sprite.
bool act3d_prop(int id, float x, float y, bool left, int tick);
// Turned by roll (radians, clockwise) about (cx, cy). feet: how far its base is
// below that point, or < 0 to turn about its own middle.
bool act3d_prop_rot(int id, float cx, float cy, float feet, float roll, int tick);
void act3d_prop_preload(int id);   // so it doesn't load mid-course
void act3d_enemy_preload(int enemy);
// Forget the models of the last course. Only inside a frame, before drawing.
void act3d_release_props(void);
void act3d_set_world(int world);   // the goal fort has snow on it only in World 3

// Koopa, Buzzy Beetle, Spiny or Dry Bones as a model. The archive names are
// tried from a built-in list of likely names (the Japanese enemy names the
// game uses) and from sdmc:/3ds/nsmbw-3ds/models.cfg; false when none loads,
// so the caller draws the sprite. `shell`: draw the shell pose when the
// model has an animation called "shell" or "slide", else false.
bool act3d_enemy(int enemy, float x, float y, bool left, int tick);
