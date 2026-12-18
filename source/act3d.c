#include <math.h>
#include <stdio.h>
#include <string.h>
#include "act3d.h"
#include "r3d.h"

enum { SZ_SMALL, SZ_BIG, SZ_FIRE };

static R3DModel *g_body[3], *g_head[3];
static R3DAnims *g_pa;               // player animations (P_rcha)
static R3DModel *g_goomba;
static R3DAnims *g_ga;
static bool g_loaded, g_on = true;
static char g_status[64] = "3D: not loaded";

typedef struct {
	char key[120];
	R3DModel *m;
	R3DAnims *a;
} Named;
static Named g_named[24];
static int g_nnamed;

typedef struct {
	bool tried, ok;
	R3DModel *m;
	R3DAnims *a;
	const BrAnim *anim;
	float scale;
} EnemyLoad;
static EnemyLoad g_en[EN_COUNT];

static R3DModel *g_bg[2];            // [0] bgA, [1] bgB
static int g_bg_id[2] = { -1, -1 };

static const float PLAYER_SCALE[3] = { 0.9f, 1.2f, 1.2f };

void act3d_init(void)
{
	if (!r3d_init()) {
		snprintf(g_status, sizeof g_status, "3D: shader failed");
		return;
	}
	static const char *const bodies[3] = { "SMB_model", "MB_model", "MB_model" };
	static const char *const heads[3] = { "SMH_model", "MH_model", "MH_model" };
	int ok = 0;
	for (int i = 0; i < 3; i++) {
		g_body[i] = r3d_load("Mario", "model.brres", bodies[i]);
		g_head[i] = r3d_load("Mario", "model.brres", heads[i]);
		if (i == SZ_FIRE) {
			r3d_set_variant(g_body[i], '1', "player_");
			r3d_set_variant(g_head[i], '1', "player_");
		}
		ok += g_body[i] != NULL;
	}
	g_pa = r3d_anims_load("P_rcha", "model.brres");
	g_goomba = r3d_load("kuribo", "kuribo.brres", "kuribo");
	g_ga = r3d_anims_load("kuribo", "kuribo.brres");
	g_loaded = true;
	snprintf(g_status, sizeof g_status, "3D: mario %s, goomba %s",
	         ok == 3 && g_pa ? "ok" : "missing", g_goomba ? "ok" : "missing");
}

void act3d_exit(void)
{
	for (int i = 0; i < 3; i++) {
		r3d_free(g_body[i]);
		r3d_free(g_head[i]);
		g_body[i] = g_head[i] = NULL;
	}
	for (int i = 0; i < 2; i++) {
		r3d_free(g_bg[i]);
		g_bg[i] = NULL;
		g_bg_id[i] = -1;
	}
	for (int i = 0; i < g_nnamed; i++) {
		r3d_free(g_named[i].m);
		r3d_anims_free(g_named[i].a);
	}
	g_nnamed = 0;
	for (int i = 0; i < EN_COUNT; i++) {
		r3d_free(g_en[i].m);
		r3d_anims_free(g_en[i].a);
		g_en[i] = (EnemyLoad){ 0 };
	}
	r3d_free(g_goomba);
	r3d_anims_free(g_pa);
	r3d_anims_free(g_ga);
	g_goomba = NULL;
	g_pa = g_ga = NULL;
	r3d_exit();
	g_loaded = false;
}

bool act3d_ok(void) { return g_loaded && g_on; }

void act3d_toggle(void)
{
	g_on = !g_on;
}

const char *act3d_status(void) { return g_on ? g_status : "3D: off (L)"; }

static float frames_of(const BrAnim *a) { return a ? (float)(branim_frames(a) > 0 ? branim_frames(a) : 1) : 1.0f; }

