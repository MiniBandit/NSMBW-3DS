// The credits: a course where the names come up from below as bricks with letters on.
// Mario can stand on them, and break them from below; some hold coins.
#pragma once
#include <stdbool.h>
#include "player.h"

#define STAFF_COURSE "01-42"
#define STAFF_VIEW_W 680           // the whole width of the text is seen at once
#define STAFF_VIEW_H 408

// left, bottom: where the view is in the course, in pixels
bool staff_open(float left, float bottom);
void staff_close(void);
bool staff_on(void);
// One step: the text goes on. False once it is all over, the last card too.
bool staff_step(void);
int staff_movers(const Player *p, Mover *mv, int n, int max);   // adds the bricks near him
enum { STAFF_NOTHING, STAFF_COIN, STAFF_BROKE };
int staff_hit(int mover_id);       // his head hit it
void staff_skip(int line);         // for looking at it (demo.h)
void staff_draw(float cam_x, float cam_y);
void staff_draw_hud(void);
