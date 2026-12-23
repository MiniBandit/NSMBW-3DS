#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "house.h"

#define U 1.5f                   // game units to pixels
#define PI 3.14159265f

enum { S_CHEST = 203, S_CANNON = 202, S_BALLOON = 412, S_CANNON_GAME = 429, S_PANEL = 428, S_PANEL_GAME = 430 };

#define RULES_T    480           // the windows close by themselves
#define RESULT_T   540
#define RESULT_T2  300           // of the cannons
#define CANNON_TOP 56.0f
#define CANNON_ARM 32.0f         // the ball leaves this far from the joint
#define SHOT_SPEED 15.0f
#define SHOT_FALL  0.5f
#define AIM_MAX    (13500.0f * PI / 32768.0f)
#define AIM_TURN   (400.0f * PI / 32768.0f)
#define AIM_STEP   (800.0f * PI / 32768.0f)
#define AIM_GAIN   1.4f

static void say(House *h, int what, float x, float y, int arg)
{
	if (h->nev < (int)(sizeof h->ev / sizeof *h->ev))
		h->ev[h->nev++] = (HouseEvent){ what, x, y, arg };
}

static void go(House *h, int state) { h->state = state; h->t = 0; }

int house_own(int item)
{
	static const signed char OWN[7] = { OWN_MUSHROOM, OWN_MINI, OWN_FIRE, OWN_ICE, OWN_PENGUIN, OWN_PROPELLER, OWN_STAR };
	return item >= 0 && item < 7 ? OWN[item] : -1;
}

void house_open(House *h, const Level *lv, int layout)
{
	memset(h, 0, sizeof *h);
	for (int i = 0; i < lv->nspr; i++) {
		const LvSprite *s = &lv->spr[i];
		float x = (float)s->x + 12, y = (float)s->y + 24;
		const u8 *b = s->settings;
		u32 w = (u32)b[2] << 24 | (u32)b[3] << 16 | (u32)b[4] << 8 | b[5];
		switch (s->type) {
		case S_CHEST:
			if ((w & 15) == 7 || !h->kind) {
				if ((w >> 8 & 15) != 0)
					break;               // one that has to be won first
				h->kind = HOUSE_CHEST;
				h->cx = x;
				h->cy = y;
			}
			break;
		case S_PANEL_GAME:  h->kind = HOUSE_PANELS; break;
		case S_CANNON_GAME: h->kind = HOUSE_CANNONS; break;
		case S_PANEL:
			if (h->npanel < HOUSE_PANELS_MAX)
				h->panel[h->npanel++] = (HousePanel){ .x = x + 8 * U, .y = y, .item = (int)(w >> (8 + 4 * (layout % 6)) & 15) };
			break;
		case S_CANNON:
			if (h->ncannon < HOUSE_CANNONS_MAX)
				h->cannon[h->ncannon++] = (HouseCannon){ x, y, 0, 0 };
			break;
		case S_BALLOON:
			if (h->nballoon < HOUSE_BALLOONS_MAX) {
				HouseBalloon *a = &h->balloon[h->nballoon++];
				float ry = (float)s->y + 8 * U;     // in the middle of the tile's left edge, or of its top
				x = (float)s->x;
				if (w >> 16 & 1)
					x += 8 * U, ry -= 8 * U;
				a->ups = (int)(w >> 12 & 3) + 1;
				rail_start(&a->r, lv, x, ry, 1.6f * U, w & 1);
				a->rides = a->r.state == RAIL_ON;
				if (!a->rides)
					a->r.x = x, a->r.y = ry;
			}
			break;
		}
	}
	if (h->kind == HOUSE_CHEST)
		h->state = HS_PLAY;
}

