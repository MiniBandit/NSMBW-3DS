// What the games in the Toad houses look and sound like (house.h has the rules).
#pragma once
#include "house.h"

void house_preload(const House *h);                  // sounds; when the area opens
void house_shout(const House *h);                    // sounds and effects of the step just done
void house_draw_back(const House *h, float cam_x, float cam_y);   // behind the player
void house_draw_front(const House *h, float cam_x, float cam_y);  // before him
void house_draw_ui(const House *h);                  // title, rules, results
void house_draw_toads(const Level *lv, float cam_x, float cam_y, int tick);
