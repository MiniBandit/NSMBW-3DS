// NSMBW-3DS - the world map (course select). See wm3d.h.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wm3d.h"
#include "wmgraph.h"
#include "r3d.h"
#include "u8arc.h"

#define MAP_DIR "sdmc:/nsmbw/files/WorldMap"

#define MAX_EXTRA 6

static WgGraph g_g;
static bool g_ready;
static char g_err[96];
static int g_world;
static R3DModel *g_map;
static R3DModel *g_extra[MAX_EXTRA];
static int g_nextra;
static R3DModel *g_mb, *g_mh;
static R3DAnims *g_pa;
static int g_course_of[WG_MAX_POINTS];     // point -> index into the course list, -1

// where Mario is
static int g_cur;
static int g_prev = -1;                    // the stop he came from
static WgWay g_way;
static bool g_walking;
static float g_dist;                       // distance along the way so far
static float g_len[WG_MAX_CHAIN];          // length of each step of the way
static float g_total;
static bool g_arrived;
static float g_yaw;
static float g_anim_t;
static float g_cam[3];                     // the point the camera looks at
static bool g_cam_init;

static const char *const SKIP = "";

static void set_err(const char *m) { snprintf(g_err, sizeof g_err, "%s", m); }
const char *wm3d_error(void) { return g_err; }
bool wm3d_ready(void) { return g_ready; }
int wm3d_world(void) { return g_world; }
bool wm3d_idle(void) { return !g_walking; }
int wm3d_course(void) { return g_ready ? g_course_of[g_cur] : -1; }
const char *wm3d_point(void) { return g_ready ? g_g.p[g_cur].name : ""; }

bool wm3d_arrived(void)
{
	bool a = g_arrived;
	g_arrived = false;
	return a;
}

// first of the given file names present in the archive
static const unsigned char *find_csv(const U8Arc *a, const char *kind, int world, unsigned *size)
{
	char nm[32];
	snprintf(nm, sizeof nm, "%sW%d.csv", kind, world);
	const unsigned char *d = u8_find_name(a, nm, size);
	if (!d) {
		snprintf(nm, sizeof nm, "%sW%da.csv", kind, world);
		d = u8_find_name(a, nm, size);
	}
	return d;
}

static R3DModel *load_map_model(int world, const char *model)
{
	char path[160];
	snprintf(path, sizeof path, "%s/CS_W%d.arc", MAP_DIR, world);
	return r3d_load_path(path, "model.brres", model);
}

void wm3d_close(void)
{
	g_ready = false;
	r3d_free(g_map);
	g_map = NULL;
	for (int i = 0; i < g_nextra; i++)
		r3d_free(g_extra[i]);
	g_nextra = 0;
	r3d_free(g_mb);
	r3d_free(g_mh);
	g_mb = g_mh = NULL;
	r3d_anims_free(g_pa);
	g_pa = NULL;
	g_walking = false;
	g_cam_init = false;
}

