// NSMBW-3DS - player (placeholder) movement and tile collision.
//
// World units are pixels, 24 px per tile, y grows downwards. The player is a
// box PLAYER_HALF_W*2 wide and PLAYER_HEIGHT tall standing on the point (x, y).
// Tuned for a 60 Hz step.

#include <math.h>
#include "player.h"

#define WALK_MAX   2.2f
#define RUN_MAX    3.6f
#define ACCEL_WALK 0.10f
#define ACCEL_RUN  0.15f
#define FRICTION   0.12f
#define SKID       0.28f
#define AIR_CTRL   0.75f

#define GRAVITY      0.55f
#define GRAVITY_HOLD 0.22f   // while rising with A held: variable jump height
#define JUMP_VY      6.6f
#define JUMP_RUN_BONUS 0.35f
#define FALL_MAX     6.5f

#define SWIM_MAX      1.6f
#define SWIM_GRAVITY  0.07f
#define SWIM_FALL_MAX 1.4f
#define SWIM_STROKE   2.6f

#define STEP_UP   6.0f      // edges this small are walked over
#define SNAP_DOWN 8.0f      // stick to the ground when walking down slopes

static inline int fdiv24(float v) { return (int)floorf(v / TILE_PX); }

int coll_type(const CollMap *m, int tx, int ty)
{
	if (tx < 0 || tx >= m->w || ty < 0 || ty >= m->h)
		return C_EMPTY;
	return m->cells[ty * m->w + tx] & 0xFF;
}

static inline bool is_wall(int t)
{
	return t == C_SOLID || t == C_QBLOCK || t == C_BRICK;
}

// Surface y of tile (tx, ty) under world column px, or -1 if it has none.
static float tile_surface(const CollMap *m, int tx, int ty, float px, int *type_out)
{
	int t = coll_type(m, tx, ty);
	*type_out = t;
	if (is_wall(t))
		return (float)(ty * TILE_PX);
	if (t == C_SLOPE || t == C_ONEWAY) {
		int hid = m->cells[ty * m->w + tx] >> 8;
		int col = (int)floorf(px) - tx * TILE_PX;
		if (col < 0) col = 0;
		if (col > TILE_PX - 1) col = TILE_PX - 1;
		int h = m->heights[hid * TILE_PX + col];
		if (h >= TILE_PX)
			return -1.0f;
		return (float)(ty * TILE_PX + h);
	}
	return -1.0f;
}

// Highest ground surface for column px between from_y (feet before the
// move) and to_y (feet after the move). One-way and slope surfaces only
// count if the feet were at or above them before the move.
float coll_ground(const CollMap *m, float px, float from_y, float to_y)
{
	float best = -1.0f;
	int ty0 = fdiv24(from_y - STEP_UP);
	int ty1 = fdiv24(to_y);
	int tx = fdiv24(px);
	for (int ty = ty0; ty <= ty1; ty++) {
		int t;
		float s = tile_surface(m, tx, ty, px, &t);
		if (s < 0)
			continue;
		// how far above the old feet a surface may be and still be landed on
		float above = (t == C_ONEWAY) ? 0.5f : STEP_UP;
		if (s > to_y + 0.01f || s < from_y - above)
			continue;
		if (best < 0 || s < best)
			best = s;
	}
	return best;
}

void player_init(Player *p, float x, float y)
{
	*p = (Player){0};
	p->x = x;
	p->y = y;
	p->height = PLAYER_HEIGHT;
	p->bumped_tx = p->bumped_ty = -1;
}

void player_set_big(Player *p, bool big)
{
	if (!big)
		p->fire = false;
	p->big = big;
	p->height = big ? PLAYER_HEIGHT_BIG : PLAYER_HEIGHT;
}

void coll_find_spawn(const CollMap *m, float *x, float *y)
{
	for (int tx = 0; tx < m->w; tx++) {
		for (int ty = 0; ty < m->h; ty++) {
			int t = coll_type(m, tx, ty);
			if (is_wall(t) || t == C_SLOPE) {
				*x = (float)(tx * TILE_PX + TILE_PX * 2);
				*y = (float)(ty * TILE_PX);
				return;
			}
		}
	}
	*x = 48.0f;
	*y = 0.0f;
}

