// See config.h.
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "config.h"

#define CONFIG_DIR "sdmc:/3ds/nsmbw-3ds"
#define CONFIG_FILE CONFIG_DIR "/settings.txt"

Config g_config;

void config_load(void)
{
	g_config = (Config){ .music = 10, .sound = 10 };
	FILE *f = fopen(CONFIG_FILE, "r");
	if (!f)
		return;
	char name[32];
	int v;
	while (fscanf(f, "%31s %d", name, &v) == 2) {
		if (!strcmp(name, "all_courses")) g_config.all_open = v != 0;
		else if (!strcmp(name, "music") && v >= 0 && v <= 10) g_config.music = v;
		else if (!strcmp(name, "sound") && v >= 0 && v <= 10) g_config.sound = v;
		else if (!strcmp(name, "seen_credit")) g_config.seen_credit = v != 0;
	}
	fclose(f);
}

void config_store(void)
{
	mkdir("sdmc:/3ds", 0777);
	mkdir(CONFIG_DIR, 0777);
	FILE *f = fopen(CONFIG_FILE, "w");
	if (!f)
		return;
	fprintf(f, "all_courses %d\nmusic %d\nsound %d\nseen_credit %d\n", g_config.all_open, g_config.music, g_config.sound,
	        g_config.seen_credit);
	fclose(f);
}
