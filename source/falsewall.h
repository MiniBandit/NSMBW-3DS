// NSMBW-3DS - false walls: the front layer opens up around the player who walks behind it.
#pragma once

#include "level.h"

enum { FW_HIDES,         // the front layer hides whoever is behind it
       FW_OPENS,         // a round hole opens around the player
       FW_BEHIND };      // the player is in front of it at all times

// A new area (NULL: none). The hole starts closed.
void falsewall_enter(const Level *lv);
int falsewall_kind(const Level *lv, int zone);
// Is there wall of the front layer at this point (pixels)?
bool falsewall_at(const Level *lv, float x, float y);
// One frame: x and y are the player's feet.
void falsewall_update(const Level *lv, int zone, float x, float y, float height, bool mini, bool small);
// The hole: false when there is none.
bool falsewall_hole(float *x, float *y, float *r);
// How much of the wall is left at this distance from the middle of a hole, 0 to 1.
float falsewall_alpha(float dist, float r);
