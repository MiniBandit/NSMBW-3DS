// NSMBW-3DS - the lower screen: lives, coins, star coins, the item in reserve and a
// small map of the course with Mario's head on it. On the world map: the item stock.
// Drawn with the game's own icons and fonts from the disc files on the SD card.
#pragma once
#include <stdbool.h>
#include <citro2d.h>
#include "level.h"

typedef enum { LOWER_BLACK, LOWER_COURSE, LOWER_MAP } LowerKind;

typedef struct {
	LowerKind kind;
	int world;
	const char *course;      // "01-01"
	int lives, coins, stars; // stars: a bit each in a course, how many on the map
	int reserve;             // ITEM_* + 1, 0 none
	const Level *lv;
	const LvZone *zone;      // the part of the course he is in
	float x, y;              // his feet, course pixels
	float flag_x, flag_y;    // the goal's foot, x < 0 none here
	float mid_x, mid_y;      // and the midway flag's
	bool flag_got, mid_got;  // his already
	const int *items;        // the stock, as OWN_* in house.h
} LowerView;

// Draws only if something on it changed; the screen keeps its picture until then.
void lower_draw(C3D_RenderTarget *bot, const LowerView *v);
void lower_new_area(void);       // the small map is made again
bool lower_hit_reserve(int px, int py);
bool lower_hit_stock(int px, int py);
void lower_exit(void);