bool coll_box_wall(const CollMap *m, float x, float y, float half_w, float height)
{
	int tx0 = fdiv24(x - half_w);
	int tx1 = fdiv24(x + half_w - 0.01f);
	int ty0 = fdiv24(y - height);
	int ty1 = fdiv24(y - STEP_UP - 0.01f);
	for (int ty = ty0; ty <= ty1; ty++)
		for (int tx = tx0; tx <= tx1; tx++)
			if (is_wall(coll_type(m, tx, ty)))
				return true;
	return false;
}

u32 player_update(Player *p, CollMap *m, u32 held, u32 down)
{
	u32 ev = 0;
	if (p->dead)
		return 0;

	// --- horizontal input ---
	bool run = (held & (KEY_B | KEY_Y)) != 0;
	float maxv = p->in_water ? SWIM_MAX : (run ? RUN_MAX : WALK_MAX);
	float acc = (run ? ACCEL_RUN : ACCEL_WALK) * (p->on_ground ? 1.0f : AIR_CTRL);
	int dir = 0;
	if (held & (KEY_LEFT | KEY_CPAD_LEFT)) dir -= 1;
	if (held & (KEY_RIGHT | KEY_CPAD_RIGHT)) dir += 1;

	if (dir != 0) {
		if (p->vx * dir < 0)
			p->vx += dir * SKID;          // turning round
		else if (p->vx * dir < maxv)
			p->vx = (dir > 0) ? fminf(p->vx + acc, maxv) : fmaxf(p->vx - acc, -maxv);
		else                              // over the cap (let go of B): ease down
			p->vx = (dir > 0) ? fmaxf(maxv, p->vx - FRICTION) : fminf(-maxv, p->vx + FRICTION);
		p->facing_left = dir < 0;
	} else if (p->on_ground) {
		if (p->vx > 0) p->vx = fmaxf(0, p->vx - FRICTION);
		else if (p->vx < 0) p->vx = fminf(0, p->vx + FRICTION);
	}

	// --- swim: every press of A is a stroke upwards; at the surface it
	// jumps out of the water ---
	if (p->at_surface && !p->on_ground && (down & (KEY_A | KEY_X))) {
		p->vy = -JUMP_VY;
		p->jump_held = true;
	} else if (p->in_water && (down & (KEY_A | KEY_X))) {
		p->vy = p->on_ground ? -SWIM_STROKE * 1.3f : -SWIM_STROKE;
		p->on_ground = false;
		p->jump_held = false;
	}
	// --- wall jump: pressing into a wall while falling, then A ---
	else if ((down & (KEY_A | KEY_X)) && !p->on_ground && p->wall_dir != 0 && !p->in_water) {
		p->vy = -JUMP_VY * 0.95f;
		p->vx = -p->wall_dir * 3.0f;
		p->facing_left = p->wall_dir > 0;
		p->jump_held = true;
		p->wall_dir = 0;
		ev |= PLAYER_EV_JUMP;
	}
	// --- jump ---
	else if ((down & (KEY_A | KEY_X)) && p->on_ground) {
		p->vy = -(JUMP_VY + fabsf(p->vx) * JUMP_RUN_BONUS);
		p->on_ground = false;
		p->jump_held = true;
		ev |= PLAYER_EV_JUMP;
	}
	if (!(held & (KEY_A | KEY_X)))
		p->jump_held = false;

	// --- gravity ---
	float g = (p->vy < 0 && p->jump_held) ? GRAVITY_HOLD : GRAVITY;
	if (p->in_water) {
		p->vy += SWIM_GRAVITY;
		if (p->vy > SWIM_FALL_MAX) p->vy = SWIM_FALL_MAX;
		if (p->vy < -SWIM_STROKE * 1.3f) p->vy = -SWIM_STROKE * 1.3f;
	} else {
		p->vy += g;
		if (p->vy > FALL_MAX) p->vy = FALL_MAX;
	}

	// --- move X, stop at walls ---
	float nx = p->x + p->vx;
	int pushing = dir;
	if (nx < PLAYER_HALF_W) { nx = PLAYER_HALF_W; p->vx = 0; }
	if (nx > m->w * TILE_PX - PLAYER_HALF_W) { nx = m->w * TILE_PX - PLAYER_HALF_W; p->vx = 0; }
	if (coll_box_wall(m, nx, p->y, PLAYER_HALF_W, p->height)) {
		// slide up to the wall edge
		if (p->vx > 0)
			nx = (float)(fdiv24(nx + PLAYER_HALF_W) * TILE_PX) - PLAYER_HALF_W - 0.01f;
		else if (p->vx < 0)
			nx = (float)((fdiv24(nx - PLAYER_HALF_W) + 1) * TILE_PX) + PLAYER_HALF_W + 0.01f;
		if (coll_box_wall(m, nx, p->y, PLAYER_HALF_W, p->height))
			nx = p->x;
		p->vx = 0;
	}
	p->x = nx;

	// against a wall in the air, pushing into it: slide down it slowly
	p->wall_dir = 0;
	if (!p->on_ground && pushing != 0 && !p->in_water &&
	    coll_box_wall(m, p->x + pushing * 1.5f, p->y - 2.0f, PLAYER_HALF_W, p->height - 4.0f)) {
		p->wall_dir = pushing;
		if (p->vy > 2.0f)
			p->vy = 2.0f;
	}

	// --- move Y ---
	float ny = p->y + p->vy;
	if (p->vy >= 0) {
		float to = ny + (p->on_ground ? SNAP_DOWN : 0.0f);
		float best = -1.0f;
		const float probes[3] = { -PLAYER_HALF_W + 2, 0, PLAYER_HALF_W - 2 };
		for (int i = 0; i < 3; i++) {
			float s = coll_ground(m, p->x + probes[i], p->y, to);
			if (s >= 0 && (best < 0 || s < best))
				best = s;
		}
		if (best >= 0) {
			p->y = best;
			p->vy = 0;
			p->on_ground = true;
		} else {
			p->y = ny;
			p->on_ground = false;
		}
	} else {
		// rising: check the head
		p->on_ground = false;
		float head = ny - p->height;
		int ty = fdiv24(head);
		int hit_tx = -1;
		for (int i = -1; i <= 1; i++) {
			float px = p->x + i * (PLAYER_HALF_W - 2);
			int tx = fdiv24(px);
			if (is_wall(coll_type(m, tx, ty))) {
				// prefer the block nearest the centre
				if (hit_tx < 0 || i == 0)
					hit_tx = tx;
			}
		}
		if (hit_tx >= 0) {
			p->y = (float)((ty + 1) * TILE_PX) + p->height;
			p->vy = 0;
			int t = coll_type(m, hit_tx, ty);
			if (t == C_QBLOCK || t == C_BRICK) {
				p->bumped_tx = hit_tx;
				p->bumped_ty = ty;
				p->bump_timer = 8;
				ev |= PLAYER_EV_BUMP;
			}
		} else {
			p->y = ny;
		}
	}

	// --- coins ---
	{
		int tx0 = fdiv24(p->x - PLAYER_HALF_W);
		int tx1 = fdiv24(p->x + PLAYER_HALF_W - 0.01f);
		int ty0 = fdiv24(p->y - p->height);
		int ty1 = fdiv24(p->y - 0.01f);
		for (int ty = ty0; ty <= ty1; ty++)
			for (int tx = tx0; tx <= tx1; tx++)
				if (coll_type(m, tx, ty) == C_COIN) {
					m->cells[ty * m->w + tx] = C_EMPTY;
					p->coins++;
					ev |= PLAYER_EV_COIN;
				}
	}

	if (p->bump_timer > 0)
		p->bump_timer--;
	if (p->invuln > 0)
		p->invuln--;
	if (p->star > 0)
		p->star--;

	if (p->on_ground && fabsf(p->vx) > 0.1f)
		p->anim++;

	if (p->y > (float)(m->h * TILE_PX + 48)) {
		p->dead = true;
		ev |= PLAYER_EV_FELL;
	}
	return ev;
}
