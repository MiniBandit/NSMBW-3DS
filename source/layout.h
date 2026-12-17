#pragma once
#include <stdbool.h>

// Runtime player for the game's own menu layouts (BRLYT inside a U8 .arc),
// read from the user's disc dump on the SD card and drawn with citro2d.
// Picture panes are drawn with their material's first texture; text boxes
// and window frames are skipped for now (fonts come next).

typedef struct Layout Layout;

// blyt: name inside arc/blyt/ (e.g. "pauseMenu_00.brlyt"), or NULL for the first one.
Layout *layout_load(const char *arc_path, const char *blyt);
void layout_free(Layout *l);

// Draw centred at (cx, cy) on the current target, fitted into w x h.
void layout_draw(Layout *l, float cx, float cy, float w, float h);

// Show or hide a pane (and its children) by name. Returns false if not found.
bool layout_set_visible(Layout *l, const char *pane, bool visible);

const char *layout_error(void);

// One-line summary for debugging: size, panes, pictures, textures loaded.
void layout_info(const Layout *l, char *out, int n);
