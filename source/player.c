// NSMBW-3DS - player movement and tile collision.
//
// World units are pixels, 24 px per tile, y grows downwards. The player is a
// box PLAYER_HALF_W*2 wide and PLAYER_HEIGHT tall standing on the point (x, y).
// One step is one of the game's 60 frames a second.

#include <math.h>
#include <stddef.h>
#include "player.h"

// Movement, read out of the game's program (US disc). The game counts 16 units
// to a tile and 60 steps a second, y upwards; U turns its units into our pixels.
#define U 1.5f

typedef struct {
	float walk, mid, run;    // speeds: walking, half way, dashing
	float ground[9];         // acceleration on the ground, see ground_accel()
	float air[7];            // and in the air, see air_accel()
	float skid;              // turning round at speed
	float ice[9];            // as ground, on ice
	float ice_skid[2];       // up to mid, and faster
} MoveTable;

static const MoveTable MOVE[2] = {
	{ 1.5f, 2.25f, 3.0f,                                      // 0x802eeef0
	  { 0.035f, 0.05f, 0.07f, 0.1f, 0.1f, 0.03f, 0.06f, 0.029f, 0.021f },
	  { 0.0f, 0.08f, 0.03f, 0.06f, 0.029f, 0.021f, 0.09f },   // 0x802f5580
	  0.12f,
	  { 0.013f, 0.015f, 0.018f, 0.021f, 0.02f, 0.03f, 0.06f, 0.028f, 0.02f }, { 0.028f, 0.032f } },
	{ 2.0f, 3.25f, 4.0f,                                      // with a star
	  { 0.035f, 0.05f, 0.07f, 0.13f, 0.13f, 0.04f, 0.078f, 0.039f, 0.027f },
	  { 0.0f, 0.11f, 0.04f, 0.078f, 0.039f, 0.027f, 0.12f },
	  0.12f,
	  { 0.013f, 0.015f, 0.0245f, 0.027f, 0.06f, 0.04f, 0.078f, 0.038f, 0.026f }, { 0.038f, 0.042f } },
};

// Gravity by how fast he is rising: the first band whose limit he is above, else
// the last value (0x802eefe0).
static const float GRAV_LIMIT[5] = { 2.5f, 1.5f, 0.3f, -0.12f, -3.0f };
static const float GRAV_FREE[6]  = { -0.34f, -0.34f, -0.34f, -0.25f, -0.34f, -0.34f };
static const float GRAV_HELD[6]  = { -0.06f, -0.25f, -0.34f, -0.08f, -0.31f, -0.34f };
#define FALL_MAX      4.0f
// The mini's (0x802f5618): he floats.
static const float MINI_LIMIT[5] = { 2.5f, 1.5f, 0.0f, -2.0f, -2.0f };
static const float MINI_FREE[6]  = { -0.09f, -0.09f, -0.09f, -0.06f, -0.09f, -0.09f };
static const float MINI_HELD[6]  = { -0.04f, -0.06f, -0.09f, -0.06f, -0.09f, -0.09f };
#define MINI_JUMP     0.8125f    // of anyone else's jump
#define MINI_FALL     2.5f
#define MINI_SLIDE    0.75f      // down a wall

// On Yoshi (0x802ef074), and his treading the air (0x8014d070).
static const float YOSHI_HELD[6] = { -0.06f, -0.25f, -0.34f, -0.1f, -0.1f, -0.1f };
#define FLUTTER_FROM  -2.0f      // falling faster than this with the button down
#define FLUTTER_TO    2.4f       // until he rises like that
#define FLUTTER_SIDE  1.5f

// The propeller suit (0x8013c520 to 0x8013ca7c, numbers at 0x802f570c).
#define PROP_GROUND_T 38         // frames it lifts him from the ground, at 3 units
#define PROP_AIR_T    50         // and from the air, at 2.5
#define PROP_GRAVITY  0.1f       // on the way down
#define PROP_FALL     1.25f
#define PROP_FALL_SLOW 1.0f      // once it has nearly stopped turning
#define PROP_SPIN_T   100        // frames until then

// The penguin on his belly (0x8012b1d0, 0x8012b5b0).
#define BELLY_MAX     4.0f
#define BELLY_KEEP    30
#define BELLY_SPEED   0.9f       // he has to be walking at least this fast

#define JUMP_SPEED    3.628f
#define JUMP_THIRD    1.05f      // the third of three jumps in a row
#define CHAIN_FRAMES  8          // to jump again after landing
#define BOUNCE_HELD   4.128f     // off an enemy, holding jump
#define SKID_SPEED    2.5f       // from this fast, turning round is a skid

#define SLIDE_MAX     2.0f       // down a wall
#define SLIDE_LET_GO  15         // frames of pushing away before he lets go
#define KICK_VX       2.25f      // wall jump
#define KICK_VY       3.5f
#define KICK_LOCK_VY  0.75f      // he can't steer until he is slower than this
#define KICK_AGAIN    16         // frames before he can take hold of a wall again

#define POUND_HOLD    4          // frames Down has to be held in the air
#define POUND_UP_T    10         // he winds up, rising a unit a frame (the pose's length)
#define POUND_HANG_T  5
#define POUND_SPEED   6.0f
#define POUND_STEER   0.3f
#define POUND_LAND_T  20         // on the ground with Down held; 6 without
#define POUND_RISE_T  20

#define SPIN_JUMP     3.228f     // 0x80129460
#define TWIRL_T       13         // a turn at 5120 / 65536 a frame
#define TWIRL_AGAIN   30
#define BOLT_T         30               // one turn on a bolt (0x80129330)

#define SWIM_WALK     0.5625f
#define SWIM_SPEED    1.125f
#define SWIM_STROKE   1.0f       // each stroke adds this
#define SWIM_RISE     1.8f       // up to this
#define SWIM_KICKOFF  1.25f      // off the bottom
#define SWIM_SINK     1.5f
#define SWIM_SINK_HELD 0.5f
#define SWIM_LEAP     3.5f       // out of the water

#define PENGUIN_SWIM  1.6875f    // in every direction (0x80131990)
#define PENGUIN_WALK  0.84375f

#define STEP_UP   6.0f      // edges this small are walked over
#define SNAP_DOWN 8.0f      // stick to the ground when walking down slopes

static inline int fdiv24(float v) { return (int)floorf(v / TILE_PX); }

int coll_type(const CollMap *m, int tx, int ty)
{
	if (tx < 0 || tx >= m->w || ty < 0 || ty >= m->h)
		return C_EMPTY;
	int t = m->cells[ty * m->w + tx] & 0x0F;
	return t == C_RAIL ? C_EMPTY : t;
}

// What he stands on is made of, 0 for nothing special.
static int ground_kind(const CollMap *m, const Player *p)
{
	int ty = fdiv24(p->y + 2.0f);
	for (int i = 0; i < 3; i++) {
		int tx = fdiv24(p->x + (i == 0 ? 0.0f : i == 1 ? -PLAYER_HALF_W : PLAYER_HALF_W)), t = coll_type(m, tx, ty);
		if (t == C_SOLID || t == C_SLOPE || t == C_ONEWAY)
			return m->cells[ty * m->w + tx] >> 4 & 15;
		if (t != C_EMPTY && t != C_COIN)
			return 0;
	}
	return 0;
}

static const NetBox *moving_net(const CollMap *m, float x, float y)
{
	for (int i = 0; i < m->nnets; i++)
		if (fabsf(x - m->nets[i].x) < m->nets[i].hw && fabsf(y - m->nets[i].y) < m->nets[i].hh)
			return &m->nets[i];
	return NULL;
}

static bool net_at(const CollMap *m, float x, float y)
{
	return moving_net(m, x, y) || coll_type(m, fdiv24(x), fdiv24(y)) == C_FENCE;
}

