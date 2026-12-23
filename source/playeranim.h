// NSMBW-3DS - which of the disc's animations the player is in, and how fast it
// plays. Names, speeds, blends and rules are the game's own. No drawing here.
#pragma once
#include "player.h"

typedef enum {
	PA_WAIT, PA_RUN, PA_DASH, PA_DASH2, PA_JUMP, PA_FALL, PA_LAND, PA_JUMP_B, PA_FALL_B, PA_LAND_B,
	PA_JUMP_C, PA_TURN, PA_TURNED, PA_WALL, PA_FIRE, PA_STAR, PA_SWIM, PA_SWIM_WAIT, PA_SWIM_WALK,
	PA_SWIM_STAND, PA_PADDLE, PA_PADDLE2, PA_SWIM_FIRE, PA_POLE_START, PA_POLE,
	PA_GOAL_POSE, PA_GOAL_HOP, PA_GOAL_LAND, PA_GOAL_CAP, PA_NET, PA_NET_UP,
	PA_NET_SIDE, PA_VINE, PA_VINE_UP,
	PA_POUND_UP, PA_POUND, PA_POUND_LAND, PA_POUND_RISE, PA_SLIDE, PA_SLIDE_END, PA_SLIDE_STOOP, PA_STOOP_START, PA_STOOP, PA_SPIN, PA_TWIRL,
	PA_CARRY, PA_CARRY_WALK, PA_THROW,
	PA_NET_HIT, PA_LOOK, PA_DEAD,
	PA_PROP_DOWN, PA_BELLY, PA_BELLY_JUMP, PA_BELLY_FALL, PA_RIDE_ON, PA_FLUTTER, PA_COUNT
} PlayerAnimId;

typedef struct {
	const char *name;
	bool once;           // stops on its last frame
	float rate, blend;   // frames per step; steps to change over from the pose before
} PlayerAnimDef;

extern const PlayerAnimDef PLAYER_ANIMS[PA_COUNT];

typedef struct {
	int id;
	float frame, rate;
	float blend;         // steps of the change-over left; 0: none
	float yaw;           // degrees, 67.5 to the right
	int combo;           // which jump in a row this is
	int paddle;          // swimming: what the last press of the button led to
	bool air, water, btn, started;
} PlayerAnim;

// One step. frames[]: the length of each animation. threw: a fireball left this step.
void player_anim_step(PlayerAnim *m, const Player *p, const float frames[PA_COUNT], bool threw);
