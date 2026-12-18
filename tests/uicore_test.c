#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/uicore.h"

int main(void)
{
	UiBtn b[3] = { { 10, 10, 100, 30, "a", 1, -1 }, { 10, 50, 100, 30, "b", 2, 0 }, { 50, 20, 100, 100, "c", 4, 1 } };
	assert(ui_hit(b, 3, 20, 20) == 0);
	assert(ui_hit(b, 3, 20, 60) == 1);
	assert(ui_hit(b, 3, 60, 25) == 2);      // overlap: later wins
	assert(ui_hit(b, 3, 5, 5) == -1);
	assert(ui_hit(b, 3, 10, 40) == -1);     // right below the first (exclusive edge)
	uint8_t solid[256] = { 0 };
	solid[1] = 1;
	uint16_t cells[8 * 4];
	memset(cells, 0, sizeof cells);
	cells[3 * 8 + 0] = 1;                   // column 0, row 3
	cells[1 * 8 + 5] = 0x0301;              // column 5, row 1 (high byte ignored)
	cells[2 * 8 + 6] = 0x0100;              // type 0: not solid
	int tops[4];
	ui_minimap_tops(cells, 8, 4, solid, 4, tops);
	assert(tops[0] == 3 && tops[1] == 4 && tops[2] == 1 && tops[3] == 4);
	ui_minimap_tops(cells, 8, 4, solid, 16, (int[16]){ 0 });   // more cols than tiles: no crash
	puts("uicore ok");
	return 0;
}
