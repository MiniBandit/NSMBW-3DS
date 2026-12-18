#include "uicore.h"

int ui_hit(const UiBtn *b, int n, int px, int py)
{
	int r = -1;
	for (int i = 0; i < n; i++)
		if (px >= b[i].x && px < b[i].x + b[i].w && py >= b[i].y && py < b[i].y + b[i].h)
			r = i;
	return r;
}

void ui_minimap_tops(const uint16_t *cells, int w, int h, const uint8_t solid[256],
                     int cols, int *tops)
{
	for (int c = 0; c < cols; c++) {
		int x0 = (int)((long)c * w / cols), x1 = (int)((long)(c + 1) * w / cols);
		if (x1 <= x0)
			x1 = x0 + 1;
		int best = h;
		for (int x = x0; x < x1 && x < w; x++)
			for (int y = 0; y < best; y++)
				if (solid[cells[y * w + x] & 0xFF]) {
					best = y;
					break;
				}
		tops[c] = best;
	}
}
