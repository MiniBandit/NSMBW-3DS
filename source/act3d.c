#include <math.h>
#include <stdio.h>
#include <string.h>
#include "act3d.h"
#include "backdrop.h"
#include "playeranim.h"
#include "stereo.h"
#include "r3d.h"


static R3DModel *g_body[FORM_COUNT], *g_head[FORM_COUNT];
bool act3d_headless;
static R3DAnims *g_pa;               // player animations (P_rcha)
static R3DModel *g_goomba;
static R3DAnims *g_ga;
static bool g_loaded, g_on = true;
static char g_status[64] = "3D: not loaded";

// models and animation sets by name, shared by everything that uses them
typedef struct { char key[124]; R3DModel *m; } ModelSlot;
typedef struct { char key[84]; R3DAnims *a; } AnimSlot;
static ModelSlot g_models[128];
static AnimSlot g_anims[48];
static int g_nmodels, g_nanims;

typedef struct {
	bool tried, ok;
	R3DModel *m;
	R3DAnims *a;
	const BrAnim *anim;
	float scale;
} EnemyLoad;
static EnemyLoad g_en[EN_COUNT];

static PlayerAnim g_mario;
static BrLive g_mario_pose;
static const R3DModel *g_mario_body;     // whose pose that is
static const BrAnim *g_mario_anim[PA_COUNT];
static float g_mario_frames[PA_COUNT], g_mario_w = 1.0f;
static const BrAnim *g_mount_anim[PA_COUNT], *g_eat_anim[2][2][5];     // Yoshi's to go with them; and his and Mario's for the tongue, [2]: ducking
static BrLive g_mount_pose;
static bool g_rode;
static int g_form, g_anim_set = -1;      // what he wears, and whose animations those are

static R3DModel *get_model(const char *arc, const char *brres, const char *model, char variant, const char *prefix);
static R3DAnims *get_anims(const char *arc, const char *brres);

static R3DModel *g_bg[2][3];         // [0] bgA, [1] bgB; one per different model id
static unsigned g_bg_groups[2];      // which Scroll parts they have
static LvBg g_bg_def[2];
static bool g_bg_set;

// What he wears, by FORM_*. All bodies are drawn at the same size, as everyone else; `hips`:
// r3d_fit_bones (0x802f1100). The mini is the small one at 0.6, as far as he shrinks to it.
static const struct { const char *body, *head; char variant; float scale, hips; } LOOK[FORM_COUNT] = {
	[FORM_SMALL]     = { "SMB_model",  "SMH_model",  0,   1.5f, 0.546f },
	[FORM_BIG]       = { "MB_model",   "MH_model",   0,   1.5f, 1 },
	[FORM_FIRE]      = { "MB_model",   "MH_model",   '1', 1.5f, 1 },
	[FORM_MINI]      = { "SMB_model",  "SMH_model",  0,   0.9f, 0.546f },
	[FORM_PROPELLER] = { "PLMB_model", "PLMH_model", 0,   1.5f, 1 },
	[FORM_PENGUIN]   = { "PMB_model",  "PMH_model",  0,   1.5f, 0.72f },
	[FORM_ICE]       = { "MB_model",   "MH_model",   '2', 1.5f, 1 },
};
static bool g_look_tried[FORM_COUNT];

// The mini is the small one drawn smaller.
static int look_of(int form) { return form == FORM_MINI ? FORM_SMALL : form; }

static void load_look(int form)
{
	int i = look_of(form);
	if (g_look_tried[i])
		return;
	g_look_tried[i] = true;
	g_body[i] = r3d_load("Mario", "model.brres", LOOK[i].body);
	g_head[i] = r3d_load("Mario", "model.brres", LOOK[i].head);
	r3d_fit_bones(g_body[i], LOOK[i].hips);
	r3d_hide_named(g_head[i], "mat_player_hair", true);   // the full hair is for when the cap is off
	if (LOOK[i].variant) {
		r3d_set_variant(g_body[i], LOOK[i].variant, "player_");
		r3d_set_variant(g_head[i], LOOK[i].variant, "player_");
	}
}

static void free_look(int i)
{
	r3d_free(g_body[i]);
	r3d_free(g_head[i]);
	g_body[i] = g_head[i] = NULL;
	g_look_tried[i] = false;
}

void act3d_form_preload(int form)
{
	if (g_loaded && form >= 0 && form < FORM_COUNT)
		load_look(form);
}

