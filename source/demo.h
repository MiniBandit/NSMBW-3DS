// NSMBW-3DS - scripted runs for looking at the game without a player
// (make DEMO=1). Reads sdmc:/3ds/nsmbw-3ds/demo/script.txt, one command a line:
//
//   course 01-01        start a course
//   world 1             open a world's map (world 01-22: standing at that course)
//   hold right+b 60     hold buttons for so many frames
//   press a             press for one frame, then let go for one
//   wait 30             do nothing for so many frames
//   area 2              go to this area of the course
//   warp 1200           put the player at this x (pixels), on the ground
//   warp 1200,300       the same, on the first ground below that y
//   state               write where the player is to demo/log.txt
//   shot name           save the top screen as demo/name.ppm
//   flag 1              set demo_flag, for switching things while testing
//   tilt 50             tilt the console to the right (degrees)
//   quit
//
// Not part of a normal build.
#pragma once
extern float demo_slider, demo_tilt;
#ifdef DEMO
#include <3ds.h>
#include <stdbool.h>

typedef enum { DEMO_NONE, DEMO_COURSE, DEMO_AREA, DEMO_WORLD, DEMO_WARP, DEMO_STATE, DEMO_ARRIVE, DEMO_CLEAR, DEMO_SHELL, DEMO_QUIT } DemoAct;

extern int demo_flag;
void demo_init(void);
// Once per frame: replaces the buttons, returns an action for main to do.
DemoAct demo_step(u32 *down, u32 *held, char *arg, int n);
void demo_frame_end(void);         // after C3D_FrameEnd: takes a pending shot
void demo_log(const char *fmt, ...);
#else
#define demo_log(...) ((void)0)
#endif
