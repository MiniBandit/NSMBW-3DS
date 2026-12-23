// The console lock against tools/vault.py: vault_test <folder made by vault_test.py>
#undef NDEBUG
#include "../source/vault.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static char *in(const char *dir, const char *name) { static char b[16][300]; static int i; i = (i + 1) % 16; snprintf(b[i], 300, "%s/%s", dir, name); return b[i]; }

int main(int argc, char **argv)
{
	assert(argc == 2);
	uint8_t h[32], want[4] = { 0xba, 0x78, 0x16, 0xbf };
	vault_sha256("abc", 3, h);
	assert(!memcmp(h, want, 4));
	char ours[VAULT_CODE], other[VAULT_CODE], code[VAULT_CODE] = "";
	vault_code_of("0123456789abcdef0123456789ABCDEF", ours);
	vault_code_of("0123456789abcdef0123456789abcdee", other);
	FILE *f = fopen(in(argv[1], "code.txt"), "r");
	assert(f && fread(code, 1, VAULT_CODE - 1, f) == VAULT_CODE - 1 && !strcmp(code, ours) && strcmp(ours, other));
	fclose(f);

	char *lock = in(argv[1], "lock.bin");
	const char *paths[2] = { "/nowhere/lock.bin", lock };
	assert(vault_unlock(paths, 1, ours) == VAULT_NONE);
	assert(!vault_fopen(in(argv[1], "secret.bin")));                // scrambled, and nothing to open it with
	assert(vault_expect(in(argv[1], "plain.bin")) == VAULT_NONE);
	assert(vault_expect(in(argv[1], "secret.bin")) == VAULT_LOCKED);  // its lock was taken out
	assert(vault_unlock(paths, 2, other) == VAULT_LOCKED);
	assert(!vault_fopen(in(argv[1], "secret.bin")));
	assert((f = vault_fopen(in(argv[1], "plain.bin"))));            // the first course
	fclose(f);
	const char *bad[1] = { in(argv[1], "tampered.bin") };
	assert(vault_unlock(bad, 1, ours) == VAULT_LOCKED);
	const char *cut[1] = { in(argv[1], "cut.bin") };
	assert(vault_unlock(cut, 1, ours) == VAULT_LOCKED);

	assert(vault_unlock(paths, 2, ours) == VAULT_OPEN);
	FILE *a = vault_fopen(in(argv[1], "secret.bin")), *b = fopen(in(argv[1], "plain.bin"), "rb");
	assert(a && b);
	fseek(a, 0, SEEK_END);
	fseek(b, 0, SEEK_END);
	long n = ftell(b);
	assert(n > 100000 && ftell(a) == n);
	unsigned r = 1;
	for (int i = 0; i < 400; i++) {              // any place, any length, as fread and fseek do
		static char x[70000], y[70000];
		r = r * 1103515245u + 12345u;
		long at = (long)(r >> 8) % n;
		size_t len = (r >> 4) % (i % 9 ? 300 : sizeof x);
		if (i % 3) {
			fseek(a, at, SEEK_SET);
			fseek(b, at, SEEK_SET);
		}
		size_t p = fread(x, 1, len, a), q = fread(y, 1, len, b);
		assert(p == q && !memcmp(x, y, p) && ftell(a) == ftell(b));
	}
	fclose(a);
	fclose(b);
	puts("vault ok");
	return 0;
}