bool wm3d_open(int world, const char (*courses)[8], int ncourses)
{
	wm3d_close();
	g_err[0] = 0;
	if (world < 1 || world > 9 || !r3d_ready()) {
		set_err(r3d_ready() ? "bad world" : "3D drawing is not available");
		return false;
	}
	g_world = world;

	// the map's own model: CS_Wn, or CS_Wna when the world has several sections
	char nm[48];
	snprintf(nm, sizeof nm, "CS_W%d", world);
	g_map = load_map_model(world, nm);
	if (!g_map) {
		snprintf(nm, sizeof nm, "CS_W%da", world);
		g_map = load_map_model(world, nm);
	}
	if (!g_map) {
		set_err("CS_Wn.arc missing under WorldMap");
		return false;
	}
	static const char *const extras[] = { "CS_W%d_Palm", "CS_W%d_Ibara", "CS_W%daCloud", "CS_W%d_Cloud",
	                                      "CS_W%d_MoveCloud01", "CS_W%d_MoveCloud02" };
	for (unsigned i = 0; i < sizeof extras / sizeof *extras && g_nextra < MAX_EXTRA; i++) {
		snprintf(nm, sizeof nm, extras[i], world);
		R3DModel *m = load_map_model(world, nm);
		if (m)
			g_extra[g_nextra++] = m;
	}

	// the graph
	char path[160];
	snprintf(path, sizeof path, "%s/RouteInfo.arc", MAP_DIR);
	U8Arc arc;
	if (!u8_open_file(&arc, path)) {
		set_err("RouteInfo.arc missing under WorldMap");
		return false;
	}
	unsigned rs = 0, ps = 0;
	const unsigned char *rd = find_csv(&arc, "route", world, &rs);
	const unsigned char *pd = find_csv(&arc, "point", world, &ps);
	if (!rd || !pd) {
		u8_close(&arc);
		set_err("route csv not in RouteInfo.arc");
		return false;
	}
	wg_init(&g_g, world);
	wg_add_routes(&g_g, (const char *)rd, (int)rs);
	wg_add_points(&g_g, (const char *)pd, (int)ps);
	u8_close(&arc);

	// positions from the map model's bones; courses from the course list
	int start = -1, placed = 0;
	for (int i = 0; i < g_g.np; i++) {
		WgPoint *p = &g_g.p[i];
		p->has_pos = r3d_bone_pos(g_map, p->name, p->pos);
		placed += p->has_pos;
		g_course_of[i] = -1;
		if (p->course_no >= 0) {
			char want[8];
			snprintf(want, sizeof want, "%02d-%02d", world, p->course_no);
			for (int c = 0; c < ncourses; c++)
				if (!strcmp(courses[c], want))
					g_course_of[i] = c;
		}
		if (p->kind == WG_START && start < 0)
			start = i;
	}
	if (start < 0 || placed < 2) {
		set_err("no start point or no bones matched");
		return false;
	}
	g_cur = start;
	g_prev = -1;
	g_walking = false;

	// Mario
	g_mb = r3d_load("Mario", "model.brres", "SMB_model");
	g_mh = r3d_load("Mario", "model.brres", "SMH_model");
	g_pa = r3d_anims_load("P_rcha", "model.brres");
	g_ready = true;
	(void)SKIP;
	return true;
}

// Move Mario to the stop that runs course `idx`.
bool wm3d_goto_course(int idx)
{
	if (!g_ready)
		return false;
	for (int i = 0; i < g_g.np; i++)
		if (g_course_of[i] == idx) {
			g_cur = i;
			g_prev = -1;
			g_walking = false;
			g_cam_init = false;
			return true;
		}
	return false;
}

static void dist3(const float *a, const float *b, float *out) { for (int i = 0; i < 3; i++) out[i] = b[i] - a[i]; }

static void start_way(const WgWay *w)
{
	g_way = *w;
	g_walking = true;
	g_dist = 0;
	g_total = 0;
	for (int k = 0; k + 1 < w->n; k++) {
		float d[3];
		dist3(g_g.p[w->pt[k]].pos, g_g.p[w->pt[k + 1]].pos, d);
		g_len[k] = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
		g_total += g_len[k];
	}
}

static void state(const u8 *progress, bool *open, bool *avail)
{
	bool cleared[WG_MAX_POINTS], secret[WG_MAX_POINTS];
	for (int i = 0; i < g_g.np; i++) {
		int c = g_course_of[i];
		cleared[i] = c >= 0 && progress && (progress[c] & 1);
		secret[i] = cleared[i];   // the save keeps one flag per course, not a secret exit
	}
	wg_state(&g_g, cleared, secret, open, avail);
}

void wm3d_update(int dx, int dy, const u8 *progress)
{
	if (!g_ready)
		return;
	g_anim_t += 1.0f;
	bool open[WG_MAX_EDGES], avail[WG_MAX_POINTS];
	state(progress, open, avail);

	if (g_walking) {
		g_dist += 3.2f;
		if (g_dist >= g_total) {
			int dest = g_way.dest;
			g_prev = g_cur;
			g_cur = dest;
			g_walking = false;
			g_arrived = true;
			// a bare fork with one way on keeps going
			if (g_g.p[dest].kind == WG_FORK && g_course_of[dest] < 0) {
				WgWay ways[8];
				int n = wg_ways(&g_g, dest, open, ways, 8), pick = -1, cnt = 0;
				for (int i = 0; i < n; i++)
					if (ways[i].dest != g_prev) {
						pick = i;
						cnt++;
					}
				if (cnt == 1)
					start_way(&ways[pick]);
			}
		}
		return;
	}
	if (!dx && !dy)
		return;
	WgWay ways[8];
	int n = wg_ways(&g_g, g_cur, open, ways, 8), best = -1;
	float bestd = 0.35f;
	float il = 1.0f / sqrtf((float)(dx * dx + dy * dy));
	for (int i = 0; i < n; i++) {
		const float *a = g_g.p[ways[i].pt[0]].pos, *b = g_g.p[ways[i].pt[1]].pos;
		float vx = b[0] - a[0], vz = b[2] - a[2];
		float l = sqrtf(vx * vx + vz * vz);
		if (l < 1e-3f)
			continue;
		float d = (vx * dx + vz * dy) * il / l;
		if (d > bestd) {
			bestd = d;
			best = i;
		}
	}
	if (best >= 0)
		start_way(&ways[best]);
}

