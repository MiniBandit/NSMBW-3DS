// World map graph from the game's RouteInfo CSVs. See wmgraph.h.
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include "wmgraph.h"

void wg_init(WgGraph *g, int world)
{
	memset(g, 0, sizeof *g);
	g->world = world;
}

WgKind wg_kind(const char *n)
{
	if (strlen(n) != 4)
		return WG_OTHER;
	if (n[0] == 'W' && isdigit((unsigned char)n[1])) {
		if (isdigit((unsigned char)n[2]) && isdigit((unsigned char)n[3]))
			return WG_LEVEL;
		switch (n[2]) {
		case 'T': return WG_TOWER;
		case 'C': return WG_CASTLE;
		case 'G': return WG_GHOST;
		case 'A': return WG_AIRSHIP;
		case 'K': return WG_TOAD;
		case 'W': return WG_CANNON;
		case 'S': return WG_START;
		case 'X': return WG_PEACH;
		}
		return WG_OTHER;
	}
	if (n[0] == 'F')
		return WG_FORK;
	if (n[0] == 'K')
		return WG_WAY;
	return WG_OTHER;
}

// The course file a point runs. Levels are numbered in the name; the others
// follow the tilesets of the course files on the disc: the tower is x-22
// (Pa1_toride), the castle x-24 (Pa1_shiro), ghost houses x-21 (Pa1_obake),
// Toad houses x-26..29 (Pa1_KinokoHouse, K0 is 26), airships x-38 (Pa1_hikousen).
int wg_course_no(const char *n)
{
	switch (wg_kind(n)) {
	case WG_LEVEL:   return (n[2] - '0') * 10 + (n[3] - '0');
	case WG_TOWER:   return 22;
	case WG_CASTLE:  return 24;
	case WG_GHOST:   return 21;
	case WG_AIRSHIP: return 38;
	case WG_TOAD:    return 26 + (n[3] - '0');
	case WG_PEACH:   return 41;              // Pa1_peach_castle
	default:         return -1;
	}
}

int wg_find(const WgGraph *g, const char *name)
{
	for (int i = 0; i < g->np; i++)
		if (!strncmp(g->p[i].name, name, 4))
			return i;
	return -1;
}

static int add_point(WgGraph *g, const char *name)
{
	int i = wg_find(g, name);
	if (i >= 0)
		return i;
	if (g->np >= WG_MAX_POINTS)
		return -1;
	WgPoint *p = &g->p[g->np];
	memset(p, 0, sizeof *p);
	memcpy(p->name, name, 4);
	p->kind = wg_kind(p->name);
	p->course_no = wg_course_no(p->name);
	return g->np++;
}

// Split one CSV line into fields (commas inside double quotes stay). Fields are
// NUL-terminated in place. Returns the field count.
static int split_line(char *line, char **f, int max)
{
	int n = 0;
	char *p = line;
	while (n < max) {
		if (*p == '"') {
			f[n++] = ++p;
			while (*p && *p != '"')
				p++;
			if (*p)
				*p++ = 0;
			if (*p == ',')
				p++;
			else if (!*p)
				break;
		} else {
			f[n++] = p;
			while (*p && *p != ',')
				p++;
			if (!*p)
				break;
			*p++ = 0;
		}
	}
	return n;
}

// "R<from><to>" -> two 4-character names
static bool route_names(const char *tok, char a[5], char b[5])
{
	if (strlen(tok) != 9 || tok[0] != 'R')
		return false;
	memcpy(a, tok + 1, 4);
	memcpy(b, tok + 5, 4);
	a[4] = b[4] = 0;
	return wg_kind(a) != WG_OTHER && wg_kind(b) != WG_OTHER;
}

