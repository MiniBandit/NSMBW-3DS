// See vault.h.
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "vault.h"
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>

#define MAGIC "NSMBWLK1"
#define HEAD 16

static VaultState g_state;
static uint8_t g_key[32];
static char g_code[VAULT_CODE];

// ------------------------------------------------------------ SHA-256
static uint32_t ror(uint32_t x, int n) { return x >> n | x << (32 - n); }

static void sha_block(uint32_t h[8], const uint8_t *p)
{
	static const uint32_t K[64] = {
		0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
	};
	uint32_t w[64], s[8];
	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
	for (int i = 16; i < 64; i++)
		w[i] = w[i - 16] + w[i - 7] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) +
		       (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
	memcpy(s, h, sizeof s);
	for (int i = 0; i < 64; i++) {
		uint32_t a = s[7] + (ror(s[4], 6) ^ ror(s[4], 11) ^ ror(s[4], 25)) + ((s[4] & s[5]) ^ (~s[4] & s[6])) + K[i] + w[i];
		uint32_t b = (ror(s[0], 2) ^ ror(s[0], 13) ^ ror(s[0], 22)) + ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
		memmove(s + 1, s, 7 * sizeof *s);
		s[4] += a;
		s[0] = a + b;
	}
	for (int i = 0; i < 8; i++)
		h[i] += s[i];
}

void vault_sha256(const void *data, size_t n, uint8_t out[32])
{
	uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	const uint8_t *p = data;
	size_t left = n;
	for (; left >= 64; left -= 64, p += 64)
		sha_block(h, p);
	uint8_t end[128] = { 0 };
	if (left)
		memcpy(end, p, left);
	end[left] = 0x80;
	size_t size = left < 56 ? 64 : 128;
	for (int i = 0; i < 8; i++)
		end[size - 1 - (size_t)i] = (uint8_t)((uint64_t)n * 8 >> (8 * i));
	for (size_t i = 0; i < size; i += 64)
		sha_block(h, end + i);
	for (int i = 0; i < 32; i++)
		out[i] = (uint8_t)(h[i / 4] >> (24 - 8 * (i % 4)));
}

// ------------------------------------------------------------ ChaCha20
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

#define QR(a, b, c, d) \
	a += b; d = ror(d ^ a, 16); c += d; b = ror(b ^ c, 20); \
	a += b; d = ror(d ^ a, 24); c += d; b = ror(b ^ c, 25)

void vault_chacha(const uint8_t key[32], const uint8_t nonce[8], uint64_t at, uint8_t *buf, size_t n)
{
	uint32_t in[16] = { 0x61707865, 0x3320646e, 0x79622d32, 0x6b206574 };
	for (int i = 0; i < 8; i++)
		in[4 + i] = le32(key + 4 * i);
	in[14] = le32(nonce);
	in[15] = le32(nonce + 4);
	size_t skip = (size_t)(at % 64);
	for (uint64_t block = at / 64; n; block++) {
		in[12] = (uint32_t)block;
		in[13] = (uint32_t)(block >> 32);
		uint32_t x[16];
		memcpy(x, in, sizeof x);
		for (int r = 0; r < 10; r++) {
			QR(x[0], x[4], x[8], x[12]);
			QR(x[1], x[5], x[9], x[13]);
			QR(x[2], x[6], x[10], x[14]);
			QR(x[3], x[7], x[11], x[15]);
			QR(x[0], x[5], x[10], x[15]);
			QR(x[1], x[6], x[11], x[12]);
			QR(x[2], x[7], x[8], x[13]);
			QR(x[3], x[4], x[9], x[14]);
		}
		for (int i = 0; i < 16; i++)
			x[i] += in[i];
		size_t m = 64 - skip < n ? 64 - skip : n;
		if (m == 64) {                    // whole words: this runs for every byte that is loaded
			for (int i = 0; i < 16; i++) {
				uint32_t w;
				memcpy(&w, buf + 4 * i, 4);
				w ^= x[i];                // both the 3DS and the test machines are little-endian
				memcpy(buf + 4 * i, &w, 4);
			}
		} else {
			for (size_t i = 0; i < m; i++)
				buf[i] ^= (uint8_t)(x[(skip + i) / 4] >> (8 * ((skip + i) % 4)));
		}
		buf += m;
		n -= m;
		skip = 0;
	}
}

