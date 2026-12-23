// World map graph: parsing, unlocking and walking over forks. The CSV text
// here is written for the test; it follows the layout of the game's files
// (RouteInfo.arc: pointWn.csv / routeWn.csv).
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/wmgraph.h"

#define WALK "\x93\xb9"      // a Shift-JIS kanji
#define JUMP "\x83\x57\x83\x83\x83\x93\x83\x76"   // katakana

static const char ROUTES[] =
	"RW1S0W101," WALK ",\r\n"
	"RW1S0K011," WALK ",\r\n"
	"RK011W1X0," WALK ",\r\n"
	"RW101W102," WALK ",\r\n"
	"RW102W1T0," WALK ",\r\n"
	"RW1T0K041," WALK ",\r\n"
	"RK041K042," JUMP ",\r\n"
	"RK042W104," WALK ",\r\n"
	"RW104Fb00," WALK ",\r\n"
	"RFb00Fb01," WALK ",\r\n"
	"RFb01W105," WALK ",\r\n"
	"RFb00W106," WALK ",\r\n"
	"RW105W1C0," WALK ",\r\n"
	"RW106W1C0," WALK ",\r\n"
	"RW102W1K1," WALK ",\r\n"
	"RW106W1K1," WALK ",\r\n";

static const char POINTS[] =
	"0,W1S0,,\"\",\"RW1S0W101\",,\"\",,\r\n"
	"1,W101,,\"\",\"RW101W102\",,\"\",,\r\n"
	"2,W102,,\"\",\"RW102W1T0,RW102W1K1\",,\"\",,\r\n"
	"3,W1T0,,\"\",\"RW1T0W104\",,\"\",,\r\n"
	"4,W104,demo1,\"W105,W106\",\"RW104Fb00,kuribo\",,\"\",,\r\n"
	"5,W105,,\"\",\"RW105W1C0\",,\"\",,\r\n"
	"6,W106,,\"\",\"RW106W1C0\",,\"\",\"RW106W1K1\",\r\n"
	"7,W1C0,,,,,\"\",,\r\n"
	"8,W1K1,,,,,\"\",,\r\n"
	"9,Fb00,\"kuribo2,stop\",,,,\"\",,\r\n"
	"10,Fb01,\"kuribo2,stop\",,,,\"\",,\r\n"
	"11,W1X0,,,,,\"\",,\r\n";

static int ways_to(const WgGraph *g, int from, const bool *open, int dest, WgWay *out)
{
	WgWay w[8];
	int n = wg_ways(g, from, open, w, 8), hits = 0;
	for (int i = 0; i < n; i++)
		if (w[i].dest == dest) {
			*out = w[i];
			hits++;
		}
	return hits;
}

