// homeart_test in.cia out.cia: draws a made-up logo into a CIA (tests/homeart_test.py made
// it and checks the result), then into damaged copies, which must not crash.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/homeart.h"

int main(int argc, char **argv)
{
	FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
	if (!f)
		return 1;
	fseek(f, 0, SEEK_END);
	size_t n = (size_t)ftell(f);
	rewind(f);
	uint8_t *file = malloc(n);
	if (fread(file, 1, n, f) != n)
		return 1;
	fclose(f);
	enum { W = 126, H = 52 };
	static uint32_t logo[W * H];
	for (int y = 2; y < H; y++)              // red, with an empty edge on top
		for (int x = 0; x < W; x++)
			logo[y * W + x] = 0xFF0000FF;
	for (size_t cut = 0; cut < n; cut += 997) {
		uint8_t *c = malloc(cut ? cut : 1);
		memcpy(c, file, cut);
		homeart_put(c, cut, logo, W, H);
		free(c);
	}
	srand(1);
	for (int i = 0; i < 300; i++) {
		uint8_t *c = malloc(n);
		memcpy(c, file, n);
		for (int k = 0; k < 4; k++)      // the headers are where it can go wrong
			c[(size_t)rand() % (i & 1 ? 0x20 : 0x3A00)] = (uint8_t)rand();
		homeart_put(c, n, logo, W, H);
		free(c);
	}
	if (!homeart_put(file, n, logo, W, H))
		return 1;
	f = fopen(argv[2], "wb");
	fwrite(file, 1, n, f);
	fclose(f);
	free(file);
	return 0;
}
