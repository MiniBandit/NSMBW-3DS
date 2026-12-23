// NSMBW-3DS - the story scenes at the start and the end of the game, played from the
// disc's own models, animations and cue files (MovieDemo).
#pragma once
#include <stdbool.h>
#include <3ds.h>
#include <citro3d.h>

typedef enum { MOVIE_OPENING, MOVIE_ENDING, MOVIE_AFTER, MOVIE_COUNT } MovieId;

// Loads it all, which takes a moment. False: files are missing, there is nothing to show.
bool movie_open(MovieId id);
bool movie_playing(void);
MovieId movie_id(void);
// Once per frame. False when it is over; close it then.
bool movie_step(void);
void movie_draw(C3D_RenderTarget *top);
void movie_close(void);
void movie_seek(float frame);      // for looking at it (demo.h)
