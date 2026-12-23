// NSMBW-3DS - the world map (course select), built from the game's own data:
// the map model WorldMap/CS_W<n>.arc, the point and route lists in
// WorldMap/RouteInfo.arc (see wmgraph.c), and Mario's model and animations.
// The camera looks down on the map from the south and follows Mario.
#pragma once
#include <stdbool.h>
#include <3ds.h>

// Load world `world` (1-9). `courses` is the course list ("01-01"...); the map's
// points are matched to it by name. Returns false if the map files are missing
// (wm3d_error() says what).
bool wm3d_open(int world, const char (*courses)[8], int ncourses);
void wm3d_close(void);
bool wm3d_ready(void);
const char *wm3d_error(void);
int wm3d_world(void);

// One frame. dx/dy is the D-pad or circle pad direction (-1, 0, 1; dy -1 = up).
// `progress[i]` per course: bit 0 cleared. Mario walks to the next stop in that
// direction when it is open.
// Mario's jump for joy on the way into the course he stands on; wm3d_entering is true until it is over.
void wm3d_enter(void);
bool wm3d_entering(void);
void wm3d_update(int dx, int dy, const u8 *progress);
bool wm3d_idle(void);
// Stand Mario on the stop that runs course `idx` (false if the map has none).
bool wm3d_goto_course(int idx);
// He stands where the map goes on in another one (World 3): cover the screen, then wm3d_cross.
bool wm3d_link(void);
void wm3d_cross(void);
// Index into the course list of the stop Mario stands on, -1 for a stop with no
// course (a fork, the start).
int wm3d_course(void);
// Four-character name of the stop, e.g. "W101".
const char *wm3d_point(void);
// A short cue when Mario arrives somewhere new (true once per arrival).
bool wm3d_arrived(void);

// Draw the map to the current target (400x240). The caller has begun the scene.
void wm3d_draw(const u8 *progress);