// position and heading on the current way
static void mario_pos(float out[3], float *yaw, bool *jumping)
{
	*jumping = false;
	const float *p0 = g_g.p[g_cur].pos;
	if (!g_walking) {
		memcpy(out, p0, sizeof(float) * 3);
		return;
	}
	float d = g_dist;
	int k = 0;
	while (k + 2 < g_way.n && d > g_len[k]) {
		d -= g_len[k];
		k++;
	}
	float t = g_len[k] > 1e-3f ? fminf(d / g_len[k], 1.0f) : 1.0f;
	const float *a = g_g.p[g_way.pt[k]].pos, *b = g_g.p[g_way.pt[k + 1]].pos;
	for (int i = 0; i < 3; i++)
		out[i] = a[i] + (b[i] - a[i]) * t;
	if (g_way.jump[k]) {
		out[1] += sinf(t * 3.14159f) * 40.0f;
		*jumping = true;
	}
	float vx = b[0] - a[0], vz = b[2] - a[2];
	if (fabsf(vx) + fabsf(vz) > 1e-3f)
		*yaw = atan2f(vx, vz) * 57.29578f;
}

static float frames_of(const BrAnim *a) { return a ? (float)(branim_frames(a) > 0 ? branim_frames(a) : 1) : 1.0f; }

// Roads are drawn by materials named mtR<from><to><letter> ("mtRW101W102a"); a road
// whose edge is not open yet is not drawn, as in the game.
static void hide_closed_roads(const u8 *progress)
{
	bool open[WG_MAX_EDGES], avail[WG_MAX_POINTS];
	state(progress, open, avail);
	int n = r3d_material_count(g_map);
	for (int i = 0; i < n && i < 64; i++) {
		const char *nm = r3d_material_name(g_map, i);
		if (strncmp(nm, "mtR", 3) || strlen(nm) < 12)
			continue;
		char a[5], b[5];
		memcpy(a, nm + 3, 4); a[4] = 0;
		memcpy(b, nm + 7, 4); b[4] = 0;
		int pa = wg_find(&g_g, a), pb = wg_find(&g_g, b);
		if (pa < 0 || pb < 0)
			continue;
		for (int e = 0; e < g_g.ne; e++)
			if ((g_g.e[e].a == pa && g_g.e[e].b == pb) || (g_g.e[e].a == pb && g_g.e[e].b == pa)) {
				r3d_hide_material(g_map, i, !open[e]);
				break;
			}
	}
}

void wm3d_draw(const u8 *progress)
{
	if (!g_ready)
		return;
	hide_closed_roads(progress);
	float mp[3];
	bool jumping;
	mario_pos(mp, &g_yaw, &jumping);

	// the camera eases towards Mario
	if (!g_cam_init) {
		memcpy(g_cam, mp, sizeof g_cam);
		g_cam_init = true;
	}
	for (int i = 0; i < 3; i++)
		g_cam[i] += (mp[i] - g_cam[i]) * 0.12f;
	const float at[3] = { g_cam[0], g_cam[1], g_cam[2] };
	const float eye[3] = { g_cam[0], g_cam[1] + 520.0f, g_cam[2] + 640.0f };

	static const float white[4] = { 1, 1, 1, 1 };
	r3d_begin_world(400, 240, eye, at, 32.0f, 40.0f, 8000.0f);
	r3d_draw_static(g_map, white);
	for (int i = 0; i < g_nextra; i++)
		r3d_draw_static(g_extra[i], white);

	if (g_mb && g_pa) {
		const char *an = jumping ? "jump" : g_walking ? "walk" : "wait";
		const BrAnim *a = r3d_anim(g_pa, an);
		float fr = a ? fmodf(g_anim_t * 0.5f, frames_of(a)) : 0;
		float yaw = g_walking ? g_yaw : 0.0f;
		r3d_draw_world_attached(g_mb, g_mh, "face_1", a, fr, mp, yaw, 3.0f, white);
	}
	r3d_end();
}
