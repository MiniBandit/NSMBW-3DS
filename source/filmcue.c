#include "filmcue.h"
#include <stdlib.h>

static int32_t word(const uint8_t *p)
{
	return (int32_t)((uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]);
}

bool cues_read(CueList *l, const uint8_t *data, size_t size)
{
	size_t n = size / 36;
	*l = (CueList){ 0 };
	if (!data || !n || !(l->cue = calloc(n, sizeof *l->cue)))
		return false;
	for (size_t i = 0; i < n; i++) {
		const uint8_t *p = data + i * 36;
		Cue c = { word(p), word(p + 4), { 0 } };
		for (int k = 0; k < 7; k++)
			c.arg[k] = word(p + 8 + 4 * k);
		if (c.type >= CUE_CUT && c.type <= CUE_RUMBLE && c.frame < 100000)   // the rest is filling
			l->cue[l->n++] = c;
	}
	return l->n > 0;
}

void cues_free(CueList *l)
{
	free(l->cue);
	*l = (CueList){ 0 };
}

FilmView cues_view(const CueList *l, float frame)
{
	FilmView v = { .zoom = 1.0f };
	for (int i = 0; i < l->n; i++) {
		const Cue *c = &l->cue[i];
		if ((float)c->frame > frame)
			continue;
		if (c->type == CUE_CUT) {
			v.cut = c->arg[0];
			v.cut_start = c->frame;
		} else if (c->type == CUE_CAMERA) {
			const int *a = c->arg;
			float t = a[6] > 0 ? (frame - (float)c->frame) / (float)a[6] : 0.0f;
			if (t > 1.0f)
				t = 1.0f;
			v.x = (float)a[0] + (float)(a[3] - a[0]) * t;
			v.y = (float)a[1] + (float)(a[4] - a[1]) * t;
			v.zoom = ((float)a[2] + (float)(a[5] - a[2]) * t) / 100.0f;
		}
	}
	return v;
}

int cues_end(const CueList *l)
{
	for (int i = 0; i < l->n; i++)
		if (l->cue[i].type == CUE_END)
			return l->cue[i].frame;
	return 0;
}

int cues_next(const CueList *l, int i, int type, float from, float to)
{
	while (++i < l->n) {
		const Cue *c = &l->cue[i];
		if (c->type == type && (float)c->frame > from && (float)c->frame <= to)
			return i;
	}
	return -1;
}
