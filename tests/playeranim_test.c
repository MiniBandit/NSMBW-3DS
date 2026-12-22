// The player's animations: which one, how fast, and changing between them.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/playeranim.h"

static float F[PA_COUNT];
static void steps(PlayerAnim *m, const Player *p, int n) { while (n--) player_anim_step(m, p, F, false); }

int main(void)
{
	for (int i = 0; i < PA_COUNT; i++) {
		assert(PLAYER_ANIMS[i].name);
		F[i] = 20;
	}
	PlayerAnim m = { 0 };
	Player p = { 0 };
	p.on_ground = true;
	steps(&m, &p, 1);
	assert(m.id == PA_WAIT && m.frame == 0 && m.yaw == 67.5f && m.blend == 0);
	steps(&m, &p, 5);
	assert(fabsf(m.frame - 6.0f) < 0.01f);
	// faster on foot: the stride goes on from run to dash
	p.vx = 1.0f * 1.5f;
	steps(&m, &p, 1);
	assert(m.id == PA_RUN && m.rate == 2.0f && m.blend == 10);
	steps(&m, &p, 3);
	p.vx = 2.0f * 1.5f;
	steps(&m, &p, 1);
	assert(m.id == PA_DASH && m.rate == 3.0f && m.frame == 8);
	p.vx = 3.0f * 1.5f;
	steps(&m, &p, 1);
	assert(m.id == PA_DASH2 && m.rate == 4.5f);
	// skid, stop, stand
	p.skid = true; p.facing_left = true;
	steps(&m, &p, 1);
	assert(m.id == PA_TURN && m.yaw == 22.5f);
	steps(&m, &p, 3);
	assert(m.yaw == -67.5f);
	p.skid = false; p.vx = 0;
	steps(&m, &p, 1);
	assert(m.id == PA_TURNED);
	steps(&m, &p, 8);
	assert(m.id == PA_WAIT);
	// jump, fall, land
	p.on_ground = false; p.jumped = true; p.vy = -5;
	steps(&m, &p, 2);
	assert(m.id == PA_JUMP);
	p.vy = 1;
	steps(&m, &p, 1);
	assert(m.id == PA_FALL && m.blend == 10);
	p.on_ground = true; p.vy = 0;
	steps(&m, &p, 1);
	assert(m.id == PA_LAND);
	// second and third jump in a row; the third keeps rolling as it falls
	p.on_ground = false; p.chain = 1; p.vy = -5;
	steps(&m, &p, 1);
	assert(m.id == PA_JUMP_B);
	p.vy = 1;
	steps(&m, &p, 1);
	assert(m.id == PA_FALL_B);
	p.on_ground = true;
	steps(&m, &p, 1);
	assert(m.id == PA_LAND_B);
	p.on_ground = false; p.chain = 2; p.vy = -5;
	steps(&m, &p, 1);
	p.vy = 3;
	steps(&m, &p, 9);
	assert(m.id == PA_JUMP_C);
	// down a wall and off it again
	p.wall_dir = 1;
	steps(&m, &p, 1);
	assert(m.id == PA_WALL);
	p.wall_dir = 0; p.chain = 0; p.vy = -5;
	steps(&m, &p, 1);
	assert(m.id == PA_JUMP);
	// walking off an edge is a fall at once
	p.on_ground = true; p.vx = 1;
	steps(&m, &p, 1);
	p.on_ground = false; p.jumped = false; p.vy = 0.1f;
	steps(&m, &p, 1);
	assert(m.id == PA_FALL);
	// a fireball, then back
	p.on_ground = true; p.vx = 0;
	steps(&m, &p, 30);
	player_anim_step(&m, &p, F, true);
	assert(m.id == PA_FIRE);
	steps(&m, &p, 18);
	assert(m.id == PA_WAIT);
	// swimming strokes
	p.in_water = true; p.on_ground = false;
	steps(&m, &p, 1);
	assert(m.id == PA_SWIM_WAIT);
	p.jump_btn = true;
	steps(&m, &p, 1);
	assert(m.id == PA_PADDLE);
	steps(&m, &p, 25);
	assert(m.id == PA_SWIM);
	p.jump_btn = false;
	steps(&m, &p, 1);
	assert(m.id == PA_PADDLE2);
	steps(&m, &p, 25);
	assert(m.id == PA_SWIM_WAIT);
	p.in_water = false; p.dead = true;
	steps(&m, &p, 1);
	assert(m.id == PA_DEAD && m.yaw == 0);
	puts("playeranim ok");
	return 0;
}
