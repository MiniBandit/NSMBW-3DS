// NSMBW-3DS - save files: three slots on the SD card, one byte of progress
// per course (bit 0 cleared, bits 1-3 star coins).
#pragma once
#include <stdbool.h>
#include <3ds.h>

#define SAVE_FILES 3
#define SAVE_MAX_COURSES 300

// The course list, as shown by the course select (names like "01-01").
void save_set_courses(const char (*names)[8], int n);
// Load a slot into the working progress array (an empty slot gives zeros).
void save_load(int file);
// Write the working progress back to the current slot.
void save_store(void);
int save_current(void);
u8 *save_progress(void);
// A slot's summary without loading it.
bool save_exists(int file);
// `world` is the world number of the last cleared course (1 for a new file).
void save_summary(int file, int *cleared, int *star_coins, int *world);
void save_erase(int file);
void save_copy(int from, int to);
// What goes with the current file besides the courses.
// power: 0 small, 1 big, 2 with fire; items: as OWN_* in house.h;
// reserve: the item on the lower screen, ITEM_* + 1, 0 none;
// star: used on the map, for the next course (not kept in the file).
typedef struct { int lives, coins, score, continues, power, items[7], reserve; bool star; } SaveStats;
SaveStats *save_stats(void);
int save_lives(int file);
