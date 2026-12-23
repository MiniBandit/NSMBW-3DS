#include "rooftop.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <citro2d.h>
#include "audio.h"
#include "demo.h"
#include "gamefiles.h"
#include "r3d.h"
#include "stereo.h"

// Everything here is in the game's units with y up, and in its frames. The steps, places
// and times are those of the game's program (castle scene 0x8089f6d0, airship 0x808ef600,
// Bowser Jr. 0x808ec5e0, Peach 0x809528d0). Angles are 65536 to the turn there.
#define ROOF_SPRITE 408
#define DEG(a) ((a) * 360.0f / 65536.0f)
#define FACE 0x2000                // to the right; minus that: to the left
#define AWAY 22016                 // half turned to the ship behind him

enum { SHIP, JR, PEACH, CAST };
static const struct { const char *arc, *model; float scale; } WHO[CAST] = {
	{ "KoopaShip", "KoopaShip", 1.0f }, { "koopaJr", "koopaJr", 1.25f }, { "peach", "peach", 1.0f },
};
// Where the two stand on the ship: its bones Position_Jr and Position_Peach.
static const float DECK[CAST][3] = { [JR] = { -134.67f, 86.8f, 14.28f }, [PEACH] = { -98.99f, 86.8f, 66.71f } };

// their numbers in the sound archive
enum { S_HELP = 1089, S_MOCK = 1251, S_MOCK_2 = 1252, S_LEAP = 1253, S_GO = 1254, S_ANGRY = 1255, S_SHOCK = 1256,
       S_HOP = 1437, S_JUMP = 1438, S_LAND = 1444, S_ENGINE = 1475 };
#define ENGINE_LOOP 340            // frames between two starts of the propellers' noise (6 s long, fading)

typedef struct { float t, v; } Key;

// Between two keys it starts and stops gently (the game's curves, level at each key).
static float curve(const Key *k, int n, float t)
{
	if (t <= k[0].t)
		return k[0].v;
	for (int i = 1; i < n; i++)
		if (t <= k[i].t) {
			float u = (t - k[i - 1].t) / (k[i].t - k[i - 1].t);
			return k[i - 1].v + (k[i].v - k[i - 1].v) * u * u * (3.0f - 2.0f * u);
		}
	return k[n - 1].v;
}
#define CURVE(k, t) curve(k, (int)(sizeof(k) / sizeof *(k)), t)

typedef struct {
	R3DModel *m;
	R3DAnims *anims;
	const BrAnim *a;
	const char *name;
	BrTexAnim *pics;
	float len, t;
	bool loop, ended;
} Actor;

typedef enum { J_WAIT, J_MOCK, J_LEAP, J_BOARD, J_MOCK_LONG, J_ANGRY, J_FALL } JrState;

static struct {
	bool on, late;                 // late: worlds 4 and 6, Bowser Jr. misses the ship
	Actor a[CAST];
	float x, y;                    // of the scene
	float ship[3], ship_yaw, ship_pitch;
	float bob, bob_v, sway, sway_v, away;       // clocks; away < 0: the ship is still there
	JrState js;
	int jstep, jleft;
	float jx, jy, jvx, jvy, jyaw;
	bool jright, jboard, landed, fell;
	int pstep, wait, step, hum;
} R;

static void play(int who, const char *anim, bool loop)
{
	Actor *a = &R.a[who];
	a->a = r3d_anim(a->anims, anim);
	a->len = a->a ? branim_frames(a->a) : 1.0f;
	a->t = 0;
	a->loop = loop;
	a->ended = false;
	if (a->pics)
		brtexanim_free(a->pics);
	a->pics = who == PEACH && a->m ? r3d_film_pictures(a->m, anim) : NULL;
}

static void roll(Actor *a)
{
	a->t += 1.0f;
	if (a->loop) {
		a->t = fmodf(a->t, a->len);
	} else if (a->t >= a->len - 1.0f) {
		a->t = a->len - 1.0f;
		a->ended = true;
	}
}

static bool at_frame(const Actor *a, int f) { return (int)a->t == f && !a->ended; }

const LvSprite *roof_here(const Level *lv)
{
	for (int i = 0; i < lv->nspr; i++)
		if (lv->spr[i].type == ROOF_SPRITE)
			return &lv->spr[i];
	return NULL;
}

bool roof_on(void) { return R.on; }

