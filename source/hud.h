// NSMBW-3DS - in-course HUD on the top screen: lives, coins, star coins,
// score and time. Uses the game's own HUD layout when one is found on the
// SD card and its text panes can be told apart by name; otherwise a native
// strip in the same style.
#pragma once
#include <stdbool.h>

typedef struct {
	int lives, coins, score, stars, time_left;
} HudData;

void hud_init(void);
void hud_exit(void);
// Draws on the active top scene.
void hud_draw(const HudData *d);
// "layout" or "native", for the debug screens.
const char *hud_mode(void);
