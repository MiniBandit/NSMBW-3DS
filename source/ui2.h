// NSMBW-3DS - the bottom-screen half of the two-screen UI: touch buttons, the
// in-course panel (lives, coins, star coins, score, time, minimap) and the
// buttons that act as START / L / SELECT. Hit testing is in uicore.c.
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include <citro2d.h>
#include "uicore.h"
#include "player.h"

// A button in the game's window style. `hot`: highlighted (the selection).
void ui2_button(C2D_TextBuf tb, const UiBtn *b, bool hot);

typedef struct {
	const char *course_label;
	int lives, coins, score, stars, time_left;
	bool big, fire;
	float px, py;            // player, world pixels
	float cam_x, view_w;     // visible span, world pixels
	float goal_x;            // < 0 if none
	float level_w, level_h;  // world pixels
	const char *note;        // short status line, may be NULL
} Ui2Play;

// Build the minimap of a freshly loaded area.
void ui2_set_level(const CollMap *m);
// Draw the whole bottom screen during play (clears nothing: caller did).
void ui2_draw_play(C2D_TextBuf tb, const Ui2Play *d, bool three_d);
// A tap at (px, py) during play: KEY_START (pause), KEY_L (3D) or KEY_SELECT
// (restart), or 0.
u32 ui2_play_tap(int px, int py);
