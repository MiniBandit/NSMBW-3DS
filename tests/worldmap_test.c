#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/worldmap.h"

int main(void)
{
	// world 1: levels 1-4, ghost house, tower, castle, a toad house, a cannon
	// stop; and a course of world 2 that must stay out of the map
	const char names[][8] = { "01-01", "01-02", "01-03", "01-04", "01-20", "01-22", "01-24",
	                          "01-26", "01-36", "02-01" };
	int n = sizeof names / sizeof *names;
	unsigned char prog[16] = { 0 };
	WorldMap w;
	wm_build(&w, names, n, 1);
	assert(w.count == 9);
	// spine order: 1-1 .. 1-4, ghost, tower, castle
	int spine = 0;
	for (int i = 0; i < w.count; i++)
		if (!w.n[i].side) spine++;
	assert(spine == 7);
	assert(w.n[0].course == 0 && w.n[4].kind == WK_GHOST && w.n[5].kind == WK_TOWER && w.n[6].kind == WK_CASTLE);
	assert(wm_kind("01-26") == WK_TOAD && wm_kind("01-36") == WK_CANNON && wm_kind("01-02") == WK_LEVEL);
	// starting on 1-1, nothing cleared: the next stop is locked
	assert(wm_course(&w) == 0);
	assert(!wm_move(&w, 1, 0, prog));
	prog[0] = 1;   // 1-1 cleared
	assert(wm_move(&w, 1, 0, prog));
	assert(wm_course(&w) == -1);
	assert(!wm_move(&w, 1, 0, prog));   // already walking
	for (int i = 0; i < 400 && !wm_idle(&w); i++)
		wm_update(&w);
	assert(wm_idle(&w) && wm_course(&w) == 1);
	// walking back is always allowed
	assert(wm_move(&w, -1, 0, prog));
	for (int i = 0; i < 400 && !wm_idle(&w); i++)
		wm_update(&w);
	assert(wm_course(&w) == 0);
	// the side stop on 1-1 (above it) opens once 1-1 is cleared
	assert(wm_move(&w, 0, -1, prog));
	for (int i = 0; i < 400 && !wm_idle(&w); i++)
		wm_update(&w);
	assert(w.n[w.cur].side && wm_course(&w) == 7);
	// jumping the marker to a course
	assert(wm_select_course(&w, 3) && wm_course(&w) == 3);
	assert(!wm_select_course(&w, 9));   // world 2's course is not in the map
	puts("worldmap ok");
	return 0;
}