int house_movers(const House *h, Mover *mv, int n, int max)
{
	if (h->kind == HOUSE_CHEST && n < max)
		mv[n++] = (Mover){ .solid = true, .x0 = h->cx - 16 * U, .x1 = h->cx + 16 * U, .top = h->cy - 24 * U, .bottom = h->cy };
	for (int i = 0; h->kind == HOUSE_CANNONS && i < h->ncannon && n < max; i++) {
		const HouseCannon *c = &h->cannon[i];
		mv[n++] = (Mover){ .solid = true, .x0 = c->x - 16 * U, .x1 = c->x + 16 * U, .top = c->y - CANNON_TOP * U, .bottom = c->y };
	}
	return n;
}

// ------------------------------------------------------------ the chest

static bool chest(House *h, Player *p)
{
	if (!h->chest_t) {
		if (!(p->on_ground && !p->dead && fabsf(p->y - (h->cy - 24 * U)) < 6 && fabsf(p->x - h->cx) < 22 * U))
			return false;
		h->chest_t = 1;
		say(h, HE_CHEST_OPEN, h->cx, h->cy, 0);
		p->vx = 0;
		return true;
	}
	h->chest_t++;
	if (h->chest_t == 5) {
		h->got[OWN_STAR]++;
		say(h, HE_CHEST_ITEM, h->cx, h->cy - 20 * U, 0);
	}
	if (h->chest_t == 5 + 21 + 180)
		go(h, HS_LEAVE);
	h->t++;
	return true;
}

// ------------------------------------------------------------ the panels

// Once it has gone round: does it match one that is open already?
static void opened(House *h, HousePanel *q)
{
	q->open = true;
	for (int i = 0; i < h->npanel; i++) {
		HousePanel *o = &h->panel[i];
		if (o == q || !o->open || o->matched || o->turn || o->item != q->item)
			continue;
		o->matched = q->matched = true;
		if (q->item >= PANEL_BOWSER) {
			say(h, q->item == PANEL_JR ? HE_PAIR_JR : HE_PAIR_BOWSER, q->x, q->y, 0);
			go(h, HS_STOP);
			return;
		}
		h->got[house_own(q->item)]++;
		say(h, HE_PAIR, q->x, q->y, q->item);
		say(h, HE_PAIR, o->x, o->y, -1);
		for (int k = 0; k < h->npanel; k++)
			if (h->panel[k].item < PANEL_BOWSER && !h->panel[k].matched)
				return;
		say(h, HE_PERFECT, 0, 0, 0);
		go(h, HS_STOP);
		return;
	}
	say(h, q->item >= PANEL_BOWSER ? (q->item == PANEL_JR ? HE_JR : HE_BOWSER) : HE_NO_PAIR, q->x, q->y, 0);
}

static bool panels(House *h, Player *p)
{
	for (int i = 0; i < h->npanel; i++) {
		HousePanel *q = &h->panel[i];
		if (!q->turn)
			continue;
		bool his = h->swung == i + 1;
		if (++q->turn > PANEL_TURN) {
			q->turn = 0;
			if (his) {
				h->swung = 0;
				p->x = q->x + h->swing_dx;
				p->swing = 0;
			}
			if (h->state == HS_PLAY)
				opened(h, q);
			else
				q->open = true;
		} else if (his) {
			float a = 2 * PI * (float)q->turn / PANEL_TURN;
			p->x = q->x + h->swing_dx * cosf(a);
			p->swing = 360.0f * (float)q->turn / PANEL_TURN;
			p->vx = p->vy = 0;
		}
	}
	if (h->swung && p->punch && ++p->punch > PUNCH_T)     // his arm goes on meanwhile
		p->punch = 0;
	if (h->state != HS_PLAY)
		return true;
	if (p->climb == CLIMB_NET && p->punch == PUNCH_HIT && !h->swung) {
		float y = p->y - p->height * 0.7f;
		p->punch++;
		for (int i = 0; i < h->npanel; i++) {
			HousePanel *q = &h->panel[i];
			if (fabsf(p->x - q->x) > PANEL_HW || fabsf(y - q->y) > PANEL_HH)
				continue;
			if (q->open || q->turn)
				break;
			q->turn = 1;
			h->swung = i + 1;
			h->swing_dx = p->x - q->x;
			say(h, HE_PANEL_HIT, q->x, q->y, 0);
			say(h, HE_PANEL_OPEN, q->x, q->y, 0);
			return true;
		}
		say(h, HE_FENCE_HIT, p->x, y, 0);
	}
	return h->swung != 0;
}

