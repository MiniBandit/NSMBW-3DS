// A player's progress has to survive every update: a file as 0.3.5 wrote it is read,
// written again and read once more; and a save cut short by a power loss costs nothing.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "../source/save.h"
#include "../source/vault.h"

VaultState vault_state(void) { return VAULT_NONE; }

#define DIR "sdmc:/3ds/nsmbw-3ds/"

static void rec(FILE *f, const char *name, int v)
{
	char n[6] = { 0 };
	memcpy(n, name, 5);
	fwrite(n, 1, 6, f);
	fputc(v, f);
}

static void old_save(const char *path)
{
	FILE *f = fopen(path, "wb");
	assert(f);
	rec(f, "01-01", 15);
	rec(f, "03-05", 5);
	rec(f, "08-24", 1);
	rec(f, "@life", 42); rec(f, "@coin", 77); rec(f, "@cont", 3);
	rec(f, "@scor", 0); rec(f, "@scor", 1); rec(f, "@scor", 2); rec(f, "@scor", 3);
	rec(f, "@powr", 2);
	for (int i = 0; i < 7; i++)
		rec(f, "@item", i + 1);
	fclose(f);
}

static void check(void)
{
	save_load(0);
	const u8 *p = save_progress();
	const SaveStats *s = save_stats();
	assert(p[0] == 15 && p[1] == 0 && p[2] == 5 && p[3] == 1);
	assert(s->lives == 42 && s->coins == 77 && s->continues == 3 && s->power == 2);
	assert(s->score == 0x010203);
	for (int i = 0; i < 7; i++)
		assert(s->items[i] == i + 1);
}

int main(void)
{
	static const char names[][8] = { "01-01", "01-02", "03-05", "08-24" };
	mkdir("sdmc:", 0777), mkdir("sdmc:/3ds", 0777), mkdir("sdmc:/3ds/nsmbw-3ds", 0777);
	save_set_courses(names, 4);
	remove(DIR "save1.new");
	old_save(DIR "save1.dat");
	check();
	save_store();
	assert(access(DIR "save1.new", F_OK) != 0);
	memset(save_progress(), 0, 4);
	check();
	// the power went after the old one was taken away
	rename(DIR "save1.dat", DIR "save1.new");
	assert(save_exists(0));
	check();
	save_store();
	check();
	// or while the new one was being written
	FILE *f = fopen(DIR "save1.new", "wb");
	fwrite("01-0", 1, 4, f);
	fclose(f);
	check();
	save_store();
	check();
	save_erase(0);
	assert(!save_exists(0));
	puts("save ok");
	return 0;
}
