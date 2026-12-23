// The story scenes' cue reader on a made-up file.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include "../source/filmcue.h"

static uint8_t buf[36 * 8];

static void put(int i, const int32_t w[9])
{
	for (int k = 0; k < 9; k++)
		for (int b = 0; b < 4; b++)
			buf[i * 36 + k * 4 + b] = (uint8_t)((uint32_t)w[k] >> (24 - 8 * b));
}

int main(void)
{
	put(0, (int32_t[9]){ 0, CUE_CUT, 0 });
	put(1, (int32_t[9]){ 0, CUE_CAMERA, -100, 20, 100, 100, 40, 200, 50 });
	put(2, (int32_t[9]){ 30, CUE_SOUND, 7 });
	put(3, (int32_t[9]){ 30, CUE_SOUND, 8 });
	put(4, (int32_t[9]){ 60, CUE_CUT, 1 });
	put(5, (int32_t[9]){ 60, CUE_CAMERA, 5, 6, 150, 0, 0, 0, 0 });
	put(6, (int32_t[9]){ 0, 99 });                   // filling
	put(7, (int32_t[9]){ 90, CUE_END });
	CueList l;
	assert(cues_read(&l, buf, sizeof buf) && l.n == 7 && cues_end(&l) == 90);
	FilmView v = cues_view(&l, 25);
	assert(v.cut == 0 && fabsf(v.x) < 1e-4f && fabsf(v.y - 30) < 1e-4f && fabsf(v.zoom - 1.5f) < 1e-4f);
	assert(fabsf(cues_view(&l, 55).x - 100) < 1e-4f);     // stays where the move ended
	v = cues_view(&l, 75);
	assert(v.cut == 1 && v.cut_start == 60 && v.x == 5 && v.zoom == 1.5f);
	// each sound once, however the frames fall
	int heard = 0;
	for (float a = -1, b = 0.7f; a < 90; a = b, b += 1.3f)
		for (int i = -1; (i = cues_next(&l, i, CUE_SOUND, a, b)) >= 0;)
			heard += l.cue[i].arg[0];
	assert(heard == 15);
	cues_free(&l);
	assert(!cues_read(&l, buf, 35) && !cues_read(&l, NULL, 0));
	puts("filmcue ok");
	return 0;
}