// ------------------------------------------------------------ the cannons

static void fly(House *h, const CollMap *map, Player *p)
{
	CollMap bare = *map, *m = &bare;
	bare.nmv = 0;                    // or he would hit the cannon he comes out of
	float half = PLAYER_HALF_W;
	p->x += p->vx;
	if (p->x < half || p->x > (float)(m->w * LV_TILE) - half || coll_box_wall(m, p->x, p->y - 2, half, p->height - 4)) {
		p->x -= p->vx;
		p->vx = 0;
	}
	float was = p->y;
	p->y += p->vy;
	p->vy = fminf(p->vy + SHOT_FALL * U, 4.0f * U);
	if (p->vy < 0 && coll_box_wall(m, p->x, p->y - 2, half, p->height - 4)) {
		p->y = was;
		p->vy = 0;
	}
	for (int i = 0; i < h->nballoon; i++) {
		HouseBalloon *a = &h->balloon[i];
		float dx = p->x - a->r.x, dy = p->y - p->height / 2 - a->r.y, d = 23 * U * 0.9f + p->height / 2;
		if (a->popped || dx * dx + dy * dy > d * d)
			continue;
		a->popped = true;
		h->ups += a->ups;
		say(h, HE_POP, a->r.x, a->r.y, a->ups);
	}
	if (p->vy <= 0)
		return;
	float g = coll_ground(m, p->x, was - 1, p->y), low = (float)(m->h * LV_TILE);
	if (p->y > low)
		g = low;
	for (int i = 0; i < h->ncannon; i++)       // or on top of a cannon
		if (fabsf(p->x - h->cannon[i].x) < 16 * U && was <= h->cannon[i].y - CANNON_TOP * U + 1 && p->y >= h->cannon[i].y - CANNON_TOP * U)
			g = h->cannon[i].y - CANNON_TOP * U;
	if (g < 0)
		return;
	p->y = g;
	p->vx = p->vy = 0;
	p->on_ground = true;
	h->flying = false;
	h->flown = true;
	go(h, HS_STOP);
}

static bool cannons(House *h, const Level *lv, const CollMap *m, Player *p, u32 held, u32 down, float tilt)
{
	for (int i = 0; i < h->nballoon; i++)
		if (h->balloon[i].rides && !h->balloon[i].popped)
			rail_step(&h->balloon[i].r, lv);
	for (int i = 0; i < h->ncannon; i++)
		if (h->cannon[i].shot)
			h->cannon[i].shot++;
	if (h->state != HS_PLAY)
		return true;
	if (h->flying) {
		fly(h, m, p);
		return true;
	}
	if (!h->in) {
		for (int i = 0; i < h->ncannon; i++) {
			const HouseCannon *c = &h->cannon[i];
			float top = c->y - CANNON_TOP * U;
			if (p->dead || fabsf(p->x - c->x) > 14 * U || p->y < top - 4 || p->y > top + 12 || p->vy < 0)
				continue;
			h->in = i + 1;
			h->angle = h->aim = 0;
			p->vx = p->vy = 0;
			say(h, HE_IN_CANNON, c->x, top, 0);
			return true;
		}
		return false;
	}
	HouseCannon *c = &h->cannon[h->in - 1];
	// the console turned like a wheel, or the pad
	float want = tilt * AIM_GAIN;
	if (held & (KEY_LEFT | KEY_CPAD_LEFT))
		want = h->aim - AIM_TURN;
	else if (held & (KEY_RIGHT | KEY_CPAD_RIGHT))
		want = h->aim + AIM_TURN;
	else if (fabsf(tilt) < 0.12f)
		want = h->aim;               // it lies flat: stays where the pad left it
	h->aim = want < -AIM_MAX ? -AIM_MAX : want > AIM_MAX ? AIM_MAX : want;
	float to = roundf(h->aim / AIM_STEP) * AIM_STEP, d = to - h->angle;
	h->angle += d > AIM_TURN ? AIM_TURN : d < -AIM_TURN ? -AIM_TURN : d;
	c->angle = h->angle;
	float s = sinf(h->angle), k = cosf(h->angle);
	p->x = c->x + s * CANNON_ARM * U;
	p->y = c->y - (CANNON_JOINT + k * CANNON_ARM) * U;
	p->on_ground = false;
	if (down & (KEY_A | KEY_B)) {
		c->shot = 1;
		h->in = 0;
		h->flying = true;
		p->vx = s * SHOT_SPEED * U;
		p->vy = -k * SHOT_SPEED * U;
		p->facing_left = s < 0;
		p->jumped = true;
		say(h, HE_SHOT, p->x, p->y, 0);
	}
	return true;
}

