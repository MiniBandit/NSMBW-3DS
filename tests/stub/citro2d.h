// The few names of citro2d that host tests need; drawing does nothing.
#pragma once
#include <3ds.h>
#include <stdbool.h>
#include <stddef.h>
typedef struct { int unused; } Tex3DS_SubTexture;
typedef struct { void *tex; const Tex3DS_SubTexture *subtex; } C2D_Image;
typedef void *C2D_SpriteSheet;
#define C2D_Color32(r, g, b, a) ((u32)((r) | (g) << 8 | (b) << 16 | (u32)(a) << 24))
static inline bool C2D_DrawImageAtRotated(C2D_Image i, float x, float y, float d, float a, const void *t, float sx, float sy)
{ (void)i; (void)x; (void)y; (void)d; (void)a; (void)t; (void)sx; (void)sy; return true; }
static inline bool C2D_DrawRectSolid(float x, float y, float z, float w, float h, u32 c)
{ (void)x; (void)y; (void)z; (void)w; (void)h; (void)c; return true; }
