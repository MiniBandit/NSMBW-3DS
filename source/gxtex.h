#pragma once
#include <stdbool.h>
#include <stdint.h>

// GX texture formats used by the game's files
enum { GX_I4 = 0, GX_I8 = 1, GX_IA4 = 2, GX_IA8 = 3, GX_RGB565 = 4,
       GX_RGB5A3 = 5, GX_RGBA8 = 6, GX_C4 = 8, GX_C8 = 9, GX_CMPR = 14 };

// Size in bytes of a GX image (blocks padded to whole tiles).
unsigned gx_size(int fmt, int w, int h);

// Decode a GX image into linear RGBA8 (one uint32 per pixel, 0xRRGGBBAA).
bool gx_decode(int fmt, const uint8_t *src, int w, int h, uint32_t *dst);

// The same for the palette formats GX_C4 and GX_C8. pal: n big-endian entries
// in palfmt (0 IA8, 1 RGB565, 2 RGB5A3).
bool gx_decode_pal(int fmt, const uint8_t *src, int w, int h, int palfmt, const uint8_t *pal, int n,
                   uint32_t *dst);

// One image out of a TPL file (as used by layouts). Returns false if
// index is out of range or the format isn't supported.
bool tpl_image(const uint8_t *tpl, unsigned size, int index,
               int *fmt, int *w, int *h, const uint8_t **data);

// Swizzle linear RGBA8 into the 3DS GPU's tiled layout for a GPU_RGBA8
// texture of size tw x th (powers of two >= 8, image placed top-left).
void c3d_swizzle_rgba8(const uint32_t *src, int w, int h, uint32_t *dst, int tw, int th);