void roof_close(void)
{
	if (!R.on)
		return;
	for (int i = 0; i < CAST; i++) {
		if (R.a[i].pics)
			brtexanim_free(R.a[i].pics);
		r3d_anims_free(R.a[i].anims);
		r3d_free(R.a[i].m);
	}
	audio_film_free();
	memset(&R, 0, sizeof R);
}

bool roof_open(const LvSprite *at)
{
	roof_close();
	R.on = true;
	for (int i = 0; i < CAST; i++) {
		char path[96], brres[40];
		snprintf(path, sizeof path, GAME_FILES "/Object/%s.arc", WHO[i].arc);
		snprintf(brres, sizeof brres, "%s.brres", WHO[i].arc);
		R.a[i].m = r3d_film_load(path, brres, WHO[i].model);
		R.a[i].anims = r3d_anims_load_path(path, brres);
		if (!R.a[i].m || !R.a[i].anims) {
			demo_log("roof: no %s", WHO[i].arc);
			roof_close();
			return false;
		}
	}
	static const int IDS[] = { S_HELP, S_MOCK, S_MOCK_2, S_LEAP, S_GO, S_ANGRY, S_SHOCK, S_HOP, S_JUMP, S_LAND, S_ENGINE };
	audio_film_load(IDS, (int)(sizeof IDS / sizeof *IDS));
	R.x = (float)at->x / 1.5f;
	R.y = -(float)at->y / 1.5f;
	int world = at->settings[5] & 15;
	R.late = world == 3 || world == 5;
	R.ship[0] = R.x + 424.0f;
	R.ship[1] = R.y + 32.0f;
	R.ship_yaw = 2304.0f;
	R.bob_v = R.sway_v = 1.0f;
	R.sway = 5.0f;
	R.away = -1.0f;
	R.jx = R.x + 200.0f;
	R.jy = R.y + 16.0f;
	R.jyaw = -FACE;
	R.wait = 45;
	play(SHIP, "KoopaShip", true);
	play(JR, "wait", true);
	play(PEACH, "ship_wait", true);
	demo_log("roof: open, linear free %lu K", (unsigned long)(linearSpaceFree() >> 10));
	return true;
}

// The model's matrix for something turned by yaw and then tilted, as the game does it.
static void turned(float out[12], float pitch, float yaw, float k)
{
	float cy = cosf(yaw * 9.58738e-5f), sy = sinf(yaw * 9.58738e-5f);
	float cp = cosf(pitch * 9.58738e-5f), sp = sinf(pitch * 9.58738e-5f);
	const float r[12] = { k * cy, 0, k * sy, 0, k * sp * sy, k * cp, -k * sp * cy, 0, -k * cp * sy, k * sp, k * cp * cy, 0 };
	memcpy(out, r, sizeof r);
}

static void deck_spot(int who, float out[3])
{
	float m[12];
	turned(m, R.ship_pitch, R.ship_yaw, 1.0f);
	const float *p = DECK[who];
	for (int i = 0; i < 3; i++)
		out[i] = R.ship[i] + m[i * 4] * p[0] + m[i * 4 + 1] * p[1] + m[i * 4 + 2] * p[2];
}

static void swing(float *t, float *v)          // 0 to 90 frames and back
{
	*t += *v;
	if (*t >= 90.0f)
		*t = 180.0f - *t, *v = -1.0f;
	else if (*t <= 0.0f)
		*t = -*t, *v = 1.0f;
}

static void ship_step(void)
{
	static const Key BOB[] = { { 0, 0 }, { 90, 16 } }, SWAY[] = { { 0, 96 }, { 90, -96 } };
	static const Key X[] = { { 0, 0 }, { 120, 0 }, { 400, 500 }, { 1000, 2000 } }, Y[] = { { 0, 0 }, { 500, 500 } };
	static const Key PITCH[] = { { 0, 0 }, { 120, -2400 }, { 300, -3200 } }, YAW[] = { { 1, 0 }, { 2, 0 }, { 500, 12288 } };
	swing(&R.bob, &R.bob_v);
	swing(&R.sway, &R.sway_v);
	R.ship[0] = R.x + 424.0f;
	R.ship[1] = R.y + 32.0f + CURVE(BOB, R.bob);
	R.ship_pitch = CURVE(SWAY, R.sway);
	if (R.away >= 0) {
		R.away += 1.0f;
		R.ship[0] += CURVE(X, R.away);
		R.ship[1] += CURVE(Y, R.away);
		R.ship_pitch = CURVE(PITCH, R.away);
		R.ship_yaw = 2304.0f + CURVE(YAW, R.away);
	}
	if (R.hum-- <= 0) {
		audio_film_play(S_ENGINE);
		R.hum = ENGINE_LOOP;
	}
}