static bool vine_at(const CollMap *m, float x, float y)
{
	return fabsf(x - m->vine_x) < 12.0f && y > m->vine_top && y < m->vine_bottom;
}

static bool spike(const CollMap *m, float x, float y, int way)
{
	int tx = fdiv24(x), ty = fdiv24(y);
	return coll_type(m, tx, ty) == C_SPIKE && m->cells[ty * m->w + tx] >> 8 == way;
}

static inline bool is_wall(int t)
{
	return t == C_SOLID || t == C_QBLOCK || t == C_BRICK || t == C_HARD || t == C_SPIKE;
}

// Surface y of tile (tx, ty) under world column px, or -1 if it has none.
static float tile_surface(const CollMap *m, int tx, int ty, float px, int *type_out)
{
	int t = coll_type(m, tx, ty);
	*type_out = t;
	if (is_wall(t))
		return (float)(ty * TILE_PX);
	if (t == C_ONEWAY)
		return (float)(ty * TILE_PX);
	if (t == C_SLOPE) {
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

Mover mover_tilted(float cx, float cy, float hw, float hh, float ang, float dx, float dy, float dang)
{
	float c = fabsf(cosf(ang)), s = fabsf(sinf(ang));
	float ex = hw * c + hh * s, ey = hw * s + hh * c;
	return (Mover){ .solid = true, .tilt = true, .cx = cx, .cy = cy, .hw = hw, .hh = hh, .ang = ang,
	                .dang = dang, .dx = dx, .dy = dy,
	                .x0 = cx - ex, .x1 = cx + ex, .top = cy - ey, .bottom = cy + ey };
}

// Not a plain box: its sides are not at x0 and x1 all the way down.
static bool shaped(const Mover *v) { return v->tilt || v->round; }

// Where column px goes into a tilted box and out of it again. walk: only if the
// face it goes in through is flat enough to stand on (50 degrees).
static bool tilt_span(const Mover *v, float px, float *top, float *bottom, bool walk)
{
	if (v->round) {                  // a wheel: the rim above and below
		float dx = px - v->cx;
		if (fabsf(dx) >= v->r * (walk ? 0.9f : 1.0f))
			return false;
		float h = sqrtf(v->r * v->r - dx * dx);
		*top = v->cy - h;
		if (bottom)
			*bottom = v->cy + h;
		return true;
	}
	float c = cosf(v->ang), s = sinf(v->ang), lo = 1e9f, hi = -1e9f, steep = 0;
	float kx[4], ky[4];
	for (int i = 0; i < 4; i++) {
		float a = (i == 0 || i == 3) ? -v->hw : v->hw, b = i < 2 ? -v->hh : v->hh;
		kx[i] = v->cx + a * c - b * s;
		ky[i] = v->cy + a * s + b * c;
	}
	for (int i = 0; i < 4; i++) {
		int j = (i + 1) & 3;
		float w = kx[j] - kx[i];
		if (fabsf(w) < 0.01f || (px - kx[i]) * (px - kx[j]) > 0)
			continue;
		float m = (ky[j] - ky[i]) / w, y = ky[i] + (px - kx[i]) * m;
		if (y < lo) {
			lo = y;
			steep = fabsf(m);
		}
		if (y > hi)
			hi = y;
	}
	if (hi < lo || (walk && steep > 1.19f))
		return false;
	*top = lo;
	if (bottom)
		*bottom = hi;
	return true;
}

// How far a tilted box reaches to each side between rows y0 and y1.
static bool tilt_sides(const Mover *v, float y0, float y1, float *left, float *right)
{
	Mover t = *v;                    // the same with x and y changed over
	t.cx = v->cy;
	t.cy = v->cx;
	t.ang = -v->ang;
	t.hw = v->hh;
	t.hh = v->hw;
	bool any = false;
	if (v->round && y0 < v->cy && y1 > v->cy) {      // the widest place is between the rows
		*left = v->cx - v->r;
		*right = v->cx + v->r;
		return true;
	}
	for (int i = 0; i <= 4; i++) {
		float l, r;
		if (!tilt_span(&t, y0 + (y1 - y0) * (float)i / 4, &l, &r, false))
			continue;
		if (!any || l < *left) *left = l;
		if (!any || r > *right) *right = r;
		any = true;
	}
	return any;
}

// The slots of a rolling hill (0x808b2280, 0x808afc50), in the game's units: how wide
// the rim is open, the walls inside, and the pipe's mouth they end at.
#define SLOT_WALL   16.0f
#define SLOT_THICK  14.0f
#define SLOT_FLOOR  48.0f
#define SLOT_TURN   (2.0f * 3.14159265f / 65536.0f)

static float slot_open(const Mover *v) { return (v->slots == 1 ? 560.0f : 736.0f) * 0.5f * SLOT_TURN; }

// The slot nearest to a direction from the middle (radians clockwise from the top).
static float slot_near(const Mover *v, float dir)
{
	float step = 2.0f * 3.14159265f / (float)v->slots;
	return v->ang + roundf((dir - v->ang) / step) * step;
}

// The pipe's mouth at the bottom of a slot, where it crosses column px.
static bool slot_floor(const Mover *v, float px, float *top)
{
	if (!v->round || !v->slots)
		return false;
	float dx = px - v->cx, depth = v->r - SLOT_FLOOR * U;
	if (fabsf(dx) > v->r * 0.9f)
		return false;
	float a = slot_near(v, asinf(dx / v->r)), c = cosf(a), s = sinf(a);
	if (c < 0.5f)
		return false;
	float along = (dx - depth * s) / c;
	if (fabsf(along) > (SLOT_WALL + 2.0f) * U)
		return false;
	*top = v->cy - depth * c + along * s;
	return true;
}

// Between the walls of a slot, below the rim: where they are at height y.
static bool slot_walls(const Mover *v, float px, float y, float *l, float *r)
{
	if (!v->round || !v->slots)
		return false;
	float dx = px - v->cx, up = v->cy - y;
	float a = slot_near(v, atan2f(dx, up)), c = cosf(a), s = sinf(a);
	float along = dx * c - up * s, out = dx * s + up * c;
	if (c < 0.5f || fabsf(along) >= SLOT_WALL * U || out > v->r - 2.0f * U || out < v->r - 80.0f * U)
		return false;
	*l = v->cx + (up * s - SLOT_WALL * U) / c;
	*r = v->cx + (up * s + SLOT_WALL * U) / c;
	return true;
}

// Height of a mover's top at column px; false if it does not reach there.
static bool mover_top(const Mover *v, float px, float *top)
{
	if (v->round) {
		float dx = px - v->cx;
		if (fabsf(dx) > v->r * 0.9f)     // too steep to stand on
			return false;
		if (v->slots) {
			float a = asinf(dx / v->r);
			if (fabsf(a - slot_near(v, a)) < slot_open(v))
				return false;
		}
		*top = v->cy - sqrtf(v->r * v->r - dx * dx);
		return true;
	}
	if (v->tilt)
		return tilt_span(v, px, top, NULL, true);
	*top = v->top + fmaxf(0, v->bevel - fminf(px - v->x0, v->x1 - px));
	return px >= v->x0 && px <= v->x1;
}

static bool map_box_wall(const CollMap *m, float x, float y, float half_w, float height);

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
	for (int i = 0; i < m->nmv; i++) {
		const Mover *v = &m->mv[i];
		float top;
		if (slot_floor(v, px, &top) && to_y >= top - 0.01f && from_y <= top + 8.0f && (best < 0 || top < best))
			best = top;
		if (!mover_top(v, px, &top) || to_y < top - 0.01f)
			continue;
		// from above only: compare with where it was before it moved, too
		float was = top - v->dy, lim = (was > top ? was : top) + (v->round || v->bevel > 0 ? 8.0f : v->tilt ? 8.0f + fabsf(v->dang) * v->hw : 4.0f);
		if (from_y <= lim && (best < 0 || top < best))
			best = top;
	}
	return best;
}

bool coll_carry(const CollMap *m, float *x, float *y, float half_w, float height)
{
	for (int i = 0; i < m->nmv; i++) {
		const Mover *v = &m->mv[i];
		float nx = *x, ny = *y, top;
		if (v->round) {
			// (as it was before it turned; one foot may still be on the rim)
			Mover was = *v;
			was.ang -= v->omega;
			bool rim = false;
			for (int k = -1; k <= 1 && !rim; k++)
				rim = mover_top(&was, *x + (float)k * 5.0f * U, &top) && fabsf(*y - top) <= 3.0f;
			bool in = !rim && slot_floor(&was, *x, &top) && fabsf(*y - top) <= 3.0f;
			if (!rim && !in)
				continue;
			if (!in) {                         // the ground beside it holds him, not the hill
				float g = coll_ground(&(CollMap){ m->cells, m->heights, m->w, m->h, NULL, 0 }, *x, *y - 1.0f, *y + 1.0f);
				if (g >= 0 && (!mover_top(&was, *x, &top) || g <= top + 0.5f))
					continue;
			}
			nx = *x + v->omega * (v->cy - *y);
			if (in ? slot_floor(v, nx, &top) : mover_top(v, nx, &top))
				ny = top;
		} else if (v->tilt) {                  // as it was, then turned with it
			Mover was = mover_tilted(v->cx - v->dx, v->cy - v->dy, v->hw, v->hh, v->ang - v->dang, 0, 0, 0);
			if (!mover_top(&was, *x, &top) || fabsf(*y - top) > 3.0f)
				continue;
			float rx = *x - was.cx, ry = *y - was.cy, c = cosf(v->dang), sn = sinf(v->dang);
			nx = v->cx + rx * c - ry * sn;
			ny = v->cy + rx * sn + ry * c;
			if (mover_top(v, nx, &top))
				ny = top;
		} else {
			if (*x + half_w <= v->x0 - v->dx || *x - half_w >= v->x1 - v->dx ||
			    fabsf(*y - (v->top - v->dy)) > 1.5f)
				continue;
			nx = *x + v->dx;
			ny = v->top;
		}
		if (ny > *y) {                          // where it meets the ground, not down into that
			float g = coll_ground(&(CollMap){ m->cells, m->heights, m->w, m->h, NULL, 0 }, nx, *y, ny);
			if (g >= 0)
				ny = g;
		}
		*y = ny;
		if (!map_box_wall(m, nx, ny, half_w, height))   // not into a wall
			*x = nx;
		return true;
	}
	return false;
}

bool coll_push(const CollMap *m, float *x, float *y, float half_w, float height)
{
	for (int i = 0; i < m->nmv; i++) {
		const Mover *v = &m->mv[i];
		float wl, wr;
		if (slot_walls(v, *x, *y - height * 0.5f, &wl, &wr)) {    // the walls take him along
			float nx = fmaxf(wl + half_w, fminf(wr - half_w, *x));
			if (!map_box_wall(m, nx, *y, half_w, height))
				*x = nx;
			continue;
		}
		if (!v->solid || *x + half_w <= v->x0 || *x - half_w >= v->x1 || *y <= v->top + STEP_UP ||
		    *y - height >= v->bottom)
			continue;
		if (shaped(v)) {
			float top, bot, l, r;
			if (mover_top(v, *x, &top) && *y <= top + STEP_UP)
				continue;                    // stands on it
			if (!tilt_sides(v, *y - height, *y - STEP_UP, &l, &r) || *x + half_w <= l || *x - half_w >= r)
				continue;
			bool over = tilt_span(v, *x, &top, &bot, false);
			if (over && bot - (*y - height) < 12.0f && bot > *y - height) {    // on the head
				float feet = bot + height;
				float g = coll_ground(&(CollMap){ m->cells, m->heights, m->w, m->h, NULL, 0 }, *x, *y, feet);
				if (g >= 0 && g < feet - STEP_UP)
					return true;
				*y = feet;
			} else {
				float nx = *x + half_w - l < r - (*x - half_w) ? l - half_w - 0.01f : r + half_w + 0.01f;
				if (map_box_wall(m, nx, *y, half_w, height))
					return true;
				*x = nx;
			}
			continue;
		}
		float left = *x + half_w - v->x0, right = v->x1 - (*x - half_w), up = v->bottom - (*y - height);
		if (v->dy > 0 && up <= left && up <= right) {        // it came down on the head
			float feet = v->bottom + height;
			float g = coll_ground(&(CollMap){ m->cells, m->heights, m->w, m->h, NULL, 0 }, *x, *y, feet);
			if (g >= 0 && g < feet - STEP_UP)
				return true;
			*y = feet;
		} else {
			float nx = left < right ? v->x0 - half_w - 0.01f : v->x1 + half_w + 0.01f;
			if (map_box_wall(m, nx, *y, half_w, height))
				return true;
			*x = nx;
		}
	}
	return false;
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
	if (!big || !p->big)
		player_set_form(p, big ? FORM_BIG : FORM_SMALL);
}

static float standing(const Player *p)
{
	return p->big || p->ride ? PLAYER_HEIGHT_BIG : player_mini(p) ? PLAYER_HEIGHT_MINI : PLAYER_HEIGHT;
}

void player_ride(Player *p, bool on)
{
	p->ride = on;
	p->mount_t = p->eat = 0;
	p->flutter = p->fluttered = p->crouch = p->belly = p->spin = false;
	p->pound = POUND_NONE;
	p->slide = SLIDE_NONE;
	p->prop = PROP_NONE;
	p->twirl = p->wall_dir = p->chain = 0;
	p->height = standing(p);
}

void player_set_form(Player *p, int form)
{
	if (form < 0 || form >= FORM_COUNT)
		form = FORM_SMALL;
	p->form = (u8)form;
	p->fire = form == FORM_FIRE;
	p->big = form != FORM_SMALL && form != FORM_MINI;
	p->crouch = p->belly = false;
	p->prop = PROP_NONE;
	p->height = standing(p);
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

static bool map_box_wall(const CollMap *m, float x, float y, float half_w, float height)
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

bool coll_box_wall(const CollMap *m, float x, float y, float half_w, float height)
{
	for (int i = 0; i < m->nmv; i++) {
		const Mover *v = &m->mv[i];
		float wl, wr;
		if (slot_walls(v, x, y - STEP_UP, &wl, &wr) && (x - half_w < wl || x + half_w > wr))
			return true;
		if (!v->solid || x + half_w <= v->x0 || x - half_w >= v->x1 || y - STEP_UP <= v->top ||
		    y - height >= v->bottom)
			continue;
		float top, l, r;
		if (!shaped(v))
			return true;
		if (!(mover_top(v, x, &top) && y <= top + STEP_UP + 2.0f) &&
		    tilt_sides(v, y - height, y - STEP_UP, &l, &r) && x + half_w > l && x - half_w < r)
			return true;
	}
	return map_box_wall(m, x, y, half_w, height);
}

float coll_walk(const CollMap *m, float *x, float y, float vx, float half_w, float height)
{
	if (vx == 0)
		return 0;
	// only what is in front stops it: something it already stands in, or that moved
	// up behind it, must not turn it round again on every frame
	float nx = *x + vx, half = half_w * 0.5f, dir = vx < 0 ? -1.0f : 1.0f;
	if (!coll_box_wall(m, nx + dir * half, y, half, height)) {
		*x = nx;
		return vx;
	}
	return coll_box_wall(m, *x - vx - dir * half, y, half, height) ? vx : -vx;   // shut in: waits
}

static float chase(float v, float target, float step)
{
	return v < target ? fminf(v + step, target) : fmaxf(v - step, target);
}

// The ground's slope under his feet, as the game sorts it: how much of his speed
// is left walking up it or down it (0x802ee978).
// 0 flat to 4 steep; *down: which way it goes down.
static int slope_kind(const CollMap *m, const Player *p, int *down)
{
	*down = 0;
	float l = coll_ground(m, p->x - 4.0f, p->y - 2.0f, p->y + 10.0f);
	float r = coll_ground(m, p->x + 4.0f, p->y - 2.0f, p->y + 10.0f);
	if (l < 0 || r < 0)
		return 0;
	float t = fabsf(r - l) / 8.0f;             // tan 7, 20.3, 35.8, 54.2 degrees
	int k = t < 0.123f ? 0 : t < 0.370f ? 1 : t < 0.721f ? 2 : t < 1.387f ? 3 : 4;
	*down = !k ? 0 : r > l ? 1 : -1;
	return k;
}

static float slope_factor(int kind, bool downhill)
{
	static const float down[5] = { 1.0f, 1.25f, 1.25f, 1.44f, 1.62f };
	static const float up[5]   = { 1.0f, 0.6875f, 0.6875f, 0.5f, 0.3f };
	return downhill ? down[kind] : up[kind];
}

// How fast his speed changes on a slope (0x8004bac0): with a direction held or
// sliding, and letting go.
static float slope_accel(int kind, bool downhill)
{
	static const float a[5][2] = { { 0.1f, 0.03f }, { 0.04f, 0.03f }, { 0.05f, 0.045f }, { 0.07f, 0.12f }, { 0.17f, 0.17f } };
	return a[kind][!downhill];
}

static float slope_rest(int kind, bool downhill)
{
	static const float a[5][2] = { { 0.035f, 0.035f }, { 0.0315f, 0.046f }, { 0.028f, 0.06f }, { 0.021f, 0.123f }, { 0.014f, 0.175f } };
	return a[kind][!downhill];
}

// Is what he stands on part of the course's own ground, a slope?
static bool on_slope(const CollMap *m, const Player *p)
{
	int tx = fdiv24(p->x);
	return coll_type(m, tx, fdiv24(p->y + 1.0f)) == C_SLOPE || coll_type(m, tx, fdiv24(p->y - 1.0f)) == C_SLOPE;
}

// Sliding down slopes on his behind (0x800481c0, 0x80048630). Down on any slope starts
// it. It goes on while the slope does, holds its speed for a moment and in the air, and
// runs out on the flat. Walking off on the flat, pushing uphill or Up ends it.
#define SLIDE_SPEED 4.0f
#define SLIDE_KEEP  3            // frames on the flat before it slows down
#define SLIDE_STAND_T 20         // getting up (the pose's length)
static float slide(Player *p, u32 held, u32 down, float v, int dir, int slope, int downhill, bool ice)
{
	bool low = held & (KEY_DOWN | KEY_CPAD_DOWN);
	if (p->slide != SLIDE_GO) {                // it is over: he gets up, or stays down
		if (++p->slide_t >= SLIDE_STAND_T || dir || !p->on_ground || p->slide == SLIDE_STOOP)
			p->slide = SLIDE_NONE;
		return p->slide ? chase(v, 0, 0.09f) : v;
	}
	if (!p->on_ground) {
		if (down & (KEY_LEFT | KEY_CPAD_LEFT | KEY_RIGHT | KEY_CPAD_RIGHT | KEY_UP | KEY_CPAD_UP))
			p->slide = SLIDE_NONE;
		return v;
	}
	int press = (down & (KEY_RIGHT | KEY_CPAD_RIGHT) ? 1 : 0) - (down & (KEY_LEFT | KEY_CPAD_LEFT) ? 1 : 0);
	if ((held & (KEY_UP | KEY_CPAD_UP)) || (!low && (slope ? press == -downhill : dir != 0))) {
		p->slide = SLIDE_NONE;
		return v;
	}
	if (slope) {
		p->slide_t = SLIDE_KEEP;
		float a = slope_accel(slope, v * (float)downhill >= 0);
		if (dir)
			a *= dir == downhill ? 1.1f : 0.9f;
		p->facing_left = downhill < 0;
		return chase(v, SLIDE_SPEED * (float)downhill, a);
	}
	if (p->slide_t > 0)
		p->slide_t--;
	else if (fabsf(v) < 1.1f) {
		p->slide = low ? SLIDE_STOOP : SLIDE_STAND;
		if (low)
			v = 0;
	}
	return chase(v, 0, ice ? 0.09f * 0.375f : 0.09f);
}

// Does the slide on his belly end? A push the other way, Up, or too slow to go on.
static bool belly_over(const Player *p, u32 held, u32 down)
{
	u32 back = p->facing_left ? KEY_RIGHT | KEY_CPAD_RIGHT : KEY_LEFT | KEY_CPAD_LEFT;
	return p->form != FORM_PENGUIN || p->in_water || p->climb || p->carry ||
	       (p->on_ground && ((down & back) || (held & (KEY_UP | KEY_CPAD_UP)) ||
	                         (p->belly_t == 0 && fabsf(p->vx) < 0.5f * U)));
}

static float belly(Player *p, float v, int dir, int slope, int downhill, bool slick)
{
	if (!p->on_ground)
		return v;
	if (slope) {
		p->belly_t = BELLY_KEEP;
		v = chase(v, BELLY_MAX * (float)downhill, slope_accel(slope, v * (float)downhill >= 0) * 1.2f);
		if (v != 0)
			p->facing_left = v < 0;
		return v;
	}
	if (p->belly_t > 0) {
		p->belly_t--;
		return v;
	}
	float stop = slick ? 0.005f : 0.01f;
	if (dir && v * (float)dir < 0)
		stop *= 4.0f;
	return chase(v, 0, stop);
}

// How fast his speed changes on the ground (0x8004bc80), v in the game's units.
static float ground_accel(const MoveTable *t, float v, float target, int dir, bool dash, bool ice)
{
	const float *a = ice ? t->ice : t->ground;
	float s = fabsf(v);
	if (ice && dir == 0 && s < 0.5f)
		return 0.004f;
	if (s > t->run)
		return 0.75f;
	if (dir == 0)
		return s < t->walk ? a[1] : a[0];
	if (v * (float)dir < 0)
		return a[3];
	if (s < 0.5f)
		return a[4];
	if (s < t->walk)
		return dash ? a[6] : a[5];
	if (s < t->mid)
		return fabsf(target) < t->mid ? a[0] : a[7];
	return fabsf(target) < t->mid ? a[0] : a[8];
}

// The same in the air (0x8004c310): letting go keeps all of his speed.
static float air_accel(const MoveTable *t, float v, int dir, bool dash)
{
	const float *a = t->air;
	float s = fabsf(v);
	if (dir == 0)
		return a[0];
	if (v * (float)dir < 0)
		return a[6];
	if (s < 0.5f)
		return a[1];
	if (s < t->walk)
		return dash ? a[3] : a[2];
	return s < t->mid ? a[4] : a[5];
}

static float gravity(float vy, bool held, bool mini, bool ride)
{
	const float *g = ride && held ? YOSHI_HELD : mini ? held ? MINI_HELD : MINI_FREE : held ? GRAV_HELD : GRAV_FREE;
	const float *limit = mini ? MINI_LIMIT : GRAV_LIMIT;
	for (int i = 0; i < 5; i++)
		if (vy > limit[i])
			return g[i];
	return g[5];
}

bool player_leap_in(Player *p)
{
	float up = -p->vy / U;
	up += gravity(up, true, player_mini(p), false);
	p->vy = -up * U;
	p->x += p->vx;
	p->y += p->vy;
	return up > 0;
}

static void take_off(Player *p, float speed)
{
	p->spin = false;
	p->pound = POUND_NONE;
	p->twirl = p->down_t = 0;
	p->vy = -speed * U * (player_mini(p) && !p->ride ? MINI_JUMP : 1.0f);
	p->flutter = p->fluttered = false;
	p->slide = SLIDE_NONE;
	p->prop = PROP_NONE;
	p->on_ground = false;
	p->jumped = true;
	p->thrown = SPRUNG_NONE;
	p->skid = false;
}

void player_spring(Player *p, float speed, int how)
{
	take_off(p, speed);
	p->vy = -speed * U;
	p->thrown = (u8)how;
	p->chain = 0;
	p->wall_dir = 0;
	p->wall_lock = false;
}

void player_bounce(Player *p)
{
	take_off(p, p->jump_btn ? BOUNCE_HELD : JUMP_SPEED);
	p->chain = 0;
	p->wall_dir = 0;
	p->wall_lock = false;
}

// Is there a wall at column px beside him? His sides reach from 4 units above his
// feet to 19 (11 when small); what is higher or lower does not stop him.
static bool side_hit(const CollMap *m, const Player *p, float px, float *left, float *right)
{
	float y1 = p->y - 4.0f * U - 0.01f, y0 = p->y - (p->big || p->ride ? p->crouch || p->belly ? 11.0f : 19.0f : player_mini(p) ? 7.0f : 11.0f) * U;
	int tx = fdiv24(px);
	for (int ty = fdiv24(y0); ty <= fdiv24(y1); ty++)
		if (is_wall(coll_type(m, tx, ty))) {
			*left = (float)(tx * TILE_PX);
			*right = *left + TILE_PX;
			return true;
		}
	for (int i = 0; i < m->nmv; i++) {
		const Mover *v = &m->mv[i];
		float wl, wr;
		if (slot_walls(v, p->x, y1, &wl, &wr) && (px <= wl || px >= wr)) {
			*left = px <= wl ? wl - SLOT_THICK * U : wr;
			*right = *left + SLOT_THICK * U;
			return true;
		}
		if (v->tilt && px > v->x0 && px < v->x1 && y1 > v->top && y0 < v->bottom) {
			float top;
			if ((mover_top(v, p->x, &top) && p->y <= top + 8.0f) || !tilt_sides(v, y0, y1, left, right) ||
			    px <= *left || px >= *right)
				continue;
			return true;
		}
		if (v->solid && !shaped(v) && px > v->x0 && px < v->x1 && y1 > v->top && y0 < v->bottom) {
			*left = v->x0;
			*right = v->x1;
			return true;
		}
	}
	return false;
}

// On a net or a vine (0x80132a80): both ways on a net, a vine is slow to the side.
static void climb(Player *p, const CollMap *m, u32 held, int dir, bool dash)
{
	bool vine = p->climb == CLIMB_VINE;
	bool up = held & (KEY_UP | KEY_CPAD_UP), down = held & (KEY_DOWN | KEY_CPAD_DOWN);
	float y = vine ? (dash ? 1.5f : 1.0f) : dash ? 0.625f : 0.5f;
	float x = vine ? (up || down ? 0 : dash ? 0.7f : 0.5f) : dash ? 0.625f : 0.5f;
	p->vy = 0;
	if (up && (vine ? vine_at(m, p->x, p->y - p->height) : net_at(m, p->x, p->y - p->height)))        // no further than the hands reach
		p->vy = -y * U;
	else if (down && !up)
		p->vy = y * U;
	p->vx = (float)dir * x * U;
	p->wall_dir = 0;
	p->skid = false;
}

void player_hands(const Player *p, float *x, float *y)
{
	float s = p->big ? 1.5f : player_mini(p) ? 0.45f : 0.75f;   // small Mario's are half as high up
	*x = p->x + (p->facing_left ? -7.5f : 7.5f) * s;
	*y = p->y - 16.6f * s;
}

// Ducking, and up again where there is room.
static void set_crouch(Player *p, const CollMap *m, bool on)
{
	bool mini = player_mini(p);
	float tall = standing(p);
	if (!on && p->crouch && coll_box_wall(m, p->x, p->y, PLAYER_HALF_W * 0.5f, tall))
		return;
	p->crouch = on;
	p->height = !on ? tall : p->ride ? PLAYER_CROUCH_RIDE : p->big ? PLAYER_CROUCH_BIG : mini ? PLAYER_CROUCH_MINI : PLAYER_CROUCH;
}

// The ground pound (0x80049050 to 0x80049880): up a little, a moment's rest, then
// straight down. Down has to be pressed in the air and held; Up calls it off.
static u32 pound(Player *p, u32 held)
{
	bool down = held & (KEY_DOWN | KEY_CPAD_DOWN);
	p->pound_t++;
	switch (p->pound) {
	case POUND_UP:
		if (p->pound_t >= POUND_UP_T)
			p->pound = POUND_HANG, p->pound_t = 0;
		break;
	case POUND_HANG:
		if (p->pound_t >= POUND_HANG_T)
			p->pound = POUND_FALL, p->pound_t = 0;
		break;
	case POUND_FALL:
		if (held & (KEY_UP | KEY_CPAD_UP))
			p->pound = POUND_NONE;
		else if (p->on_ground) {
			p->pound = POUND_DOWN;
			p->pound_t = 0;
			return PLAYER_EV_LAND;
		}
		break;
	case POUND_DOWN:
		if (p->pound_t >= POUND_LAND_T && down)
			p->pound = POUND_NONE;       // stays down
		else if (p->pound_t >= 6 && !down)
			p->pound = POUND_RISE, p->pound_t = 0;
		break;
	case POUND_RISE:
		if (p->pound_t >= POUND_RISE_T)
			p->pound = POUND_NONE;
		break;
	}
	if (p->pound >= POUND_DOWN && !p->on_ground)
		p->pound = POUND_NONE;
	return 0;
}

int player_ground(const Player *p, const CollMap *m) { return ground_kind(m, p); }

static u32 step(Player *p, CollMap *m, u32 held, u32 down)
{
	u32 ev = 0;
	p->bumped_mover = p->pounded_mover = 0;
	if (p->dead)
		return 0;

	const MoveTable *t = &MOVE[p->star > 0];
	bool dash = (held & (KEY_B | KEY_Y)) != 0;
	p->dash = dash;
	if (p->throw_t > 0 && ++p->throw_t > THROW_FRAMES)
		p->throw_t = 0;
	if (p->carry && !dash && p->throw_t == 0)
		p->throw_t = 1;
	bool btn = (held & (KEY_A | KEY_X)) != 0, press = (down & (KEY_A | KEY_X)) != 0;
	int dir = 0;
	if (held & (KEY_LEFT | KEY_CPAD_LEFT)) dir -= 1;
	if (held & (KEY_RIGHT | KEY_CPAD_RIGHT)) dir += 1;
	p->jump_btn = btn;
	float v = p->vx / U;               // the game's units from here on
	float belt = 0;                    // carried along by what he stands on
	bool mini = player_mini(p) && !p->ride, penguin = p->form == FORM_PENGUIN && !p->ride;
	int kind = p->on_ground ? ground_kind(m, p) : 0;
	bool icy = kind == GROUND_ICE;
	if (penguin && icy && !p->belly)           // his feet hold
		kind = 0;
	int downhill = 0, slope = p->on_ground ? slope_kind(m, p, &downhill) : 0;

	if (p->chain_timer > 0)
		p->chain_timer--;
	if (p->wall_wait > 0)
		p->wall_wait--;
	if (p->on_ground || p->in_water || -p->vy / U < KICK_LOCK_VY)
		p->wall_lock = false;

	// --- nets ---
	if (p->climb == CLIMB_NET) {
		const NetBox *n = moving_net(m, p->x, p->y - p->height * 0.5f);
		if (n) {
			p->x += n->dx;
			p->y += n->dy;
		}
	}
	bool on_vine = vine_at(m, p->x, p->y - p->height * 0.5f);
	bool on_net = on_vine || net_at(m, p->x, p->y - p->height * 0.5f);
	if (p->climb && (!on_net || p->in_water || (p->on_ground && !(held & (KEY_UP | KEY_CPAD_UP)))))
		p->climb = CLIMB_NONE;
	if (!p->climb && !p->ride && on_net && !p->in_water && (held & (KEY_UP | KEY_CPAD_UP)) && p->vy >= 0 && !p->wall_dir) {
		p->climb = on_vine ? CLIMB_VINE : CLIMB_NET;
		p->jumped = p->wall_lock = false;
		p->chain = 0;
	}

	// --- ground pound, ducking, spins ---
	const u32 DOWN = KEY_DOWN | KEY_CPAD_DOWN;
	bool loose = !p->on_ground && !p->in_water && !p->climb && !p->wall_dir;
	if (!loose)
		p->down_t = 0;
	else if (down & DOWN)
		p->down_t = 1;
	else if (p->down_t && dir == 0 && (held & DOWN))
		p->down_t++;
	else if (!(held & DOWN))
		p->down_t = 0;
	if (p->in_water || p->climb || p->wall_dir)
		p->pound = POUND_NONE, p->spin = false, p->twirl = 0;
	if (p->prop && (p->on_ground || p->in_water || p->climb || p->wall_dir || p->carry))
		p->prop = PROP_NONE;
	if (p->on_ground || p->in_water || p->climb || p->wall_dir)
		p->prop_used = false;
	if (p->belly && belly_over(p, held, down))
		p->belly = false;
	if (!p->belly && penguin && p->on_ground && !p->in_water && !p->pound && !p->carry && !p->slide &&
	    (held & DOWN) && ((slope && on_slope(m, p)) || ((held & (KEY_B | KEY_Y)) && fabsf(v) >= BELLY_SPEED))) {
		p->belly = true;
		p->belly_t = BELLY_KEEP;
		if (slope)
			p->facing_left = downhill < 0;
		p->skid = false;
		float s = fabsf(v), d = p->facing_left ? -1.0f : 1.0f;
		v = fmaxf(-BELLY_MAX, fminf(BELLY_MAX, v + d * fmaxf(0.5f, fminf(1.0f, 0.2f + s / t->walk))));
		ev |= PLAYER_EV_BELLY;
	}
	if (p->belly)
		p->down_t = 0;
	if (p->pound)
		ev |= pound(p, held);
	else if (p->prop && loose && (held & DOWN)) {     // the drill
		if (p->prop == PROP_DOWN) {
			p->prop = PROP_DRILL;
			p->pound = POUND_FALL;
			p->pound_t = p->down_t = 0;
			ev |= PLAYER_EV_POUND;
		}
	} else if (loose && !p->prop && p->down_t > POUND_HOLD && !p->carry) {
		p->pound = POUND_UP;
		p->pound_t = p->twirl = p->down_t = 0;
		p->spin = p->jumped = p->wall_lock = false;
		p->chain = 0;
		ev |= PLAYER_EV_POUND;
	}
	if (p->on_ground) {
		p->spin = false;
		p->twirl = 0;
		bool low = !p->in_water && ((held & DOWN) || p->pound == POUND_DOWN);
		if (low && slope && !p->pound && !p->carry && !p->slide && !p->belly && !mini && !penguin && on_slope(m, p)) {
			p->slide = SLIDE_GO;
			p->facing_left = downhill < 0;
			p->skid = false;
		}
		set_crouch(p, m, low || p->slide == SLIDE_GO || p->belly);
	} else if (p->crouch && !p->slide && !p->belly && !(p->jumped && (held & DOWN))) {
		set_crouch(p, m, false);               // a crouching jump stays low
	}
	if (p->in_water || p->climb || p->wall_dir || p->pound || p->carry)
		p->slide = SLIDE_NONE;
	if (p->climb != CLIMB_NET)
		p->punch = 0;
	int steer = dir;
	if (p->crouch && p->on_ground && !p->belly)
		dir = 0;
	if (p->twirl > 0)
		p->twirl--;
	if (p->twirl_wait > 0)
		p->twirl_wait--;
	if ((down & KEY_R) && p->form == FORM_PROPELLER && !p->prop_used && !p->carry && !p->pound && !p->in_water &&
	    !p->climb && !p->wall_dir && !(p->on_ground && p->on_bolt)) {
		bool ground = p->on_ground;
		set_crouch(p, m, false);
		take_off(p, 0.5f);
		if (!ground)
			p->vy = fminf(p->vy, 0);
		p->jumped = p->wall_lock = false;
		p->chain = 0;
		p->prop = PROP_UP;
		p->prop_air = !ground;
		p->prop_t = ground ? PROP_GROUND_T : PROP_AIR_T;
		p->prop_used = true;
		p->climb = CLIMB_NONE;
		p->twirl_wait = TWIRL_AGAIN;
		down &= ~KEY_R;
		loose = true;
		ev |= PLAYER_EV_PROP;
	} else if ((down & KEY_R) && p->prop == PROP_DOWN) {
		p->prop_t = 0;                         // round it goes again
		down &= ~KEY_R;
		ev |= PLAYER_EV_RESPIN;
	}
	if ((down & KEY_R) && loose && !p->carry && !p->pound && !p->spin && !p->prop && !p->belly && p->twirl_wait == 0) {
		p->twirl = TWIRL_T;
		p->twirl_wait = TWIRL_AGAIN;
		ev |= PLAYER_EV_TWIRL;
	}
	if ((p->pound && p->pound < POUND_RISE) || p->prop)
		press = false;

	// --- jumps ---
	if (p->bolt_t > 0 && (--p->bolt_t == 0 || !p->on_ground))
		p->bolt_t = 0;
	if ((down & KEY_R) && p->on_ground && p->on_bolt && !p->carry && !p->pound) {
		p->bolt_t = BOLT_T;                    // he turns with it instead of jumping
		v = 0;
		ev |= PLAYER_EV_TWIRL;
	} else if ((down & KEY_R) && p->on_ground && !p->carry && !p->in_water && !p->crouch && !p->pound && !p->prop) {
		take_off(p, SPIN_JUMP);
		p->spin = true;
		p->chain = 0;
		ev |= PLAYER_EV_SPIN;
	} else if (p->climb && press) {
		p->climb = CLIMB_NONE;
		take_off(p, JUMP_SPEED);
		v = 0;
		ev |= PLAYER_EV_JUMP;
	} else if (p->climb) {
		;
	} else if (p->at_surface && !p->on_ground && press) {
		take_off(p, SWIM_LEAP);
		ev |= PLAYER_EV_JUMP;
	} else if (p->in_water && penguin && (!p->on_ground || (held & (KEY_UP | KEY_CPAD_UP)))) {
		if (p->on_ground)                      // off the bottom
			p->vy = -0.5f * U, p->on_ground = false;
		p->wall_dir = 0;                       // he steers up and down instead
	} else if (p->in_water) {
		if (press && p->on_ground) {
			p->vy = -SWIM_KICKOFF * U;
			p->on_ground = false;
			ev |= PLAYER_EV_JUMP;
		} else if (press) {
			p->vy = fmaxf(p->vy - SWIM_STROKE * U, -SWIM_RISE * U);
			ev |= PLAYER_EV_JUMP;
		}
		p->wall_dir = 0;
	} else if (p->wall_dir != 0 && press) {
		take_off(p, KICK_VY);
		v = -(float)p->wall_dir * KICK_VX;
		p->facing_left = p->wall_dir > 0;
		p->wall_dir = 0;
		p->wall_lock = true;
		p->wall_wait = KICK_AGAIN;
		p->chain = 0;
		ev |= PLAYER_EV_JUMP;
	} else if (p->on_ground && press && p->belly) {
		take_off(p, fmaxf(3.0f, fminf(3.627f, 3.0f + (fabsf(v) - 1.5f) * 0.6f)));
		p->chain = 0;                          // and stays on his belly
		ev |= PLAYER_EV_JUMP;
	} else if (p->on_ground && press) {
		// faster running jumps higher (0x80127470); three in a row at full
		// speed, and the third goes higher still
		float s = fabsf(v), speed = JUMP_SPEED;
		speed += s >= t->run ? 0.3f : s < 0.7f ? 0.0f : s < 1.5f ? 0.18f : s < 2.8f ? 0.24f : 0.3f;
		if (p->chain_timer == 0 || s < 3.0f || p->ride)
			p->chain = 0;
		if (p->chain == 2)
			speed *= JUMP_THIRD;
		if (p->wet)
			speed = 2.3f + (p->at_surface ? 1.2f : 0);
		take_off(p, speed);
		ev |= PLAYER_EV_JUMP;
	}
	p->jump_held = btn && p->jumped && p->vy < 0;

	// --- along the ground, through the air, through water ---
	if (p->belly) {
		v = belly(p, v, steer, slope, downhill, icy || kind == GROUND_SNOW || p->on_water);
	} else if (p->prop && p->prop != PROP_DRILL) {
		// steering in the air: quicker while it lifts him; let go, his speed stays (0x8013c3f0)
		float top = p->prop == PROP_UP ? 2.5f : 1.5f;
		if (dir) {
			p->facing_left = dir < 0;
			v = chase(v, (float)dir * top, p->prop == PROP_UP ? 0.08f : v * (float)dir < 0 ? 0.11f : 0.07f);
		} else if (fabsf(v) > top) {
			v = chase(v, v < 0 ? -top : top, 0.05f);
		}
	} else if (p->slide) {
		v = slide(p, held, down, v, steer, slope && on_slope(m, p) ? slope : 0, downhill, kind == GROUND_ICE);
	} else if (p->pound) {
		v = p->pound == POUND_FALL ? chase(v, (float)dir * POUND_STEER, 0.1f) : 0;
	} else if (p->climb) {
		if (p->punch || (p->climb == CLIMB_NET && (down & (KEY_B | KEY_Y)))) {
			p->vx = p->vy = 0;                 // hits what is on the net, hanging still
			if (++p->punch > PUNCH_T)
				p->punch = 0;
		} else {
			climb(p, m, held, dir, dash);
		}
		v = p->vx / U;
	} else if (p->wall_dir != 0) {
		v = (float)p->wall_dir;            // holding on
		p->wall_away = dir == -p->wall_dir ? p->wall_away + 1 : 0;
		if (p->wall_away >= SLIDE_LET_GO) {
			p->wall_dir = 0;
			v = 0;
		}
	} else if (p->in_water && penguin) {
		float target = (float)dir * (p->on_ground ? PENGUIN_WALK : PENGUIN_SWIM);
		v = chase(v, target, dir == 0 ? 0.015625f : v * target < 0 || fabsf(v) > fabsf(target) ? 0.0625f : 0.0546875f);
		if (dir)
			p->facing_left = dir < 0;
	} else if (p->in_water) {
		float target = (float)dir * (p->on_ground ? SWIM_WALK : SWIM_SPEED), acc, s = fabsf(v);
		if (v * target < 0)
			acc = 0.017f;
		else if (s > fabsf(target))
			acc = p->on_ground ? 0.05f : 0.017f;
		else
			acc = 0.025f;
		v = chase(v, target, acc);
		if (dir)
			p->facing_left = dir < 0;
	} else if (p->on_ground) {
		if (dir && v * (float)dir < 0 && fabsf(v) >= SKID_SPEED)
			p->skid = true;
		if (!dir || v * (float)dir >= 0)
			p->skid = false;
		float target = (float)dir * (dash ? t->run : t->walk);
		if (dir)
			target *= slope_factor(slope, dir == downhill) * (p->wet ? 0.5f : 1.0f);
		bool ice = kind == GROUND_ICE;
		float skid = !ice ? t->skid : t->ice_skid[fabsf(v) >= t->mid];
		float a = p->skid ? skid : ground_accel(t, v, target, dir, dash, ice);
		if (slope && !p->skid) {
			bool along = v >= 0 ? downhill > 0 : downhill < 0;
			a = !dir ? slope_rest(slope, along) : v * (float)dir < 0 ? t->ground[3] :
			    slope_accel(slope, along) * (dir == downhill ? 1.1f : 0.9f);
		}
		v = chase(v, target, a);
		belt = kind == GROUND_BELT_RIGHT ? 0.5f : kind == GROUND_BELT_LEFT ? -0.5f : 0;
		if (dir)
			p->facing_left = dir < 0;
	} else if (p->flutter) {
		v = chase(fmaxf(-FLUTTER_SIDE, fminf(FLUTTER_SIDE, v)), (float)dir * FLUTTER_SIDE, dir ? 0.05f : 0);
		if (dir)
			p->facing_left = dir < 0;
	} else if (!p->wall_lock) {
		float s = fabsf(v), target = 0;
		if (dir)
			target = (float)dir * (dash || s >= t->run ? t->run : s > t->walk ? s : t->walk);
		v = chase(v, target, air_accel(t, v, dir, dash));
		v = fmaxf(-t->run, fminf(t->run, v));
		if (dir)
			p->facing_left = dir < 0;
	}
	p->vx = v * U;

	// --- up and down ---
	float up = -p->vy / U;
	if (p->climb) {
		;
	} else if (p->pound == POUND_UP || p->pound == POUND_HANG) {
		up = p->pound == POUND_UP ? 1.0f : 0.0f;
	} else if (p->pound == POUND_FALL) {
		up = -POUND_SPEED;
	} else if (p->prop == PROP_UP) {
		up = p->prop_air ? chase(up, 2.5f, 1.0f) : chase(up, 3.0f, 0.7f);
		if (--p->prop_t <= 0)
			p->prop = PROP_DOWN, p->prop_t = 0;
	} else if (p->prop == PROP_DOWN) {
		p->prop_t++;
		up = fmaxf(up - PROP_GRAVITY, p->prop_t < PROP_SPIN_T ? -PROP_FALL_SLOW : -PROP_FALL);
	} else if (p->in_water && penguin && !p->on_ground) {
		int rise = (held & (KEY_UP | KEY_CPAD_UP) ? 1 : 0) - (held & (KEY_DOWN | KEY_CPAD_DOWN) ? 1 : 0);
		if (btn && !rise)
			rise = 1;
		up = chase(fmaxf(up, -PENGUIN_SWIM), (float)rise * PENGUIN_SWIM, rise ? 0.0546875f : 0.015625f);
	} else if (p->flutter) {
		up += up > -1.0f ? 0.07f : 0.2f;
		if (!btn || up > FLUTTER_TO)
			p->flutter = false;
	} else if (p->twirl > 0 && up < 0) {   // it holds him up (0x80127c74)
		up = chase(up, 0, fminf(fmaxf(-0.15f * up, 0.1f), 1.0f));
	} else if (p->in_water) {
		if (up < -SWIM_SINK)               // he hits the water
			up = -SWIM_SINK;
		float target = btn ? -SWIM_SINK_HELD : -SWIM_SINK;
		up = chase(up, target, up >= 0 ? 0.0429688f : up >= target ? 0.0273438f : 0.09375f);
	} else {
		if (p->on_ground)
			p->thrown = SPRUNG_NONE;
		bool light = p->thrown ? p->thrown == SPRUNG_JUMP : btn || p->spin;
		up += gravity(up, light && !p->on_ground, mini, p->ride) * (p->wet ? 0.3f : 1.0f);
		if (p->wet)
			up = fmaxf(up, -SWIM_SINK);
		up = fmaxf(up, p->wall_dir ? mini ? -MINI_SLIDE : -SLIDE_MAX : mini ? -MINI_FALL : -FALL_MAX);
	}
	if (p->ride && p->jumped && btn && !p->on_ground && !p->wet && !p->pound && !p->fluttered && up < FLUTTER_FROM)
		p->flutter = p->fluttered = true;
	p->vy = -up * U;

	// --- move X, stop at walls ---
	const float side = 8.0f * U;
	float nx = p->x + p->vx + belt * U, wl, wr;
	if (nx < side) { nx = side; p->vx = 0; }
	if (nx > m->w * TILE_PX - side) { nx = m->w * TILE_PX - side; p->vx = 0; }
	int touch = 0;
	if (side_hit(m, p, nx + side, &wl, &wr) && !side_hit(m, p, p->x, &(float){0}, &(float){0})) {
		nx = wl - side;
		touch = 1;
		if (p->vx > 0) p->vx = 0;
	}
	if (side_hit(m, p, nx - side - 0.01f, &wl, &wr) && !side_hit(m, p, p->x, &(float){0}, &(float){0})) {
		nx = wr + side + 0.01f;
		if (!touch || dir < 0)
			touch = -1;
		if (p->vx < 0) p->vx = 0;
	}
	p->x = nx;
	if (p->belly && touch)                     // up he gets
		p->belly = false;

	// falling against a wall and pushing into it: he takes hold and slides
	if (p->wall_dir != 0) {
		if (touch != p->wall_dir)
			p->wall_dir = 0;
	} else if (!p->on_ground && !p->in_water && !p->climb && dir != 0 && touch == dir && p->vy > 0 && p->wall_wait == 0 && !p->belly && !p->ride && p->prop != PROP_DRILL) {
		p->wall_dir = dir;
		p->wall_away = 0;
		p->facing_left = dir < 0;
		p->vy = fminf(p->vy, SLIDE_MAX * U);
	}

	// --- move Y ---
	float ny = p->y + p->vy;
	if (p->vy >= 0) {
		float to = ny + (p->on_ground ? SNAP_DOWN : 0.0f);
		float best = -1.0f;
		const float probes[3] = { -5.0f * U, 0, 4.0f * U };     // his feet
		for (int i = 0; i < 3; i++) {
			float s = coll_ground(m, p->x + probes[i], p->y, to);
			if (s >= 0 && (best < 0 || s < best))
				best = s;
		}
		// on a slope he stands with his middle, not on the higher foot
		float mid = coll_ground(m, p->x, p->y, to + (p->on_ground ? 8.0f : 0.0f));
		if (mid >= 0 && best >= 0 && coll_type(m, fdiv24(p->x), fdiv24(mid + 0.5f)) == C_SLOPE)
			best = mid;
		// a running mini and a sliding penguin stay on top of the water
		p->on_water = p->glide_y > 0 && p->y <= p->glide_y + 2.0f && to >= p->glide_y && (best < 0 || best > p->glide_y) &&
		              ((mini && fabsf(p->vx) > 0.3f * U) || (p->belly && fabsf(p->vx) > 1.5f * U)) && !p->pound;
		if (p->on_water)
			best = p->glide_y;
		if (best >= 0 && p->pound == POUND_FALL) {     // what he lands on may give way
			for (int i = 1; i < 4; i++) {
				int tx = fdiv24(p->x + probes[i % 3]), ty = fdiv24(best + 2.0f), t = coll_type(m, tx, ty);
				if ((t == C_QBLOCK || t == C_BRICK) && fabsf(best - (float)(ty * TILE_PX)) < 1.0f) {
					p->bumped_tx = tx;
					p->bumped_ty = ty;
					p->bump_timer = 8;
					ev |= PLAYER_EV_BUMP;
					if (t == C_BRICK && p->big)
						best = -1.0f;          // through it and on
					break;
				}
			}
		}
		for (int i = 0; i < m->nmv && best >= 0 && p->pound == POUND_FALL; i++) {
			float top;
			for (int k = 0; k < 3; k++)
				if (mover_top(&m->mv[i], p->x + probes[k], &top) && fabsf(top - best) < 1.0f)
					p->pounded_mover = m->mv[i].id;
		}
		if (best >= 0) {
			p->y = best;
			p->vy = 0;
			if (!p->on_ground && p->jumped) {      // the next jump may follow on
				p->chain = (p->chain + 1) % 3;
				p->chain_timer = CHAIN_FRAMES;
			}
			p->jumped = p->flutter = false;
			p->wall_dir = 0;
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
		for (int i = -1; i <= 1; i++) {        // his head is 3 units wide
			float px = p->x + (float)i * 1.5f * U;
			int tx = fdiv24(px);
			int t = coll_type(m, tx, ty);
			if (is_wall(t) || (t == C_HIDDEN && p->y - p->height >= (float)((ty + 1) * TILE_PX) - 1.0f)) {
				// prefer the block nearest the centre
				if (hit_tx < 0 || i == 0)
					hit_tx = tx;
			}
		}
		if (hit_tx >= 0) {
			p->y = (float)((ty + 1) * TILE_PX) + p->height;
			p->vy = 0;
			if (p->prop == PROP_UP) {          // knocked down again
				p->prop = PROP_DOWN;
				p->prop_t = 0;
				p->vy = 1.5f * U;
			}
			int t = coll_type(m, hit_tx, ty);
			if (t == C_QBLOCK || t == C_BRICK || t == C_HIDDEN) {
				p->bumped_tx = hit_tx;
				p->bumped_ty = ty;
				p->bump_timer = 8;
				ev |= PLAYER_EV_BUMP;
			}
		} else {
			p->y = ny;
			for (int i = 0; i < m->nmv; i++) {
				const Mover *v = &m->mv[i];
				if (v->tilt || (v->round && v->solid)) {
					float top, bot;
					if (tilt_span(v, p->x, &top, &bot, false) && head < bot && head - p->vy >= bot - 6.0f) {
						p->y = bot + p->height;
						p->vy = v->dy > 0 ? v->dy : 0;
						p->bumped_mover = v->id;
					}
					continue;
				}
				if (v->solid && p->x + 1.5f * U > v->x0 && p->x - 1.5f * U < v->x1 &&
				    head < v->bottom && head - p->vy >= v->bottom - 4.0f) {
					p->y = v->bottom + p->height;
					p->vy = v->dy > 0 ? v->dy : 0;
					p->bumped_mover = v->id;
				}
			}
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
	float mid = p->y - p->height * 0.5f;
	if ((p->on_ground && (spike(m, p->x - 6.0f, p->y + 2.0f, 2) || spike(m, p->x + 6.0f, p->y + 2.0f, 2))) ||
	    spike(m, p->x, p->y - p->height - 2.0f, 3) ||
	    spike(m, p->x + side + 2.0f, mid, 0) || spike(m, p->x - side - 2.0f, mid, 1))
		ev |= PLAYER_EV_SPIKED;
	return ev;
}

u32 player_update(Player *p, CollMap *m, u32 held, u32 down)
{
	if (!p->ride || p->dead)
		return step(p, m, held, down);
	// on Yoshi: he doesn't swim, he wades
	bool water = p->in_water, top = p->at_surface;
	p->wet = water;
	p->in_water = false;
	if (p->mount_t > 0)
		p->mount_t--, held = down = 0;
	u32 ev = step(p, m, held & ~(u32)KEY_R, down & ~(u32)KEY_R);
	p->in_water = water;
	p->at_surface = top;
	return ev;
}
