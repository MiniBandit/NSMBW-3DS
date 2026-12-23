// NSMBW-3DS - player movement and tile collision.
#pragma once

#include <stdbool.h>
#include <3ds.h>

// collision types, keep in sync with tools/mkcoll.py
enum {
	C_EMPTY = 0,
	C_SOLID,
	C_ONEWAY,
	C_SLOPE,
	C_COIN,
	C_QBLOCK,
	C_BRICK,
	C_HARD,              // stone (1) or wooden (2) block
	C_SPIKE,             // points left, right, up, down (0 to 3)
	C_FENCE,             // a net to climb on
	C_RAIL,              // a rail (rail.h): nothing to anyone else, coll_type() calls it empty
	C_HIDDEN,            // a ? block nobody sees or touches until a head hits it from below
};

// what the ground is made of
enum { GROUND_ICE = 1, GROUND_SNOW, GROUND_QUICKSAND, GROUND_BELT_RIGHT, GROUND_BELT_LEFT };

#define TILE_PX 24

typedef struct {
	u16 *cells;          // per map cell: bits 0-3 type, 4-7 ground, 8-15 height id or detail
	const u8 *heights;   // 24 bytes per height id
	int w, h;            // map size in tiles
	const struct Mover *mv;   // platforms and blocks that move; may be NULL
	int nmv;
	float vine_x, vine_top, vine_bottom;   // a vine to climb, bottom 0: none
	const struct NetBox *nets;   // wire nets that move
	int nnets;
} CollMap;

typedef struct NetBox { float x, y, hw, hh, dx, dy; } NetBox;   // middle, half sizes, how far it went

// Something that moves and can be stood on. Box: the top from x0 to x1 (all of
// it down to `bottom` when solid). Round: a hill of radius r turning by omega.
typedef struct Mover {
	bool round, solid;
	float x0, x1, top, bottom;
	float cx, cy, r, omega;
	int slots;           // round: slots cut into the rim, evenly spaced, the first turned by ang from the top
	float bevel;         // box: how far in from each end its top starts to slope down, 45 degrees
	float dx, dy;        // how far it went this frame
	// Tilted box (tilt): centre (cx, cy), half sizes, turned by ang (radians,
	// clockwise), of which dang this frame. x0..bottom are its bounds. Solid.
	bool tilt;
	float hw, hh, ang, dang;
	int id;              // whose it is: 1 + the index in Gimmicks, 0 nobody asks
} Mover;

// What he is, numbered as in the game's program. Everything but small and mini is big.
enum { FORM_SMALL, FORM_BIG, FORM_FIRE, FORM_MINI, FORM_PROPELLER, FORM_PENGUIN, FORM_ICE, FORM_COUNT };

enum { GOAL_NONE, GOAL_POSE, GOAL_HOP, GOAL_LANDED, GOAL_FRONT, GOAL_CAP, GOAL_WALK };

typedef struct {
	float x, y;          // feet centre, world pixels
	float vx, vy;
	bool on_ground;
	bool facing_left;
	bool jump_held;      // rising from a jump with the button still held
	bool jump_btn;       // the button is down
	bool jumped;         // in the air because of a jump
	u8 thrown;           // by a spring: SPRUNG_* until he lands
	bool skid;           // turning round at speed
	int chain, chain_timer;   // jumps in a row, frames left to go on
	int bumped_mover;    // Mover.id of what his head hit this frame, 0 none
	int pounded_mover;   // and of what a ground pound came down on
	bool on_bolt;        // stands on a bolt (gimmick.c), which he can turn
	int bolt_t;          // turning on it, frames left
	int coins;
	int anim;            // frame counter for the walk animation
	int bumped_tx, bumped_ty, bump_timer;  // last block hit from below
	bool dead;
	bool big;            // after a mushroom: taller, survives one hit
	bool fire;           // after a fire flower (implies big): throws fireballs
	u8 form;             // FORM_*, which big and fire follow (player_set_form)
	int prop;            // PROP_*: the propeller suit's flight
	int prop_t;          // frames it still lifts him, and coming down since he last spun
	bool prop_air;       // it started in the air
	bool prop_used;      // once until he has stood on something
	bool belly;          // the penguin slides
	int belly_t;         // frames before that slows down
	float glide_y;       // set by the caller: water he can slide or run across, 0 none
	bool on_water;       // he does
	float height;        // current hitbox height
	int invuln;          // frames of flashing invulnerability after a hit
	bool in_water;       // set by the caller each frame: swim physics
	bool at_surface;     // set by the caller: head out of the water (A jumps out)
	int wall_dir;        // sliding down a wall: -1 left, 1 right, 0 not
	int wall_away, wall_wait;   // frames pushed away from it, until the next hold
	bool wall_lock;      // no steering yet after a wall jump
	int climb;           // CLIMB_*: holding on to a net or a vine
	int pound;           // POUND_*: the ground pound
	int pound_t;         // frames in this part of it
	int down_t;          // in the air: frames since Down was pressed, 0 not since take-off
	bool crouch;
	int slide;           // SLIDE_*: down a slope on his behind; knocks enemies out
	int slide_t;         // frames in this part of it, and until he slows down on the flat
	bool spin;           // in the air because of a spin jump
	int twirl;           // the small spin in mid-air: frames left
	int twirl_wait;      // until the next
	bool dash;           // the run button is down: also takes hold of things and keeps it
	bool carry;          // has something in his hands (its owner sets and clears this)
	int throw_t;         // throwing it: frames so far, 0 not
	int pole;            // sliding down the goal pole: frames so far
	int goal;            // what he does after it (GOAL_*), and for how many frames
	int goal_t;
	bool looks;          // looks up at something in the distance (rooftop.h)
	int star;            // frames of star invincibility left
	int punch;           // hitting the net he hangs on: frames so far, 0 not
	bool ride;           // on Yoshi (yoshi.c)
	int mount_t;         // getting on: frames left
	bool flutter;        // Yoshi treads the air
	bool fluttered;      // once a jump
	bool wet;            // and wades
	int eat;             // EAT_*: Yoshi's tongue, at that frame of its animation
	float eat_f;
	int stun;            // frames he can't do anything: shaken, or in ice
	bool iced;           // the latter
	float swing;         // degrees he is turned with a panel of the net (house.h)
} Player;