bool act3d_player(const Player *p, float x, float y)
{
	static float phase, air_t, idle_t;
	if (!act3d_ok())
		return false;
	int set = p->fire ? SZ_FIRE : p->big ? SZ_BIG : SZ_SMALL;
	R3DModel *body = g_body[set], *head = g_head[set];
	if (!body || !g_pa)
		return false;
	const char *name;
	float frame = 0, yaw = p->facing_left ? -90.0f : 90.0f, sc = PLAYER_SCALE[set];
	float speed = fabsf(p->vx);
	if (p->dead) {
		name = "dead";
		yaw = 0;
		sc *= 0.75f;
	} else if (!p->on_ground) {
		name = p->vy < 0 ? "jump" : "jump2";
		air_t += 1.0f;
		const BrAnim *a = r3d_anim(g_pa, name);
		frame = fminf(air_t * 0.8f, frames_of(a) - 1.0f);
	} else if (speed > 1.6f && ((p->vx > 0) == p->facing_left)) {
		// sliding against the facing direction: the disc's own "turn" animation
		air_t = 0;
		name = "turn";
		const BrAnim *a = r3d_anim(g_pa, name);
		phase += 0.4f;
		frame = fminf(phase, frames_of(a) - 1.0f);
	} else if (speed > 0.1f) {
		air_t = 0;
		bool run = speed > 2.9f;
		name = run ? "run" : "walk";
		phase += speed * (run ? 0.085f : 0.11f);
		const BrAnim *a = r3d_anim(g_pa, name);
		frame = fmodf(phase / 8.0f, 1.0f) * frames_of(a);
	} else {
		air_t = 0;
		phase = 0;
		name = "wait";
		idle_t += 1.0f;
		const BrAnim *a = r3d_anim(g_pa, name);
		frame = fmodf(idle_t * 0.5f, frames_of(a));
	}
	const BrAnim *a = r3d_anim(g_pa, name);
	if (!a)
		return false;
	R3DPlace pl = { .x = x, .y = y, .scale = sc, .yaw = yaw, .tint = { 1, 1, 1, 1 } };
	if (p->star > 0) {
		static const float cols[4][3] = { { 1, 0.4f, 0.4f }, { 1, 1, 0.4f }, { 0.5f, 1, 0.5f }, { 0.5f, 0.8f, 1 } };
		const float *c = cols[(p->star / 4) & 3];
		pl.tint[0] = c[0]; pl.tint[1] = c[1]; pl.tint[2] = c[2];
	}
	r3d_begin(400, 240);
	r3d_draw_attached(body, head, "face_1", a, frame, &pl);
	r3d_end();
	return true;
}

bool act3d_goomba(float x, float y, bool facing_left, int anim, bool squashed)
{
	if (!act3d_ok() || !g_goomba || !g_ga)
		return false;
	const BrAnim *a = r3d_anim(g_ga, "walk");
	if (!a)
		return false;
	float frame = fmodf((float)(anim % 32) / 32.0f, 1.0f) * frames_of(a);
	R3DPlace pl = { .x = x, .y = y, .scale = 1.15f, .yaw = facing_left ? -70.0f : 70.0f,
	                .tint = { 1, 1, 1, 1 }, .yscale = squashed ? 0.33f : 1.0f };
	r3d_begin(400, 240);
	r3d_draw(g_goomba, a, squashed ? 0 : frame, &pl);
	r3d_end();
	return true;
}

// ---------------------------------------------------------------- backgrounds

void act3d_set_background(int bga, int bgb)
{
	if (!g_loaded)
		return;
	int want[2] = { bga, bgb };
	for (int i = 0; i < 2; i++) {
		if (g_bg_id[i] == want[i])
			continue;
		r3d_free(g_bg[i]);
		g_bg[i] = NULL;
		g_bg_id[i] = want[i];
		if (want[i] >= 0 && want[i] != 0xFFFF) {
			char name[24];
			snprintf(name, sizeof name, "bg%c_%04X", i == 0 ? 'A' : 'B', want[i]);
			char file[32];
			snprintf(file, sizeof file, "%s.brres", name);
			g_bg[i] = r3d_load(name, file, name);
		}
	}
}

// One layer tiled sideways. The placement is the one the pre-rendered
// background used (tools/mklevels.py renders the model front-on at 0.55
// pixels per unit; main drew it at 0.3 horizontal parallax, settling near
// the bottom of the zone).
static void layer(R3DModel *m, float cam_x, float cam_y, float bottom_cam, float px, float py)
{
	const float K = 0.55f;
	float lo[2], hi[2];
	r3d_bounds(m, lo, hi);
	float bw = (hi[0] - lo[0]) * K, bh = (hi[1] - lo[1]) * K;
	if (bw < 8 || bh < 8)
		return;
	float by = 240.0f - bh * 0.55f - (cam_y - bottom_cam) * py;
	float bx = -fmodf(cam_x * px, bw);
	for (float x = bx; x < 400.0f; x += bw) {
		R3DPlace pl = { .x = x - lo[0] * K, .y = by + hi[1] * K, .scale = K, .yaw = 0,
		                .tint = { 1, 1, 1, 1 }, .flat = true };
		r3d_draw(m, NULL, 0, &pl);
	}
}

bool act3d_background(float cam_x, float cam_y, float bottom_cam)
{
	if (!act3d_ok() || (!g_bg[0] && !g_bg[1]))
		return false;
	r3d_begin(400, 240);
	if (g_bg[1])
		layer(g_bg[1], cam_x, cam_y, bottom_cam, 0.15f, 0.08f);
	if (g_bg[0])
		layer(g_bg[0], cam_x, cam_y, bottom_cam, 0.3f, 0.15f);
	r3d_end();
	return true;
}

