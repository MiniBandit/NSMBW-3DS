// NSMBW-3DS - the port's own settings, kept next to the save files.
#pragma once
#include <stdbool.h>

typedef struct {
	bool all_open;    // every world and course can be entered; off: as the story goes
	int music, sound; // how loud, 0 to 10
	bool seen_credit; // the first start's screen has been shown
} Config;

extern Config g_config;
void config_load(void);
void config_store(void);
