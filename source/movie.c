#include "movie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <citro2d.h>
#include "audio.h"
#include "demo.h"
#include "filmcue.h"
#include "filmfx.h"
#include "gamefiles.h"
#include "layout.h"
#include "msgtext.h"
#include "r3d.h"
#include "screen.h"
#include "screens.h"
#include "stereo.h"
#include "u8arc.h"

#define DIR GAME_FILES "/MovieDemo/"
#define CUTS 5
#define SPARE (4u << 20)          // graphics memory to leave free, in bytes
#define SOON 300.0f               // how many frames ahead sounds are read
#define FPS 0.05994f               // the Wii's frames per millisecond

// Who is in which cut, with which animation, as the game's program has it. The pictures
// (eyes, flowers, clouds) have an animation of the same name, except where `pics` says so.
typedef struct { const char *arc, *model, *anim[CUTS], *pics; bool scenery; } Cast;

#define PLAYER(m) { m, m, { "000_010" m, "000_020" m, NULL, NULL, "000_050" m } }
#define CHILD(m) { m, m, { "000_010" m } }
#define FIELD "DEMO_field_op"
static const Cast OPENING[] = {
	{ FIELD, FIELD "_A_Back", { "000_010" FIELD "_A_Back", NULL, "000_010" FIELD "_A_Back" }, .scenery = true },
	{ FIELD, FIELD "_A", { "000_010" FIELD "_A", NULL, "000_010" FIELD "_A" }, .scenery = true },
	{ FIELD, FIELD "_C_Back", { NULL, "000_020" FIELD "_C_Back" }, .scenery = true },
	{ FIELD, FIELD "_C", { NULL, "000_020" FIELD "_C" }, .scenery = true },
	{ FIELD, FIELD "_B_Back", { [3] = "000_040" FIELD "_B_Back" }, .scenery = true },
	{ FIELD, FIELD "_B", { [3] = "000_040" FIELD "_B" }, .scenery = true },
	{ FIELD, FIELD "_D_Back", { [4] = "000_050" FIELD "_D_Back" }, .scenery = true },
	{ FIELD, FIELD "_D", { [4] = "000_050" FIELD "_D" }, .scenery = true },
	PLAYER("MB"), PLAYER("LB"), PLAYER("KYB"), PLAYER("KBB"), CHILD("peach"),
	CHILD("koopaJr"), CHILD("iggy"), CHILD("larry"), CHILD("lemmy"), CHILD("ludwig"), CHILD("morton"),
	CHILD("roy"), CHILD("wendy"),
	{ "KDB", "KDB", { [2] = "000_030KDB0" } },
	{ "KDB", "KDB", { [2] = "000_030KDB1" } },
	{ "Cake", "Cake", { "000_010Cake", "000_020Cake" } },
	{ "PresentBox_propeller", "PresentBox_propeller",
	  { "000_010PresentBox_propeller", NULL, "000_030PresentBox_propeller", "000_040PresentBox_propeller" } },
	{ "PresentBox_penguin", "PresentBox_penguin",
	  { "000_010PresentBox_penguin", NULL, "000_030PresentBox_penguin", "000_040PresentBox_penguin" } },
	{ "PresentBox_other", "PresentBox_other", { "PresentBox_other", NULL, "PresentBox_other" } },
	{ "Cannon", "Cannon", { [2] = "000_030Cannon" } },
	{ "cobKoopaShip", "cobKoopaShip", { [1] = "000_020cobKoopaShip", [4] = "000_050cobKoopaShip" } },
	{ "I_propeller_model", "I_propeller_model", { [3] = "000_040I_propeller", [4] = "000_050I_propeller" } },
	{ "I_penguin_model", "I_penguin_model", { [3] = "000_040I_penguin", [4] = "000_050I_penguin" } },
	{ "I_propeller_exp", "I_propeller_exp", { [3] = "000_040I_propeller_exp" } },
	{ "I_penguin_exp", "I_penguin_exp", { [3] = "000_040I_penguin_exp" } },
};
#undef FIELD
#undef PLAYER
#undef CHILD