static bool turn(float *a, float to, float by)
{
	float d = to - *a;
	if (fabsf(d) <= by) {
		*a = to;
		return true;
	}
	*a += d > 0 ? by : -by;
	return false;
}

static void jr_state(JrState s)
{
	R.js = s;
	R.jstep = 1;
	switch (s) {
	case J_MOCK:
	case J_MOCK_LONG:
		play(JR, "prov", false);
		audio_film_play(S_MOCK);
		if (s == J_MOCK_LONG)
			R.away = 0;             // off it goes
		break;
	case J_LEAP:
	case J_ANGRY:
		play(JR, "wait", true);
		R.jright = true;
		break;
	case J_FALL:
		play(JR, "jump_st", false);
		break;
	default:
		break;
	}
}

static void jr_step(void)
{
	Actor *a = &R.a[JR];
	const float G = 0.185f;
	switch (R.js) {
	case J_WAIT:
		break;
	case J_MOCK:
		if (a->ended)
			jr_state(J_LEAP);
		break;
	case J_LEAP:
		if (R.jstep == 1) {
			if (turn(&R.jyaw, AWAY, 2816)) {
				play(JR, "jump_st", false);
				R.jstep++;
			}
		} else if (R.jstep == 2) {
			if (a->ended) {
				// as long in the air as it takes to come down on the deck
				float to[3], y = R.jy, v = 7.4f;
				deck_spot(JR, to);
				int n = 0;
				do {
					v -= G;
					y += v;
					n++;
				} while (v >= 0 || y >= to[1]);
				play(JR, "jumpA", false);
				R.jvx = (to[0] - R.jx) / (float)(n + 2);
				R.jvy = 7.4f;
				R.jleft = 35;
				audio_film_play(S_JUMP);
				audio_film_play(S_LEAP);
				R.jstep++;
			}
		} else if (R.jstep == 3) {
			float to[3];
			deck_spot(JR, to);
			if (--R.jleft == 0)
				R.landed = true;
			R.jvy = fmaxf(R.jvy - G, -4.0f);
			R.jx += R.jvx;
			R.jy += R.jvy;
			if (R.jx > to[0])
				R.jx = to[0], R.jvx = 0;
			if (R.jvy < 0 && R.jy < to[1]) {
				R.jboard = true;
				play(JR, "jump_ed", false);
				audio_film_play(S_LAND);
				R.js = J_BOARD;
				R.jstep = 1;
			}
		}
		break;
	case J_BOARD:                       // from here on he turns with the ship
		if (R.jstep == 1 && a->ended) {
			play(JR, "wait", true);
			R.jstep++;
		} else if (R.jstep == 2 && turn(&R.jyaw, 65536 - FACE, 2560)) {
			play(JR, "go", false);
			R.jstep++;
		} else if (R.jstep == 3) {
			if (at_frame(a, 19))
				audio_film_play(S_GO);
			if (a->ended) {
				play(JR, "go_wait", true);
				R.away = 0;
				R.jstep++;
			}
		}
		break;
	case J_MOCK_LONG:
		if (R.jstep == 1 && a->ended) {
			play(JR, "prov2", false);
			audio_film_play(S_MOCK_2);
			R.jstep++;
		} else if (R.jstep == 2) {
			if (at_frame(a, 21) || at_frame(a, 41) || at_frame(a, 58) || at_frame(a, 78))
				audio_film_play(S_LAND);
			if (a->ended)
				jr_state(J_ANGRY);
		}
		break;
	case J_ANGRY:                       // he looks round, and it has gone
		if (R.jstep == 1) {
			if (turn(&R.jyaw, AWAY, 2816)) {
				play(JR, "shock", false);
				R.jstep++;
			}
		} else {
			static const s16 AT[][2] = { { 10, S_SHOCK }, { 91, S_ANGRY }, { 103, S_HOP }, { 120, S_LAND }, { 123, S_HOP },
			                             { 140, S_LAND }, { 143, S_HOP }, { 160, S_LAND } };
			for (unsigned i = 0; i < sizeof AT / sizeof *AT; i++)
				if (at_frame(a, AT[i][0]))
					audio_film_play(AT[i][1]);
			if (a->ended)
				jr_state(J_FALL);
		}
		break;
	case J_FALL:
		turn(&R.jyaw, FACE, 2560);
		if (R.jstep == 1 && a->ended) {
			play(JR, "jumpA", false);
			R.jvx = 2.0f;
			R.jvy = 3.0f;
			audio_film_play(S_JUMP);
			audio_film_play(S_LEAP);
			R.jstep++;
		} else if (R.jstep == 2) {
			R.jvy = fmaxf(R.jvy - G, -4.0f);
			R.jx += R.jvx;
			R.jy += R.jvy;
			if (R.jy < R.y - 80.0f)         // 32 below the edge of the view
				R.fell = true;
		}
		break;
	}
}