// One edge per segment that leaves a stopping point, followed through the waypoints.
static void build_edges(WgGraph *g)
{
	g->ne = 0;
	for (int s = 0; s < g->nseg && g->ne < WG_MAX_EDGES; s++) {
		int a = g->seg[s].a;
		if (g->p[a].kind == WG_WAY)
			continue;
		WgEdge *e = &g->e[g->ne];
		memset(e, 0, sizeof *e);
		e->pt[0] = a;
		e->n = 1;
		int cur = s;
		for (;;) {
			int nb = g->seg[cur].b;
			if (e->n >= WG_MAX_CHAIN)
				break;
			e->jump[e->n - 1] = g->seg[cur].jump;
			e->pt[e->n++] = nb;
			if (g->p[nb].kind != WG_WAY) {
				e->a = a;
				e->b = nb;
				g->ne++;
				break;
			}
			int nx = -1;
			for (int t = 0; t < g->nseg; t++)
				if (g->seg[t].a == nb) {
					nx = t;
					break;
				}
			if (nx < 0)
				break;
			cur = nx;
		}
	}
}

void wg_add_routes(WgGraph *g, const char *text, int len)
{
	char line[256];
	int pos = 0;
	while (pos < len) {
		int n = 0;
		while (pos < len && text[pos] != '\n' && n < (int)sizeof line - 1)
			line[n++] = text[pos++];
		while (pos < len && text[pos] != '\n')
			pos++;
		pos++;
		while (n && line[n - 1] == '\r')
			n--;
		line[n] = 0;
		char *f[4];
		int nf = split_line(line, f, 4);
		if (nf < 1)
			continue;
		char a[5], b[5];
		if (!route_names(f[0], a, b) || g->nseg >= (int)(sizeof g->seg / sizeof g->seg[0]))
			continue;
		int ia = add_point(g, a), ib = add_point(g, b);
		if (ia < 0 || ib < 0)
			continue;
		// the second field is the walk / jump word in Shift-JIS; the jump word
		// (katakana) starts with 0x83, the walk word (a kanji) with 0x93-0x95
		g->seg[g->nseg].a = ia;
		g->seg[g->nseg].b = ib;
		g->seg[g->nseg].jump = nf > 1 && (unsigned char)f[1][0] == 0x83;
		g->nseg++;
	}
	build_edges(g);
}

// The edges of the route from stop `a` to stop `b`: a route may run through forks.
static bool route_path(const WgGraph *g, int cur, int b, int depth, int *edges, int *n)
{
	if (depth > 10)
		return false;
	for (int e = 0; e < g->ne; e++) {
		const WgEdge *E = &g->e[e];
		if (E->a != cur)
			continue;
		edges[*n] = e;
		(*n)++;
		if (E->b == b)
			return true;
		if (g->p[E->b].kind == WG_FORK && route_path(g, E->b, b, depth + 1, edges, n))
			return true;
		(*n)--;
	}
	return false;
}

static void add_opens(WgGraph *g, int pt, char *list, bool secret)
{
	for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
		char a[5], b[5];
		if (!route_names(tok, a, b))
			continue;
		int ia = wg_find(g, a), ib = wg_find(g, b);
		if (ia < 0 || ib < 0)
			continue;
		int path[16], np = 0;
		if (!route_path(g, ia, ib, 0, path, &np))
			continue;
		WgPoint *p = &g->p[pt];
		int *arr = secret ? p->opens2 : p->opens;
		int *cnt = secret ? &p->nopens2 : &p->nopens;
		for (int k = 0; k < np && *cnt < WG_MAX_OPENS; k++) {
			arr[(*cnt)++] = path[k];
			g->e[path[k]].named = true;
		}
	}
}

static void add_unlocks(WgGraph *g, int pt, char *list)
{
	for (char *tok = strtok(list, ","); tok; tok = strtok(NULL, ",")) {
		int i = strlen(tok) == 4 ? wg_find(g, tok) : -1;
		if (i >= 0 && g->p[pt].nunlock < WG_MAX_OPENS)
			g->p[pt].unlock[g->p[pt].nunlock++] = i;
	}
}

