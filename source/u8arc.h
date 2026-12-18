#pragma once
#include <stdbool.h>

typedef struct {
	unsigned char *buf;
	unsigned size;
	const unsigned char *nodes;
	const char *names;
	int count;
	bool owned;
} U8Arc;

bool u8_open_mem(U8Arc *a, unsigned char *buf, unsigned size);
bool u8_open_file(U8Arc *a, const char *path);   // e.g. "sdmc:/nsmbw/files/Layout/pauseMenu/pauseMenu.arc"
void u8_close(U8Arc *a);
const unsigned char *u8_find(const U8Arc *a, const char *path, unsigned *size);
// First file with this name anywhere in the archive (like the Python reader's get()).
const unsigned char *u8_find_name(const U8Arc *a, const char *name, unsigned *size);
void u8_each(const U8Arc *a, const char *prefix,
             void (*fn)(const char *path, const unsigned char *data, unsigned size, void *ud), void *ud);
