// NSMBW-3DS - the world map (course select). See wm3d.h.
#include <3ds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "demo.h"
#include "wm3d.h"
#include "stereo.h"
#include "wmgraph.h"
#include "r3d.h"
#include "u8arc.h"
#include "gamefiles.h"
#include "config.h"
#include "lockscreen.h"

#define MAP_DIR GAME_FILES "/WorldMap"

#define MAX_EXTRA 6

static WgGraph g_g;
static bool g_ready;
static char g_err[96];
static int g_world;
static R3DModel *g_map;
static R3DModel *g_extra[MAX_EXTRA];
static int g_nextra;
static R3DModel *g_mb, *g_mh;
static R3DModel *g_disc;                   // what marks a course
static float g_enter = -1;                 // frames into going into a course, -1: not

// castles, towers, Toad houses...: one model each, stood on the map's "cob" bones
#define MAX_KINDS 12
#define MAX_BUILDINGS 24
#define LINEAR_FLOOR (1536 * 1024)         // skip buildings rather than run out of memory
static struct { char name[32]; R3DModel *m; } g_kind[MAX_KINDS];
static struct { int kind; float pos[3], yaw; } g_bld[MAX_BUILDINGS];
static int g_nkind, g_nbld;
static R3DAnims *g_house;                  // the Toad houses rest below the ground until this plays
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
static float g_anim_t, g_scene_t;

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
	r3d_free(g_disc);
	g_disc = NULL;
	g_enter = -1;
	r3d_free(g_mb);
	r3d_free(g_mh);
	g_mb = g_mh = NULL;
	for (int i = 0; i < g_nkind; i++)
		r3d_free(g_kind[i].m);
	g_nkind = g_nbld = 0;
	r3d_anims_free(g_house);
	g_house = NULL;
	r3d_anims_free(g_pa);
	g_pa = NULL;
	g_walking = false;
}

// The course panels share a material with small marker shapes that sit on the
// bends of the routes; only the panels (on courses and buildings) are for show.
static bool is_marker(const char *bone)
{
	return g_disc || (bone[0] != 'W' && strncmp(bone, "cob", 3));
}

// Every map has this shadow near its start, of something that is not on the map.
static bool is_unused(const char *bone) { return !strcmp(bone, "zorome"); }

static void load_buildings(void)
{
	char path[160];
	for (int i = 0; i < r3d_bone_count(g_map) && g_nbld < MAX_BUILDINGS; i++) {
		char nm[32];
		float yaw;
		const char *bone = r3d_bone_name(g_map, i);
		if (!wg_building(bone, nm, sizeof nm, &yaw))
			continue;
		int k = 0;
		while (k < g_nkind && strcmp(g_kind[k].name, nm))
			k++;
		if (k == g_nkind) {
			if (k == MAX_KINDS)
				continue;
			snprintf(g_kind[k].name, sizeof g_kind[k].name, "%s", nm);
			snprintf(path, sizeof path, "%s/%s.arc", MAP_DIR, nm);
			g_kind[k].m = linearSpaceFree() > LINEAR_FLOOR ? r3d_load_path(path, "model.brres", nm) : NULL;
			g_nkind++;
			if (g_kind[k].m && !strncmp(nm, "cobKinoko", 9) && !g_house) {
				snprintf(path, sizeof path, "%s/cobKinokoRed.arc", MAP_DIR);
				g_house = r3d_anims_load_path(path, "model.brres");
			}
		}
		if (!g_kind[k].m || !r3d_bone_pos(g_map, bone, g_bld[g_nbld].pos))
			continue;
		g_bld[g_nbld].kind = k;
		g_bld[g_nbld].yaw = yaw;
		g_nbld++;
	}
}

