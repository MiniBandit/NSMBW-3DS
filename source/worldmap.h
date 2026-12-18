// NSMBW-3DS - world map: the courses of one world as dots on a winding path
// with side stops, Mario's marker walking between them, and the unlock rule
// (a stop opens once the one before it on the path is cleared).
//
// The layout is generated from the course list; the game's own map data is
// not read. Portable (no 3DS headers) so the host tests can run it.
#pragma once
#include <stdbool.h>

#define WM_MAX_NODES 40
#define WM_MAX_LINKS 4

typedef enum { WK_LEVEL, WK_GHOST, WK_TOWER, WK_CASTLE, WK_TOAD, WK_ENEMY, WK_CANNON, WK_AIRSHIP, WK_OTHER } WmKind;

typedef struct {
	int course;                 // index into the course list
	WmKind kind;
	float x, y;                 // 0..400 x 0..240 map space
	int gate;                   // node that must be cleared first (-1: open)
	int link[WM_MAX_LINKS];     // neighbours
	int nlink;
	bool side;                  // a side stop, not on the main path
} WmNode;

typedef struct {
	WmNode n[WM_MAX_NODES];
	int count;
	int world;
	int cur;                    // node Mario stands on (or left from)
	int dest;                   // node being walked to, -1 when idle
	float t;                    // 0..1 along the walk
	float mx, my;               // marker position
} WorldMap;

// Courses are named "WW-NN". Builds the map of `world` (1-based).
void wm_build(WorldMap *w, const char (*courses)[8], int ncourses, int world);
WmKind wm_kind(const char *course);
// progress: per course, bit 0 = cleared (may be NULL: nothing cleared)
bool wm_unlocked(const WorldMap *w, int node, const unsigned char *progress);
// Try to walk in a direction (dx, dy in -1..1). False if nothing is there,
// the stop is locked, or Mario is already walking.
bool wm_move(WorldMap *w, int dx, int dy, const unsigned char *progress);
// Put the marker on the node with this course index, if it is in the map.
bool wm_select_course(WorldMap *w, int course);
// Advance the walk by one frame.
void wm_update(WorldMap *w);
bool wm_idle(const WorldMap *w);
// Course index under the marker, -1 while walking.
int wm_course(const WorldMap *w);
