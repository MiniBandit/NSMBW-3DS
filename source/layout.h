#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <citro2d.h>
#include "lytcore.h"

// Runtime player for the game's own menu layouts (BRLYT + BRLAN + BRFNT inside
// U8 .arc files), read from the user's disc dump on the SD card and drawn
// with citro2d. See lytcore.h for the parsing; this file owns the textures
// and does the drawing: pictures, windows (frame + content), text with the
// game's fonts, material black/white colour effects, texture scrolling and
// texture-pattern animation, additive blending.

typedef struct Layout Layout;

// blyt: name inside arc/blyt/ (e.g. "pauseMenu_00.brlyt"), or NULL for the first one.
Layout *layout_load(const char *arc_path, const char *blyt);
void layout_free(Layout *l);

// The parsed layout (panes, materials). Edit base_pane / base_mat to change
// what lyt_reset restores.
Lyt *layout_data(Layout *l);

// --- panes
int layout_pane(Layout *l, const char *name);                 // index or -1
bool layout_set_visible(Layout *l, const char *pane, bool visible);   // persistent
bool layout_set_text(Layout *l, const char *pane, const char *text);  // persistent
bool layout_set_alpha(Layout *l, const char *pane, float alpha);     // persistent, 0..1
// Move a pane (persistent): offsets from the file's own position.
bool layout_nudge(Layout *l, const char *pane, float dx, float dy);

// Put it there (persistent), relative to what it hangs from.
bool layout_place(Layout *l, const char *pane, float x, float y);

// One of the layout's textures by file name, for drawing it by hand. `sub` holds the
// image's place in the texture and must outlive `out`.
bool layout_image(Layout *l, const char *tex, C2D_Image *out, Tex3DS_SubTexture *sub);

// Give the materials whose names start with `mat` another picture, from a texture archive
// (the game does this for its menu backdrop). The archive is only read, not kept.
bool layout_swap_texture(Layout *l, const char *mat, const char *arc_path, const char *tpl);

// --- animations (arc/anim/*.brlan)
// First animation whose file name contains `part`, or -1.
int layout_anim(Layout *l, const char *part);
int layout_anim_frames(Layout *l, int anim);
const char *layout_anim_name(Layout *l, int anim);
// Restore the file's values, then apply the listed animations at their frames.
void layout_pose(Layout *l, int n, const int *anims, const float *frames);
void layout_pose1(Layout *l, int anim, float frame);
// Group support: a group is a set of panes (one button, one window...).
int layout_group(Layout *l, const char *name);   // index or -1
// Like layout_pose, each animation limited to groups[i] (-1: the whole layout).
void layout_pose_groups(Layout *l, int n, const int *anims, const float *frames, const int *groups);

// Draw centred at (cx, cy) on the current target, fitted into w x h.
void layout_draw(Layout *l, float cx, float cy, float w, float h);
// As layout_draw but stretched to fill w x h (no aspect correction).
void layout_draw_fill(Layout *l, float cx, float cy, float w, float h);

// Text in screen pixels using the font of text pane `pane` of this layout (align 0 left,
// 1 centre, 2 right of x; y is the vertical centre; size is the glyph height; rgba a C2D colour).
void layout_text(Layout *l, const char *pane, const char *s, float x, float y, float size,
                 unsigned rgba, int align);

// Find <name>.arc anywhere under sdmc:/nsmbw/files (depth 4). Returns false if absent.
bool layout_find_arc(const char *name, char *out, size_t n);

// LZ10/LZ11 decompression (returns `in` untouched if it is not compressed;
// otherwise frees `in` and returns the new buffer). Shared with the 3D loader.
unsigned char *layout_unlz(unsigned char *in, unsigned *size);

const char *layout_error(void);

// One-line summary for debugging.
void layout_info(const Layout *l, char *out, int n);

// Release shared fonts (call at exit).
void layout_shutdown(void);