static void draw_buildings(const float tint[4])
{
	const BrAnim *up = g_house ? r3d_anim(g_house, "cobKinokoAppear") : NULL;
	for (int i = 0; i < g_nbld; i++) {
		const char *nm = g_kind[g_bld[i].kind].name;
		const BrAnim *a = strncmp(nm, "cobKinoko", 9) ? NULL : up;
		r3d_draw_world(g_kind[g_bld[i].kind].m, a, a ? (float)(branim_frames(a) - 1) : 0, g_bld[i].pos,
		               g_bld[i].yaw, 1.0f, tint);
	}
}

bool wm3d_open(int world, const char (*courses)[8], int ncourses)
{
	u64 t0 = svcGetSystemTick();
	(void)t0;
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
	r3d_layers(g_map);
	// (CS_Wn_Palm is left out: the game places it from its code, not from the map)
	static const char *const extras[] = { "CS_W%d_Ibara", "CS_W%daCloud", "CS_W%d_Cloud",
	                                      "CS_W%d_MoveCloud01", "CS_W%d_MoveCloud02" };
	for (unsigned i = 0; i < sizeof extras / sizeof *extras && g_nextra < MAX_EXTRA; i++) {
		snprintf(nm, sizeof nm, extras[i], world);
		R3DModel *m = r3d_load_beside(g_map, nm);
		if (m)
			g_extra[g_nextra++] = m;
	}

	char disc[96];
	snprintf(disc, sizeof disc, "%s/cobCourse.arc", MAP_DIR);
	g_disc = r3d_load_path(disc, "model.brres", "cobCourse");
	r3d_hide_parts(g_map, "mtCourseOBJ", is_marker);
	r3d_hide_parts(g_map, "mtKage", is_unused);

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
	g_mh = lock_locked() ? NULL : r3d_load("Mario", "model.brres", "SMH_model");   // the wrong console: no head
	r3d_hide_named(g_mh, "mat_player_hair", true);     // the full hair is for when the cap is off
	g_pa = r3d_anims_load("P_rcha", "model.brres");
	load_buildings();
	g_ready = true;
	demo_log("map %d loaded in %d ms", world, (int)((svcGetSystemTick() - t0) / CPU_TICKS_PER_MSEC));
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
	demo_log("walk %.0f units", g_total);
}

static void state(const u8 *progress, bool *open, bool *avail)
{
	bool cleared[WG_MAX_POINTS], secret[WG_MAX_POINTS];
	for (int i = 0; i < g_g.np; i++) {
		int c = g_course_of[i];
		int v = c >= 0 && progress ? progress[c] : 0;
		bool old = (v & WG_CLEARED) && !(v & (WG_NORMAL | WG_SECRET));
		cleared[i] = old || (v & WG_NORMAL);
		secret[i] = old || (v & WG_SECRET);
	}
	wg_state(&g_g, cleared, secret, open, avail);
	if (g_config.all_open) {
		for (int e = 0; e < g_g.ne; e++)
			open[e] = true;
		for (int i = 0; i < g_g.np; i++)
			avail[i] = true;
	}
}

#define MARIO 1.9f           // his size on the map, as in the game
#define WALK_SPEED 8.0f      // map units per 1/60 s

