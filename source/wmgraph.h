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

// What a stop's flags say of the map's camera; the first four count on a road whose two
// ends both have them.
enum {
	WG_CAM_SCROLL = 1,             // it also goes along the axis it otherwise keeps to
	WG_CAM_SCROLL_Y = 2,           // it climbs with him
	WG_CAM_SCROLL_A = 4,           // as the first
	WG_CAM_STOP = 8,               // it stays where it is
	WG_CAM_TILT = 16,              // it looks further up the map
};

// The camera of a map: between two marks it goes with him along one axis.
typedef struct {
	int axis;                      // 0 across, 2 up and down the map, -1 it never moves
	bool climbs;                   // always, as in World 8
	float from[3], to[3];          // the marks
} WgCam;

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
	int cam;                       // WG_CAM_*: what the camera does here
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

// A course's byte of progress: bits 1-3 are its star coins.
#define WG_CLEARED 1          // by any exit
#define WG_NORMAL  16         // which exits; neither is set in saves of early builds,
#define WG_SECRET  32         // where a cleared course opens everything
// Can world w be visited? courses: "WW-NN", one byte of progress each.
bool wg_world_open(const char (*courses)[8], int n, const unsigned char *progress, int w);
// Has every star coin of world w been found?
bool wg_coins_done(const char (*courses)[8], int n, const unsigned char *progress, int w);
// Does a course (its number) count among those? Some files on the disc are not in the game.
bool wg_has_coins(int no);
// The course that ends world w.
int wg_last_course(int w);
// Add the text of a routeWn.csv ("R<from><to>,<walk or jump word>") and build the
// edges between stopping points. Call before wg_add_points.
void wg_add_routes(WgGraph *g, const char *text, int len);
// Add the text of a pointWn.csv: per point the routes and points a clear opens.
void wg_add_points(WgGraph *g, const char *text, int len);
// Where the camera looks when he stands at each point.
void wg_cam_places(const WgGraph *g, const WgCam *c, int start, float (*at)[3]);
// ... and when he is at `pos` on the way from a to b.
void wg_cam_on_way(const WgGraph *g, const WgCam *c, const float (*at)[3], int a, int b,
                   const float pos[3], float out[3]);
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

// The building a "cob..." bone of the map stands for: its model's name (also the
// file's) without the number, "cobKinokoRed3" -> "cobKinokoRed". The airship's
// "90" is taken as its heading in degrees. False for other bones.
bool wg_building(const char *bone, char *model, int n, float *yaw);
