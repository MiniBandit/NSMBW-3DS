// NSMBW-3DS - the course's machinery: events and the switches that set them, blocks
// an event brings, groups that turn round a point, sliding and sinking lifts, and
// the scrolling camera. What each setting means was read out of the game's program.
#pragma once

#include <stdbool.h>
#include "level.h"
#include "player.h"
#include "rail.h"

#define MAX_GIMS   384
#define MAX_LOGIC  64
#define MAX_DELAYS 16
#define MAX_NETS   24
#define MAX_RAILS  48
#define MAX_SCROLLS 4       // one a zone
#define WII_W 624.0f          // the Wii's screen, 416 x 228 units, in our pixels
#define WII_H 342.0f

// A mushroom's cap nods on its stem when somebody steps on it or off it.
typedef struct Nod { s16 push, at; bool on; } Nod;      // at: 65536ths of a turn
void nod_step(Nod *n, bool on, bool thick);
float nod_dip(const Nod *n, bool thick);                // how far its front dips, pixels

typedef struct {
	u16 type;
	u8 set[6];
	u8 state, look;
	bool gone, was_on;
	float ox, oy;             // centre at rest, pixels
	float x, y, dx, dy;       // centre now, and how far it went this frame
	float hw, hh;             // half size of what can be stood on, 0 none
	float ang, dang;          // radians, clockwise
	float w;                  // width as drawn (lifts made of pieces)
	int ctrl;                 // the turning point it belongs to, -1 none
	int timer;
	float gone_by, speed;     // sliding: distance and speed; turning: angle, in the game's 65536ths
	float phase;
	int rider;                // Gimmicks.rail it travels with, -1 none
	Nod nod;
} Gim;

// 166: a snake of blocks. The end pieces glide, the ones between only come and go.
#define SNAKE_MAX 20
typedef struct {
	const LvPath *path;
	int n, node, t, state;    // state: 0 waits, 1 goes, 2 stopped, 3 shakes, 4 falls
	int how;                  // at the end: 0 stops, 1 goes on, 2 falls piece by piece, 3 all at once
	float speed;
	float hx, hy, tx, ty, dx, dy, tdx, tdy;     // both ends, and their way
	float at[SNAKE_MAX][2], vy[SNAKE_MAX], hvy, tvy;
	bool ice;
} Snake;

typedef struct {
	Gim g[MAX_GIMS];
	int n;
	Level *lv;
	u64 events;               // bit e - 1: event e is on
	struct { u16 type; u8 set[6]; float x, y; bool was, done; } logic[MAX_LOGIC];
	int nlogic;
	struct { int frames; u8 ev; bool on; } later[MAX_DELAYS];
	u32 rnd;
	NetBox nets[MAX_NETS];    // the wire nets that move, for the player
	int nnets;
	RailRider rail[MAX_RAILS];
	int nrail;
	Snake snake[2];
	int nsnake;
	struct { float x, y, vx, vy, ang, spin; int part, t; } bits[24];   // of crates that broke
	struct {
		const LvPath *path;
		int state;            // 0 none, 1 waiting, 2 running, 3 finished
		int node, wait, ease; // ease: frames since it took the camera over
		float x, y, speed;
		float w, h;           // the Wii's view in this zone, a wider zone is seen whole
		bool free_y;          // only from side to side: up and down it stays with him
		u8 start_ev, end_ev;
	} scroll, scrolls[MAX_SCROLLS];   // the one at work, and all of the course's
	int nscroll;
	struct { u8 kind; float x, y, vx, vy; } fire[8];   // what a launcher shot this frame
	int nfire;                // (GSHOT_*; objects_update makes them)
	float tilt;               // of the console, radians, to the right: set before gimmick_move
} Gimmicks;

enum { GSHOT_BILL, GSHOT_BIG, GSHOT_KING, GSHOT_BALL };

typedef struct {
	int coins, score;
	int item;                 // a block gave something: its setting (nybble 12), else -1
	float item_x, item_y;
	bool broke, bump, press, pswitch;
	bool hurt, kill, spring;
} GimEvents;

bool gimmick_handles(int type);
void gimmick_init(Gimmicks *s, Level *lv);
bool gimmick_event(const Gimmicks *s, int ev);
void gimmick_set_event(Gimmicks *s, int ev, bool on);
// Before player_update: moves everything and adds what can be stood on to mv.
int gimmick_move(Gimmicks *s, const Player *p, float cam_x, float cam_y, Mover *mv, int n, int max);
// After it: what the player touched.
void gimmick_update(Gimmicks *s, Player *p, const CollMap *cm, GimEvents *ev);
// Keeps the camera (400 x 240) on the part of the Wii's screen that scrolls by itself.
void gimmick_camera(const Gimmicks *s, float *cam_x, float *cam_y);
void gimmick_preload(const Gimmicks *s);   // so no model loads in the middle of a course
void gimmick_draw(const Gimmicks *s, float cam_x, float cam_y, u32 frame);
void gimmick_draw_front(const Gimmicks *s, float cam_x, float cam_y);
// Top of the ball of water that is round (x, y), -1 if none is.
float gimmick_water(const Gimmicks *s, float x, float y);