void wm3d_update(int dx, int dy, const u8 *progress)
{
	if (!g_ready)
		return;
	// by the clock, not by drawn frames: the map is slower to draw than a course
	static u64 last;
	u64 now = svcGetSystemTick();
	float dt = last ? (float)(now - last) / (float)(CPU_TICKS_PER_MSEC * 1000.0 / 60.0) : 1.0f;
	last = now;
	if (dt > 6.0f)
		dt = 1.0f;               // just back from somewhere else
	g_anim_t += dt;
	g_scene_t += dt;
	if (g_enter >= 0) {
		g_enter += dt;
		return;
	}
	bool open[WG_MAX_EDGES], avail[WG_MAX_POINTS];
	state(progress, open, avail);

	if (g_walking) {
		g_dist += WALK_SPEED * dt;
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

static float frames_of(const BrAnim *a) { return a ? (float)(branim_frames(a) > 0 ? branim_frames(a) : 1) : 1.0f; }

void wm3d_enter(void)
{
	g_enter = 0;
}

bool wm3d_entering(void)
{
	return g_ready && g_enter >= 0 && g_enter < frames_of(r3d_anim(g_pa, "course_in"));
}

// position and heading on the current way
static void mario_pos(float out[3], float *yaw, float *hop)
{
	*hop = 0;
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
		*hop = sinf(t * 3.14159f) * 40.0f;
		out[1] += *hop;
	}
	float vx = b[0] - a[0], vz = b[2] - a[2];
	if (fabsf(vx) + fabsf(vz) > 1e-3f)
		*yaw = atan2f(vx, vz) * 57.29578f;
}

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

// The game's colours for a course's disc: a slow red glow while it can be played and has
// not been (cobCourseOpen, 100 frames), blue once it has, none when no road leads there.
static void draw_discs(const u8 *progress)
{
	bool open[WG_MAX_EDGES], avail[WG_MAX_POINTS];
	state(progress, open, avail);
	float t = fmodf(g_scene_t, 100.0f) / 50.0f;
	t = t > 1 ? 2 - t : t;
	const float red[3] = { (0x26 + (0xB0 - 0x26) * t) / 255.0f, 0x2D * t / 255.0f, 0x21 * t / 255.0f };
	static const float blue[3] = { 0x23 / 255.0f, 0x23 / 255.0f, 1 }, none[3] = { 0, 0, 0 };
	for (int i = 0; g_disc && i < g_g.np; i++) {
		int c = g_course_of[i];
		if (c >= 0 && g_g.p[i].has_pos)
			r3d_draw_lamp(g_disc, "mtCourse", progress && progress[c] & WG_CLEARED ? blue : avail[i] ? red : none,
			              g_g.p[i].pos, 1.0f);
	}
}

void wm3d_draw(const u8 *progress)
{
	if (!g_ready)
		return;
	hide_closed_roads(progress);
	float mp[3];
	float hop;
	mario_pos(mp, &g_yaw, &hop);

	// the camera looks at Mario wherever he is, but does not hop with him
	const float at[3] = { mp[0], mp[1] - hop, mp[2] };
	// the game's own camera: this far away, looking down by 28 degrees, through a long lens
	const float FAR = 2400.0f, DOWN = 28.0f * 3.14159265f / 180.0f;
	const float eye[3] = { at[0], at[1] + FAR * sinf(DOWN), at[2] + FAR * cosf(DOWN) };

	static const float white[4] = { 1, 1, 1, 1 };
	r3d_begin_world(400, 240, eye, at, 16.0f, 1000.0f, 40000.0f);
	r3d_layers_at(g_map, g_scene_t);
	r3d_draw_static(g_map, white);
	for (int i = 0; i < g_nextra; i++)
		r3d_draw_static(g_extra[i], white);
	draw_discs(progress);
	draw_buildings(white);

	if (g_mb && g_pa) {
		const float sp[3] = { mp[0], mp[1] + 2.0f, mp[2] };
		r3d_draw_blob(sp, 34.0f * MARIO / 3.0f, 0.45f);
		const char *an = hop > 0 ? "jump" : g_walking ? "walk" : "wait";
		const BrAnim *a = r3d_anim(g_pa, an);
		float fr = a ? fmodf(g_anim_t * 0.5f, frames_of(a)) : 0;
		if (g_enter >= 0 && r3d_anim(g_pa, "course_in")) {
			a = r3d_anim(g_pa, "course_in");
			fr = fminf(g_enter, frames_of(a) - 1);
		}
		float yaw = g_walking ? g_yaw : 0.0f;
		r3d_draw_world_attached(g_mb, g_mh, "face_1", a, fr, mp, yaw, MARIO, white);
	}
	r3d_end();
}
