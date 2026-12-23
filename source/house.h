// NSMBW-3DS - the games in the Toad houses: the panels on the wire fence (red houses),
// the cannons and balloons (green ones) and the chest with a Star. Rules, times and
// speeds as in the Wii program. No drawing here (housedraw.c), host-tested.
#pragma once
#include "level.h"
#include "player.h"
#include "rail.h"

typedef enum { HOUSE_NONE, HOUSE_CHEST, HOUSE_PANELS, HOUSE_CANNONS } HouseKind;

// the items one can own, in the order of the game's Items screen
enum { OWN_MUSHROOM, OWN_FIRE, OWN_PROPELLER, OWN_ICE, OWN_PENGUIN, OWN_MINI, OWN_STAR, OWN_COUNT };

// what is on a panel; 0-6 are items (house_own() says which)
#define PANEL_BOWSER 7
#define PANEL_JR     8

enum { HS_START, HS_RULES, HS_PLAY, HS_STOP, HS_REVEAL, HS_RESULT, HS_LEAVE };

#define HOUSE_PANELS_MAX   18
#define HOUSE_CANNONS_MAX   4
#define HOUSE_BALLOONS_MAX 12
#define HOUSE_TITLE_T  90        // the game's name goes past first
#define CANNON_JOINT   16.67f    // what a cannon turns about, units above its foot
#define PANEL_TURN 43            // frames for once round
#define PANEL_HW   (20 * 1.5f)
#define PANEL_HH   (24 * 1.5f)

typedef struct {
	float x, y;                  // its middle, course pixels
	int item;
	int turn;                    // turning: frames so far, 0 not
	bool open, matched;
} HousePanel;

typedef struct {
	float x, y;                  // its foot
	float angle;                 // radians to the right
	int shot;                    // frames since it fired, 0 never
} HouseCannon;

typedef struct { RailRider r; bool rides, popped; int ups; } HouseBalloon;

enum { HE_PANEL_HIT, HE_FENCE_HIT, HE_PANEL_OPEN, HE_PAIR, HE_NO_PAIR, HE_BOWSER, HE_JR, HE_PAIR_BOWSER, HE_PAIR_JR,
       HE_REVEAL, HE_REVEALED, HE_PERFECT, HE_WINDOW, HE_CLICK, HE_CLOSE, HE_BEGIN, HE_WIN, HE_LOSE,
       HE_IN_CANNON, HE_SHOT, HE_POP, HE_CHEST_OPEN, HE_CHEST_ITEM };
typedef struct { int what; float x, y; int arg; } HouseEvent;

typedef struct {
	HouseKind kind;
	int state, t;                // t: frames in this state
	int age, played;             // frames in here, and since the game proper began
	HousePanel panel[HOUSE_PANELS_MAX];
	int npanel, swung;           // swung: 1 + the panel he goes round with
	float swing_dx;
	HouseCannon cannon[HOUSE_CANNONS_MAX];
	int ncannon, in;             // in: 1 + the cannon he is in
	float angle, aim;            // of that, radians to the right
	bool flying, flown;
	HouseBalloon balloon[HOUSE_BALLOONS_MAX];
	int nballoon;
	float cx, cy;                // the chest's foot
	int chest_t;                 // frames since it opens, 0 shut
	int got[OWN_COUNT], ups;     // won
	HouseEvent ev[16];
	int nev;
} House;

int house_own(int panel_item);   // the item of a panel as OWN_*, -1 for Bowser and Jr

// Which game an area has, from its sprites. layout: 0-5, how the panels are laid out.
void house_open(House *h, const Level *lv, int layout);
// Its solid parts are added to the n movers there are.
int house_movers(const House *h, Mover *mv, int n, int max);
// One step, after the player's own (`punched`: his fist is out). True: the player
// belongs to the game now and must not move by himself.
bool house_step(House *h, const Level *lv, const CollMap *m, Player *p, u32 held, u32 down, float tilt);
bool house_holds(const House *h);     // the buttons do not steer him now
bool house_carries(const House *h);   // and he is moved by the game alone
