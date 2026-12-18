// NSMBW-3DS - the world map's graph, read from the game's own RouteInfo.arc.
//
// Per world the disc has pointWn.csv (the map's points, and for each point the
// routes it opens once cleared) and routeWn.csv (the short segments a route is
// made of, and whether Mario walks or jumps along each). The positions of the
// points come from the bones of the map model (see wm3d.c); this file only
// knows names, links and unlocking. Plain C, no 3DS headers, host-tested.
//
// Point names (4 characters): W101..W108 courses, WnT0 tower, WnC0 castle,
// WnG0 ghost house, WnA0 airship, WnK# Toad house, WnW0 warp cannon, WnS#
// start, WnX0 Peach's castle, F*** forks, K### waypoints on a route.
#pragma once
#include <stdbool.h>

#define WG_MAX_POINTS 128
#define WG_MAX_EDGES  160
#define WG_MAX_CHAIN  24
#define WG_MAX_OPENS  32

typedef enum {
	WG_LEVEL, WG_TOWER, WG_CASTLE, WG_GHOST, WG_AIRSHIP, WG_TOAD, WG_CANNON,
	WG_START, WG_PEACH, WG_FORK, WG_WAY, WG_OTHER
} WgKind;

typedef struct {
	char name[8];
	WgKind kind;
	int course_no;                 // NN of the course file "WW-NN", -1 if none
	float pos[3];                  // filled by the caller from the model
	bool has_pos;
	int opens[WG_MAX_OPENS];       // edges opened when the course is cleared
	int nopens;
	int opens2[WG_MAX_OPENS];      // edges opened by a secret exit
	int nopens2;
	int unlock[WG_MAX_OPENS];      // points made available when the course is cleared
	int nunlock;
} WgPoint;

// A stretch of road between two stopping points (anything but a waypoint),
// walked through the waypoints in between.
typedef struct {
	int a, b;
	bool named;                    // some point's list opens this road (else it opens with its forks)
	int n;                         // points on the way, a .. b inclusive
	int pt[WG_MAX_CHAIN];
	bool jump[WG_MAX_CHAIN];       // jump[i]: the step from pt[i] to pt[i+1] is a jump
} WgEdge;

typedef struct {
	int world;
	WgPoint p[WG_MAX_POINTS];
	int np;
	WgEdge e[WG_MAX_EDGES];
	int ne;
	// route segments (from routeWn.csv)
	struct { int a, b; bool jump; } seg[WG_MAX_EDGES * 3];
	int nseg;
} WgGraph;

void wg_init(WgGraph *g, int world);
// Add the text of a routeWn.csv ("R<from><to>,<walk or jump word>") and build the
// edges between stopping points. Call before wg_add_points.
void wg_add_routes(WgGraph *g, const char *text, int len);
// Add the text of a pointWn.csv: per point the routes and points a clear opens.
void wg_add_points(WgGraph *g, const char *text, int len);
int wg_find(const WgGraph *g, const char *name);

// Kind of a point from its name, and the course number it runs (-1 if none).
WgKind wg_kind(const char *name);
int wg_course_no(const char *name);
// Somewhere Mario stands: everything but a waypoint (forks included).
bool wg_is_stop(const WgGraph *g, int point);

// Which roads are open and which points are available, from what has been
// cleared (cleared[i] / secret[i] per point; the start counts as cleared).
//  - a cleared point opens the routes it lists (a route may run through forks) and
//    makes the points it lists available
//  - a road that no list names and that touches a fork is open once either end is
//    reached; forks count as reached when a road to them is open
void wg_state(const WgGraph *g, const bool *cleared, const bool *secret, bool *open, bool *avail);

// A step Mario can take from a stop: the next stop and the points on the way.
typedef struct {
	int dest;
	int n;
	int pt[WG_MAX_CHAIN];
	bool jump[WG_MAX_CHAIN];
} WgWay;
int wg_ways(const WgGraph *g, int from, const bool *open, WgWay *out, int max);
