// NSMBW-3DS - rails, see rail.h.

#include <math.h>
#include <string.h>
#include "rail.h"
#include "player.h"

#define T ((float)LV_TILE)
#define RAD 0.01745329252f
#define RAIL_STOP 34

typedef struct {
	bool arc;
	float a, b, c, d;    // line: from (a, b) to (c, d); arc: middle (a, b), angles c to d
	float r;             // all in half tiles from the tile's top left, y down; degrees, anticlockwise
} Seg;

// The game's kinds, 1 to 32 (a corner has two lines: 4, and 33 for its second).
static const Seg SEG[34] = {
	[1]  = { false, 0, 2, 2, 0, 0 }, [2]  = { false, 0, 0, 2, 2, 0 },
	[4]  = { false, 0, 2, 2, 2, 0 }, [33] = { false, 2, 2, 2, 0, 0 },
	[5]  = { false, 0, 2, 2, 2, 0 }, [6]  = { false, 2, 2, 2, 0, 0 },
	[8]  = { false, 0, 1, 2, 0, 0 }, [9]  = { false, 0, 2, 2, 1, 0 },
	[10] = { false, 0, 1, 2, 2, 0 }, [11] = { false, 0, 0, 2, 1, 0 },
	[12] = { false, 1, 2, 2, 0, 0 }, [13] = { false, 0, 2, 1, 0, 0 },
	[14] = { false, 1, 0, 2, 2, 0 }, [15] = { false, 0, 0, 1, 2, 0 },
	[16] = { true, 1, 1, 180, -180, 1 },
	[17] = { true, 0, 2, 90, 0, 2 },     [18] = { true, 2, 2, 180, 90, 2 },
	[19] = { true, 0, 0, 270, 360, 2 },  [20] = { true, 2, 0, 180, 270, 2 },
	[21] = { true, 4, 4, 150, 120, 4 },  [22] = { true, 2, 4, 120, 90, 4 },
	[23] = { true, 0, 4, 90, 60, 4 },    [24] = { true, -2, 4, 60, 30, 4 },
	[25] = { true, 4, 2, 180, 150, 4 },  [26] = { true, -2, 2, 30, 0, 4 },
	[27] = { true, 4, 0, 180, 210, 4 },  [28] = { true, -2, 0, 330, 360, 4 },
	[29] = { true, 4, -2, 210, 240, 4 }, [30] = { true, 2, -2, 240, 270, 4 },
	[31] = { true, 0, -2, 270, 300, 4 }, [32] = { true, -2, -2, 300, 330, 4 },
};

static int kind_at(const Level *lv, int tx, int ty)
{
	if (tx < 0 || ty < 0 || tx >= lv->w || ty >= lv->h)
		return 0;
	u16 c = lv->coll[ty * lv->w + tx];
	return (c & 15) == C_RAIL ? c >> 8 : 0;
}

static bool has_line(int seg)
{
	return seg > 0 && seg < 34 && (SEG[seg].arc || SEG[seg].a != SEG[seg].c || SEG[seg].b != SEG[seg].d);
}

static float length(const Seg *s)
{
	float half = T / 2;
	if (s->arc)
		return fabsf(s->d - s->c) * RAD * s->r * half;
	return sqrtf((s->c - s->a) * (s->c - s->a) + (s->d - s->b) * (s->d - s->b)) * half;
}

// The point `at` along the piece of tile (tx, ty), and which way it runs there.
static void point(int tx, int ty, int seg, float at, float *x, float *y, float *dx, float *dy)
{
	const Seg *s = &SEG[seg];
	float half = T / 2, f = at / length(s), px, py;
	if (s->arc) {
		float a = (s->c + (s->d - s->c) * f) * RAD, way = s->d > s->c ? 1.0f : -1.0f;
		px = s->a + s->r * cosf(a);
		py = s->b - s->r * sinf(a);
		*dx = -sinf(a) * way;
		*dy = -cosf(a) * way;
	} else {
		float l = length(s) / half;
		px = s->a + (s->c - s->a) * f;
		py = s->b + (s->d - s->b) * f;
		*dx = (s->c - s->a) / l;
		*dy = (s->d - s->b) / l;
	}
	*x = (float)tx * T + px * half;
	*y = (float)ty * T + py * half;
}

static void place(RailRider *r)
{
	float dx, dy;
	point(r->tx, r->ty, r->seg, r->at, &r->x, &r->y, &dx, &dy);
	r->vx = dx * (float)r->dir * r->speed;
	r->vy = dy * (float)r->dir * r->speed;
}

// The rail nearest to (x, y) within `most` pixels.
static bool nearest(RailRider *r, const Level *lv, float x, float y, float most)
{
	int cx = (int)floorf(x / T), cy = (int)floorf(y / T);
	float best = most;
	bool found = false;
	for (int ty = cy - 1; ty <= cy + 1; ty++)
		for (int tx = cx - 1; tx <= cx + 1; tx++) {
			int k = kind_at(lv, tx, ty);
			for (int seg = k; has_line(seg); seg = seg == 4 ? 33 : 0) {
				float len = length(&SEG[seg]);
				for (int i = 0; i <= 24; i++) {
					float px, py, dx, dy, at = len * (float)i / 24;
					point(tx, ty, seg, at, &px, &py, &dx, &dy);
					float d = sqrtf((px - x) * (px - x) + (py - y) * (py - y));
					if (d < best - 0.01f) {
						best = d;
						r->tx = tx;
						r->ty = ty;
						r->seg = seg;
						r->at = at;
						found = true;
					}
				}
			}
		}
	return found;
}

