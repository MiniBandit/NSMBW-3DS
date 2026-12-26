// NSMBW-3DS - what he can pick up besides shells and ice: POW blocks, barrels and springs.
#pragma once

#include <stdbool.h>
#include "objects.h"

#define CARRY_ID 2000            // Mover.id of the first object's

enum { HOLD_NONE, HOLD_HANDS, HOLD_THROWN, HOLD_DROPPED, HOLD_OFF };   // Obj.hold; OFF: a POW block going off

// Does he take hold of the thing with this middle, foot and size? `grab`: the run button is
// down, `press`: since this frame. Beside it on the ground, or on top with a new press.
bool carry_takes(const Player *p, float x, float foot, float hw, float h, bool grab, bool press);

bool carry_kind(int type);
// What it is to stand on and to bump against. False: nothing just now.
bool carry_mover(const Obj *o, int i, Mover *mv);
// One frame of object i. True: he holds it or it is under way, nothing else happens with it.
bool carry_step(Obj *o, int i, Player *p, const CollMap *m, bool press, ObjEvents *ev);
