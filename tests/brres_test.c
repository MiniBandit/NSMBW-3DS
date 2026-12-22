// Dumps the posed synthetic BRRES in the same text format as
// tests/brres_ref.py (the tools/brres.py reference); run.sh diffs them.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/brres.h"
#include "../source/gxtex.h"

static uint8_t *slurp(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	long sz = ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc((size_t)sz);
	if (fread(b, 1, (size_t)sz, f) != (size_t)sz) { free(b); fclose(f); return NULL; }
	fclose(f);
	*n = (size_t)sz;
	return b;
}

static void dump(const BrModel *m, const BrAnim *a, const char *label, float f)
{
	BrVert *v = malloc((size_t)m->nverts * sizeof *v);
	brmodel_pose(m, a, f, v);
	printf("frame %s tris %d\n", label, m->nverts / 3);
	for (int p = 0; p < m->nparts; p++) {
		const BrPart *pt = &m->parts[p];
		for (int i = pt->first; i < pt->first + pt->count; i += 3) {
			printf("mat %s %d\n", m->mats[pt->mat].name, pt->xlu ? 1 : 0);
			for (int k = 0; k < 3; k++) {
				const BrVert *q = &v[i + k];
				float l = sqrtf((float)(q->n[0] * q->n[0] + q->n[1] * q->n[1] + q->n[2] * q->n[2]));
				if (l < 1) l = 1;
				printf("%.4f %.4f %.4f %.4f %.4f\n", q->x, q->y, q->z, q->u, q->v);
				printf("n %.3f %.3f %.3f\n", q->n[0] / l, q->n[1] / l, q->n[2] / l);
			}
		}
	}
	free(v);
}

int main(int argc, char **argv)
{
	if (argc < 2) return 2;
	size_t n;
	uint8_t *d = slurp(argv[1], &n);
	if (!d) return 2;
	if (argc > 2 && !strcmp(argv[2], "truncate")) {
		// robustness: every prefix of the file must load or fail cleanly
		for (size_t cut = 0; cut < n; cut += 7) {
			uint8_t *c = malloc(cut ? cut : 1);
			memcpy(c, d, cut);
			Brres *b = brres_open(c, cut);
			if (b) {
				BrModel *m = brmodel_load(b, "M");
				if (m) {
					BrAnim *a = branim_load(b, "A");
					BrVert *v = malloc((size_t)(m->nverts ? m->nverts : 1) * sizeof *v);
					brmodel_pose(m, a, 5.0f, v);
					free(v);
					branim_free(a);
					brmodel_free(m);
				}
				brres_free(b);
			}
		}
		free(d);
		puts("truncation ok");
		return 0;
	}
	Brres *b = brres_open(d, n);
	if (!b) { fprintf(stderr, "open failed\n"); return 1; }
	BrModel *m = brmodel_load(b, "M");
	BrAnim *a = branim_load(b, "A");
	if (!m || !a) { fprintf(stderr, "load failed\n"); return 1; }
	const float frames[] = { 0.0f, 0.5f, 3.0f, 7.25f, 12.0f, 19.0f, 20.0f };
	dump(m, NULL, "bind", 0);
	for (size_t i = 0; i < sizeof frames / sizeof *frames; i++) {
		char lab[16];
		snprintf(lab, sizeof lab, "%g", frames[i]);
		dump(m, a, lab, frames[i]);
	}
	int fmt, w, h;
	const uint8_t *px;
	if (!brres_texture(b, "tex0", &fmt, &w, &h, &px) || fmt != 1 || w != 8 || h != 8 || px[1] != 4) {
		fprintf(stderr, "texture lookup failed\n");
		return 1;
	}
	if (strcmp(m->mats[0].tex, "tex0") || m->mats[0].wrap_s != 1 || m->mats[1].wrap_t != 2 ||
	    !m->mats[0].has_alpha_cmp || m->mats[0].aref0 != 0x80 || m->mats[1].aref0 != 0x10) {
		fprintf(stderr, "material mismatch\n");
		return 1;
	}
	if (brres_count(b, "3DModels(NW4R)") != 1 || branim_frames(a) != 20 || !branim_loops(a)) {
		fprintf(stderr, "count mismatch\n");
		return 1;
	}
	branim_free(a);
	brmodel_free(m);
	brres_free(b);
	return 0;
}