// ---------------------------------------------------------------- named models

bool act3d_named(const char *arc, const char *brres, const char *model, const char *anim,
                 float x, float y, float scale, bool left, int tick, float roll_deg)
{
	if (!act3d_ok())
		return false;
	char key[120];
	snprintf(key, sizeof key, "%s/%s/%s", arc, brres, model);
	Named *n = NULL;
	for (int i = 0; i < g_nnamed; i++)
		if (!strcmp(g_named[i].key, key))
			n = &g_named[i];
	if (!n) {
		if (g_nnamed >= 24)
			return false;
		n = &g_named[g_nnamed++];
		snprintf(n->key, sizeof n->key, "%s", key);
		n->m = r3d_load(arc, brres, model);
		n->a = r3d_anims_load(arc, brres);
	}
	if (!n->m)
		return false;
	const BrAnim *a = anim && anim[0] ? r3d_anim(n->a, anim) : NULL;
	float frame = a ? fmodf((float)tick * 0.5f, frames_of(a)) : 0.0f;
	R3DPlace pl = { .x = x, .y = y, .scale = scale, .yaw = left ? -70.0f : 70.0f,
	                .tint = { 1, 1, 1, 1 } };
	(void)roll_deg;
	r3d_begin(400, 240);
	r3d_draw(n->m, a, frame, &pl);
	r3d_end();
	return true;
}

// ------------------------------------------------------------ other enemies

// Likely archive names (unverified: the Japanese enemy names). The first
// that loads is used; models.cfg entries are tried before these.
static const char *const ENEMY_NAME[EN_COUNT][2] = {
	{ "nokonoko", "noko" },       // Koopa
	{ "met", "metto" },           // Buzzy Beetle
	{ "togezo", "togezo_met" },   // Spiny
	{ "karon", "karon_bone" },    // Dry Bones
};
static const char *const ENEMY_ANIMS[] = { "walk", "run", "move", "wait" };

static ModelCfg g_mcfg[8];
static int g_nmcfg;
static bool g_mcfg_read;

static void read_models_cfg(void)
{
	if (g_mcfg_read)
		return;
	g_mcfg_read = true;
	FILE *f = fopen("sdmc:/3ds/nsmbw-3ds/models.cfg", "r");
	if (!f)
		return;
	char line[200];
	while (fgets(line, sizeof line, f) && g_nmcfg < 8)
		if (modelcfg_parse_line(line, &g_mcfg[g_nmcfg]))
			g_nmcfg++;
	fclose(f);
}

static void load_enemy(int en)
{
	EnemyLoad *l = &g_en[en];
	l->tried = true;
	l->scale = 1.15f;
	read_models_cfg();
	const char *anim = NULL;
	for (int i = 0; i < g_nmcfg && !l->m; i++) {
		if (g_mcfg[i].enemy != en)
			continue;
		l->m = r3d_load(g_mcfg[i].arc, g_mcfg[i].brres, g_mcfg[i].model);
		if (l->m) {
			l->a = r3d_anims_load(g_mcfg[i].arc, g_mcfg[i].brres);
			if (g_mcfg[i].scale > 0)
				l->scale = g_mcfg[i].scale;
			anim = g_mcfg[i].anim[0] ? g_mcfg[i].anim : NULL;
		}
	}
	for (int i = 0; i < 2 && !l->m; i++) {
		char file[48];
		snprintf(file, sizeof file, "%s.brres", ENEMY_NAME[en][i]);
		l->m = r3d_load(ENEMY_NAME[en][i], file, ENEMY_NAME[en][i]);
		if (l->m)
			l->a = r3d_anims_load(ENEMY_NAME[en][i], file);
	}
	if (!l->a)
		return;
	if (anim)
		l->anim = r3d_anim(l->a, anim);
	for (unsigned i = 0; i < sizeof ENEMY_ANIMS / sizeof *ENEMY_ANIMS && !l->anim; i++)
		l->anim = r3d_anim(l->a, ENEMY_ANIMS[i]);
}

bool act3d_enemy(int en, float x, float y, bool left, int tick)
{
	if (!act3d_ok() || en < 0 || en >= EN_COUNT)
		return false;
	EnemyLoad *l = &g_en[en];
	if (!l->tried)
		load_enemy(en);
	if (!l->m)
		return false;
	float frame = l->anim ? fmodf((float)(tick % 32) / 32.0f, 1.0f) * frames_of(l->anim) : 0.0f;
	R3DPlace pl = { .x = x, .y = y, .scale = l->scale, .yaw = left ? -70.0f : 70.0f,
	                .tint = { 1, 1, 1, 1 } };
	r3d_begin(400, 240);
	r3d_draw(l->m, l->anim, frame, &pl);
	r3d_end();
	return true;
}
