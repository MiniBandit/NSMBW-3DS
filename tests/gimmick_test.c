// The course machinery (source/gimmick.c) on a small made-up course.
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "../source/gimmick.h"
#include "../source/lifts.h"
#include "../source/act3d.h"
int g_vw = 400, g_vh = 240;

bool act3d_copies(const char *a, const char *b, const char *c, const float (*at)[2], int n, float r, int t)
{ (void)a; (void)b; (void)c; (void)at; (void)n; (void)r; (void)t; return true; }
bool act3d_prop(int id, float x, float y, bool l, int t) { (void)id; (void)x; (void)y; (void)l; (void)t; return true; }
void act3d_prop_preload(int id) { (void)id; }
void act3d_stretch(float k) { (void)k; }
bool act3d_actor(const char *a, const char *m, const char *n, float x, float y, float s, float w, float r, float f, bool o)
{ (void)a; (void)m; (void)n; (void)x; (void)y; (void)s; (void)w; (void)r; (void)f; (void)o; return true; }
void act3d_copies_yaw(float d) { (void)d; }
void act3d_tumble(float pitch, float mid, float yaw) { (void)pitch; (void)mid; (void)yaw; }
u16 level_anim_cell(const Level *lv, u16 c, u32 f) { (void)lv; (void)f; return c; }
int level_view(const Level *lv, int zone) { (void)lv; (void)zone; return 336; }
const LvLoc *level_loc(const Level *lv, int id)
{ for (int i = 0; i < lv->nloc; i++) if (lv->loc[i].id == id) return &lv->loc[i]; return NULL; }
const LvPath *level_path(const Level *lv, int id)
{ for (int i = 0; i < lv->npath; i++) if (lv->path[i].id == id) return &lv->path[i]; return NULL; }

#define W 200
#define H 40
static u16 map[W * H], coll[W * H];
static u8 heights[24];
static Level L;
static Gimmicks S;
static Mover mv[128];
static CollMap M = { coll, heights, W, H, mv, 0 };
static GimEvents E;

static void begin(const LvSprite *sp, int n)
{
	for (int i = 0; i < W * H; i++) {
		map[i] = LV_EMPTY;
		coll[i] = i / W >= 30 ? C_SOLID : C_EMPTY;
	}
	L = (Level){ .w = W, .h = H, .map = map, .coll = coll, .spr = sp, .nspr = n,
	             .event_cell = { 7, 8, LV_EMPTY, 9, 10 } };
	gimmick_init(&S, &L);
}

static void step(Player *p, u32 held)
{
	M.nmv = gimmick_move(&S, p, p->x - 200, p->y - 170, mv, 0, 128);
	if (p->on_ground && p->vy >= 0)
		coll_carry(&M, &p->x, &p->y, PLAYER_HALF_W, p->height);
	coll_push(&M, &p->x, &p->y, PLAYER_HALF_W, p->height);
	player_update(p, &M, held, 0);
	gimmick_update(&S, p, &M, &E);
}