#define FIELD "DEMO_field_end"
static const Cast ENDING[] = {
	{ FIELD, FIELD "_A_Back", { "010_010" FIELD "_A_Back", "010_010" FIELD "_A_Back", "010_010" FIELD "_A_Back",
	  "010_040" FIELD "_A_Back" }, .pics = FIELD "_A_Back", .scenery = true },
	{ FIELD, FIELD "_A", { "010_010" FIELD "_A", "010_010" FIELD "_A", "010_010" FIELD "_A", "010_040" FIELD "_A" },
	  .pics = FIELD "_A", .scenery = true },
	{ "MB", "MB", { "010_010MB", "010_020MB", "010_030MB", "010_040MB" } },
	{ "peach", "peach", { "010_010peach", "010_020peach", "010_030peach", "010_040peach" } },
	{ "LB_hand", "LB_hand", { [1] = "010_020LB_hand", [2] = "010_030LB_hand" } },
	{ "KYB", "KYB", { [1] = "010_020KYB", [2] = "010_030KYB" } },
	{ "KBB", "KBB", { [1] = "010_020KBB", [2] = "010_030KBB" } },
	{ "Baloon", "Baloon", { [1] = "010_020Baloon", [2] = "010_030Baloon", [3] = "010_040Baloon" } },
	{ "Baloon", "Baloon", { [1] = "010_020Baloon2", [2] = "010_030Baloon2" } },
};

#define CHILD(m) { m, m, { "020_010" m, "020_020" m } }
static const Cast AFTER[] = {
	{ FIELD, FIELD "_A_Back", { FIELD "_A_Back", FIELD "_A_Back" }, .scenery = true },
	{ FIELD, FIELD "_A", { "020_010" FIELD "_A", "020_020" FIELD "_A" }, .pics = FIELD "_A", .scenery = true },
	{ "koopa", "koopa", { "020_010koopa", "020_020koopa" } },
	CHILD("koopaJr"), CHILD("iggy"), CHILD("larry"), CHILD("lemmy"), CHILD("ludwig"), CHILD("morton"),
	CHILD("roy"), CHILD("wendy"),
	{ "OmakeBaloon", "OmakeBaloon", { "020_010OmakeBaloon" }, .scenery = true },
	{ "blackplane", "blackplane", { [1] = "020_020blackplane" }, .scenery = true },
};
#undef CHILD
#undef FIELD

#define COUNT(a) (int)(sizeof(a) / sizeof *(a))
static const struct {
	const Cast *cast;
	int ncast, music;
	const char *cues, *sounds;
	int text, text_from, text_to;    // message, and when it is up; from the start
	float text_y;                    // where, in the layout's units
} FILM[MOVIE_COUNT] = {
	{ OPENING, COUNT(OPENING), MUSIC_OPENING, "demodata.bin", "demosound_op.bin", 463, 60, 500, 85.0f },
	{ ENDING, COUNT(ENDING), MUSIC_ENDING, "demodata_ed.bin", "demosound_ed.bin", 464, 3100, 3400, -128.0f },
	{ AFTER, COUNT(AFTER), 0, "demodata_omake.bin", "demosound_omake.bin", -1, 0, 0, 0 },
};

typedef struct {
	R3DModel *m;               // may be another role's: the same model twice
	bool shared, tried;
	R3DAnims *anims;
	const BrAnim *a[CUTS];
	BrTexAnim *pics[CUTS];
} Role;

static struct {
	bool on;
	MovieId id;
	CueList cues, sounds;
	Role role[COUNT(OPENING)];
	float frame, shown;        // now, and what the sounds have been played up to
	u64 last;                  // when frame was worked out
	bool started;
	int cut, wait;
	u64 leaving;               // roles that are done, a bit each
} M;

static bool read_cues(const char *arc, const char *name, CueList *l)
{
	char path[128];
	snprintf(path, sizeof path, DIR "%s.arc", arc);
	U8Arc a;
	unsigned n;
	if (!u8_open_file(&a, path))
		return false;
	const unsigned char *d = u8_find_name(&a, name, &n);
	bool ok = d && cues_read(l, d, n);
	u8_close(&a);
	return ok;
}

