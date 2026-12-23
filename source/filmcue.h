// NSMBW-3DS - the story scenes' cue files (MovieDemo/moviedata.arc, moviesound.arc):
// which cut is on, where the camera looks, what sounds when. Portable.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// What a cue does. arg: a..g of the file's records.
enum { CUE_CUT = 1, CUE_CAMERA, CUE_SOUND, CUE_EFFECT, CUE_END, CUE_RUMBLE };
typedef struct { int frame, type, arg[7]; } Cue;

typedef struct { Cue *cue; int n; } CueList;

typedef struct {
	int cut, cut_start;      // the cut that is on, and its first frame
	float x, y, zoom;        // what the camera looks at, and how wide: 1 is 224 units high
} FilmView;

bool cues_read(CueList *l, const uint8_t *data, size_t size);   // big-endian, nine words each
void cues_free(CueList *l);
FilmView cues_view(const CueList *l, float frame);
int cues_end(const CueList *l);                                // the frame of the end, 0 if none
// The cues of a type after frame `from` and up to `to`: call with i = -1, then with what
// it returned; -1 when there are no more.
int cues_next(const CueList *l, int i, int type, float from, float to);
