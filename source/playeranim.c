#include <math.h>
#include "playeranim.h"

#define U 1.5f                    // pixels per game unit

// the table at 0x802f1350 of the game's program
const PlayerAnimDef PLAYER_ANIMS[PA_COUNT] = {
	[PA_WAIT]       = { "wait",          false, 1.2f,  0 },
	[PA_RUN]        = { "run",           false, 0,    10 },
	[PA_DASH]       = { "b_dash",        false, 0,    10 },
	[PA_DASH2]      = { "b_dash2",       false, 0,    10 },
	[PA_JUMP]       = { "jump",          true,  0.5f,  1 },
	[PA_FALL]       = { "jump2",         true,  0.03f, 10 },
	[PA_LAND]       = { "jumped",        true,  0.8f,  0 },
	[PA_JUMP_B]     = { "2jmp_c_1",      true,  0.5f,  1 },
	[PA_FALL_B]     = { "2jmp_c_2",      true,  0.5f, 10 },
	[PA_LAND_B]     = { "2jumped",       true,  1.5f,  0 },
	[PA_JUMP_C]     = { "roll_jump",     true,  0.5f,  1 },
	[PA_TURN]       = { "turn",          true,  0.1f,  0 },
	[PA_TURNED]     = { "turned",        true,  3.0f,  0 },
	[PA_WALL]       = { "wsld",          true,  1.0f,  0 },
	[PA_FIRE]       = { "fire_at",       true,  1.2f,  0 },
	[PA_STAR]       = { "star_roll",     false, 1.0f,  0 },
	[PA_SWIM]       = { "swim",          false, 1.0f,  0 },
	[PA_SWIM_WAIT]  = { "swim_wait",     false, 1.0f, 10 },
	[PA_SWIM_WALK]  = { "swim_walk",     false, 0,    10 },
	[PA_SWIM_STAND] = { "swim_standing", false, 1.0f, 10 },
	[PA_PADDLE]     = { "paddle_1",      true,  1.0f,  0 },
	[PA_PADDLE2]    = { "paddle_2",      true,  1.0f,  0 },
	[PA_SWIM_FIRE]  = { "swim_fire_at",  true,  1.2f,  0 },
	[PA_POLE_START] = { "goal_start",    true,  0.5f,  5 },
	[PA_POLE]       = { "goal_wait",     false, 1.0f,  5 },
	[PA_GOAL_POSE]  = { "goal_pose",     true,  1.0f,  5 },
	[PA_GOAL_HOP]   = { "goal_jump",     true,  1.0f,  3 },
	[PA_GOAL_LAND]  = { "goal_jump_ed",  true,  1.0f,  0 },
	[PA_LOOK]       = { "waitL3",        false, 1.0f,  5 },
	[PA_GOAL_CAP]   = { "goal_puton_cap", true, 1.0f,  5 },
	[PA_NET]        = { "net_wait",      false, 1.0f,  0 },
	[PA_NET_UP]     = { "net_walk1",     false, 1.5f,  0 },
	[PA_NET_SIDE]   = { "net_walk2",     false, 1.5f,  0 },
	[PA_NET_HIT]    = { "net_attack",    true,  1.0f,  0 },
	[PA_VINE]       = { "pea_plant_wait", false, 1.0f, 0 },
	[PA_VINE_UP]    = { "pea_plant",     false, 1.5f,  0 },
	[PA_POUND_UP]   = { "hipsr",         true,  1.0f,  0 },
	[PA_POUND]      = { "hipat",         true,  1.0f,  0 },
	[PA_POUND_LAND] = { "hiped",         true,  1.0f,  0 },
	[PA_POUND_RISE] = { "sliped",        true,  1.0f,  3 },
	[PA_SLIDE]      = { "slip",          false, 1.0f,  3 },
	[PA_SLIDE_END]  = { "sliped",        true,  1.0f,  3 },
	[PA_SLIDE_STOOP] = { "slip_to_stoop", true, 1.0f,  0 },
	[PA_STOOP_START] = { "stoop_start",  true,  1.0f,  0 },
	[PA_STOOP]      = { "stoop",         false, 1.0f,  3 },
	[PA_SPIN]       = { "PL_spin_jump",  true,  1.0f,  0 },
	[PA_TWIRL]      = { "spin_low_st",   true,  1.0f,  1 },
	[PA_CARRY]      = { "carry_wait",    false, 0.5f,  3 },
	[PA_CARRY_WALK] = { "carry_walk",    false, 1.0f,  3 },
	[PA_THROW]      = { "carry_throw",   true,  1.0f,  1 },
	[PA_PROP_DOWN]  = { "spin_jump3",    false, 1.0f, 30 },
	[PA_BELLY]      = { "P_slip",        false, 1.0f, 30 },
	[PA_BELLY_JUMP] = { "P_slip_jump",   true,  0.7f,  0 },
	[PA_BELLY_FALL] = { "P_slip_jump2",  true,  0.1f, 40 },
	[PA_RIDE_ON]    = { "ride_on",       true,  1.0f,  0 },     // on Yoshi, as all that have an R before it
	[PA_FLUTTER]    = { "RFjump",        false, 3.0f,  0 },
	[PA_DEAD]       = { "dead",          true,  1.5f,  0 },
};

