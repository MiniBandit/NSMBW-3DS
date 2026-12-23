// The scene on a castle's roof once its boss is beaten: Bowser Jr. mocks Mario and leaps
// on board the airship, which leaves with Peach. In worlds 4 and 6 it leaves without him.
#pragma once
#include <stdbool.h>
#include "level.h"

#define ROOF_VIEW_W 680          // the roof is 272 units high and seen whole
#define ROOF_VIEW_H 408
#define ROOF_ENTRANCE 3

const LvSprite *roof_here(const Level *lv);   // where the scene is in this area; NULL: it has none
bool roof_open(const LvSprite *at);
void roof_close(void);
bool roof_on(void);
// One step. walk_to: where Mario is to walk, in pixels (he stands still once there);
// looks: he looks up at the ship. False: it is over.
bool roof_step(float mario_x, float *walk_to, bool *looks);
// ship: what is behind the floor (the airship and who is on board), else the rest
void roof_draw(float cam_x, float cam_y, bool ship);