enum { EAT_NONE = 0, EAT_OUT, EAT_MISS, EAT_KEEP, EAT_GULP, EAT_SPIT };
enum { POUND_NONE = 0, POUND_UP, POUND_HANG, POUND_FALL, POUND_DOWN, POUND_RISE };
enum { PROP_NONE = 0, PROP_UP, PROP_DOWN, PROP_DRILL };
enum { SLIDE_NONE = 0, SLIDE_GO, SLIDE_STAND, SLIDE_STOOP };
#define PUNCH_T   30         // the pose's length
#define PUNCH_HIT 8          // the fist is out
enum { CLIMB_NONE = 0, CLIMB_NET, CLIMB_VINE };

void player_init(Player *p, float x, float y);
// Off the top of an enemy, higher while jump is held.
enum { SPRUNG_NONE, SPRUNG_JUMP, SPRUNG_FREE };   // rises as if the button were held, or not
void player_spring(Player *p, float speed, int how);   // units a frame
void player_bounce(Player *p);
void player_set_big(Player *p, bool big);     // big keeps what he already wears
void player_set_form(Player *p, int form);
void player_ride(Player *p, bool on);          // on to Yoshi or off him
static inline bool player_mini(const Player *p) { return p->form == FORM_MINI; }
// Who throws ice.
static inline bool player_icy(const Player *p) { return p->form == FORM_ICE || p->form == FORM_PENGUIN; }
// Runs one 60 Hz step. Returns a bitmask of PLAYER_EV_* events.
int player_ground(const Player *p, const CollMap *m);   // GROUND_*, 0 ordinary
u32 player_update(Player *p, CollMap *m, u32 held, u32 down);

// Where the thing in his hands is: between them, in the game's carrying pose.
void player_hands(const Player *p, float *x, float *y);
#define THROW_LEAVES 5       // the frame of the throw it leaves his hands on
#define THROW_FRAMES 20      // and he can do something else

// A leap into the course from below the screen, through whatever is in the way; false
// once he is on his way down.
bool player_leap_in(Player *p);

#define PLAYER_EV_COIN   1   // collected a coin tile (cell already cleared)
#define PLAYER_EV_BUMP   2   // hit a ? block or brick from below (see bumped_tx/ty)
#define PLAYER_EV_FELL   4   // fell out of the level
#define PLAYER_EV_SPIKED 1024 // touched a spike
#define PLAYER_EV_POUND  2048 // starts a ground pound
#define PLAYER_EV_LAND   4096 // and lands it
#define PLAYER_EV_SPIN   8192 // a spin jump
#define PLAYER_EV_TWIRL 16384 // a spin in mid-air
#define PLAYER_EV_PROP  32768 // the propeller lifts him off
#define PLAYER_EV_RESPIN 65536 // and is spun again on the way down
#define PLAYER_EV_BELLY 131072 // the penguin drops on his belly
#define PLAYER_EV_JUMP  512  // left the ground with a jump (sound)
// 8 and 16 are used by enemies.h

// Hitbox (pixels): half width and height above the feet point.
#define PLAYER_HALF_W 8.0f
#define PLAYER_HEIGHT 24.0f       // small: 16 of the game's units
#define PLAYER_HEIGHT_BIG 40.5f   // 27
#define PLAYER_CROUCH_RIDE 24.0f  // 16
#define PLAYER_HEIGHT_MINI 18.0f  // 12
#define PLAYER_CROUCH_MINI 13.5f  // 9
#define PLAYER_CROUCH 19.5f       // 13, and 21 when big
#define PLAYER_CROUCH_BIG 31.5f

int  coll_type(const CollMap *m, int tx, int ty);
// A tilted box as a mover, with its bounds worked out.
Mover mover_tilted(float cx, float cy, float hw, float hh, float ang, float dx, float dy, float dang);
// Highest floor surface under column px between from_y and to_y, or -1.
float coll_ground(const CollMap *m, float px, float from_y, float to_y);
// True if a box (feet at x,y) overlaps a wall, ignoring the bottom step.
bool coll_box_wall(const CollMap *m, float x, float y, float half_w, float height);
// One step of vx for a walker; returns the speed to go on with: turned round at a wall ahead.
float coll_walk(const CollMap *m, float *x, float y, float vx, float half_w, float height);
// What stood at (x, y) before this frame's moves goes along with its platform.
// Call it before the thing moves by itself. False if it stands on none.
bool coll_carry(const CollMap *m, float *x, float *y, float half_w, float height);
// Pushes a box out of solid blocks that moved into it; true if it is squeezed.
bool coll_push(const CollMap *m, float *x, float *y, float half_w, float height);
// Find a sensible spawn point: first column with ground, standing on it.
void coll_find_spawn(const CollMap *m, float *x, float *y);