// ------------------------------------------------------------ the whole

static bool won(const House *h)
{
	int n = h->ups;
	for (int i = 0; i < OWN_COUNT; i++)
		n += h->got[i];
	return n > 0;
}

bool house_carries(const House *h) { return h->swung || h->in || h->flying; }

bool house_holds(const House *h)
{
	return h->kind == HOUSE_CHEST ? h->chest_t > 0 : h->kind && (h->state != HS_PLAY || h->swung || h->in || h->flying);
}

bool house_step(House *h, const Level *lv, const CollMap *m, Player *p, u32 held, u32 down, float tilt)
{
	h->nev = 0;
	if (!h->kind)
		return false;
	h->age++;
	h->played += h->state >= HS_PLAY;
	if (h->kind == HOUSE_CHEST)
		return chest(h, p);
	bool holds = true, press = down & (KEY_A | KEY_B | KEY_START);
	h->t++;
	switch (h->state) {
	case HS_START:                   // the title goes past first
		if (h->t == HOUSE_TITLE_T) {
			go(h, HS_RULES);
			say(h, HE_WINDOW, 0, 0, 0);
		}
		holds = p->on_ground;        // he may still have to come down
		break;
	case HS_RULES:
		if (h->t >= RULES_T || (h->t > 20 && press)) {
			say(h, h->t >= RULES_T ? HE_CLOSE : HE_CLICK, 0, 0, 0);
			say(h, HE_BEGIN, 0, 0, 0);
			go(h, HS_PLAY);
		}
		break;
	case HS_PLAY:
		return h->kind == HOUSE_PANELS ? panels(h, p) : cannons(h, lv, m, p, held, down, tilt);
	case HS_STOP:
		if (h->t < 80)
			break;
		if (h->kind == HOUSE_PANELS) {
			bool any = false;
			for (int i = 0; i < h->npanel; i++)
				if (!h->panel[i].open && !h->panel[i].turn)
					h->panel[i].turn = 1, any = true;
			if (any)
				say(h, HE_REVEAL, 0, 0, 0);
			go(h, HS_REVEAL);
		} else {
			say(h, won(h) ? HE_WIN : HE_LOSE, 0, 0, 0);
			go(h, HS_RESULT);
		}
		break;
	case HS_REVEAL:
		if (h->t == PANEL_TURN)
			say(h, HE_REVEALED, 0, 0, 0);
		if (h->t >= PANEL_TURN + 60) {
			say(h, won(h) ? HE_WIN : HE_LOSE, 0, 0, 0);
			go(h, HS_RESULT);
		}
		break;
	case HS_RESULT:
		if (h->t >= (h->kind == HOUSE_PANELS ? RESULT_T : RESULT_T2) || (h->t > 30 && press)) {
			say(h, press ? HE_CLICK : HE_CLOSE, 0, 0, 0);
			go(h, HS_LEAVE);
		}
		break;
	}
	if (h->kind == HOUSE_PANELS)
		panels(h, p);
	else
		cannons(h, lv, m, p, 0, 0, 0);
	return holds;
}