static bool load_role(int i)
{
	const Cast *c = &FILM[M.id].cast[i];
	Role *r = &M.role[i];
	char path[128];
	snprintf(path, sizeof path, DIR "%s.arc", c->arc);
	r->tried = true;
	for (int k = 0; k < COUNT(M.role) && !r->m; k++)
		if (k != i && M.role[k].m && !strcmp(FILM[M.id].cast[k].model, c->model)) {
			r->m = M.role[k].m;
			r->shared = true;
		}
	if (!r->m)
		r->m = r3d_film_load(path, "model.brres", c->model);
	if (!r->m) {
		demo_log("movie: no %s", c->model);
		return false;
	}
	r->anims = r3d_anims_load_path(path, "model.brres");
	demo_mem(c->model);
	for (int k = 0; k < CUTS; k++) {
		if (!c->anim[k])
			continue;
		r->a[k] = r3d_anim(r->anims, c->anim[k]);
		r->pics[k] = r3d_film_pictures(r->m, c->pics ? c->pics : c->anim[k]);
		if (!r->a[k])
			demo_log("movie: no animation %s", c->anim[k]);
	}
	return true;
}

static void free_role(Role *r)
{
	for (int k = 0; k < CUTS; k++)
		brtexanim_free(r->pics[k]);
	r3d_anims_free(r->anims);
	if (!r->shared)
		r3d_free(r->m);
	*r = (Role){ .tried = true };
}

// A new cut: whoever has no more to do goes, and who found no room before comes in (an
// old 3DS has too little memory for a whole scene).
static void change_cut(int cut)
{
	M.cut = cut;
	for (int i = 0; i < FILM[M.id].ncast; i++) {
		bool more = false;
		for (int k = cut; k < CUTS; k++)
			more |= FILM[M.id].cast[i].anim[k] != NULL;
		if (!more && M.role[i].m)
			M.leaving |= 1ull << i;
	}
	for (int i = 0; i < FILM[M.id].ncast; i++)
		if (FILM[M.id].cast[i].anim[cut] && !M.role[i].tried)
			load_role(i);
}

// What the last cut showed may still be being drawn: let go of it a few frames later.
static void let_go(void)
{
	if (!M.leaving || ++M.wait < 4)
		return;
	for (int i = 0; i < FILM[M.id].ncast; i++)
		if (M.leaving >> i & 1)
			free_role(&M.role[i]);
	M.leaving = 0;
	M.wait = 0;
}

// The sounds of the next seconds. All of a scene's at once are 6 MB, a sixth of what an
// old 3DS has.
static int sounds_soon(int *ids)
{
	int n = 0;
	for (int i = -1; n < AUDIO_FILM_MAX && (i = cues_next(&M.sounds, i, CUE_SOUND, M.shown, M.shown + SOON)) >= 0;) {
		int id = M.sounds.cue[i].arg[0], k = 0;
		while (k < n && ids[k] != id)
			k++;
		if (k == n)
			ids[n++] = id;
	}
	return n;
}

bool movie_open(MovieId id)
{
	movie_close();
	M.id = id;
	M.shown = -1.0f;
	demo_mem("film");
	bool ok = read_cues("moviedata", FILM[id].cues, &M.cues) && cues_end(&M.cues) > 0;
	read_cues("moviesound", FILM[id].sounds, &M.sounds);
	int models = 0;
	for (int i = 0; ok && i < FILM[id].ncast; i++)
		if (linearSpaceFree() > SPARE || FILM[id].cast[i].anim[0])
			models += load_role(i);
	M.on = ok && models > 0;
	if (!M.on) {
		movie_close();
		return false;
	}
	int ids[AUDIO_FILM_MAX];
	audio_film_load(ids, sounds_soon(ids));
	demo_mem("film sounds");
	filmfx_open("demo");
	demo_log("movie %d: %d of %d models, linear free %lu K", id, models, FILM[id].ncast, (unsigned long)(linearSpaceFree() >> 10));
	return true;
}

bool movie_playing(void) { return M.on; }