static bool stride(int id) { return id >= PA_RUN && id <= PA_DASH2; }

static void set(PlayerAnim *m, int id)
{
	if (m->id == id && m->started)
		return;
	if (!(m->started && stride(id) && stride(m->id)))
		m->frame = 0;                      // running and dashing share their stride
	m->id = id;
	m->rate = PLAYER_ANIMS[id].rate;
	m->blend = m->started ? PLAYER_ANIMS[id].blend : 0;
	m->started = true;
}

static bool ended(const PlayerAnim *m, const float *frames)
{
	return PLAYER_ANIMS[m->id].once && m->frame >= frames[m->id] - 1.0f;
}

// on the ground: standing, running, dashing (0x8012bf70, 0x8012c640)
static void ground(PlayerAnim *m, float v)
{
	if (v == 0) {
		set(m, PA_WAIT);
		return;
	}
	set(m, v <= 1.5f ? PA_RUN : v < 3.0f - 0.001f ? PA_DASH : PA_DASH2);
	m->rate = v <= 1.5f ? fmaxf(2.0f * v, 2.0f) : fmaxf(1.5f * v, 0.5f);
}

static void swim(PlayerAnim *m, const Player *p, const float *frames, float v)
{
	bool press = p->jump_btn && !m->btn;
	if (p->on_ground) {
		set(m, v > 0 ? PA_SWIM_WALK : PA_SWIM_STAND);
		if (v > 0)
			m->rate = fmaxf(2.0f * v, 0.5f);
		m->paddle = 0;
		return;
	}
	if (m->id != PA_PADDLE && m->id != PA_PADDLE2 && m->id != PA_SWIM && m->id != PA_SWIM_WAIT &&
	    m->id != PA_SWIM_FIRE)
		set(m, PA_SWIM_WAIT);
	if (press && (m->id != PA_PADDLE || m->frame > 9.0f)) {
		set(m, PA_PADDLE);
		m->frame = 0;
	} else if (m->id == PA_PADDLE && ended(m, frames)) {
		set(m, p->jump_btn ? PA_SWIM : PA_PADDLE2);
	} else if (m->id == PA_SWIM && !p->jump_btn) {
		set(m, PA_PADDLE2);
	} else if (ended(m, frames)) {
		set(m, PA_SWIM_WAIT);
	}
}

