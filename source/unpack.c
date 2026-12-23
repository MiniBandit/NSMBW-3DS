// See unpack.h.
#include "unpack.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define CHUNK (256 * 1024)

typedef struct {
	bool (*progress)(unsigned long long, unsigned long long, void *);
	void *arg;
	unsigned long long done, all;
	char *buf;
} Copy;

// a/name, with one slash between them ("romfs:/" already ends in one)
static bool join(char *out, size_t n, const char *a, const char *name)
{
	size_t l = strlen(a);
	return snprintf(out, n, "%s%s%s", a, l && a[l - 1] == '/' ? "" : "/", name) < (int)n;
}

int data_stamp(const char *root, DataStamp *out)
{
	char p[300];
	FILE *f = join(p, sizeof p, root, "data.txt") ? fopen(p, "r") : NULL;
	if (!f)
		return 0;
	int version = 0;
	DataStamp s = { 0 };
	if (fscanf(f, "%d %d %llu", &version, &s.files, &s.bytes) != 3)
		version = 0;
	fclose(f);
	if (out)
		*out = s;
	return version;
}

static long size_of(const char *p)
{
	struct stat st;
	return stat(p, &st) == 0 && S_ISREG(st.st_mode) ? (long)st.st_size : -1;
}

// Do two files begin alike? A scrambled file's first 16 bytes depend on its key and
// contents, lock.bin's on all of the rest (vault.h).
static bool same_start(const char *a, const char *b)
{
	char x[16], y[16];
	FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
	size_t n = f ? fread(x, 1, sizeof x, f) : 0, m = g ? fread(y, 1, sizeof y, g) : 0;
	bool same = !f == !g && n == m && !memcmp(x, y, n);
	if (f)
		fclose(f);
	if (g)
		fclose(g);
	return same;
}

bool data_same_lock(const char *a, const char *b)
{
	char p[300], q[300];
	return join(p, sizeof p, a, "lock.bin") && join(q, sizeof q, b, "lock.bin") && same_start(p, q);
}

static UnpackResult copy_file(Copy *c, const char *a, const char *b)
{
	long want = size_of(a);
	if (want >= 0 && size_of(b) == want && same_start(a, b)) {
		c->done += (unsigned long long)want;
		return c->progress(c->done, c->all, c->arg) ? UNPACK_OK : UNPACK_STOPPED;
	}
	// written under another name first: a file cut short never looks finished
	char t[320];
	snprintf(t, sizeof t, "%s.part", b);
	FILE *in = fopen(a, "rb"), *out = in ? fopen(t, "wb") : NULL;
	UnpackResult r = out ? UNPACK_OK : UNPACK_FAILED;
	size_t n;
	while (r == UNPACK_OK && (n = fread(c->buf, 1, CHUNK, in)) > 0) {
		if (fwrite(c->buf, 1, n, out) != n)
			r = UNPACK_FAILED;
		c->done += n;
		if (r == UNPACK_OK && !c->progress(c->done, c->all, c->arg))
			r = UNPACK_STOPPED;
	}
	if (in && ferror(in))
		r = UNPACK_FAILED;
	if (in)
		fclose(in);
	if (out && fclose(out) != 0)
		r = UNPACK_FAILED;
	if (r == UNPACK_OK) {
		remove(b);
		if (rename(t, b) != 0)
			r = UNPACK_FAILED;
	}
	if (r != UNPACK_OK)
		remove(t);
	return r;
}

static UnpackResult copy_dir(Copy *c, const char *a, const char *b)
{
	mkdir(b, 0777);
	DIR *d = opendir(a);
	if (!d)
		return UNPACK_FAILED;
	UnpackResult r = UNPACK_OK;
	struct dirent *e;
	while (r == UNPACK_OK && (e = readdir(d))) {
		if (e->d_name[0] == '.' || !strcmp(e->d_name, "data.txt"))
			continue;
		char pa[300], pb[300];
		if (!join(pa, sizeof pa, a, e->d_name) ||
		    !join(pb, sizeof pb, b, e->d_name)) {
			r = UNPACK_FAILED;
			break;
		}
		struct stat st;
		if (stat(pa, &st) != 0)
			r = UNPACK_FAILED;
		else
			r = S_ISDIR(st.st_mode) ? copy_dir(c, pa, pb) : copy_file(c, pa, pb);
	}
	closedir(d);
	return r;
}

UnpackResult unpack_copy(const char *from, const char *to,
                         bool (*progress)(unsigned long long, unsigned long long, void *), void *arg)
{
	DataStamp s;
	int version = data_stamp(from, &s);
	if (!version)
		return UNPACK_FAILED;
	char p[300];
	for (size_t i = 1; to[i]; i++)          // the folders above it
		if (to[i] == '/' && to[i - 1] != ':') {
			snprintf(p, sizeof p, "%.*s", (int)i, to);
			mkdir(p, 0777);
		}
	snprintf(p, sizeof p, "%s/data.txt", to);
	remove(p);                              // not complete from here on
	if (!join(p, sizeof p, from, "lock.bin") || size_of(p) < 0) {
		snprintf(p, sizeof p, "%s/lock.bin", to);
		remove(p);                          // these files have no lock: nor may the copy
	}
	snprintf(p, sizeof p, "%s/data.txt", to);
	Copy c = { progress, arg, 0, s.bytes, malloc(CHUNK) };
	if (!c.buf)
		return UNPACK_FAILED;
	UnpackResult r = copy_dir(&c, from, to);
	free(c.buf);
	if (r == UNPACK_OK) {
		FILE *f = fopen(p, "w");
		bool ok = f && fprintf(f, "%d %d %llu\n", version, s.files, s.bytes) > 0;
		if (f && fclose(f) != 0)
			ok = false;
		if (!ok)
			r = UNPACK_FAILED;
	}
	return r;
}