MovieId movie_id(void) { return M.id; }

void movie_seek(float frame) { M.frame = M.shown = frame; }

void movie_close(void)
{
	if (M.on)
		audio_free_music();
	audio_film_free();
	filmfx_close();
	for (int i = 0; i < COUNT(M.role); i++)
		free_role(&M.role[i]);
	cues_free(&M.cues);
	cues_free(&M.sounds);
	memset(&M, 0, sizeof M);
}

bool movie_step(void)
{
	if (!M.on)
		return false;
	// by the clock, not by our frames: the music doesn't wait for a slow one
	u64 now = osGetTime();
	if (!M.started) {
		M.started = true;
		if (FILM[M.id].music)
			audio_play_music(FILM[M.id].music, true);
	} else if (now - M.last < 500) {       // longer: the HOME menu was open
		M.frame += (float)(now - M.last) * FPS;
	}
	M.last = now;
	for (int i = -1; (i = cues_next(&M.sounds, i, CUE_SOUND, M.shown, M.frame)) >= 0;)
		audio_film_play(M.sounds.cue[i].arg[0]);
	M.shown = M.frame;
	int soon[AUDIO_FILM_MAX];
	audio_film_need(soon, sounds_soon(soon));
	int cut = cues_view(&M.cues, M.frame).cut;
	if (cut != M.cut && cut >= 0 && cut < CUTS)
		change_cut(cut);
	let_go();
	filmfx_begin();
	for (int i = -1; (i = cues_next(&M.cues, i, CUE_EFFECT, -1.0f, M.frame)) >= 0;) {
		const int *a = M.cues.cue[i].arg;
		filmfx_add(a[0], M.frame - (float)M.cues.cue[i].frame, (float)a[1], (float)a[2], (float)a[3], (float)a[4] * 0.01f);
	}
	return M.frame < (float)cues_end(&M.cues);
}

static void draw_message(void)
{
	int id = FILM[M.id].text, t = (int)M.frame - FILM[M.id].text_from;
	Layout *l = id >= 0 && t >= 0 ? screen_layout("demoMessage") : NULL;
	int up = FILM[M.id].text_to - FILM[M.id].text_from;
	if (!l || t >= up + pose_len(l, "outWindow"))
		return;
	layout_set_text(l, "T_demoS_00", msg_get(id));
	layout_set_text(l, "T_demo_00", msg_get(id));
	Pose p = { 0 };
	if (t >= up)
		pose_once(&p, l, "outWindow", "A00_Window", t - up);
	else if (t < pose_len(l, "inWindow"))
		pose_once(&p, l, "inWindow", "A00_Window", t);
	else
		pose_loop(&p, l, "loopWindow", "A00_Window", t);
	pose_apply(&p, l);
	layout_draw(l, 200.0f, 120.0f - FILM[M.id].text_y * 240.0f / 456.0f, 400, 240);
}

void movie_draw(C3D_RenderTarget *top)
{
	FilmView v = cues_view(&M.cues, M.frame);
	C2D_TargetClear(top, C2D_Color32(0, 0, 0, 255));
	screen_begin(top);
	r3d_state_2d();
	float height = 224.0f * v.zoom, unit = height / 240.0f;
	int cut = v.cut >= 0 && v.cut < CUTS ? v.cut : 0;
	float t = M.frame - (float)v.cut_start;
	r3d_begin_film(400, 240, v.x, v.y, height);
	for (int clear = 0; clear < 2; clear++)
		for (int i = 0; i < FILM[M.id].ncast; i++) {
			const Cast *c = &FILM[M.id].cast[i];
			const Role *r = &M.role[i];
			if (!r->m || !c->anim[cut])
				continue;
			size_t n = strlen(c->model);
			bool far = n > 5 && !strcmp(c->model + n - 5, "_Back");
			stereo_depth(far ? 8.0f * unit : 0.0f);
			r3d_film_draw(r->m, r->a[cut], t, r->pics[cut], !c->scenery, clear);
		}
	stereo_depth(0.0f);
	filmfx_draw();
	r3d_end();
	draw_message();
}
