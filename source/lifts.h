// NSMBW-3DS - more of the course's machinery: gears, swings, scales, the train and other
// things to stand on, and what is only there to be looked at. They are Gims like the
// others; gimmick.c calls this for the types lift_handles() knows.
#pragma once

#include "gimmick.h"

bool lift_handles(int type);
bool lift_turns(int type);                       // hangs from a turning point (96, 149)
void lift_set_up(Gimmicks *s, Gim *g);           // may add more to the list
void lift_step(Gimmicks *s, Gim *g, const Player *p, float cam_x);
void lift_touch(Gimmicks *s, Gim *g, Player *p, GimEvents *ev);
int lift_movers(const Gimmicks *s, int i, const Player *p, Mover *mv, int n, int max);
bool lift_draw(const Gimmicks *s, const Gim *g, float x, float y, float cam_x, float cam_y, u32 frame);
float lift_reach(const Gim *g);                  // how far from its middle it is still seen
// A ladder or an ivy within his reach: where it hangs. False if there is none.
bool lift_climb(const Gimmicks *s, const Player *p, float *x, float *top, float *bottom);
void lift_draw_back(const Gimmicks *s, float cam_x, float cam_y, u32 frame);    // scenery, behind the course

// gimmick.c
bool gim_stood_on(const Gim *g, const Player *p);
bool gim_copies(const char *arc, const char *model, const char *anim, const float (*at)[2], int n, float roll, int tick);
bool gim_pieces(const Gim *g, const char *arc, const char *base, int w, int h, bool rows, float cx, float cy);
bool gim_loading(void);                          // only fetch the models, draw nothing
Gim *gim_add(Gimmicks *s, int type, const u8 *set, float x, float y);
