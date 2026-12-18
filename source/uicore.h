// NSMBW-3DS - portable pieces of the two-screen UI (touch buttons, minimap
// columns), host-tested. Drawing is in ui2.c.
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
	int x, y, w, h;
	const char *label;
	uint32_t key;      // key bit this button acts as (libctru KEY_*), 0 none
	int sel;           // selection index to set first, -1 none
} UiBtn;

// Index of the button under (px, py), or -1. Later buttons win on overlap.
int ui_hit(const UiBtn *b, int n, int px, int py);

// For each of `cols` columns, the tile row of the highest solid tile in the
// level columns that fall in it (h when none). `solid` is a 256-entry table
// of tile type -> solid, `cells` is w*h with the type in the low byte of each
// 16-bit cell.
void ui_minimap_tops(const uint16_t *cells, int w, int h, const uint8_t solid[256],
                     int cols, int *tops);
