// NSMBW-3DS - where the game's files are. Three places, tried in this order:
//   sdmc:/nsmbw/files             the disc's files, put on the card by hand (make sd)
//   romfs:/                       inside the app: everything, in a full build
//   sdmc:/3ds/nsmbw-3ds/data      the full build's copy of its insides (unpack.h), which
//                                 is what a quick update runs from: it carries only code
// Portable.
#pragma once
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include "vault.h"

#define GAME_FILES "sdmc:/nsmbw/files"
#define GAME_FILES_INSIDE "romfs:/files"
#define DATA_DIR "sdmc:/3ds/nsmbw-3ds/data"
#define GAME_FILES_COPIED DATA_DIR "/files"

// Goes up when the program needs game files that older builds did not make
// (tools/ciafiles.py writes it into data.txt).
#define DATA_VERSION 4

// The same file below another root. False if it is not one of the disc's files.
static inline bool game_path_under(const char *root, const char *path, char *out, size_t n)
{
	size_t l = strlen(GAME_FILES);
	if (strncmp(path, GAME_FILES, l) || (path[l] && path[l] != '/'))
		return false;
	return snprintf(out, n, "%s%s", root, path + l) < (int)n;
}

static inline FILE *game_fopen(const char *path)
{
	char in[256];
	FILE *f = vault_fopen(path);
	if (!f && game_path_under(GAME_FILES_INSIDE, path, in, sizeof in))
		f = vault_fopen(in);
	if (!f && game_path_under(GAME_FILES_COPIED, path, in, sizeof in))
		f = vault_fopen(in);
	return f;
}

// A file the build made ("romfs:/lv/index.txt"): inside the app, or in the copy on the card.
static inline FILE *data_fopen(const char *path)
{
	char b[256];
	FILE *f = vault_fopen(path);
	if (!f && !strncmp(path, "romfs:", 6) && snprintf(b, sizeof b, "%s%s", DATA_DIR, path + 6) < (int)sizeof b)
		f = vault_fopen(b);
	return f;
}