void player_anim_step(PlayerAnim *m, const Player *p, const float frames[PA_COUNT], bool threw)
{
	float v = fabsf(p->vx) / U;
	if (v < 0.001f)
		v = 0;
	bool air = !p->on_ground;

	// the frame first, so that an animation starts on its frame 0
	m->frame += m->started ? m->rate : 0;
	float n = frames[m->id] > 1 ? frames[m->id] : 1;
	if (PLAYER_ANIMS[m->id].once)
		m->frame = fminf(m->frame, n - 1.0f);
	else
		m->frame = fmodf(m->frame + n, n);

	float want = p->facing_left ? -67.5f : 67.5f, step = p->in_water ? 5.625f : 45.0f;
	if (!m->started)
		m->yaw = want;
	if (p->pole > 0) {
		want = m->yaw = 90.0f;
		if (m->id != PA_POLE)
			set(m, m->id == PA_POLE_START && ended(m, frames) ? PA_POLE : PA_POLE_START);
	} else if (p->goal && p->goal < GOAL_WALK) {      // off the pole, then to the front
		want = p->goal == GOAL_POSE ? 90.0f : p->goal >= GOAL_FRONT ? 0 : 67.5f;
		step = 5.625f;
		set(m, p->goal == GOAL_POSE ? PA_GOAL_POSE : p->goal == GOAL_HOP ? PA_GOAL_HOP :
		       p->goal == GOAL_LANDED ? PA_GOAL_LAND : p->goal == GOAL_FRONT ? PA_WAIT : PA_GOAL_CAP);
	} else if (p->dead) {
		want = m->yaw = 0;
		set(m, PA_DEAD);
	} else if (p->ride && p->mount_t > 0) {
		set(m, PA_RIDE_ON);
	} else if (p->ride && p->flutter) {
		set(m, PA_FLUTTER);
	} else if (p->in_water && !p->ride) {
		swim(m, p, frames, v);
		if (threw)
			set(m, PA_SWIM_FIRE);
	} else if (p->climb) {
		// his back to us, hand over hand; downwards it runs in reverse
		bool vine = p->climb == CLIMB_VINE, fast = fabsf(p->vy) > (vine ? 1.2f : 0.55f) * U || v > 0.55f;
		want = m->yaw < 0 ? -180.0f : 180.0f;
		if (p->swing != 0)
			want = m->yaw = 180.0f + p->swing;
		if (p->punch)
			set(m, PA_NET_HIT);
		else if (p->vy != 0)
			set(m, vine ? PA_VINE_UP : PA_NET_UP);
		else
			set(m, vine ? (v > 0 ? PA_VINE_UP : PA_VINE) : v > 0 ? PA_NET_SIDE : PA_NET);
		if (!p->punch && (p->vy != 0 || v > 0))
			m->rate = (fast ? 1.875f : 1.5f) * (p->vy > 0 ? -1.0f : 1.0f);
	} else if (p->wall_dir) {
		set(m, PA_WALL);
	} else if (p->belly) {
		if (!air)
			set(m, PA_BELLY);
		else if (!m->air)
			set(m, p->jumped ? PA_BELLY_JUMP : PA_BELLY_FALL);
		else if (m->id == PA_BELLY || (m->id == PA_BELLY_JUMP && ended(m, frames)))
			set(m, PA_BELLY_FALL);
	} else if (p->prop && p->prop != PROP_DRILL) {
		// round and round, slower once it only lets him down
		set(m, p->prop == PROP_DOWN && p->prop_t >= 100 ? PA_PROP_DOWN : PA_SPIN);
		m->yaw += p->prop == PROP_UP ? 65.9f : p->prop_t < 100 ? 65.9f - 0.6f * (float)p->prop_t : 5.5f;
		if (m->yaw > 360.0f)
			m->yaw -= 360.0f;
		want = m->yaw;
	} else if (p->pound) {
		set(m, PA_POUND_UP + p->pound - (p->pound > POUND_HANG ? POUND_HANG : POUND_UP));
	} else if (p->slide) {
		set(m, p->slide == SLIDE_GO ? PA_SLIDE : p->slide == SLIDE_STAND ? PA_SLIDE_END : PA_SLIDE_STOOP);
	} else if (p->crouch && m->id == PA_SLIDE_STOOP && !ended(m, frames)) {
		;
	} else if (p->crouch) {
		if (m->id != PA_STOOP)
			set(m, m->id == PA_POUND_LAND || m->id == PA_SLIDE_STOOP || (m->id == PA_STOOP_START && ended(m, frames)) ? PA_STOOP : PA_STOOP_START);
	} else if (p->spin || p->twirl > 0 || p->bolt_t > 0) {
		// round and round: 8192 or 5120 of 65536 a frame
		set(m, p->spin ? PA_SPIN : PA_TWIRL);
		m->yaw += p->spin || p->bolt_t > 0 ? 45.0f : 28.125f;
		if (m->yaw > 360.0f)
			m->yaw -= 360.0f;
		want = m->yaw;
	} else if (p->throw_t > 0) {
		set(m, PA_THROW);
	} else if (p->carry) {
		set(m, !air && v > 0 ? PA_CARRY_WALK : PA_CARRY);
		if (!air && v > 0)
			m->rate = fmaxf(v, 0.5f);
	} else if (air) {
		if (!m->air || m->water || m->id == PA_WALL || (m->id >= PA_NET && m->id <= PA_THROW) || m->id == PA_FLUTTER) {
			m->combo = p->jumped && !p->ride ? p->chain : 0;
			if (p->jumped && m->id != PA_FLUTTER)
				set(m, p->star > 0 && !p->ride ? PA_STAR : m->combo == 2 ? PA_JUMP_C : m->combo == 1 ? PA_JUMP_B : PA_JUMP);
		}
		if (threw)
			set(m, PA_FIRE);
		bool busy = (m->id == PA_FIRE && !ended(m, frames)) || m->id == PA_STAR || m->id == PA_JUMP_C;
		if (!busy && (p->vy > 0 || m->id == PA_FIRE || m->id < PA_JUMP || m->id > PA_JUMP_C))
			set(m, m->combo == 1 ? PA_FALL_B : PA_FALL);
	} else if (threw) {
		set(m, PA_FIRE);
	} else if (p->skid) {
		set(m, PA_TURN);
	} else if (m->id == PA_FIRE && !ended(m, frames)) {
		;                                   // it finishes, also while walking
	} else if (v > 0) {
		ground(m, v);
	} else if (p->looks) {
		set(m, PA_LOOK);
	} else if (m->air) {
		set(m, m->combo ? PA_LAND_B : PA_LAND);
	} else if (m->id == PA_TURN) {
		set(m, PA_TURNED);
	} else if (!((m->id == PA_LAND || m->id == PA_LAND_B || m->id == PA_TURNED) && !ended(m, frames))) {
		ground(m, 0);
	}
	m->yaw += fmaxf(-step, fminf(step, want - m->yaw));
	m->air = air;
	m->water = p->in_water;
	m->btn = p->jump_btn;
}
