// NSMBW-3DS - menu screens: title, file select, course select, pause,
// course clear, game over, time up, and the debug course list (SELECT+START
// on the title). Drawn in the game's style with citro2d; the title uses the
// game's own layout, and any other screen can show a layout skin from the
// disc dump (see menus.c, the layout inspector in the debug menu).
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include <citro2d.h>

typedef enum {
	MN_TITLE, MN_FILE, MN_COURSE, MN_DEBUG, MN_INSPECT,
	MN_PAUSE, MN_CLEAR, MN_GAMEOVER, MN_TIMEUP,
	MN_CREDIT,      // the first start: who made this and where it lives
	MN_SETTINGS,    // the port's own settings (START on the file screen)
	MN_NONE,        // no screen open: the course is running
} MenuId;

typedef enum {
	MA_NONE,
	MA_PLAY,        // start course `arg` (index into the course list)
	MA_QUIT,        // leave the program
	MA_RESUME,      // pause: back to the course
	MA_RESTART,     // pause: restart the course
	MA_EXIT,        // pause / game over: back to the course select
	MA_CONTINUE,    // clear: on to the course select
	MA_LINK,        // map: he walked over to its other half
	MA_WORLD,       // map: go to the world of course `arg`
	MA_TITLE,       // map: to the title
	MA_FILE,        // file select: file `arg` was opened
	MA_RETRY,       // game over: continue with fresh lives; time up: carry on
} MenuAction;

typedef struct { MenuAction act; int arg; } MenuResult;

typedef struct {
	const char (*courses)[8];   // "01-01"...
	int ncourses;
	const u8 *progress;         // per course: bit 0 cleared, bits 1-3 star coins
	const char *course;         // current course name (in game)
	int lives, coins, score, stars, time_left;
	int time_bonus;             // points added by the time bonus (clear)
	bool scene;          // the title's course is drawn already
	const char *flag_course;    // course whose midway flag is kept, or NULL
	bool continued;             // coming from a game over: show the continue window
	int continues;
} MenuData;

void menus_init(void);
void menus_exit(void);
// Go to a screen. Entering the title resets the animation clocks.
void menu_open(MenuId id, const MenuData *d);
MenuId menu_current(void);
// Close the open screen (back to the running course).
void menu_close(void);
// One frame of input for the open screen.
MenuResult menu_update(u32 down, u32 held, const MenuData *d);
// Draw the open screen to the two targets (does the C2D_SceneBegin itself).
void menu_draw(C3D_RenderTarget *top, C3D_RenderTarget *bot, const MenuData *d);
// "World 1-2" / "World 3 Tower" ...
void course_label(const char *c, char *out, size_t n);
// True for screens drawn over the frozen course (pause, clear, game over, time up):
// main draws the course first, then calls menu_draw.
bool menu_is_overlay(void);
// Points of the time bonus counted so far (clear).
int menu_bonus_shown(void);
// Open the map of the world that holds course `course` (it takes a moment).
void menu_open_world(const MenuData *d, int course);
// The selected course (course select / debug list), for main to start.
int menu_selected_course(void);
// Where the map opens next.
void menu_select_course(int course);
