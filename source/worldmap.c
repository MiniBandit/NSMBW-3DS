#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "worldmap.h"

WmKind wm_kind(const char *c)
{
	int num = atoi(c + 3);
	if (num <= 19) return WK_LEVEL;
	if (num <= 21) return WK_GHOST;
	if (num <= 23) return WK_TOWER;
	if (num <= 25) return WK_CASTLE;
	if (num <= 29) return WK_TOAD;
	if (num >= 33 && num <= 35) return WK_ENEMY;
	if (num >= 36 && num <= 37) return WK_CANNON;
	if (num >= 38 && num <= 39) return WK_AIRSHIP;
	return WK_OTHER;
}

static bool on_spine(WmKind k)
{
	return k == WK_LEVEL || k == WK_GHOST || k == WK_TOWER || k == WK_CASTLE;
}

static int spine_rank(WmKind k)
{
	return k == WK_LEVEL ? 0 : k == WK_GHOST ? 1 : k == WK_TOWER ? 2 : 3;
}

static void link2(WorldMap *w, int a, int b)
{
	if (w->n[a].nlink < WM_MAX_LINKS) w->n[a].link[w->n[a].nlink++] = b;
	if (w->n[b].nlink < WM_MAX_LINKS) w->n[b].link[w->n[b].nlink++] = a;
}

void wm_build(WorldMap *w, const char (*courses)[8], int ncourses, int world)
{
	memset(w, 0, sizeof *w);
	w->world = world;
	w->dest = -1;
	int spine[WM_MAX_NODES], ns = 0, side[WM_MAX_NODES], nsd = 0;
	for (int i = 0; i < ncourses; i++) {
		if (atoi(courses[i]) != world)
			continue;
		WmKind k = wm_kind(courses[i]);
		if (on_spine(k)) spine[ns++] = i; else side[nsd++] = i;
		if (ns + nsd >= WM_MAX_NODES - 1)
			break;
	}
	// spine order: levels by number, then ghost house, tower, castle
	for (int a = 1; a < ns; a++)
		for (int b = a; b > 0; b--) {
			WmKind ka = wm_kind(courses[spine[b]]), kb = wm_kind(courses[spine[b - 1]]);
			int ra = spine_rank(ka), rb = spine_rank(kb);
			bool before = ra < rb || (ra == rb && atoi(courses[spine[b]] + 3) < atoi(courses[spine[b - 1]] + 3));
			if (!before) break;
			int t = spine[b]; spine[b] = spine[b - 1]; spine[b - 1] = t;
		}
	for (int i = 0; i < ns; i++) {
		WmNode *n = &w->n[w->count];
		n->course = spine[i];
		n->kind = wm_kind(courses[spine[i]]);
		float f = ns > 1 ? (float)i / (float)(ns - 1) : 0.5f;
		n->x = 36.0f + f * 328.0f;
		n->y = 140.0f + 34.0f * sinf((float)i * 1.1f);
		n->gate = i > 0 ? w->count - 1 : -1;
		w->count++;
		if (i > 0)
			link2(w, w->count - 2, w->count - 1);
	}
	// side stops hang off spine stops in turn, above first, then below
	for (int s = 0; s < nsd && ns > 0; s++) {
		int anchor = s % ns;
		WmNode *n = &w->n[w->count];
		n->course = side[s];
		n->kind = wm_kind(courses[side[s]]);
		n->side = true;
		const WmNode *an = &w->n[anchor];
		bool below = (s / ns) % 2 == 1;
		n->x = an->x + 18.0f * (float)(s / ns);
		n->y = an->y + (below ? 46.0f : -46.0f);
		n->gate = anchor;
		w->count++;
		link2(w, anchor, w->count - 1);
	}
	if (w->count) {
		w->mx = w->n[0].x;
		w->my = w->n[0].y;
	}
}

bool wm_unlocked(const WorldMap *w, int node, const unsigned char *progress)
{
	if (node < 0 || node >= w->count)
		return false;
	int g = w->n[node].gate;
	if (g < 0)
		return true;
	return progress && (progress[w->n[g].course] & 1);
}

bool wm_idle(const WorldMap *w) { return w->dest < 0; }

bool wm_move(WorldMap *w, int dx, int dy, const unsigned char *progress)
{
	if (w->dest >= 0 || w->count == 0 || (!dx && !dy))
		return false;
	const WmNode *c = &w->n[w->cur];
	int best = -1;
	float best_score = 0.3f;   // minimum alignment with the pressed direction
	for (int i = 0; i < c->nlink; i++) {
		const WmNode *o = &w->n[c->link[i]];
		float vx = o->x - c->x, vy = o->y - c->y;
		float len = sqrtf(vx * vx + vy * vy);
		if (len < 1e-3f)
			continue;
		float dl = sqrtf((float)(dx * dx + dy * dy));
		float score = (vx * dx + vy * dy) / (len * dl);
		if (score > best_score) {
			best_score = score;
			best = c->link[i];
		}
	}
	if (best < 0 || !wm_unlocked(w, best, progress))
		return false;
	w->dest = best;
	w->t = 0;
	return true;
}

bool wm_select_course(WorldMap *w, int course)
{
	for (int i = 0; i < w->count; i++)
		if (w->n[i].course == course) {
			w->cur = i;
			w->dest = -1;
			w->mx = w->n[i].x;
			w->my = w->n[i].y;
			return true;
		}
	return false;
}

void wm_update(WorldMap *w)
{
	if (w->dest < 0 || w->count == 0)
		return;
	const WmNode *a = &w->n[w->cur], *b = &w->n[w->dest];
	float len = hypotf(b->x - a->x, b->y - a->y);
	w->t += len > 1.0f ? 3.0f / len : 1.0f;   // 3 pixels a frame
	if (w->t >= 1.0f) {
		w->cur = w->dest;
		w->dest = -1;
		w->t = 0;
		w->mx = b->x;
		w->my = b->y;
		return;
	}
	w->mx = a->x + (b->x - a->x) * w->t;
	w->my = a->y + (b->y - a->y) * w->t;
}

int wm_course(const WorldMap *w)
{
	return w->count && w->dest < 0 ? w->n[w->cur].course : -1;
}
