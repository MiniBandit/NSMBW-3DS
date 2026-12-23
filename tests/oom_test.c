// A 3DS that is out of memory must lose a model, not crash: every allocation of the
// BRRES reader is made to fail in turn. ASan watches for bad writes and for leaks.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int left = -1;                     // allocations until one fails; -1: none does
static int gone(void) { return left >= 0 && left-- == 0; }
static void *t_malloc(size_t n) { return gone() ? NULL : malloc(n); }
static void *t_calloc(size_t n, size_t s) { return gone() ? NULL : calloc(n, s); }
static void *t_realloc(void *p, size_t n) { return gone() ? NULL : realloc(p, n); }
#define malloc t_malloc
#define calloc t_calloc
#define realloc t_realloc
#include "../source/brres.c"
#undef malloc
#undef calloc
#undef realloc

static void name(const Brres *b, const char *kind, char *out, size_t n)
{
	out[0] = 0;
	if (b && brres_count(b, kind) > 0)
		brres_nth(b, kind, 0, out, n);
}

int main(int argc, char **argv)
{
	(void)argc;
	FILE *f = fopen(argv[1], "rb");
	fseek(f, 0, SEEK_END);
	size_t size = (size_t)ftell(f);
	rewind(f);
	uint8_t *file = malloc(size);
	if (fread(file, 1, size, f) != size)
		return 1;
	fclose(f);
	int lost = 0, n = 0;
	for (bool done = false; !done; n++) {
		uint8_t *copy = malloc(size);
		memcpy(copy, file, size);
		left = n;
		Brres *b = brres_open(copy, size);
		char model[64], anim[64], pics[64];
		name(b, "3DModels(NW4R)", model, sizeof model);
		name(b, "AnmChr(NW4R)", anim, sizeof anim);
		name(b, "AnmTexPat(NW4R)", pics, sizeof pics);
		BrModel *m = b ? brmodel_load(b, model) : NULL;
		BrAnim *a = b ? branim_load(b, anim) : NULL;
		BrTexAnim *t = b ? brtexanim_load(b, pics) : NULL;
		if (m) {
			int keep = left;                  // the caller's own memory is there
			BrVert *out = calloc((size_t)m->nverts + 1, sizeof *out);
			left = keep;
			BrLive l = { 0 };
			float root[12];
			brmodel_pose(m, a, 1.5f, out);
			brmodel_pose_live(m, a, 2.5f, &l, 0.5f, "none", root, out);
			brlive_free(&l);
			free(out);
		} else {
			lost++;
		}
		done = left >= 0 && m;            // got through without a failure
		brtexanim_free(t);
		branim_free(a);
		brmodel_free(m);
		brres_free(b);
	}
	free(file);
	if (lost < 10)
		return 1;
	printf("oom ok: %d allocations failed in turn, %d times without the model\n", n - 1, lost);
	return 0;
}
