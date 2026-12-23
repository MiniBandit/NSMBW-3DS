// The first start's copy to the SD card, on ordinary folders.
#include "../source/unpack.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static unsigned long long last, stop_at;
static bool prog(unsigned long long done, unsigned long long all, void *arg)
{
	(void)arg;
	assert(done >= last && done <= all);
	last = done;
	return !stop_at || done < stop_at;
}
static void put(const char *p, int n, int seed)
{
	FILE *f = fopen(p, "wb");
	assert(f);
	for (int i = 0; i < n; i++) fputc((i * 7 + seed) & 255, f);
	fclose(f);
}
static void same(const char *a, const char *b)
{
	FILE *x = fopen(a, "rb"), *y = fopen(b, "rb");
	assert(x && y);
	int c;
	while ((c = fgetc(x)) != EOF) assert(fgetc(y) == c);
	assert(fgetc(y) == EOF);
	fclose(x); fclose(y);
}
int main(int argc, char **argv)
{
	assert(argc == 2);
	assert(chdir(argv[1]) == 0);
	mkdir("in", 0777); mkdir("in/lv", 0777); mkdir("in/files", 0777); mkdir("in/files/a", 0777);
	put("in/spr.t3x", 700000, 1); put("in/lv/one.lvl", 10, 2); put("in/lv/empty", 0, 0); put("in/files/a/b.arc", 300000, 3);
	FILE *f = fopen("in/data.txt", "w"); fprintf(f, "1 4 1000110\n"); fclose(f);
	DataStamp s;
	assert(data_stamp("in", &s) == 1 && s.files == 4 && s.bytes == 1000110);
	assert(data_stamp("nowhere", &s) == 0);
	// stopped half way: not complete, no half file under its real name
	stop_at = 400000; last = 0;
	assert(unpack_copy("in", "card/3ds/x/data", prog, NULL) == UNPACK_STOPPED);
	assert(data_stamp("card/3ds/x/data", NULL) == 0);
	// carries on
	stop_at = 0; last = 0;
	assert(unpack_copy("in", "card/3ds/x/data", prog, NULL) == UNPACK_OK && last == 1000010);
	assert(data_stamp("card/3ds/x/data", &s) == 1 && s.files == 4);
	same("in/spr.t3x", "card/3ds/x/data/spr.t3x"); same("in/lv/one.lvl", "card/3ds/x/data/lv/one.lvl");
	same("in/lv/empty", "card/3ds/x/data/lv/empty"); same("in/files/a/b.arc", "card/3ds/x/data/files/a/b.arc");
	// made again for other consoles: the same sizes, but not the same files
	assert(data_same_lock("in", "card/3ds/x/data"));
	put("in/spr.t3x", 700000, 9); put("in/lock.bin", 100, 4);
	assert(!data_same_lock("in", "card/3ds/x/data"));
	last = 0;
	assert(unpack_copy("in", "card/3ds/x/data", prog, NULL) == UNPACK_OK);
	same("in/spr.t3x", "card/3ds/x/data/spr.t3x"); assert(data_same_lock("in", "card/3ds/x/data"));
	// and without a lock again: the old one must not stay behind
	remove("in/lock.bin");
	last = 0;
	assert(unpack_copy("in", "card/3ds/x/data", prog, NULL) == UNPACK_OK);
	assert(access("card/3ds/x/data/lock.bin", F_OK) != 0 && data_same_lock("in", "card/3ds/x/data"));
	assert(unpack_copy("nowhere", "card/y", prog, NULL) == UNPACK_FAILED);
	puts("unpack ok");
	return 0;
}
