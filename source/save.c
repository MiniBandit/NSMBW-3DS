#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include "save.h"
#include "vault.h"

#define SAVE_DIR "sdmc:/3ds/nsmbw-3ds"

static const char (*g_names)[8];
static int g_n;
static u8 g_progress[SAVE_MAX_COURSES];
static int g_file;
static SaveStats g_stats;

void save_set_courses(const char (*names)[8], int n)
{
	g_names = names;
	g_n = n;
}

static void path_of(int file, char *out, size_t n)
{
	snprintf(out, n, SAVE_DIR "/save%d.dat", file + 1);
}

// A save is written here first and then takes the old one's place, so that one of the
// two is always whole, whenever the power goes.
static void new_path_of(int file, char *out, size_t n)
{
	snprintf(out, n, SAVE_DIR "/save%d.new", file + 1);
}

static int index_of(const char *name)
{
	for (int i = 0; i < g_n; i++)
		if (strncmp(g_names[i], name, 5) == 0)
			return i;
	return -1;
}

// Reads one slot into prog (indexed like the course list).
// The stats are stored as "courses" whose names start with '@', a byte each, which
// earlier builds skip.
static const char *const STAT[7] = { "@life", "@coin", "@cont", "@scor", "@powr", "@item", "@resv" };

static bool read_slot(int file, u8 *prog, SaveStats *st)
{
	*st = (SaveStats){ .lives = 5 };
	char path[96];
	path_of(file, path, sizeof path);
	FILE *f = fopen(path, "rb");
	if (!f) {              // the power went between the two steps
		new_path_of(file, path, sizeof path);
		f = fopen(path, "rb");
	}
	if (!f && file == 0)   // the single save of earlier builds is slot 1
		f = fopen(SAVE_DIR "/save.dat", "rb");
	if (!f)
		return false;
	char name[8];
	u8 v;
	int item = 0;                  // they follow one another
	while (fread(name, 1, 6, f) == 6 && fread(&v, 1, 1, f) == 1) {
		name[5] = 0;
		if (name[0] == '@') {
			if (!strcmp(name, STAT[0])) st->lives = v;
			else if (!strcmp(name, STAT[1])) st->coins = v;
			else if (!strcmp(name, STAT[2])) st->continues = v;
			else if (!strcmp(name, STAT[3])) st->score = st->score << 8 | v;
			else if (!strcmp(name, STAT[4])) st->power = v > 6 ? 0 : v;      // FORM_*
			else if (!strcmp(name, STAT[5]) && item < 7) st->items[item++] = v;
			else if (!strcmp(name, STAT[6])) st->reserve = v > 8 ? 0 : v;    // a form's item
			continue;
		}
		int i = index_of(name);
		if (i >= 0)
			prog[i] = v;
	}
	fclose(f);
	return true;
}

void save_load(int file)
{
	g_file = file < 0 ? 0 : file >= SAVE_FILES ? SAVE_FILES - 1 : file;
	memset(g_progress, 0, sizeof g_progress);
	read_slot(g_file, g_progress, &g_stats);
}

void save_store(void)
{
	if (vault_state() == VAULT_LOCKED)      // the wrong console: the saves stay as they are
		return;
	mkdir("sdmc:/3ds", 0777);
	mkdir(SAVE_DIR, 0777);
	char path[96], fresh[96];
	path_of(g_file, path, sizeof path);
	new_path_of(g_file, fresh, sizeof fresh);
	struct stat old;
	if (stat(path, &old) != 0)
		rename(fresh, path);                // it is the only one there is
	FILE *f = fopen(fresh, "wb");
	if (!f)
		return;
	for (int i = 0; i < g_n; i++) {
		if (!g_progress[i])
			continue;
		char name[6] = { 0 };
		memcpy(name, g_names[i], 5);
		fwrite(name, 1, 6, f);
		fwrite(&g_progress[i], 1, 1, f);
	}
	const int sc = g_stats.score;
	const struct { int k; u8 v; } st[] = { { 0, (u8)g_stats.lives }, { 1, (u8)g_stats.coins }, { 2, (u8)g_stats.continues },
	                                       { 3, (u8)(sc >> 24) }, { 3, (u8)(sc >> 16) }, { 3, (u8)(sc >> 8) }, { 3, (u8)sc }, { 4, (u8)g_stats.power },
	                                       { 5, (u8)g_stats.items[0] }, { 5, (u8)g_stats.items[1] }, { 5, (u8)g_stats.items[2] }, { 5, (u8)g_stats.items[3] },
	                                       { 5, (u8)g_stats.items[4] }, { 5, (u8)g_stats.items[5] }, { 5, (u8)g_stats.items[6] },
	                                       { 6, (u8)g_stats.reserve } };
	for (unsigned i = 0; i < sizeof st / sizeof *st; i++) {
		fwrite(STAT[st[i].k], 1, 6, f);
		fwrite(&st[i].v, 1, 1, f);
	}
	bool ok = !ferror(f);
	ok = fclose(f) == 0 && ok;
	if (!ok) {                                  // the card is full: keep the old one
		remove(fresh);
		return;
	}
	remove(path);
	rename(fresh, path);
}

SaveStats *save_stats(void) { return &g_stats; }

int save_lives(int file)
{
	static u8 tmp[SAVE_MAX_COURSES];
	SaveStats st;
	return read_slot(file, tmp, &st) ? st.lives : 5;
}

void save_copy(int from, int to)
{
	int cur = g_file;
	save_load(from);
	g_file = to;
	save_store();
	save_load(cur);
}

int save_current(void) { return g_file; }
u8 *save_progress(void) { return g_progress; }

bool save_exists(int file)
{
	char path[96];
	path_of(file, path, sizeof path);
	struct stat st;
	if (stat(path, &st) == 0)
		return st.st_size > 0;
	new_path_of(file, path, sizeof path);
	if (stat(path, &st) == 0)
		return st.st_size > 0;
	return file == 0 && stat(SAVE_DIR "/save.dat", &st) == 0 && st.st_size > 0;
}

void save_summary(int file, int *cleared, int *star_coins, int *world)
{
	static u8 tmp[SAVE_MAX_COURSES];
	memset(tmp, 0, sizeof tmp);
	SaveStats st;
	read_slot(file, tmp, &st);
	*cleared = *star_coins = 0;
	*world = 1;
	for (int i = 0; i < g_n; i++) {
		if (tmp[i] & 1) {
			int w = atoi(g_names[i]);
			if (w > *world)
				*world = w;
		}
		*cleared += tmp[i] & 1;
		*star_coins += ((tmp[i] >> 1) & 1) + ((tmp[i] >> 2) & 1) + ((tmp[i] >> 3) & 1);
	}
}

void save_erase(int file)
{
	char path[96];
	new_path_of(file, path, sizeof path);
	remove(path);
	path_of(file, path, sizeof path);
	remove(path);
	if (file == 0)
		remove(SAVE_DIR "/save.dat");
	if (file == g_file) {
		memset(g_progress, 0, sizeof g_progress);
		g_stats = (SaveStats){ .lives = 5 };
	}
}
