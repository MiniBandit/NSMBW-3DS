// The short-lived things of a course: blocks that jump when hit, the coin out of one,
// the pieces of a brick, fireworks, sparkles and smoke. Movement as in the Wii program.
#pragma once
#include "level.h"

// as COURSE in tools/mkfx.py
typedef enum {
	FX_COIN, FX_FIREWORK_Y, FX_FIREWORK_B, FX_FIREWORK_G, FX_FIREWORK_P, FX_FIREWORK_K, FX_FIREWORK_1UP,
	FX_FIREWORK_STAR, FX_POLE_SMALL, FX_POLE, FX_MIDWAY, FX_LAND_SMALL, FX_LAND, FX_BRAKE,
	FX_KICK_RIGHT, FX_KICK_LEFT, FX_KICKED, FX_HIT, FX_BURST_SMALL, FX_BURST, FX_FIREBALL_HIT, FX_POUND,
	FX_ITEM, FX_BLUE_COIN, FX_RED_COIN, FX_SPLASH, FX_ENEMY_LAND, FX_1UP,
	FX_PANEL_OPEN, FX_PAIR, FX_PANEL_BAD = FX_PAIR + 7, FX_PANEL_LOST, FX_PANELS_ALL, FX_BALLOON, FX_CHEST,
	FX_FIREBALL, FX_FIREBALL_TAIL, FX_FIREBAR, FX_FOE_FIRE, FX_FOE_FIRE_TAIL,
	FX_MAGIC_IGGY, FX_MAGIC_LARRY, FX_MAGIC_LUDWIG, FX_MAGIC_MORTON, FX_MAGIC_ROY, FX_MAGIC_KAMEK, FX_FLAME, FX_FLAME_JR,
	// (since 0.4: older data has none of these)
	FX_ICEBALL, FX_ICEBALL_TAIL, FX_ICE_HIT, FX_ICE_MISS, FX_ICE_BREAK, FX_ICE_THAW, FX_PROP,
	FX_EGG,
	FX_COUNT
} BitFx;

void bits_open(void);            // the effects' pictures: at the start of a course
void bits_close(void);
void bits_clear(void);           // a new area
void bits_step(void);            // one step of the game

void bits_fx(BitFx fx, float x, float y);              // course pixels
void bits_bump(int tx, int ty, bool down);             // a block was hit from below (or above)
void bits_coin(int tx, int ty);                        // the coin out of it
void bits_break(int tx, int ty);                       // a brick goes to pieces
// Is the block at that tile jumping? Then how far it is up and how much bigger.
bool bits_bumped(int tx, int ty, float *up, float *size);
bool bits_bump_at(int i, int *tx, int *ty);            // the i-th, false: there is none

// Draws a ball of fire or magic (course pixels) with what it leaves behind, together with the effects.
// False: this game's data has no picture for it.
typedef enum {
	FIRE_MARIO, FIRE_BAR, FIRE_FOE,
	FIRE_IGGY, FIRE_LARRY, FIRE_LUDWIG, FIRE_MORTON, FIRE_ROY, FIRE_KAMEK, FIRE_BOWSER, FIRE_JR,    // their shots
	FIRE_ICE
} FireKind;
bool bits_fire(FireKind kind, float x, float y);
bool bits_fire_sized(FireKind kind, float x, float y, float size);

void bits_draw_things(const Level *lv, float cam_x, float cam_y);                // coins and pieces
void bits_draw_fx(float cam_x, float cam_y, float view_w, float view_h);         // over everything
