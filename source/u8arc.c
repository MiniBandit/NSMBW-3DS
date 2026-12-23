// Reader for the Wii's U8 archives (.arc), used by the game for layouts,
// models and textures. The archive is loaded whole into memory; lookups
// return pointers into that buffer. Everything in the format is big-endian.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "u8arc.h"
#include "gamefiles.h"

static unsigned be32(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

bool u8_open_mem(U8Arc *a, unsigned char *buf, unsigned size)
{
	memset(a, 0, sizeof *a);
	if (size < 32 || be32(buf) != 0x55AA382D)
		return false;
	unsigned root = be32(buf + 4);
	if (root + 12 > size)
		return false;
	a->buf = buf;
	a->size = size;
	a->nodes = buf + root;
	a->count = be32(a->nodes + 8);          // root dir's "size" = node count
	if (root + a->count * 12 > size)
		return false;
	a->names = (const char *)(a->nodes + a->count * 12);
	return true;
}

bool u8_open_file(U8Arc *a, const char *path)
{
	FILE *f = game_fopen(path);
	if (!f)
		return false;
	fseek(f, 0, SEEK_END);
	long n = ftell(f);
	fseek(f, 0, SEEK_SET);
	unsigned char *b = malloc(n);
	if (!b || vault_read(f, b, (size_t)n) != (size_t)n) {
		free(b);
		fclose(f);
		return false;
	}
	fclose(f);
	if (!u8_open_mem(a, b, (unsigned)n)) {
		free(b);
		return false;
	}
	a->owned = true;
	return true;
}

void u8_close(U8Arc *a)
{
	if (a->owned)
		free(a->buf);
	memset(a, 0, sizeof *a);
}

static const char *node_name(const U8Arc *a, int i)
{
	return a->names + (be32(a->nodes + i * 12) & 0xFFFFFF);
}

// Walk "dir/sub/file" from the root. Leading "./" or "/" is ignored.
const unsigned char *u8_find(const U8Arc *a, const char *path, unsigned *size)
{
	while (*path == '.' || *path == '/')
		path++;
	int i = 1, end = a->count;   // children of the root
	while (*path) {
		const char *slash = strchr(path, '/');
		size_t len = slash ? (size_t)(slash - path) : strlen(path);
		int found = -1;
		while (i < end) {
			const unsigned char *n = a->nodes + i * 12;
			const char *nm = node_name(a, i);
			bool dir = n[0] == 1;
			if (strlen(nm) == len && strncmp(nm, path, len) == 0) {
				found = i;
				break;
			}
			i = dir ? (int)be32(n + 8) : i + 1;   // skip a whole directory
		}
		if (found < 0)
			return NULL;
		const unsigned char *n = a->nodes + found * 12;
		if (!slash) {
			if (n[0] == 1)
				return NULL;
			if (size)
				*size = be32(n + 8);
			return a->buf + be32(n + 4);
		}
		if (n[0] != 1)
			return NULL;
		i = found + 1;
		end = (int)be32(n + 8);
		path = slash + 1;
	}
	return NULL;
}

// First file node with this exact name, wherever it sits in the archive.
const unsigned char *u8_find_name(const U8Arc *a, const char *name, unsigned *size)
{
	for (int i = 1; i < a->count; i++) {
		const unsigned char *n = a->nodes + i * 12;
		if (n[0] == 0 && strcmp(node_name(a, i), name) == 0) {
			if (size)
				*size = be32(n + 8);
			return a->buf + be32(n + 4);
		}
	}
	return NULL;
}

// Calls fn for every file whose path starts with prefix (e.g. "arc/timg/").
void u8_each(const U8Arc *a, const char *prefix,
             void (*fn)(const char *path, const unsigned char *data, unsigned size, void *ud), void *ud)
{
	// rebuild paths with a stack of directory end indices
	char path[256];
	int ends[16], lens[16], depth = 0;
	path[0] = 0;
	for (int i = 1; i < a->count; i++) {
		while (depth > 0 && i >= ends[depth - 1]) {
			depth--;
			path[lens[depth]] = 0;
		}
		const unsigned char *n = a->nodes + i * 12;
		const char *nm = node_name(a, i);
		size_t pl = strlen(path);
		if (n[0] == 1) {
			if (depth < 16 && pl + strlen(nm) + 2 < sizeof path) {
				lens[depth] = (int)pl;
				ends[depth++] = (int)be32(n + 8);
				strcat(path, nm);
				strcat(path, "/");
			}
		} else if (pl + strlen(nm) + 1 < sizeof path) {
			char full[256];
			snprintf(full, sizeof full, "%s%s", path, nm);
			if (strncmp(full, prefix, strlen(prefix)) == 0)
				fn(full, a->buf + be32(n + 4), be32(n + 8), ud);
		}
	}
}