void wg_add_points(WgGraph *g, const char *text, int len)
{
	char line[512];
	int pos = 0;
	while (pos < len) {
		int n = 0;
		while (pos < len && text[pos] != '\n' && n < (int)sizeof line - 1)
			line[n++] = text[pos++];
		while (pos < len && text[pos] != '\n')
			pos++;
		pos++;
		while (n && line[n - 1] == '\r')
			n--;
		line[n] = 0;
		char *f[10];
		int nf = split_line(line, f, 10);
		if (nf < 5 || strlen(f[1]) != 4)
			continue;
		int pt = add_point(g, f[1]);
		if (pt < 0)
			continue;
		static const char *const CAM[] = { "scroll", "scrollY", "scrollA", "camstop", "tilt" };
		for (char *w = f[2]; *w; ) {
			size_t l = strcspn(w, ", ");
			for (int k = 0; k < 5; k++)
				if (l == strlen(CAM[k]) && !strncmp(w, CAM[k], l))
					g->p[pt].cam |= 1 << k;
			w += l + (w[l] != 0);
		}
		add_unlocks(g, pt, f[3]);
		add_opens(g, pt, f[4], false);
		if (nf > 7)
			add_opens(g, pt, f[7], true);
	}
}

static float between(float v, float a, float b)
{
	float lo = a < b ? a : b, hi = a < b ? b : a;
	return v < lo ? lo : v > hi ? hi : v;
}

// The game's map camera (module 4, 0x80dc5ff0 on): it moves by what he moves.
void wg_cam_on_way(const WgGraph *g, const WgCam *c, const float (*at)[3], int a, int b,
                   const float pos[3], float out[3])
{
	int both = g->p[a].cam & g->p[b].cam;
	const float *pa = g->p[a].pos;
	for (int k = 0; k < 3; k++) {
		bool moves = c->axis >= 0 && !(both & WG_CAM_STOP) &&
			(k == c->axis || (k == 1 ? c->climbs || (both & WG_CAM_SCROLL_Y) : (both & (WG_CAM_SCROLL | WG_CAM_SCROLL_A)) != 0));
		float v = at[a][k] + (moves ? pos[k] - pa[k] : 0);
		if (moves && k == c->axis) {
			// from the marks on it catches up with him, unless it was held behind
			float held = at[a][k] - between(pa[k], c->from[k], c->to[k]);
			v = between(pos[k] + held, c->from[k], c->to[k]);
		}
		out[k] = v;
	}
}

void wg_cam_places(const WgGraph *g, const WgCam *c, int start, float (*at)[3])
{
	bool seen[WG_MAX_POINTS] = { false };
	int queue[WG_MAX_POINTS], n = 0;
	for (int i = 0; i < g->np; i++)
		for (int k = 0; k < 3; k++)
			at[i][k] = k == c->axis ? between(g->p[i].pos[k], c->from[k], c->to[k]) : c->from[k];
	seen[start] = true;
	queue[n++] = start;
	for (int q = 0; q < n; q++)
		for (int e = 0; e < g->ne; e++) {
			int a = queue[q], b = g->e[e].a == a ? g->e[e].b : g->e[e].b == a ? g->e[e].a : -1;
			if (b < 0 || seen[b] || !g->p[b].has_pos)
				continue;
			seen[b] = true;
			queue[n++] = b;
			wg_cam_on_way(g, c, (const float (*)[3])at, a, b, g->p[b].pos, at[b]);
		}
}

bool wg_has_coins(int no)
{
	return no < 20 || no == 21 || no == 22 || no == 24 || no == 38;
}

bool wg_coins_done(const char (*courses)[8], int n, const unsigned char *progress, int w)
{
	int seen = 0;
	for (int i = 0; i < n; i++) {
		if (atoi(courses[i]) != w || !wg_has_coins(atoi(courses[i] + 3)))
			continue;
		seen++;
		if (!progress || (progress[i] & 0x0E) != 0x0E)
			return false;
	}
	return seen > 0;
}

int wg_last_course(int w)
{
	return w == 4 || w == 6 ? 38 : 24;       // these two end with an airship
}