void act3d_init(void)
{
	if (!r3d_init()) {
		snprintf(g_status, sizeof g_status, "3D: shader failed");
		return;
	}
	int ok = 0;
	for (int i = FORM_SMALL; i <= FORM_FIRE; i++) {     // the rest when it is put on
		load_look(i);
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
	for (int i = 0; i < FORM_COUNT; i++)
		free_look(i);
	act3d_set_background(NULL);
	act3d_release_props();
	r3d_free(g_goomba);
	r3d_anims_free(g_pa);
	memset(g_mario_anim, 0, sizeof g_mario_anim);
	brlive_free(&g_mario_pose);
	brlive_free(&g_mount_pose);
	r3d_anims_free(g_ga);
	g_goomba = NULL;
	g_pa = g_ga = NULL;
	r3d_exit();
	g_loaded = false;
}

void act3d_release_props(void)
{
	for (int i = FORM_MINI; i < FORM_COUNT; i++)
		if (i != g_form)
			free_look(i);
	for (int i = 0; i < g_nmodels; i++)
		r3d_free(g_models[i].m);
	for (int i = 0; i < g_nanims; i++)
		r3d_anims_free(g_anims[i].a);
	g_nmodels = g_nanims = 0;
	if (g_anim_set == 3)                     // half of them were Yoshi's
		g_anim_set = -1;
	g_mount_pose.over = NULL;
	for (int i = 0; i < EN_COUNT; i++) {
		r3d_free(g_en[i].m);
		r3d_anims_free(g_en[i].a);
		g_en[i] = (EnemyLoad){ 0 };
	}
}

bool act3d_ok(void) { return g_loaded && g_on; }

void act3d_toggle(void)
{
	g_on = !g_on;
}

const char *act3d_status(void) { return g_on ? g_status : "3D: off (L)"; }

static float frames_of(const BrAnim *a) { return a ? (float)(branim_frames(a) > 0 ? branim_frames(a) : 1) : 1.0f; }

void act3d_player_reset(void)
{
	g_mario = (PlayerAnim){ 0 };
	g_mario_w = 1.0f;
}

// The table's second and third column, where they are not just the name with an R.
static const char *riding_name(int id)
{
	switch (id) {
	case PA_POLE_START: return "tree_start";
	case PA_POLE: return "tree_wait";
	case PA_GOAL_POSE: return "tree_pose";
	case PA_JUMP_B: case PA_JUMP_C: case PA_STAR: return "jump";
	case PA_FALL_B: return "jump2";
	case PA_LAND_B: return "jumped";
	default: return PLAYER_ANIMS[id].name;
	}
}

static void eat_anims(void)
{
	static const char *const NAME[5] = { "eat", "eat_fail", "eat_success", "eat_successB", "eat_out" };
	for (int low = 0; low < 2; low++)
		for (int i = 0; i < 5; i++) {
			char n[40];
			snprintf(n, sizeof n, "YB_R%s%s", low ? "S" : "", NAME[i]);
			g_eat_anim[0][low][i] = r3d_anim(get_anims("Y_rcha", "model.brres"), n);
			g_eat_anim[1][low][i] = r3d_anim(g_pa, n + 3);
		}
}

void act3d_player_step(const Player *p, bool threw)
{
	if (!g_pa)
		return;
	g_form = p->form;
	// the suits have some of their own
	int suit = p->ride ? 3 : g_form == FORM_PENGUIN ? 1 : g_form == FORM_PROPELLER ? 2 : 0;
	if (!g_mario_anim[PA_WAIT] || suit != g_anim_set) {
		g_anim_set = suit;
		for (int i = 0; i < PA_COUNT; i++) {
			char own[40];
			snprintf(own, sizeof own, "%s%s", suit == 1 ? "P_" : suit == 2 ? "PL_" : i == PA_RIDE_ON || i == PA_FLUTTER ? "" : "R",
			         suit == 3 ? riding_name(i) : PLAYER_ANIMS[i].name);
			g_mario_anim[i] = suit ? r3d_anim(g_pa, own) : NULL;
			if (!g_mario_anim[i] && suit == 3)
				snprintf(own, sizeof own, "Rwait"), g_mario_anim[i] = r3d_anim(g_pa, own);
			if (suit == 3) {
				char his[48];
				snprintf(his, sizeof his, "YB_%s", own);
				g_mount_anim[i] = r3d_anim(get_anims("Y_rcha", "model.brres"), his);
			}
			if (!g_mario_anim[i])
				g_mario_anim[i] = r3d_anim(g_pa, PLAYER_ANIMS[i].name);
			g_mario_frames[i] = frames_of(g_mario_anim[i]);
		}
	}
	player_anim_step(&g_mario, p, g_mario_frames, threw);
	g_mario_pose.over = g_mount_pose.over = NULL;
	if (p->ride && p->eat) {
		eat_anims();
		g_mount_pose.over = g_eat_anim[0][p->crouch][p->eat - 1];
		g_mario_pose.over = g_eat_anim[1][p->crouch][p->eat - 1];
		g_mount_pose.over_from = g_mario_pose.over_from = "spin";
		g_mount_pose.over_frame = g_mario_pose.over_frame = p->eat_f;
	}
	g_mario_w = g_mario.blend > 0 ? 1.0f / (g_mario.blend + 1.0f) : 1.0f;
	g_mario.blend = fmaxf(g_mario.blend - 1.0f, 0);
}

const char *act3d_player_pose(void) { return PLAYER_ANIMS[g_mario.id].name; }

// Two steps to a round of his walk and run.
int act3d_step(const Player *p)
{
	static int last;
	bool runs = g_mario.id >= PA_RUN && g_mario.id <= PA_DASH2 && p->on_ground && p->vx != 0;
	int half = runs && g_mario_frames[g_mario.id] > 0 ? 1 + (g_mario.frame * 2 >= g_mario_frames[g_mario.id]) : 0;
	int now = half != last ? half : 0;
	last = half;
	return now;
}

static float g_rotor;

static R3DModel *mount(void) { return get_model("Yoshi", "model.brres", "YB_model", 0, ""); }

// His place on Yoshi's hips (0x801456bc): moved by so much, by what he wears, turned -125
// degrees about z and -90 about y, at the size he has.
static void seat_of(int form, float size, float m[12])
{
	static const float AT[4][2] = { { -9.2f, -6.5f }, { -2.5f, -7 }, { 1, -6.5f }, { -5.5f, -6 } };
	const float *at = AT[form == FORM_SMALL ? 1 : form == FORM_MINI ? 2 : form == FORM_PENGUIN ? 3 : 0];
	const float c = -0.5735764f, s = -0.8191520f;
	const float r[12] = { 0, -s, -c, at[0], 0, c, -s, at[1], 1, 0, 0, 0 };
	for (int i = 0; i < 12; i++)
		m[i] = (i & 3) == 3 ? r[i] : r[i] * size;
}

bool act3d_yoshi(const char *anim, float x, float y, bool left, float frame, bool once)
{
	if (!act3d_ok())
		return false;
	R3DModel *m = mount();
	const BrAnim *a = r3d_anim(get_anims("Y_rcha", "model.brres"), anim);
	if (!m)
		return false;
	R3DPlace pl = { .x = x, .y = y, .scale = 1.5f, .yaw = left ? -67.5f : 67.5f, .tint = { 1, 1, 1, 1 }, .lit = true };
	r3d_begin(400, 240);
	r3d_draw(m, a, once ? fminf(frame, frames_of(a) - 1.0f) : fmodf(frame, frames_of(a)), &pl);
	r3d_end();
	return true;
}

bool act3d_player(const Player *p, float x, float y)
{
	if (!act3d_ok())
		return false;
	int set = look_of(p->form);
	load_look(set);
	if (!g_body[set])
		set = p->big ? FORM_BIG : FORM_SMALL;
	R3DModel *body = g_body[set], *head = act3d_headless ? NULL : g_head[set];
	if (set == FORM_PROPELLER && p->prop && p->prop != PROP_DRILL)     // the thing on his helmet
		g_rotor = fmodf(g_rotor + (p->prop == PROP_UP ? 67.0f : p->prop_t < 100 ? 27.0f : 5.5f), 360.0f);
	if (set == FORM_PROPELLER)
		r3d_turn(head, "player_plp", 1, g_rotor);
	const BrAnim *a = g_mario_anim[g_mario.id];
	if (!body || !g_pa || !a)
		return false;
	float frame = g_mario.frame, yaw = g_mario.yaw, sc = LOOK[p->form].scale;
	if (g_mario_body != body) {              // the sizes have different bones
		g_mario_body = body;
		g_mario_w = 1.0f;
	}
	R3DPlace pl = { .x = x, .y = y, .scale = sc, .yaw = yaw, .tint = { 1, 1, 1, 1 }, .lit = true };
	if (p->star > 0) {
		static const float cols[4][3] = { { 1, 0.4f, 0.4f }, { 1, 1, 0.4f }, { 0.5f, 1, 0.5f }, { 0.5f, 0.8f, 1 } };
		const float *c = cols[(p->star / 4) & 3];
		pl.tint[0] = c[0]; pl.tint[1] = c[1]; pl.tint[2] = c[2];
	}
	if (p->ride != g_rode)
		g_mario_w = 1.0f;
	g_rode = p->ride;
	r3d_begin(400, 240);
	if (p->ride && mount()) {
		float seat[12];
		seat_of(p->form, sc / 1.5f, seat);
		pl.scale = 1.5f;
		r3d_draw_rider(mount(), "skl_root", g_mount_anim[g_mario.id], &g_mount_pose, seat, body, head, "face_1", a, &g_mario_pose,
		               frame, g_mario_w, &pl);
	} else
		r3d_draw_live(body, head, "face_1", a, frame, &g_mario_pose, g_mario_w, &pl);
	r3d_end();
	return true;
}

static float g_turn;                 // act3d_tumble()
#define FACING 45.0f                 // how far enemies are turned to the side (0x8042c1a4)

bool act3d_goomba(float x, float y, bool facing_left, int anim, bool squashed)
{
	if (!act3d_ok() || !g_goomba || !g_ga)
		return false;
	const BrAnim *a = r3d_anim(g_ga, "walk");
	if (!a)
		return false;
	float frame = fmodf((float)anim, frames_of(a));
	R3DPlace pl = { .x = x, .y = y, .scale = 1.5f, .yaw = (facing_left ? -FACING : FACING) + g_turn,
	                .tint = { 1, 1, 1, 1 }, .yscale = squashed ? 0.33f : 1.0f, .lit = true };
	r3d_begin(400, 240);
	r3d_draw(g_goomba, a, squashed ? 0 : frame, &pl);
	r3d_end();
	return true;
}

// ---------------------------------------------------------------- backgrounds

static void free_layer(int i)
{
	for (int k = 0; k < 3; k++) {
		r3d_free(g_bg[i][k]);
		g_bg[i][k] = NULL;
	}
	g_bg_groups[i] = 0;
}

void act3d_set_background(const LvBg bg[2])
{
	if (!g_loaded)
		return;
	for (int i = 0; i < 2; i++) {
		if (!bg) {
			free_layer(i);
			continue;
		}
		if (g_bg_set && !memcmp(g_bg_def[i].id, bg[i].id, sizeof bg[i].id)) {
			g_bg_def[i] = bg[i];
			continue;
		}
		free_layer(i);
		g_bg_def[i] = bg[i];
		for (int k = 0; k < 3; k++) {
			int id = bg[i].id[k];
			if (id == 0 || id == 0x000A || id == 0xFFFF || (k > 0 && id == bg[i].id[0]) || (k > 1 && id == bg[i].id[1]))
				continue;              // nothing, the empty model, or loaded for a row above
			char name[24], file[32];
			snprintf(name, sizeof name, "bg%c_%04X", i == 0 ? 'A' : 'B', (unsigned)id);
			snprintf(file, sizeof file, "%s.brres", name);
			g_bg[i][k] = r3d_load(name, file, name);
			g_bg_groups[i] |= r3d_backdrop_prepare(g_bg[i][k]);
		}
	}
	g_bg_set = bg != NULL;
}

// One layer. near, far: how deep its first and last part are behind the screen.
static void layer(int i, float dx, float below, float above, float near, float far)
{
	Backdrop b;
	float shift[BD_GROUPS];
	backdrop_place(g_bg_def, i, g_bg_groups[i], dx, below, above, view_h() / 1.5f, &b);
	stereo_depth(near);
	float base = stereo_shift();
	r3d_begin(400, 240);
	int n = 0, k = 0;
	for (int g = 0; g < BD_GROUPS; g++)
		n += (int)(g_bg_groups[i] >> g & 1);
	for (int g = 0; g < BD_GROUPS; g++) {
		stereo_depth(near + (n > 1 ? (far - near) * (float)k / (float)(n - 1) : 0));
		shift[g] = stereo_shift() - base;
		k += (int)(g_bg_groups[i] >> g & 1);
	}
	stereo_depth(far);
	for (int row = -1; row < 12; row++) {
		int id = backdrop_model(&g_bg_def[i], row);
		if (id < 0)
			continue;
		while (id > 0 && !g_bg[i][id])       // the same model as a row above it
			id--;
		R3DBackdrop p = { .x = b.x, .y = b.y, .shift = shift, .scale = b.scale, .step_x = b.step_x,
		                  .dy = b.step_y * (float)row, .depth = i ? 1 : 2, .haze = g_bg_def[i].haze,
		                  .haze_near = g_bg_def[i].haze_near, .haze_far = g_bg_def[i].haze_far };
		r3d_backdrop(g_bg[i][id], &p);
	}
	r3d_end();
}

bool act3d_background(float dx, float below, float above)
{
	if (!act3d_ok() || !g_bg_set || (!g_bg_groups[0] && !g_bg_groups[1]))
		return false;
	const float U = 1.0f / 1.5f;
	layer(1, dx * U, below * U, above * U, 8.0f, 10.0f);
	layer(0, dx * U, below * U, above * U, 5.5f, 8.0f);
	return true;
}

// ---------------------------------------------------------------- named models

static R3DModel *get_model(const char *arc, const char *brres, const char *model,
                           char variant, const char *prefix)
{
	char key[124];
	snprintf(key, sizeof key, "%s/%s/%s%c%s", arc, brres, model, variant ? variant : '0', prefix && *prefix == ',' ? prefix : "");
	for (int i = 0; i < g_nmodels; i++)
		if (!strcmp(g_models[i].key, key))
			return g_models[i].m;
	if (g_nmodels >= (int)(sizeof g_models / sizeof *g_models))
		return NULL;
	ModelSlot *n = &g_models[g_nmodels++];
	snprintf(n->key, sizeof n->key, "%s", key);
	n->m = r3d_load(arc, brres, model);
	if (n->m && variant)
		r3d_set_variant(n->m, variant, prefix);
	return n->m;
}

static R3DAnims *get_anims(const char *arc, const char *brres)
{
	char key[84];
	snprintf(key, sizeof key, "%s/%s", arc, brres);
	for (int i = 0; i < g_nanims; i++)
		if (!strcmp(g_anims[i].key, key))
			return g_anims[i].a;
	if (g_nanims >= (int)(sizeof g_anims / sizeof *g_anims))
		return NULL;
	AnimSlot *n = &g_anims[g_nanims++];
	snprintf(n->key, sizeof n->key, "%s", key);
	return n->a = r3d_anims_load(arc, brres);
}

static float g_copies_yaw, g_stretch;

void act3d_copies_yaw(float deg) { g_copies_yaw = deg; }

bool act3d_copies(const char *arc, const char *model, const char *anim, const float (*at)[2], int n,
                  float roll, int tick)
{
	float yaw = g_copies_yaw;
	float stretch = g_stretch;
	g_copies_yaw = g_stretch = 0;
	if (!act3d_ok())
		return false;
	char brres[40];
	snprintf(brres, sizeof brres, "%.30s.brres", arc);
	char name[48], variant = 0;          // "model#2": its pictures ending in .0 become .2
	snprintf(name, sizeof name, "%s", model);
	char *hash = strchr(name, '#');
	if (hash) {
		*hash = 0;
		variant = hash[1];
	}
	R3DModel *m = get_model(arc, brres, name, variant, hash && hash[2] == ',' ? hash + 2 : "");
	if (!m)
		return false;
	const BrAnim *a = anim ? r3d_anim(get_anims(arc, brres), anim) : NULL;
	float frame = a ? fminf((float)tick, frames_of(a) - 1.0f) : 0.0f;
	r3d_begin(400, 240);
	for (int i = 0; i < n; i++) {
		R3DPlace pl = { .x = at[i][0], .y = at[i][1], .scale = 1.5f, .tint = { 1, 1, 1, 1 }, .lit = true, .roll = roll, .yaw = yaw, .yscale = stretch };
		r3d_draw(m, a, frame, &pl);
	}
	r3d_end();
	return true;
}

void act3d_stretch(float k) { g_stretch = k; }

void act3d_hide(const char *arc, const char *model, const char *material, bool hide)
{
	char brres[40];
	snprintf(brres, sizeof brres, "%.30s.brres", arc);
	R3DModel *m = act3d_ok() ? get_model(arc, brres, model, 0, "") : NULL;
	if (m)
		r3d_hide_named(m, material, hide);
}

void act3d_aim(const char *arc, const char *model, const char *bone, float deg)
{
	char brres[40];
	snprintf(brres, sizeof brres, "%.30s.brres", arc);
	r3d_aim(get_model(arc, brres, model, 0, ""), bone, deg);
}

bool act3d_balloon(float x, float y, float scale, int number)
{
	// its skin, the number on it, and what shines on it
	static const char *const SKIN[3] = { ",skin", ",number", ",shine" };
	if (!act3d_ok())
		return false;
	for (int i = 0; i < 3; i++) {
		char tex[24];
		snprintf(tex, sizeof tex, i == 0 ? "MG_balloonA.0" : i == 1 ? "MG_balloonB.%d" : "MG_balloon_env", number - 1);
		R3DModel *m = get_model("MG_balloon", "MG_balloon.brres", "MG_balloon", (char)(i == 1 ? '0' + number : '0'), SKIN[i]);
		r3d_ball(m, tex);
		R3DPlace pl = { .x = x, .y = y, .scale = 1.5f * scale, .tint = { 1, 1, 1, 1 } };
		r3d_begin(400, 240);
		r3d_draw(m, NULL, 0, &pl);
		r3d_end();
	}
	return true;
}

bool act3d_toad(float x, float y, int tick)
{
	static const char *const ARC = "MG_kinopio", *const FILE_ = "MG_kinopio.brres";
	R3DModel *body = act3d_ok() ? get_model(ARC, FILE_, "KDB_model", 0, "") : NULL;
	R3DModel *head = body ? get_model(ARC, FILE_, "KDH_model", 0, "") : NULL;
	const BrAnim *a = body ? r3d_anim(g_pa, "wait") : NULL;
	if (!a)
		return false;
	// The animation is Mario's, who is longer everywhere: a Toad turns his joints like him, but
	// keeps his own arms, legs and neck. His ankles are 2.5 units up when he stands.
	r3d_own_bones(body);
	float f = fmodf((float)tick, frames_of(a)), ankle = r3d_bone_height(body, a, f, "ankle_l1");
	R3DPlace pl = { .x = x, .y = y, .scale = 1.5f, .dy = (ankle - 2.5f) * 1.5f, .yaw = 0, .tint = { 1, 1, 1, 1 }, .lit = true };
	r3d_begin(400, 240);
	r3d_draw_attached(body, head, "face_1", a, f, &pl);
	r3d_end();
	return true;
}

void act3d_tumble(float pitch, float mid, float yaw)
{
	r3d_tumble(pitch, mid);
	g_turn = yaw;
}

bool act3d_actor(const char *arc, const char *model, const char *anim, float x, float y, float scale,
                 float yaw, float roll, float frame, bool once)
{
	float stretch = g_stretch;
	g_stretch = 0;
	if (!act3d_ok())
		return false;
	char brres[40];
	snprintf(brres, sizeof brres, "%.30s.brres", arc);
	R3DModel *m = get_model(arc, brres, model, 0, "");
	if (!m)
		return false;
	const BrAnim *a = anim ? r3d_anim(get_anims(arc, brres), anim) : NULL;
	float f = !a ? 0.0f : once ? fminf(frame, frames_of(a) - 1.0f) : fmodf(frame, frames_of(a));
	R3DPlace pl = { .x = x, .y = y, .scale = 1.5f * scale, .yaw = yaw, .roll = roll, .yscale = stretch, .tint = { 1, 1, 1, 1 }, .lit = true };
	r3d_begin(400, 240);
	r3d_draw(m, a, f, &pl);
	r3d_end();
	return true;
}

bool act3d_named(const char *arc, const char *brres, const char *model, const char *anim,
                 float x, float y, float scale, bool left, int tick, float roll_deg)
{
	if (!act3d_ok())
		return false;
	R3DModel *m = get_model(arc, brres, model, 0, NULL);
	if (!m)
		return false;
	const BrAnim *a = anim && anim[0] ? r3d_anim(get_anims(arc, brres), anim) : NULL;
	float frame = a ? fmodf((float)tick * 0.5f, frames_of(a)) : 0.0f;
	R3DPlace pl = { .x = x, .y = y, .scale = scale, .yaw = left ? -70.0f : 70.0f,
	                .tint = { 1, 1, 1, 1 }, .lit = true, .roll = roll_deg * 0.017453292f };
	if (roll_deg != 0.0f)
		pl.yaw = 0;       // gears turn face-on
	r3d_begin(400, 240);
	r3d_draw(m, a, frame, &pl);
	r3d_end();
	return true;
}

// ---------------------------------------------------------------- objects and items

enum { F_LOOP = 0, F_ONCE = 1, F_SWAY = 2, F_POSE = 4 };   // F_ONCE: stop at the last frame; F_POSE: tick is the frame

typedef struct {
	const char *arc, *model;
	const char *anim[2];     // the first one the archive has; none: still
	float scale;             // pixels per model unit
	float yaw;               // facing right
	float spin;              // degrees per frame about the vertical axis
	int flags;
	const char *variant;     // texture names starting with this use set 1
} PropDef;

static const PropDef PROPS[A3_BOSS] = {
	[A3_COIN]          = { "obj_coin", "obj_coin", { 0 }, 1.5f, 0, 5.0f, 0, NULL },
	[A3_RED_COIN]      = { "obj_coin", "obj_coin_red", { 0 }, 1.5f, 0, 5.0f, 0, NULL },
	[A3_STAR_COIN]     = { "star_coin", "star_coinA", { 0 }, 1.5f, 0, 3.0f, 0, NULL },
	[A3_RED_RING]      = { "red_ring", "red_ring", { 0 }, 1.5f, 0, 3.0f, 0, NULL },
	[A3_MIDWAY]        = { "middle_flag", "middle_flag", { "wait" }, 1.5f, -90, 0, 0, NULL },
	[A3_MUSHROOM]      = { "I_kinoko", "I_kinoko", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_1UP]           = { "I_kinoko", "I_kinoko", { 0 }, 1.5f, 0, 0, 0, "I_kinoko" },
	[A3_FIRE]          = { "I_fireflower", "I_fireflower", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_PROPELLER]     = { "I_propeller", "I_propeller_model", { "wait" }, 1.5f, 0, 0, 0, NULL },
	[A3_ICE]           = { "I_iceflower", "I_iceflower", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_PENGUIN]       = { "I_penguin", "I_penguin", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_MINI]          = { "I_kinoko", "I_kinoko", { 0 }, 0.75f, 0, 0, 0, ",I_kinoko=2" },
	[A3_EGG]           = { "I_yoshi_egg", "I_yoshi_egg", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_STAR]          = { "I_star", "I_star", { 0 }, 1.5f, 0, 0, F_SWAY, NULL },
	[A3_SHELL]         = { "nokonokoA", "nokonoko_shell", { 0 }, 1.5f, 0, 20.0f, 0, NULL },
	[A3_BUZZY_SHELL]   = { "met", "met_shell", { 0 }, 1.5f, 0, 20.0f, 0, NULL },
	[A3_DRYBONES_DOWN] = { "karon", "karon", { "down" }, 1.5f, 65, 0, F_ONCE, NULL },
	[A3_PIRANHA]       = { "pakkun", "pakkun", { "attack" }, 1.5f, 20, 0, 0, NULL },
	[A3_CHEEP]         = { "pukupuku", "pukupuku", { "swim" }, 1.5f, 90, 0, 0, NULL },
	[A3_CHEEP_SPINY]   = { "pukupuku_toge", "pukupuku_toge", { "swim" }, 1.5f, 90, 0, 0, NULL },
	[A3_THWOMP]        = { "dossun", "dossun", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_THWOMP_BIG]    = { "dossun", "big_dossun", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_HAMMERBRO]     = { "bros", "bros", { "walk" }, 1.5f, 60, 0, 0, NULL },
	[A3_HAMMERBRO_THROW] = { "bros", "bros", { "throw" }, 1.5f, 60, 0, F_ONCE, NULL },
	[A3_HAMMER]        = { "bros", "bros_hammer", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_BULLET]        = { "killer", "killer", { 0 }, 1.5f, 90, 0, 0, NULL },
	[A3_BOO]           = { "teresa", "teresaA", { "wait" }, 1.5f, 20, 0, 0, NULL },
	[A3_BOO_SHY]       = { "teresa", "teresaA", { "shay_teresaA" }, 1.5f, 20, 0, F_ONCE, NULL },
	[A3_PODOBOO]       = { "bubble", "bubble", { 0 }, 1.5f, 0, 0, F_SWAY, NULL },
	[A3_MIDWAY_ON]     = { "middle_flag", "middle_flag", { "wait" }, 1.5f, -90, 0, 0, "middle_flag" },
	[A3_MIDWAY_SWING]  = { "middle_flag", "middle_flag", { "swing" }, 1.5f, -90, 0, F_ONCE, "middle_flag" },
	// (the flags are built edge-on: both hang along the pole's depth)
	[A3_GOAL_FLAG]     = { "goal_set", "goal_flag", { "wait" }, 1.5f, -90, 0, 0, NULL },
	[A3_GOAL_SECRET]   = { "goal_set", "goal_flag", { "wait" }, 1.5f, -90, 0, 0, "goal_" },
	[A3_GOAL_DOWN]     = { "goal_set", "goal_flag", { "position" }, 1.5f, -90, 0, F_POSE, NULL },
	[A3_GOAL_SECRET_DOWN] = { "goal_set", "goal_flag", { "position" }, 1.5f, -90, 0, F_POSE, "goal_" },
	[A3_GOAL_BASE]     = { "goal_set", "baseA", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_GOAL_FORT]     = { "goal_set", "toride_std", { 0 }, 1.5f, 0, 0, 0, NULL },
	// (behind a secret exit all of it is red)
	[A3_GOAL_BASE_SECRET] = { "goal_set", "baseA", { 0 }, 1.5f, 0, 0, 0, "toride" },
	[A3_GOAL_FORT_SECRET] = { "goal_set", "toride_std", { 0 }, 1.5f, 0, 0, 0, "toride" },
	[A3_BLUE_COIN]     = { "obj_coin", "obj_coin_blue", { 0 }, 1.5f, 0, 5.0f, 0, NULL },
	[A3_PSWITCH]       = { "switch", "switch_P", { 0 }, 1.5f, 0, 0, 0, NULL },
	[A3_PSWITCH_DOWN]  = { "switch", "switch_P", { "down_switch_P" }, 1.5f, 0, 0, F_ONCE, NULL },
	[A3_SIGN]          = { "kanban_yajirushi", "kanban_yajirushi", { "kanban_yajirushi" }, 1.5f, 0, 0, F_POSE, NULL },
};

static const char *const BOSS_ARC[A3_BOSSES] = { "larry", "wendy", "iggy", "lemmy", "morton", "roy", "ludwig" };
static const char *const BOSS_SHELL[A3_BOSSES] = { "larry_shell", "wendy_shell", "iggy_shell", "lemmy_shell",
                                                   "morton_shell", "roy_shell", "ludwig_shell" };

static bool prop_def(int id, PropDef *d)
{
	if (id < 0 || id >= A3_COUNT)
		return false;
	if (id < A3_BOSS) {
		*d = PROPS[id];
		return true;
	}
	int b = (id - A3_BOSS) / A3_BOSS_POSES;
	static const PropDef pose[A3_BOSS_POSES] = {
		[A3_WAIT] = { NULL, NULL, { "demo_battleA_wait", "wait" }, 1.5f, 35, 0, 0, NULL },
		[A3_JUMP] = { NULL, NULL, { "jumpA", "jump_st" }, 1.5f, 35, 0, F_ONCE, NULL },
		[A3_HURT] = { NULL, NULL, { "damage" }, 1.5f, 35, 0, F_ONCE, NULL },
		[A3_SPIN] = { NULL, NULL, { 0 }, 1.3f, 0, 20.0f, 0, NULL },
	};
	int k = (id - A3_BOSS) % A3_BOSS_POSES;
	*d = pose[k];
	d->arc = BOSS_ARC[b];
	d->model = k == A3_SPIN ? BOSS_SHELL[b] : BOSS_ARC[b];
	return true;
}

static R3DModel *prop_model(const PropDef *d, R3DAnims **an)
{
	char file[48];
	snprintf(file, sizeof file, "%s.brres", d->arc);
	*an = d->anim[0] ? get_anims(d->arc, file) : NULL;
	return get_model(d->arc, file, d->model, d->variant ? '1' : 0, d->variant);
}

void act3d_prop_preload(int id)
{
	PropDef d;
	R3DAnims *an;
	if (g_loaded && prop_def(id, &d))
		prop_model(&d, &an);
}

static int g_course_world;
void act3d_set_world(int world) { g_course_world = world; }

static bool draw_prop(int id, float x, float y, float feet, bool rot, bool left, int tick, float roll)
{
	PropDef d;
	R3DAnims *an;
	if (!act3d_ok() || !prop_def(id, &d))
		return false;
	R3DModel *m = prop_model(&d, &an);
	if (!m)
		return false;
	if (id == A3_GOAL_FORT || id == A3_GOAL_FORT_SECRET)
		r3d_hide_named(m, "mat_toride_std_shadow_snow", g_course_world != 3);
	const BrAnim *a = NULL;
	for (int i = 0; i < 2 && !a && d.anim[i]; i++)
		a = r3d_anim(an, d.anim[i]);
	float frame = 0;
	if (a)
		frame = d.flags & F_POSE ? fminf((float)tick, frames_of(a) - 1.0f)
		      : d.flags & F_ONCE ? fminf((float)tick * 0.5f, frames_of(a) - 1.0f)
		                         : fmodf((float)tick * 0.5f, frames_of(a));
	float lo[2], hi[2];
	r3d_bounds(m, lo, hi);
	R3DPlace pl = { .x = x, .y = y, .scale = d.scale, .yaw = left ? -d.yaw : d.yaw,
	                .tint = { 1, 1, 1, 1 }, .lit = true, .roll = roll };
	pl.yaw += fmodf(d.spin * (float)tick, 360.0f);
	if (d.flags & F_SWAY)
		pl.yaw += 30.0f * sinf((float)tick * 0.1f);
	if (rot && feet < 0)
		pl.dy = (lo[1] + hi[1]) * 0.5f * d.scale;
	else                                       // lowest point on the feet line
		pl.dy = lo[1] * d.scale + (rot ? feet : 0.0f);
	r3d_begin(400, 240);
	r3d_draw(m, a, frame, &pl);
	r3d_end();
	return true;
}

bool act3d_prop(int id, float x, float y, bool left, int tick)
{
	return draw_prop(id, x, y, 0, false, left, tick, 0);
}

bool act3d_prop_rot(int id, float cx, float cy, float feet, float roll, int tick)
{
	return draw_prop(id, cx, cy, feet, true, false, tick, roll);
}

// ------------------------------------------------------------ other enemies

// The names and sizes tools/mksprites.py uses. models.cfg entries are tried first.
static const struct { const char *name; float scale; } ENEMY[EN_COUNT] = {
	{ "nokonokoA", 1.5f },       // Koopa
	{ "met", 1.5f },              // Buzzy Beetle
	{ "togezo", 1.5f },           // Spiny
	{ "karon", 1.5f },           // Dry Bones
};
static const char *const ENEMY_ANIMS[] = { "walk", "walkA", "run", "move", "wait" };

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
	l->scale = 1.5f;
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
	if (!l->m) {
		char file[48];
		snprintf(file, sizeof file, "%s.brres", ENEMY[en].name);
		l->m = r3d_load(ENEMY[en].name, file, ENEMY[en].name);
		l->scale = ENEMY[en].scale;
		if (l->m)
			l->a = r3d_anims_load(ENEMY[en].name, file);
	}
	if (!l->a)
		return;
	if (anim)
		l->anim = r3d_anim(l->a, anim);
	for (unsigned i = 0; i < sizeof ENEMY_ANIMS / sizeof *ENEMY_ANIMS && !l->anim; i++)
		l->anim = r3d_anim(l->a, ENEMY_ANIMS[i]);
}

void act3d_enemy_preload(int en)
{
	if (g_loaded && en >= 0 && en < EN_COUNT && !g_en[en].tried)
		load_enemy(en);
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
	float frame = l->anim ? fmodf((float)tick, frames_of(l->anim)) : 0.0f;
	R3DPlace pl = { .x = x, .y = y, .scale = l->scale, .yaw = (left ? -FACING : FACING) + g_turn,
	                .tint = { 1, 1, 1, 1 }, .lit = true };
	r3d_begin(400, 240);
	r3d_draw(l->m, l->anim, frame, &pl);
	r3d_end();
	return true;
}
