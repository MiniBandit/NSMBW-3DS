// The game's message file (BMG). See msgtext.h.
#include <stdint.h>
#include <string.h>
#include "msgtext.h"
#ifdef __3DS__
#include "u8arc.h"
static U8Arc g_arc;
static bool g_arc_open;
#endif

static const unsigned char *g_d;
static unsigned g_size;
static const unsigned char *g_inf, *g_dat;
static unsigned g_n, g_esz, g_datsz;

static unsigned be32(const unsigned char *p) { return (unsigned)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static unsigned be16(const unsigned char *p) { return (unsigned)p[0] << 8 | p[1]; }

bool msg_parse(const unsigned char *d, unsigned size)
{
	g_n = 0;
	g_inf = g_dat = NULL;
	if (size < 0x30 || memcmp(d, "MESGbmg1", 8))
		return false;
	unsigned off = 0x20;
	while (off + 8 <= size) {
		unsigned sz = be32(d + off + 4);
		if (sz < 8 || off + sz > size)
			break;
		if (!memcmp(d + off, "INF1", 4) && sz >= 16) {
			g_n = be16(d + off + 8);
			g_esz = be16(d + off + 10);
			g_inf = d + off + 16;
			if (g_esz < 4 || 16 + (unsigned)g_n * g_esz > sz)
				g_n = 0;
		} else if (!memcmp(d + off, "DAT1", 4)) {
			g_dat = d + off + 8;
			g_datsz = sz - 8;
		}
		off += sz;
	}
	g_d = d;
	g_size = size;
	if (!g_inf || !g_dat)
		g_n = 0;
	return g_n > 0;
}

int msg_count(void) { return (int)g_n; }

const char *msg_get(int index) { return msg_with(index, ""); }

const char *msg_with(int index, const char *icon)
{
	static char buf[8][256];
	static int next;
	char *out = buf[next++ & 7];
	out[0] = 0;
	if (index < 0 || (unsigned)index >= g_n)
		return out;
	unsigned o = be32(g_inf + (unsigned)index * g_esz);
	int n = 0;
	while (o + 2 <= g_datsz && n < 255) {
		unsigned c = be16(g_dat + o);
		o += 2;
		if (c == 0)
			break;
		if (c == 0x1A) {                 // inline code: length byte counts the whole code
			unsigned ln = o < g_datsz ? g_dat[o] : 2;
			o += ln > 2 ? ln - 2 : 0;
			for (; *icon && n < 255; icon++)
				out[n++] = *icon;
			continue;
		}
		out[n++] = c < 256 ? (char)c : '?';
	}
	out[n] = 0;
	return out;
}

#ifdef __3DS__
bool msg_load_disc(void)
{
	if (g_arc_open)
		return g_n > 0;
	if (!u8_open_file(&g_arc, "sdmc:/nsmbw/files/US/EngUS/Message/Message.arc"))
		return false;
	g_arc_open = true;
	unsigned sz = 0;
	const unsigned char *d = u8_find_name(&g_arc, "wii_mj2d.bmg", &sz);
	return d && msg_parse(d, sz);
}

void msg_free(void)
{
	if (g_arc_open)
		u8_close(&g_arc);
	g_arc_open = false;
	g_n = 0;
}
#endif
