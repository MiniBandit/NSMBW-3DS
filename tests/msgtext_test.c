// BMG reader on a synthetic file: lookup, inline codes dropped, bounds.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../source/msgtext.h"

static unsigned char f[256];
static int n;
static void p32(unsigned v) { f[n++] = v >> 24; f[n++] = v >> 16; f[n++] = v >> 8; f[n++] = v; }
static void p16(unsigned v) { f[n++] = v >> 8; f[n++] = v; }

int main(void)
{
	memcpy(f, "MESGbmg1", 8); n = 8;
	p32(0); p32(2); n = 0x20;                // size / section count are not checked
	// INF1: 2 entries of 8 bytes
	memcpy(f + n, "INF1", 4); n += 4; p32(8 + 8 + 16); p16(2); p16(8); p32(0);
	p32(0); p32(0);                          // entry 0: offset 0
	p32(12); p32(0);                         // entry 1: offset 12 (after "Hi!" + NUL... below)
	// DAT1: "\0" lead, then "Continue" and "A" + code(6 bytes) + "B"
	int dat = n;
	memcpy(f + n, "DAT1", 4); n += 4; p32(8 + 24);
	// offset 0: "Hi" (3 x UTF-16 = 6 bytes incl NUL)
	p16('H'); p16('i'); p16(0);
	// offset 6: padding
	p16(0); p16(0); p16(0);
	// offset 12: "A", inline code 1A 06 01 00 0d, "B"
	p16('A'); p16(0x1A); f[n++] = 6; f[n++] = 1; f[n++] = 0; f[n++] = 0x0d; p16('B'); p16(0);
	(void)dat;
	assert(msg_parse(f, (unsigned)n));
	assert(msg_count() == 2);
	assert(!strcmp(msg_get(0), "Hi"));
	assert(!strcmp(msg_get(1), "AB"));
	assert(!strcmp(msg_get(2), "") && !strcmp(msg_get(-1), ""));
	assert(!msg_parse((const unsigned char *)"not a bmg file at all, definitely.....", 40));
	puts("msgtext ok");
	return 0;
}