static void peach_step(void)
{
	Actor *a = &R.a[PEACH];
	if (R.pstep == 1 && a->ended) {
		play(PEACH, "ship_helpme_wait", true);
		R.pstep++;
	} else if (R.pstep == 2 && R.away >= 0 && !R.late) {
		play(PEACH, "ship_helpme2", false);
		R.pstep++;
	} else if (R.pstep == 3) {
		if (at_frame(a, 12))
			audio_film_play(S_HELP);
		if (a->ended) {
			play(PEACH, "ship_helpme_wait", true);
			R.pstep++;
		}
	}
}

bool roof_step(float mario_x, float *walk_to, bool *looks)
{
	for (int i = 0; i < CAST; i++)
		roll(&R.a[i]);
	ship_step();
	jr_step();
	peach_step();

	const float FIRST = R.x + 96.0f, SECOND = R.x + 160.0f;
	*looks = false;
	*walk_to = mario_x;
	bool there;
	switch (R.step) {
	case 0:                             // he comes in
		if (--R.wait <= 0)
			R.step++;
		break;
	case 1:
		*walk_to = FIRST * 1.5f;
		if (mario_x >= *walk_to) {
			R.step++;
			R.wait = 15;
		}
		break;
	case 2:
		*looks = true;
		if (--R.wait == 0) {
			jr_state(R.late ? J_MOCK_LONG : J_MOCK);
			play(PEACH, "ship_helpme", false);
			R.pstep = 1;
			R.step++;
		}
		break;
	case 3:
		*looks = true;
		if (R.late ? R.fell : R.landed)
			R.step++;
		break;
	case 4:                             // after them, to the edge
		*walk_to = SECOND * 1.5f;
		there = mario_x >= *walk_to;
		*looks = there;
		if (!R.late && R.ship[1] > R.y + 32.0f + 368.0f)
			return false;
		if (there && R.late && ++R.wait >= 40)
			return false;
		break;
	}
	return true;
}

void roof_draw(float cam_x, float cam_y, bool ship)
{
	const float h = ROOF_VIEW_H / 1.5f, unit = h / 240.0f;
	r3d_begin_film(400, 240, (cam_x + ROOF_VIEW_W * 0.5f) / 1.5f, -(cam_y + ROOF_VIEW_H * 0.5f) / 1.5f, h);
	C3D_DepthMap(true, -0.2f, 0.2f);        // in front of the scenery, behind Mario
	for (int clear = 0; clear < 2; clear++)
		for (int i = 0; i < CAST; i++) {
			bool aboard = i != JR || R.jboard;
			if (aboard != ship)
				continue;
			const Actor *a = &R.a[i];
			float yaw = i == SHIP ? R.ship_yaw : i == PEACH ? R.ship_yaw + FACE : R.jboard ? R.ship_yaw + R.jyaw : R.jyaw;
			float at[3] = { R.jx, R.jy, 0 }, m[12];
			if (i == SHIP)
				memcpy(at, R.ship, sizeof at);
			else if (aboard)
				deck_spot(i, at);
			turned(m, aboard ? R.ship_pitch : 0, yaw, WHO[i].scale);
			for (int k = 0; k < 3; k++)
				m[k * 4 + 3] = at[k];
			r3d_film_at(m, DEG(yaw));
			stereo_depth(aboard ? 3.0f * unit : 0.0f);
			r3d_film_draw(a->m, a->a, a->t, a->pics, true, clear);
		}
	r3d_film_at(NULL, 0);
	stereo_depth(0.0f);
	C3D_DepthMap(true, -1.0f, 0.0f);
	r3d_end();
}