bool wg_world_open(const char (*courses)[8], int n, const unsigned char *progress, int w)
{
	if (w <= 1)
		return true;
	for (int i = 0; i < n; i++) {
		int cw = atoi(courses[i]), no = atoi(courses[i] + 3);
		if ((progress[i] & WG_CLEARED) && (cw == w || (cw == w - 1 && no == wg_last_course(cw))))
			return true;
	}
	return false;
}

bool wg_is_stop(const WgGraph *g, int i)
{
	return g->p[i].kind != WG_WAY;
}

void wg_state(const WgGraph *g, const bool *cleared, const bool *secret, bool *open, bool *avail)
{
	bool listed[WG_MAX_POINTS];     // made available by a cleared point's unlock list
	for (int e = 0; e < g->ne; e++)
		open[e] = false;
	for (int i = 0; i < g->np; i++)
		avail[i] = g->p[i].kind == WG_START, listed[i] = false;
	for (int i = 0; i < g->np; i++) {
		const WgPoint *p = &g->p[i];
		bool normal = p->kind == WG_START || (cleared && cleared[i]);
		if (!normal && !(secret && secret[i]))
			continue;
		for (int k = 0; normal && k < p->nopens; k++)
			open[p->opens[k]] = true;
		if (secret && secret[i])
			for (int k = 0; k < p->nopens2; k++)
				open[p->opens2[k]] = true;
		for (int k = 0; k < p->nunlock; k++)
			listed[p->unlock[k]] = true;
		// the road to Peach's castle is in no list: open from the beginning
		if (p->kind == WG_START)
			for (int e = 0; e < g->ne; e++)
				if (g->e[e].a == i && g->p[g->e[e].b].kind == WG_PEACH)
					open[e] = true;
		// a start that lists nothing (world 6, 8) opens its own roads
		if (p->kind == WG_START && !p->nopens)
			for (int e = 0; e < g->ne; e++)
				if (g->e[e].a == i && !g->e[e].named)
					open[e] = true;
	}
	// A road no list names, next to a fork, is open once one end is reached.
	bool changed = true;
	while (changed) {
		changed = false;
		for (int e = 0; e < g->ne; e++) {
			const WgEdge *E = &g->e[e];
			if (!open[e] && !E->named &&
			    (g->p[E->a].kind == WG_FORK || g->p[E->b].kind == WG_FORK) &&
			    (avail[E->a] || avail[E->b])) {
				open[e] = true;
				changed = true;
			}
			if (open[e]) {
				if (!avail[E->a]) avail[E->a] = changed = true;
				if (!avail[E->b]) avail[E->b] = changed = true;
			}
		}
	}
	for (int i = 0; i < g->np; i++)
		if (listed[i])
			avail[i] = true;
}

int wg_ways(const WgGraph *g, int from, const bool *open, WgWay *out, int max)
{
	int n = 0;
	for (int e = 0; e < g->ne && n < max; e++) {
		if (!open[e])
			continue;
		const WgEdge *E = &g->e[e];
		if (E->a != from && E->b != from)
			continue;
		bool fwd = E->a == from;
		WgWay *w = &out[n++];
		w->dest = fwd ? E->b : E->a;
		w->n = E->n;
		for (int k = 0; k < E->n; k++) {
			w->pt[k] = fwd ? E->pt[k] : E->pt[E->n - 1 - k];
			// the step from k to k+1 uses the road's own flag for that stretch
			w->jump[k] = fwd ? E->jump[k] : (k + 1 < E->n ? E->jump[E->n - 2 - k] : false);
		}
	}
	return n;
}

bool wg_building(const char *bone, char *model, int n, float *yaw)
{
	int l = (int)strlen(bone);
	if (strncmp(bone, "cob", 3))
		return false;
	while (l > 3 && bone[l - 1] >= '0' && bone[l - 1] <= '9')
		l--;
	if (l == 3 || l >= n)
		return false;
	memcpy(model, bone, (size_t)l);
	model[l] = 0;
	*yaw = !strcmp(model, "cobKoopaShip") ? (float)atoi(bone + l) : 0.0f;
	return true;
}
