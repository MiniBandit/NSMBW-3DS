// NSMBW-3DS - the lower screen: the world's scenery, and on it the course's name, the item in
// reserve, the lives, star coins and coins. On the world map the item stock is in the middle.
// Pictures and fonts are the game's own, from the disc files on the SD card.
#pragma once
#include <stdbool.h>
#include <citro2d.h>

typedef enum { LOWER_BLACK, LOWER_COURSE, LOWER_MAP } LowerKind;

typedef struct {
	LowerKind kind;
	int world;
	const char *course;      // "01-01"
	bool house;              // a Toad house: no star coins there
	int lives, coins, stars; // stars: a bit each in a course, how many on the map
	int reserve;             // ITEM_* + 1, 0 none
	const int *items;        // the stock, as OWN_* in house.h; on the map
} LowerView;

// Draws only if something on it changed; the screen keeps its picture until then.
void lower_draw(C3D_RenderTarget *bot, const LowerView *v);
bool lower_hit_reserve(int px, int py);
bool lower_hit_stock(int px, int py);
