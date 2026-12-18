// Host unit test for source/lytcore.c, using files from make_lyt_samples.py.
// Build and run: tests/run.sh
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../source/lytcore.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define NEAR(a, b) CHECK(fabsf((float)(a) - (float)(b)) < 0.01f)

static uint8_t *slurp(const char *dir, const char *name, unsigned *n)
{
	char path[256];
	snprintf(path, sizeof path, "%s/%s", dir, name);
	FILE *f = fopen(path, "rb");
	if (!f) { printf("cannot open %s\n", path); exit(2); }
	fseek(f, 0, SEEK_END);
	*n = (unsigned)ftell(f);
	fseek(f, 0, SEEK_SET);
	uint8_t *b = malloc(*n);
	if (fread(b, 1, *n, f) != *n) exit(2);
	fclose(f);
	return b;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : ".";
	unsigned n;
	uint8_t *lyd = slurp(dir, "t.brlyt", &n);
	Lyt *l = calloc(1, sizeof *l);
	CHECK(lyt_parse(l, lyd, n));
	NEAR(l->width, 608);
	NEAR(l->height, 456);
	CHECK(l->ntex == 2 && !strcmp(l->tex_name[1], "b.tpl"));
	CHECK(l->nfont == 1 && !strcmp(l->font_name[0], "test.brfnt"));
	CHECK(l->nmat == 2);
	CHECK(!strcmp(l->mat[0].name, "mat_pic"));
	CHECK(l->mat[0].ntexmap == 1 && l->mat[0].tm[0].tex == 0 && l->mat[0].tm[0].wrap_s == 1);
	CHECK(l->mat[0].nsrt == 1);
	NEAR(l->mat[0].srt[0].tx, 0.25f);
	CHECK(l->mat[1].white[1] == 255 && l->mat[1].white[2] == 255 - 255);
	CHECK(l->mat[1].has_blend && l->mat[1].blend_dst == 1);
	CHECK(l->npane == 4);
	int root = lyt_find_pane(l, "RootPane"), pic = lyt_find_pane(l, "P_pic");
	int txt = lyt_find_pane(l, "T_coin"), wnd = lyt_find_pane(l, "W_box");
	CHECK(root == 0 && pic == 1 && txt == 2 && wnd == 3);
	CHECK(l->pane[pic].parent == root && l->pane[txt].parent == root);
	CHECK(l->pane[root].parent == -1);
	CHECK(l->pane[pic].kind == LYT_PICTURE && l->pane[txt].kind == LYT_TEXT);
	NEAR(l->pane[pic].tx, 10);
	NEAR(l->pane[pic].ty, -20);
	NEAR(l->pane[pic].w, 64);
	CHECK(l->pane[pic].mat == 0);
	NEAR(l->pane[pic].vcol[0][0], 255);
	NEAR(l->pane[pic].vcol[3][3], 128);
	NEAR(l->pane[pic].alpha, 200 / 255.0f);
	CHECK(l->pane[txt].text_len == 6);
	CHECK(l->pane[txt].text[0] == 'x' && l->pane[txt].text[3] == '\n');
	CHECK(l->pane[txt].mat == 1 && l->pane[txt].text_pos == 4 && l->pane[txt].text_align == 0);
	NEAR(l->pane[txt].fsx, 10);
	NEAR(l->pane[txt].lspace, 2);
	NEAR(l->pane[txt].vcol[0][1], 255);
	NEAR(l->pane[txt].vcol[2][1], 0);
	CHECK(l->pane[wnd].kind == LYT_WINDOW && l->pane[wnd].nframes == 8);
	CHECK(l->pane[wnd].content_mat == 1);
	NEAR(l->pane[wnd].inflate[2], 6);
	CHECK(l->pane[wnd].frame[5].flip == 5 && l->pane[wnd].frame[7].flip == 1);
	float a;
	CHECK(lyt_pane_shown(l, pic, &a));
	NEAR(a, 200 / 255.0f);       // child doesn't influence-alpha unless flagged (flag set: 3)
	l->pane[root].alpha = 0.5f;
	CHECK(lyt_pane_shown(l, pic, &a));
	NEAR(a, 200 / 255.0f * 0.5f);
	l->pane[root].visible = false;
	CHECK(!lyt_pane_shown(l, pic, &a));
	lyt_reset(l);
	CHECK(l->pane[root].visible);

	// ---- animation
	unsigned an;
	uint8_t *lan = slurp(dir, "t.brlan", &an);
	LytAnim *anim = calloc(1, sizeof *anim);
	CHECK(lytanim_parse(anim, lan, an));
	CHECK(anim->frames == 10 && anim->loop && anim->nentry == 2);
	CHECK(anim->nfiles == 2 && !strcmp(anim->file[1], "b.tpl"));
	lytanim_bind(anim, l);
	CHECK(anim->entry[0].target == pic && anim->entry[1].target == 0);
	CHECK(anim->file_tex[0] == 0 && anim->file_tex[1] == 1);
	lytanim_apply(anim, l, 0);
	NEAR(l->pane[pic].tx, 10);
	CHECK(l->pane[pic].visible);
	NEAR(l->pane[pic].alpha, 1.0f);
	CHECK(l->mat[0].tm[0].tex == 0);
	lytanim_apply(anim, l, 5);   // hermite with zero slopes: midpoint at t = 0.5
	NEAR(l->pane[pic].tx, 60);
	NEAR(l->pane[pic].rz, 45);
	NEAR(l->pane[pic].alpha, 0.5f);
	CHECK(!l->pane[pic].visible);
	CHECK(l->mat[0].white[0] == 255 || l->mat[0].white[0] == 178 || l->mat[0].white[0] == 177);
	NEAR(l->mat[0].srt[0].tx, 0.5f);
	CHECK(l->mat[0].tm[0].tex == 1);
	lytanim_apply(anim, l, 10);
	NEAR(l->pane[pic].tx, 110);
	NEAR(l->pane[pic].alpha, 0.0f);
	lyt_reset(l);
	NEAR(l->pane[pic].tx, 10);
	CHECK(l->mat[0].tm[0].tex == 0);

	// ---- font + text
	unsigned fn;
	uint8_t *fnt = slurp(dir, "t.brfnt", &fn);
	LytFont f;
	CHECK(lytfont_parse(&f, fnt, fn));
	CHECK(f.cell_w == 8 && f.cols == 3 && f.nsheets == 1 && f.sheet_w == 32);
	CHECK(f.width == 8 && f.height == 8 && f.leading == 9);
	CHECK(f.ncwdh == 1 && f.ncmap == 2);
	LytGlyph g;
	CHECK(lytfont_glyph(&f, 'B', &g));
	CHECK(g.sheet == 0 && g.x == 9 && g.y == 0 && g.glyph_w == 7 && g.char_w == 8 && g.left == 1);
	CHECK(lytfont_glyph(&f, '1', &g));
	CHECK(g.x == 18 && g.glyph_w == 4 && g.char_w == 5 && g.left == 0);
	CHECK(lytfont_glyph(&f, 'Z', &g));   // unmapped: the alternate glyph (index 2)
	CHECK(g.x == 18);
	CHECK(lytfont_sheet(&f, 0) != NULL && lytfont_sheet(&f, 1) == NULL);

	LytPane *tp = &l->pane[txt];
	tp->w = 100; tp->h = 40; tp->fsx = 8; tp->fsy = 8; tp->cspace = 0; tp->lspace = 0;
	lyt_set_text(l, txt, "AB");
	LytQuad q[16];
	int nq = lyt_text_quads(&f, tp, q, 16);
	CHECK(nq == 2);
	// centred block: widths 7 ("A") + 8 ("B") = 15, height 8, in a 100 x 40 box
	NEAR(q[0].y, 16);
	NEAR(q[0].x, (100 - 15) / 2.0f);                  // 'A' left = 0
	NEAR(q[1].x, (100 - 15) / 2.0f + 7 + 1);          // 'B' left = 1 after an advance of 7
	NEAR(q[0].w, 6);
	CHECK(q[1].sx == 9 && q[1].sh == 8);
	lyt_set_text(l, txt, "A\nB");
	nq = lyt_text_quads(&f, tp, q, 16);
	CHECK(nq == 2);
	NEAR(q[1].y - q[0].y, 9);                          // leading 9
	tp->text_align = 2;                                // right aligned lines
	lyt_set_text(l, txt, "AB\nA");
	nq = lyt_text_quads(&f, tp, q, 16);
	CHECK(nq == 3);
	NEAR(q[2].x, (100 - 15) / 2.0f + 8);               // "A" right-aligned under "AB"
	lytanim_free(anim);
	free(anim); free(l); free(lyd); free(lan); free(fnt);
	printf(fails ? "%d FAILED\n" : "all lytcore tests passed\n", fails);
	return fails != 0;
}
