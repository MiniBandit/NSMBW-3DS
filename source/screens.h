// NSMBW-3DS - the game's own screens that sit around the courses, each drawn from
// its layout on the disc (Layout/<name>/<name>.arc): the wipes between scenes, the
// card before a course, the world map's boxes and menu, the yes/no window, the
// Star Coin list, the continue window and the points that pop up in a course.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include "layout.h"

#define SCREEN_SCALE (240.0f / 456.0f)     // layout units to pixels
#define SCREEN_SPREAD 76.0f                // the layouts are 4:3: how far each side moves out

void screens_init(void);
void screens_exit(void);
// A layout by name, loaded on first use and kept. NULL if the disc file is missing.
Layout *screen_layout(const char *name);
void screen_draw(Layout *l);

// Animations to play together, each on one group of panes (NULL: all of them).
typedef struct { int n, a[12], g[12]; float f[12]; } Pose;
void pose_once(Pose *p, Layout *l, const char *anim, const char *group, int t);   // holds its last frame
void pose_loop(Pose *p, Layout *l, const char *anim, const char *group, int t);
void pose_apply(const Pose *p, Layout *l);
int  pose_len(Layout *l, const char *anim);

// --- wipes: cover the screen, then uncover it
typedef enum { WIPE_CIRCLE, WIPE_MARIO, WIPE_BOWSER, WIPE_DOWN, WIPE_UP } Wipe;
int  wipe_len(Wipe w, bool cover);
void wipe_draw(Wipe w, bool cover, int t);

// World number, and the course's number or its picture in the game's icon font.
void course_parts(const char *course, int *world, char num[4], bool *picture);

void pregame_draw(const char *course, int lives, int t);
#define PREGAME_FRAMES 130

// --- the map
typedef struct {
	int lives, world;
	const char *course;      // the stop's course, NULL if it has none
	int stars;               // its star coins, a bit each
	bool flag;               // its midway flag is kept
	int t;                   // frames since the map opened
	bool menu;               // the map menu is up: its own Back replaces the hint
} MapUi;
void mapui_draw(const MapUi *m);
void mapmenu_draw(int sel, int t, int sel_t, bool can_save);
// The same window with other words on its four buttons.
void settings_draw(const char *const rows[4], int sel, int t, int sel_t);
void ask_text_draw(const char *text, bool yes_no, int sel, int t, int sel_t);
void ask_draw(int msg, bool yes_no, int sel, int t, int sel_t);
void continue_draw(int used, int lives_after, int t);
#define CONTINUE_FRAMES 170
// The items won in the Toad houses (as OWN_* in house.h); hit: the frame one was used, 0 not
void stock_draw(const int *items, int sel, int t, int sel_t, int hit, bool works);
void coins_draw(int world, const char (*courses)[8], int n, const u8 *progress, int t);

// --- points
void points_clear(void);
void points_add(float x, float y, int points);    // 0: "1UP"
void points_step(void);
void points_move(float dx, float dy);    // all that are up
void points_draw(float cam_x, float cam_y);
