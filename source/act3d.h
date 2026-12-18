// NSMBW-3DS - the game's own character models in the course: Mario with his
// skeletal animations, the Goomba, and the two parallax background layers.
// Everything falls back to the pre-rendered sprites when the models can't be
// read (no disc dump, unknown names), so each call returns whether it drew.
#pragma once
#include <stdbool.h>
#include "player.h"
#include "excfg.h"

void act3d_init(void);
void act3d_exit(void);
bool act3d_ok(void);             // models loaded and 3D switched on
void act3d_toggle(void);         // L button: 3D models on / off
const char *act3d_status(void);  // for the bottom screen

// Player at world feet (x, y) minus the camera.
bool act3d_player(const Player *p, float x, float y);
// Goomba; squashed shows the flattened body.
bool act3d_goomba(float x, float y, bool facing_left, int anim, bool squashed);

// Backgrounds of the current course (bgA near, bgB far). Cheap if unchanged.
void act3d_set_background(int bga, int bgb);
// Draws both layers with parallax; returns false if neither is available.
bool act3d_background(float cam_x, float cam_y, float bottom_cam);

// Any model by name (cached, up to 8; a failed load is remembered). Draws at
// screen (x, y) feet, facing left or right, `anim` frames into the named
// animation (empty: bind pose), rotated about the screen normal by roll_deg.
bool act3d_named(const char *arc, const char *brres, const char *model, const char *anim,
                 float x, float y, float scale, bool left, int tick, float roll_deg);

// Koopa, Buzzy Beetle, Spiny or Dry Bones as a model. The archive names are
// tried from a built-in list of likely names (the Japanese enemy names the
// game uses) and from sdmc:/3ds/nsmbw-3ds/models.cfg; false when none loads,
// so the caller draws the sprite. `shell`: draw the shell pose when the
// model has an animation called "shell" or "slide", else false.
bool act3d_enemy(int enemy, float x, float y, bool left, int tick);
