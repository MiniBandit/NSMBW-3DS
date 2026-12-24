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
//   movie 0            a story scene: 0 opening, 1 ending, 2 after the credits
//   seek 1200          go to that frame of it
//   staff 100          the credits, from that line on
//   roof               the scene on the castle's roof (first: course 01-24, area 2)
//   state               write where the player is to demo/log.txt
//   shot name           save the top screen as demo/name.ppm
//   flag 1              set demo_flag, for switching things while testing
//   steps 2             game steps a picture, as when the drawing is too slow for 60
//   tilt 50             tilt the console to the right (degrees)
//   probe name          log the memory, the stack and the slowest frame since the last one
//   fail 40 7           about one memory request in 40 fails, by the dice of number 7 (0: none)
//   eat 2000            take ordinary memory until only so many KB are left (0: give it back)
//   eatl 2000           the same with the graphics memory
//   quit
//
// Not part of a normal build.
#pragma once
extern float demo_slider, demo_tilt;
extern int demo_touch[2];
#ifdef DEMO
#include <3ds.h>
#include <stdbool.h>

typedef enum { DEMO_NONE, DEMO_COURSE, DEMO_AREA, DEMO_WORLD, DEMO_WARP, DEMO_UNDER, DEMO_MATCH, DEMO_ITEMS, DEMO_SIZE, DEMO_TIME, DEMO_STATE, DEMO_ARRIVE, DEMO_CLEAR, DEMO_SHELL, DEMO_MOVIE, DEMO_STAFF, DEMO_ROOF, DEMO_SEEK, DEMO_QUIT } DemoAct;

extern int demo_flag;
void demo_init(void);
// Once per frame: replaces the buttons, returns an action for main to do.
DemoAct demo_step(u32 *down, u32 *held, char *arg, int n);
void demo_frame_end(void);         // after C3D_FrameEnd: takes a pending shot
void demo_work(void);              // the steps of this frame are done, now it waits for the screen
void demo_log(const char *fmt, ...);
void demo_mem(const char *when);   // ordinary memory: in use, the most so far, what there is
// where loading spends its time: PROF(n, "what", work;) adds up, demo_prof_log() writes and clears
#define DEMO_PROFS 12
extern u64 demo_prof_t[DEMO_PROFS];
extern const char *demo_prof_n[DEMO_PROFS];
void demo_prof_log(const char *when);
#define PROF(k, what, ...) do { u64 t_ = svcGetSystemTick(); __VA_ARGS__; \
	demo_prof_t[k] += svcGetSystemTick() - t_; demo_prof_n[k] = what; } while (0)
#else
#define demo_log(...) ((void)0)
#define demo_prof_log(when) ((void)0)
#define demo_mem(when) ((void)0)
#define demo_work() ((void)0)
#define PROF(k, what, ...) do { __VA_ARGS__; } while (0)
#endif
