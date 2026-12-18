// NSMBW-3DS - layout core: BRLYT / BRLAN / BRFNT parsing, animation and text
// layout. Plain C with no 3DS headers, so it can be unit-tested on a PC
// (tests/lyt_test.c). layout.c draws what this produces with citro2d.
//
// Formats (Wii / NW4R):
//   BRLYT  "RLYT"  panes (pan1 pic1 txt1 wnd1 bnd1), materials (mat1),
//                  texture names (txl1), font names (fnl1)
//   BRLAN  "RLAN"  animations of pane transform / visibility / vertex
//                  colour / material colour / texture SRT / texture pattern
//   BRFNT  "RFNT"  glyph sheets (TGLP), widths (CWDH), char map (CMAP)
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define LYT_MAX_PANES 320
#define LYT_MAX_MATS  160
#define LYT_MAX_TEXS  80
#define LYT_MAX_FONTS 8
#define LYT_TEXT_MAX  96        // UTF-16 code units kept per text pane
#define LYT_NAME      24

enum { LYT_PANE, LYT_PICTURE, LYT_TEXT, LYT_WINDOW, LYT_BOUNDING };

typedef struct { uint16_t tex; uint8_t wrap_s, wrap_t; } LytTexMap;
typedef struct { float tx, ty, rot, sx, sy; } LytSRT;

typedef struct {
	char name[24];
	int16_t black[4], white[4], reg3[4];   // tev colour registers (0..255, signed)
	uint8_t konst[4][4];
	int ntexmap;
	LytTexMap tm[3];
	int nsrt;
	LytSRT srt[3];
	int ngen;
	bool has_blend;
	uint8_t blend_op, blend_src, blend_dst;   // GX blend; src ONE/dst ONE = additive
} LytMat;

typedef struct {
	uint16_t mat;
	uint8_t flip;       // 0 none, 1 flip H, 2 flip V, 3 rot 90, 4 rot 180, 5 rot 270
} LytFrame;

typedef struct {
	char name[17];
	int kind;
	int parent;                // pane index or -1
	bool visible;              // dynamic
	bool influence_alpha;      // alpha is multiplied by the parent's
	int origin;                // 0..8 (x = o % 3: left/centre/right, y = o / 3)
	float alpha;               // 0..1 dynamic
	float tx, ty, tz, rx, ry, rz, sx, sy, w, h;   // dynamic
	float vcol[4][4];          // dynamic corner colours TL TR BL BR, RGBA 0..255
	                           // (text: TL/TR = top colour, BL/BR = bottom colour)
	int mat;                   // picture / window content / text material
	float tc[4][2];            // picture texture coordinates TL TR BL BR (set 0)
	// text
	uint16_t text[LYT_TEXT_MAX];
	int text_len;
	int font;                  // index into Lyt.font_name
	int text_pos;              // 0..8: where the text block sits in the box
	int text_align;            // 0 left 1 centre 2 right
	float fsx, fsy, cspace, lspace;
	// window
	float inflate[4];          // content inflation L R T B
	int nframes;
	LytFrame frame[8];         // LT RT LB RB L R T B (4: corners only, 1: left)
	int content_mat;
} LytPane;

#define LYT_MAX_GROUPS 32
#define LYT_GROUP_PANES 16
// A group of panes (BRLYT grp1): the game plays an animation on one group at a
// time, e.g. one button of a menu.
typedef struct { char name[17]; int n; int pane[LYT_GROUP_PANES]; } LytGroup;

typedef struct {
	float width, height;
	int npane;
	LytPane pane[LYT_MAX_PANES];
	int nmat;
	LytMat mat[LYT_MAX_MATS];
	int ntex;
	char tex_name[LYT_MAX_TEXS][64];
	int nfont;
	char font_name[LYT_MAX_FONTS][64];
	int ngroup;
	LytGroup group[LYT_MAX_GROUPS];
	// base copies (the file's own values) for lyt_reset
	LytPane base_pane[LYT_MAX_PANES];
	LytMat base_mat[LYT_MAX_MATS];
} Lyt;