int main(void)
{
	Player p;
	// a mushroom cube swinging: he rides it the whole way, never sinks in or falls through
	const LvSprite cube[] = { { 366, 40 * 24, 20 * 24, { 0, 0, 0, 0, 1, 5 } }, { 96, 47 * 24, 27 * 24, { 0, 0, 0x10, 0x30, 0, 5 } } };
	begin(cube, 2);
	assert(S.n == 2 && S.g[0].ctrl == 1 && S.g[0].hw == 180);
	player_init(&p, S.g[0].x, S.g[0].y - 200);
	float most = 0, off = 0;
	for (int i = 0; i < 1500; i++) {
		step(&p, 0);
		most = fmaxf(most, fabsf(S.g[0].ang));
		if (i > 60) {
			assert(p.on_ground);
			float c = cosf(S.g[0].ang), s = sinf(S.g[0].ang), dx = p.x - S.g[0].x, dy = p.y - S.g[0].y;
			off = fmaxf(off, fabsf(-dx * s + dy * c + S.g[0].hh));
		}
	}
	printf("swing %.1f degrees, feet within %.2f px of its top\n", most * 57.29578f, off);
	assert(fabsf(most * 57.29578f - 11.25f) < 0.1f && off < 1.5f);

	// going round and round: nothing gets inside it
	const LvSprite spin[] = { { 366, 40 * 24, 24 * 24, { 0, 0, 0, 0, 0, 5 } }, { 149, 42 * 24, 26 * 24, { 0, 0, 0, 0x11, 0, 5 } } };
	begin(spin, 2);
	player_init(&p, S.g[0].x - 200, 30 * 24);
	int inside = 0;
	for (int i = 0; i < 3000; i++) {
		step(&p, (i / 200) & 1 ? KEY_LEFT : KEY_RIGHT);
		float c = cosf(S.g[0].ang), s = sinf(S.g[0].ang), dx = p.x - S.g[0].x, dy = p.y - 12 - S.g[0].y;
		inside += fabsf(dx * c + dy * s) < S.g[0].hw - 14 && fabsf(-dx * s + dy * c) < S.g[0].hh - 14;
	}
	printf("inside the turning cube for %d of 3000 frames\n", inside);
	assert(inside == 0);

	// every lift with many settings and with him on it: nothing leaves its place for nowhere
	static const short LIFTS[] = { 274, 286, 346, 345, 331, 214, 178, 129, 260, 460, 354, 172, 228, 219, 312, 173, 145, 122, 297,
	                               330, 464, 103, 475, 472, 473, 291, 292, 133, 135, 370, 242, 397, 424, 453, 359, 391 };
	for (unsigned k = 0; k < sizeof LIFTS / sizeof *LIFTS; k++)
		for (int v = 0; v < 48; v++) {
			LvSprite l[2] = { { (u16)LIFTS[k], 40 * 24, 22 * 24, { 0, 0, (u8)(v * 3), (u8)(v * 53), (u8)(v * 29), (u8)(v * 7) } },
			                  { v & 1 ? 96 : 149, 42 * 24, 24 * 24, { 0, 0, 0x10, 0x31, 0, (u8)(v * 7) } } };
			begin(l, 2);
			player_init(&p, S.g[0].x, S.g[0].y - S.g[0].hh - 30);
			for (int i = 0; i < 700; i++) {
				if (i % 230 == 229) {
					p.x = S.g[0].x + (float)(i % 5) * 9 - 18;
					p.y = S.g[0].y - S.g[0].hh - 4;
				}
				step(&p, i / 90 & 1 ? KEY_RIGHT : i & 64 ? KEY_UP : 0);
				gimmick_draw(&S, p.x - 200, p.y - 120, (u32)i);
				lift_draw_back(&S, p.x - 200, p.y - 120, (u32)i);
				float vx, vt, vb;
				lift_climb(&S, &p, &vx, &vt, &vb);
				for (int j = 0; j < S.n; j++)
					assert(isfinite(S.g[j].x + S.g[j].y + S.g[j].ang + S.g[j].hw));
			}
			gimmick_preload(&S);
		}

	// a ? switch brings blocks; a place in the course takes them away again
	static const LvLoc loc[] = { { 3, 100 * 24, 20 * 24, 48, 240 } };
	const LvSprite sw[] = { { 40, 20 * 24, 29 * 24, { 0, 4, 0, 0, 0, 0 } }, { 191, 30 * 24, 25 * 24, { 0, 4, 0, 0, 0, 0x13 } },
	                        { 38, 0, 0, { 0, 4, 3, 0xff, 0, 0x11 } } };
	begin(sw, 3);
	L.loc = loc;
	L.nloc = 1;
	player_init(&p, 20 * 24 + 12, 27 * 24);
	assert(coll[25 * W + 30] == C_EMPTY);
	for (int i = 0; i < 60; i++)
		step(&p, 0);
	assert(gimmick_event(&S, 4) && coll[25 * W + 30] == C_SOLID && coll[26 * W + 33] == C_SOLID && map[25 * W + 31] == 7);
	p.x = 101 * 24;
	step(&p, 0);
	step(&p, 0);
	assert(!gimmick_event(&S, 4) && coll[25 * W + 30] == C_EMPTY);

	// a gate slides 4 tiles left and comes back to where it was
	const LvSprite gate[] = { { 467, 40 * 24, 20 * 24, { 0, 0, 0x03, 0x2e, 0x43, 0 } } };
	begin(gate, 1);
	player_init(&p, 1000, 30 * 24);
	float x0 = S.g[0].x, far = 0;
	int back = 0;
	for (int i = 0; i < 700; i++) {
		step(&p, 0);
		far = fmaxf(far, x0 - S.g[0].x);
		back += i > 100 && S.g[0].x == x0;
	}
	assert(fabsf(far - 96) < 0.01f && back > 40);

	// the scrolling camera goes along its path and takes him with it
	static const LvNode way[] = { { 240, 420, 1.5f, 0, 0, 0 }, { 900, 420, 1.5f, 0, 0, 0 } };
	const LvSprite scr[] = { { 91, 0, 0, { 0, 0, 0, 0x31, 0, 1 } } };
	begin(scr, 1);
	L.path[0] = (LvPath){ 1, 2, 0, way };
	L.npath = 1;
	gimmick_init(&S, &L);
	player_init(&p, 300, 30 * 24);
	for (int i = 0; i < 400; i++) {
		step(&p, 0);
		assert(!E.kill);
	}
	assert(S.scroll.state == 2 && p.x >= S.scroll.x + 11.9f);
	float cx = 0, cy = 0;
	gimmick_camera(&S, &cx, &cy);
	assert(cx == S.scroll.x);
	for (int i = 0; i < 100; i++)
		step(&p, 0);
	assert(S.scroll.state == 3);
	begin(cube, 2);
	gimmick_preload(&S);
	gimmick_draw(&S, 900, 400, 0);
	// crates: two stacked ones stay put; a ground pound breaks the wooden one he is on, and
	// what is inside comes out, but not the iron one below
	const LvSprite crates[] = { { 289, 40 * 24, 28 * 24, { 0, 0, 0, 0, 0x01, 0 } }, { 289, 40 * 24, 24 * 24, { 0, 0, 0, 0, 0, 0x01 } } };
	begin(crates, 2);
	assert(S.n == 2);
	player_init(&p, S.g[0].x, 20 * 24);
	bool broke = false, item = false;
	for (int i = 0; i < 60; i++)
		step(&p, 0);
	assert(fabsf(S.g[0].y + 24 - 30 * 24) < 1 && fabsf(S.g[1].y + 24 - 28 * 24) < 1 && p.on_ground);
	p.y -= 60;
	p.on_ground = false;
	for (int i = 0; i < 90; i++) {
		M.nmv = gimmick_move(&S, &p, p.x - 200, p.y - 170, mv, 0, 128);
		player_update(&p, &M, KEY_DOWN, i == 2 ? KEY_DOWN : 0);
		gimmick_update(&S, &p, &M, &E);
		broke |= E.broke;
		item |= E.item == 1;
	}
	assert(broke && item && S.g[1].gone && !S.g[0].gone && fabsf(p.y - 28 * 24) < 1);

	// a bolt: standing on it he turns it, and the blocks of its number move as far as it goes
	const LvSprite bolt[] = { { 316, 50 * 24, 20 * 24, { 0, 0, 0x22, 0, 1, 0x02 } }, { 315, 40 * 24, 29 * 24, { 0, 0, 0x20, 0, 0, 0x02 } } };
	begin(bolt, 2);
	player_init(&p, S.g[1].x, 27 * 24);
	for (int i = 0; i < 40; i++)
		step(&p, 0);
	assert(p.on_ground && p.on_bolt);
	float y = S.g[0].y;
	for (int i = 0; i < 60; i++) {
		M.nmv = gimmick_move(&S, &p, p.x - 200, p.y - 170, mv, 0, 128);
		player_update(&p, &M, 0, i == 0 || i == 29 ? KEY_R : 0);
		gimmick_update(&S, &p, &M, &E);
		assert(p.on_ground);
	}
	printf("bolt: blocks went up %.1f units\n", (y - S.g[0].y) / 1.5f);
	assert(fabsf((y - S.g[0].y) / 1.5f - 32) < 1.5f);
	for (int i = 0; i < 200; i++)
		step(&p, 0);
	assert(S.g[0].y == y);

	// a wire net that moves takes him along, and never lets go of him
	const LvSprite net[] = { { 376, 40 * 24, 24 * 24, { 0, 0, 0, 0, 0x10, 0x31 } } };
	begin(net, 1);
	player_init(&p, S.g[0].x, S.g[0].y + 10);
	float lo = 1e9f, hi = 0;
	for (int i = 0; i < 1200; i++) {
		M.nmv = gimmick_move(&S, &p, p.x - 200, p.y - 170, mv, 0, 128);
		M.nets = S.nets;
		M.nnets = S.nnets;
		player_update(&p, &M, i < 4 ? KEY_UP : 0, 0);
		gimmick_update(&S, &p, &M, &E);
		assert(p.climb == CLIMB_NET);
		lo = fminf(lo, p.x);
		hi = fmaxf(hi, p.x);
	}
	printf("net carried him over %.0f units\n", (hi - lo) / 1.5f);
	assert(fabsf((hi - lo) / 1.5f - 96) < 3);
	M.nnets = 0;
	// a burst of lava reaches its full height and goes away again; sand throws him up
	const LvSprite jets[] = { { 268, 40 * 24, 24 * 24, { 0 } }, { 229, 60 * 24, 24 * 24, { 0 } } };
	begin(jets, 2);
	float peak[2] = { 0, 0 };
	int again[2] = { 0, 0 };
	for (int i = 0; i < 3000; i++) {
		player_init(&p, 10 * 24, 10 * 24);
		M.nmv = gimmick_move(&S, &p, 0, 0, mv, 0, 128);
		for (int k = 0; k < 2; k++) {
			peak[k] = fmaxf(peak[k], S.g[k].gone_by);
			again[k] += peak[k] > 0.9f && S.g[k].gone_by == 0;
		}
	}
	printf("lava rose to %.2f, sand to %.2f\n", peak[0], peak[1]);
	assert(peak[0] >= 1.35f && peak[0] < 1.6f && peak[1] >= 0.95f && peak[1] < 1.1f && again[0] && again[1]);
	while (S.g[1].gone_by < 0.9f)
		gimmick_move(&S, &p, 0, 0, mv, 0, 128);
	player_init(&p, S.g[1].ox, S.g[1].oy - 60);
	gimmick_update(&S, &p, &M, &E);
	assert(p.vy == -6.0f);
	while (S.g[0].gone_by < 1.3f)
		gimmick_move(&S, &p, 0, 0, mv, 0, 128);
	player_init(&p, S.g[0].ox, S.g[0].oy - 60);
	E.hurt = false;
	gimmick_update(&S, &p, &M, &E);
	assert(E.hurt);
	puts("gimmicks ok");
	return 0;
}