// ------------------------------------------------------------ the console's code
void vault_code_of(const char *id0, char out[VAULT_CODE])
{
	static const char abc[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";     // no I, L, O, U
	char text[64] = "NSMBW-3DS console ", code[17];
	size_t l = strlen(text);
	for (int i = 0; id0[i] && l < sizeof text - 1; i++)
		text[l++] = id0[i] >= 'A' && id0[i] <= 'Z' ? (char)(id0[i] + 32) : id0[i];
	uint8_t h[32];
	vault_sha256(text, l, h);
	for (int i = 0; i < 15; i++) {
		int bit = 5 * i, v = (h[bit / 8] << 8 | h[bit / 8 + 1]) >> (11 - bit % 8) & 31;
		code[i] = abc[v];
	}
	vault_sha256(code, 15, h);
	code[15] = abc[h[0] & 31];                    // so that a typing mistake is noticed
	for (int i = 0, j = 0; i < 16; i++) {
		if (i && i % 4 == 0)
			out[j++] = '-';
		out[j++] = code[i];
		out[j] = 0;
	}
}

VaultState vault_unlock(const char *const paths[], int n, const char *code)
{
	g_state = VAULT_NONE;
	memset(g_key, 0, sizeof g_key);
	snprintf(g_code, sizeof g_code, "%s", code);
	uint8_t d[HEAD + 12 + 3 * 48];
	size_t got = 0;
	for (int i = 0; i < n && !got; i++) {
		FILE *f = fopen(paths[i], "rb");
		if (!f)
			continue;
		got = fread(d, 1, sizeof d, f);
		fclose(f);
		got = got ? got : 1;
	}
	if (!got)
		return g_state;
	g_state = VAULT_LOCKED;                       // until shown otherwise
	uint8_t h[32];
	if (got < HEAD + 12 || memcmp(d, "NSMBWKEY", 8))
		return g_state;
	vault_sha256(d + HEAD, got - HEAD, h);
	uint32_t count = le32(d + HEAD);
	if (memcmp(h, d + 8, 8) || count > 3 || got != HEAD + 12 + count * 48)
		return g_state;
	for (uint32_t i = 0; i < count; i++) {
		const uint8_t *c = d + HEAD + 12 + 48 * i;
		uint8_t t[14 + 16 + VAULT_CODE], key[32 + 5];
		memcpy(t, "NSMBW-3DS lock", 14);
		memcpy(t + 14, c, 16);
		size_t l = strlen(g_code);
		memcpy(t + 30, g_code, l);
		vault_sha256(t, 30 + l, h);
		for (int k = 0; k < 32; k++)
			key[k] = c[16 + k] ^ h[k];
		memcpy(key + 32, "check", 5);
		vault_sha256(key, sizeof key, h);
		if (!memcmp(h, d + HEAD + 4, 8)) {
			memcpy(g_key, key, 32);
			g_state = VAULT_OPEN;
		}
	}
	return g_state;
}

VaultState vault_expect(const char *path)
{
	uint8_t head[8];
	FILE *f = g_state == VAULT_NONE ? fopen(path, "rb") : NULL;
	if (f && fread(head, 1, 8, f) == 8 && !memcmp(head, MAGIC, 8))
		g_state = VAULT_LOCKED;
	if (f)
		fclose(f);
	return g_state;
}

VaultState vault_state(void) { return g_state; }
const char *vault_code(void) { return g_code; }

// ------------------------------------------------------------ files
typedef struct { FILE *f; uint8_t nonce[8]; long at, size; } Scrambled;

#ifdef __3DS__
typedef size_t IoSize;
#else
typedef int IoSize;
#endif

static long file_read(Scrambled *s, char *buf, size_t n)
{
	size_t got = vault_read(s->f, buf, n);
	vault_chacha(g_key, s->nonce, (uint64_t)s->at, (uint8_t *)buf, got);
	s->at += (long)got;
	return got || !ferror(s->f) ? (long)got : -1;
}

static long file_seek(Scrambled *s, long to, int whence)
{
	to += whence == SEEK_CUR ? s->at : whence == SEEK_END ? s->size : 0;
	if (to < 0 || fseek(s->f, HEAD + to, SEEK_SET))
		return -1;
	return s->at = to;
}

static int file_close(void *c)
{
	Scrambled *s = c;
	int r = fclose(s->f);
	free(s);
	return r;
}

#ifdef __linux__
static ssize_t read_cb(void *c, char *buf, size_t n) { return file_read(c, buf, n); }
static int seek_cb(void *c, off64_t *to, int whence)
{
	long r = file_seek(c, (long)*to, whence);
	*to = r;
	return r < 0 ? -1 : 0;
}
#else
static int read_cb(void *c, char *buf, IoSize n) { return (int)file_read(c, buf, (size_t)n); }
static fpos_t seek_cb(void *c, fpos_t to, int whence) { return (fpos_t)file_seek(c, (long)to, whence); }
#endif

FILE *vault_fopen(const char *path)
{
#ifdef VAULT_TRACE                          // what is opened, for tools/firstcourse.txt
	FILE *log = fopen(VAULT_TRACE, "a");
	if (log) {
		fprintf(log, "%s\n", path);
		fclose(log);
	}
#endif
	FILE *f = fopen(path, "rb");
	uint8_t head[HEAD];
	if (!f)
		return NULL;
	if (fread(head, 1, HEAD, f) != HEAD || memcmp(head, MAGIC, 8)) {
		rewind(f);
		return f;                             // as it is
	}
	Scrambled *s = g_state == VAULT_OPEN ? malloc(sizeof *s) : NULL;
	if (!s || fseek(f, 0, SEEK_END)) {
		free(s);
		fclose(f);
		return NULL;
	}
	*s = (Scrambled){ .f = f, .size = ftell(f) - HEAD };
	memcpy(s->nonce, head + 8, 8);
	fseek(f, HEAD, SEEK_SET);
#ifdef __linux__
	FILE *out = fopencookie(s, "rb", (cookie_io_functions_t){ read_cb, NULL, seek_cb, file_close });
#else
	FILE *out = funopen(s, read_cb, NULL, seek_cb, file_close);
#endif
	if (!out)
		file_close(s);
	else
		setvbuf(out, NULL, _IOFBF, 16384);
	return out;
}

size_t vault_read(FILE *f, void *buf, size_t n)
{
	int fd = fileno(f);
	long at = ftell(f);
	if (fd < 0 || at < 0 || lseek(fd, at, SEEK_SET) != at)
		return fread(buf, 1, n, f);           // unscrambled on the way
	size_t got = 0;
	while (got < n) {
		ssize_t r = read(fd, (char *)buf + got, n - got);
		if (r <= 0)
			break;
		got += (size_t)r;
	}
	fseek(f, at + (long)got, SEEK_SET);
	return got;
}