// Parse a BRLYT file image. Returns false if it isn't one.
bool lyt_parse(Lyt *l, const uint8_t *data, unsigned size);
// Restore every animated value to the file's own.
void lyt_reset(Lyt *l);
int lyt_find_pane(const Lyt *l, const char *name);
int lyt_find_group(const Lyt *l, const char *name);
int lyt_find_mat(const Lyt *l, const char *name);
int lyt_find_tex(const Lyt *l, const char *name);
// Replace a text pane's string (ASCII / Latin-1 in, stored as UTF-16).
void lyt_set_text(Lyt *l, int pane, const char *s);
// World alpha (0..1) of a pane and whether it is shown (visible chain).
bool lyt_pane_shown(const Lyt *l, int pane, float *alpha);

// ------------------------------------------------------------ animation

typedef struct { float frame, value, slope; } LytKey;

typedef struct {
	uint8_t kind;          // 'P' pane SRT, 'V' visibility, 'C' vertex colour,
	                       // 'M' material colour, 'S' texture SRT, 'T' texture pattern
	uint8_t id;            // texture slot (S, T)
	uint8_t target;        // see lytcore.c
	uint8_t step;          // 1 = step keys, 0 = hermite
	uint16_t nkeys;
	uint16_t key0;         // index into LytAnim.keys
} LytCurve;

typedef struct {
	char name[24];
	bool is_mat;
	int target;            // pane / material index in the bound Lyt, -1 unresolved
	int ncurve, curve0;
} LytAnimEntry;

#define LYT_ANIM_MAX_FILES   16

typedef struct {
	int frames;            // duration
	bool loop;
	int nfiles;
	char file[LYT_ANIM_MAX_FILES][48];   // texture file names for patterns
	int file_tex[LYT_ANIM_MAX_FILES];    // matching Lyt texture index, -1 none
	int nentry;
	LytAnimEntry *entry;
	int ncurve;
	LytCurve *curve;
	int nkey;
	LytKey *key;
} LytAnim;

bool lytanim_parse(LytAnim *a, const uint8_t *data, unsigned size);
void lytanim_free(LytAnim *a);
// Resolve pane / material / texture names against a layout.
void lytanim_bind(LytAnim *a, const Lyt *l);
// Apply the animation at a frame to the layout's dynamic values.
void lytanim_apply(const LytAnim *a, Lyt *l, float frame);
// Only the entries that drive panes (or the materials of panes) of group `group`;
// group < 0 applies everything.
void lytanim_apply_group(const LytAnim *a, Lyt *l, float frame, int group);

// ------------------------------------------------------------ font

typedef struct {
	const uint8_t *d;      // whole file
	unsigned size;
	int width, height, ascent, leading;
	int cell_w, cell_h, baseline;
	int sheet_fmt, sheet_w, sheet_h, cols, rows, nsheets;
	unsigned sheet_size, sheet_off;
	unsigned cwdh[16]; int ncwdh;      // offsets of the CWDH blocks
	unsigned cmap[16]; int ncmap;
	int def_left, def_glyph, def_char; // default width entry
	int alter;                         // glyph for unmapped characters
} LytFont;

typedef struct {
	int sheet;
	int x, y, w, h;        // pixel rect in the glyph sheet
	int left, glyph_w, char_w;
} LytGlyph;

bool lytfont_parse(LytFont *f, const uint8_t *data, unsigned size);
bool lytfont_glyph(const LytFont *f, unsigned ch, LytGlyph *g);
// Start of a sheet's texel data (GX format f->sheet_fmt, sheet_w x sheet_h).
const uint8_t *lytfont_sheet(const LytFont *f, int sheet);

typedef struct {
	float x, y, w, h;      // destination rect relative to the pane centre (y down)
	int sheet;
	int sx, sy, sw, sh;    // source rect in the sheet
} LytQuad;

// Lay out a UTF-16 string into glyph quads for a text pane. Returns the
// number of quads written (at most max).
int lyt_text_quads(const LytFont *f, const LytPane *p, LytQuad *out, int max);
