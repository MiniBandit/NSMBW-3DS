// NSMBW-3DS - the game's own icon and splash on a quick update. An update is given to
// other people, so it has only plain pictures. It carries itself a second time
// (romfs:/again.cia); at its first start the game's logo, from the player's own files, is
// drawn into that one, and it is installed over the first. Portable; on the 3DS main.c
// does the installing. tools/openbanner.py makes a banner that can be drawn into.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Draws the logo (0xRRGGBBAA, w x h) into the icon and the banner of a CIA with one
// unencrypted content, and puts its checksums right. False: not such a file; it may be
// half changed then.
bool homeart_put(uint8_t *cia, size_t size, const uint32_t *logo, int w, int h);