int main(void)
{
	assert(wg_kind("W101") == WG_LEVEL && wg_course_no("W106") == 6);
	assert(wg_kind("W1T0") == WG_TOWER && wg_course_no("W1T0") == 22);
	assert(wg_kind("W2C0") == WG_CASTLE && wg_course_no("W2C0") == 24);
	assert(wg_kind("W3K2") == WG_TOAD && wg_course_no("W3K2") == 28);
	assert(wg_kind("Fb00") == WG_FORK && wg_kind("K041") == WG_WAY && wg_kind("W1S0") == WG_START);

	static WgGraph g;
	wg_init(&g, 1);
	wg_add_routes(&g, ROUTES, (int)strlen(ROUTES));
	wg_add_points(&g, POINTS, (int)strlen(POINTS));
	int s0 = wg_find(&g, "W1S0"), p1 = wg_find(&g, "W101"), p2 = wg_find(&g, "W102");
	int t0 = wg_find(&g, "W1T0"), p4 = wg_find(&g, "W104"), p5 = wg_find(&g, "W105");
	int p6 = wg_find(&g, "W106"), c0 = wg_find(&g, "W1C0"), k1 = wg_find(&g, "W1K1");
	int fb0 = wg_find(&g, "Fb00"), fb1 = wg_find(&g, "Fb01"), x0 = wg_find(&g, "W1X0");
	assert(s0 >= 0 && p1 >= 0 && t0 >= 0 && p4 >= 0 && c0 >= 0 && fb0 >= 0 && x0 >= 0);
	// roads: S-101, S-X0 (through a waypoint), 101-102, 102-T, 102-K1, T-104, 104-Fb0,
	// Fb0-Fb1, Fb1-105, Fb0-106, 105-C, 106-C, 106-K1
	assert(g.ne == 13);

	bool cleared[WG_MAX_POINTS] = { false }, secret[WG_MAX_POINTS] = { false };
	bool open[WG_MAX_EDGES], avail[WG_MAX_POINTS];
	WgWay w;

	// nothing cleared: only the road out of the start; and the one to Peach's castle
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, s0, open, p1, &w) == 1 && w.n == 2);
	assert(ways_to(&g, s0, open, x0, &w) == 1 && g.p[x0].course_no == 41);
	assert(ways_to(&g, p1, open, p2, &w) == 0);
	assert(ways_to(&g, p1, open, s0, &w) == 1);      // and back the way he came

	// W101 and W102 cleared: tower and Toad house are open
	cleared[p1] = cleared[p2] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p2, open, t0, &w) == 1);
	assert(ways_to(&g, p2, open, k1, &w) == 1);

	// the tower's road to W104 has two waypoints; the second step is a jump
	cleared[t0] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, t0, open, p4, &w) == 1);
	assert(w.n == 4 && !w.jump[0] && w.jump[1] && !w.jump[2]);
	assert(ways_to(&g, p4, open, t0, &w) == 1);      // walked the other way
	assert(w.n == 4 && !w.jump[0] && w.jump[1] && !w.jump[2]);
	// before W104 is cleared the fork is shut
	assert(ways_to(&g, p4, open, fb0, &w) == 0);

	// W104 cleared: the fork opens, and the stops W105 and W106 become available
	cleared[p4] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p4, open, fb0, &w) == 1);
	assert(avail[fb0] && avail[p5] && avail[p6]);
	assert(ways_to(&g, fb0, open, fb1, &w) == 1);
	assert(ways_to(&g, fb0, open, p6, &w) == 1);
	assert(ways_to(&g, fb1, open, p5, &w) == 1);
	// the castle stays shut until a course next to it is cleared
	assert(ways_to(&g, p5, open, c0, &w) == 0 && ways_to(&g, p6, open, c0, &w) == 0);
	cleared[p5] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p5, open, c0, &w) == 1);
	assert(ways_to(&g, p6, open, c0, &w) == 0);

	// W106's secret exit opens its own road to the Toad house, only after the exit
	cleared[p6] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p6, open, k1, &w) == 0);
	secret[p6] = true;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p6, open, k1, &w) == 1);
	// the secret exit alone opens no other road
	cleared[p6] = false;
	wg_state(&g, cleared, secret, open, avail);
	assert(ways_to(&g, p6, open, k1, &w) == 1);
	// the next world waits for the last course of the one before
	{
		static const char names[5][8] = { "01-01", "01-24", "02-01", "04-24", "04-38" };
		unsigned char pr[5] = { 1, 0, 0, 1, 0 };
		assert(wg_world_open(names, 5, pr, 1) && !wg_world_open(names, 5, pr, 2) && !wg_world_open(names, 5, pr, 5));
		pr[1] = pr[4] = 1;
		assert(wg_world_open(names, 5, pr, 2) && wg_world_open(names, 5, pr, 5) && !wg_world_open(names, 5, pr, 3));
	}
	// buildings: the bone's name less its number is the model
	char b[32];
	float yaw = -1;
	assert(wg_building("cobKinokoRed3", b, sizeof b, &yaw) && !strcmp(b, "cobKinokoRed") && yaw == 0);
	assert(wg_building("cobKinoko1up0", b, sizeof b, &yaw) && !strcmp(b, "cobKinoko1up"));
	assert(wg_building("cobCastle", b, sizeof b, &yaw) && !strcmp(b, "cobCastle") && yaw == 0);
	assert(wg_building("cobCannon00", b, sizeof b, &yaw) && !strcmp(b, "cobCannon") && yaw == 0);
	assert(wg_building("cobKoopaShip90", b, sizeof b, &yaw) && !strcmp(b, "cobKoopaShip") && yaw == 90);
	assert(!wg_building("W1C0", b, sizeof b, &yaw) && !wg_building("cob", b, sizeof b, &yaw));
	assert(!wg_building("cob12", b, sizeof b, &yaw) && !wg_building("cobCastle", b, 5, &yaw));
	puts("wmgraph ok");
	return 0;
}