void rail_start(RailRider *r, const Level *lv, float x, float y, float speed, bool back)
{
	memset(r, 0, sizeof *r);
	r->x = x;
	r->y = y;
	r->speed = speed;
	r->state = RAIL_FALL;
	r->end_x = r->end_y = -1000;
	r->dir = 1;
	if (!nearest(r, lv, x, y, T * 0.75f))
		return;
	float px, py, dx, dy;
	point(r->tx, r->ty, r->seg, r->at, &px, &py, &dx, &dy);
	bool forward = fabsf(dx) > 0.01f ? dx > 0 : dy < 0;
	r->dir = forward != back ? 1 : -1;
	r->state = RAIL_ON;
	place(r);
}

static bool stop_at(const Level *lv, float x, float y)
{
	return kind_at(lv, (int)floorf(x / T), (int)floorf(y / T)) == RAIL_STOP;
}

// On to the piece that goes on from (x, y), the straightest if there are more.
static bool next_piece(RailRider *r, const Level *lv, float x, float y, float dx, float dy)
{
	int cx = (int)floorf(x / T), cy = (int)floorf(y / T), was[3] = { r->tx, r->ty, r->seg };
	float best = -0.5f;
	bool found = false;
	for (int ty = cy - 1; ty <= cy + 1; ty++)
		for (int tx = cx - 1; tx <= cx + 1; tx++) {
			int k = kind_at(lv, tx, ty);
			for (int seg = k; has_line(seg); seg = seg == 4 ? 33 : 0) {
				if (tx == was[0] && ty == was[1] && seg == was[2])
					continue;
				float len = length(&SEG[seg]);
				for (int end = 0; end < 2; end++) {
					float px, py, ex, ey, way = end ? -1.0f : 1.0f;
					point(tx, ty, seg, end ? len : 0, &px, &py, &ex, &ey);
					if (fabsf(px - x) > 1.0f || fabsf(py - y) > 1.0f)
						continue;
					float along = (ex * dx + ey * dy) * way;
					if (along > best) {
						best = along;
						r->tx = tx;
						r->ty = ty;
						r->seg = seg;
						r->at = end ? len : 0;
						r->dir = end ? -1 : 1;
						found = true;
					}
				}
			}
		}
	return found;
}

void rail_step(RailRider *r, const Level *lv)
{
	if (r->state == RAIL_FALL) {             // off an open end: down until there is a rail
		r->vy = fminf(r->vy + 0.0625f * 1.5f, 4.0f * 1.5f);
		float ox = r->x, oy = r->y, vx = r->vx;
		r->x += r->vx;
		r->y += r->vy;
		bool clear = hypotf(r->x - r->end_x, r->y - r->end_y) > T;   // of the end it left
		if (clear && r->y < (float)(lv->h * LV_TILE) && nearest(r, lv, (ox + r->x) / 2, (oy + r->y) / 2, fabsf(r->vy) / 2 + 1.0f)) {
			float px, py, dx, dy;
			point(r->tx, r->ty, r->seg, r->at, &px, &py, &dx, &dy);
			float along = dx * vx + dy * r->vy;
			r->dir = along < 0 ? -1 : 1;
			r->state = RAIL_ON;
			place(r);
		}
		return;
	}
	if (r->state != RAIL_ON)
		return;
	float left = r->speed;
	for (int guard = 0; guard < 8 && left > 0; guard++) {
		float len = length(&SEG[r->seg]), room = r->dir > 0 ? len - r->at : r->at;
		if (left < room) {
			r->at += (float)r->dir * left;
			break;
		}
		left -= room;
		if (SEG[r->seg].arc && SEG[r->seg].r == 1) {     // round and round
			r->at = r->dir > 0 ? 0 : len;
			continue;
		}
		r->at = r->dir > 0 ? len : 0;
		float x, y, dx, dy;
		point(r->tx, r->ty, r->seg, r->at, &x, &y, &dx, &dy);
		dx *= (float)r->dir;
		dy *= (float)r->dir;
		// a stop just ahead, on either side of the line
		if (stop_at(lv, x + dx * 3 + dy * 3, y + dy * 3 - dx * 3) || stop_at(lv, x + dx * 3 - dy * 3, y + dy * 3 + dx * 3)) {
			if (r->stays) {
				r->state = RAIL_STOPPED;
				place(r);
				r->vx = r->vy = 0;
				return;
			}
			r->dir = -r->dir;
			continue;
		}
		if (!next_piece(r, lv, x, y, dx, dy)) {
			r->x = r->end_x = x;
			r->y = r->end_y = y;
			r->vx = dx * r->speed;
			r->vy = dy * r->speed;
			r->state = RAIL_FALL;
			return;
		}
	}
	place(r);
}
