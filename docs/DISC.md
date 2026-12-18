# SMNE01 disc dump — notes

Source: `NSMBW/New Super Mario Bros Wii [SMNE01].wbfs` (Wii, USA), 369,098,752 bytes.
Raw bytes are not the game filesystem: WBFS stores only used blocks via a sparse
WLBA table and the disc is encrypted, so everything goes through `wit`
(extraction catalogued in `assets/arc_catalog.txt`; U8 archive reading in
`tools/u8.py`).

## Tilesets

`course1.bin` block 0 names the tileset slots for course 01-01:
`Pa0_jyotyu`, `Pa1_nohara`, `Pa2_doukutu` (loop ends at the first empty slot;
the format allows up to four). Each `Stage/Texture/{name}.arc` holds
`{name}_tex.bin.LZ` (LZS11 → 524,288 bytes of GX RGB5A3 texels, untiled from
4x4 pixel blocks into a 1024x256 atlas of 32x32 cells) plus `BG_unt/{name}.bin`
and `{name}_hd.bin` object definitions.

Art check (2026-12-16, PNG renders in `tools/render_bg.py`):

- `Pa1_nohara` — ground terrain: grass/dirt ground tiles, pipe pieces, hill
  slope tiles, flowers, fences. Terrain rows in the layer render match the
  course layout.
- `Pa0_jyotyu` — castle/objects: coins, bricks, `?` blocks, wooden blocks,
  pipes, doors, chains.
- `Pa2_doukutu` — dump exists (`scratch/Pa2_doukutu_atlas.png`); course 01-01
  uses only slots 0 and 1.

## Dithered grey blobs are intentional art

The layer-1 render shows grey checkerboard-dither blobs (a U shape and a round
blob ringed by coins) and grey squares behind some coin tiles. These are NOT
extraction bugs and NOT wrong-atlas tiles: the dither pattern exists verbatim
in the source textures (`Pa0_jyotyu` atlas contains the dithered chain/ring
cells), i.e. the Wii art itself uses 50% checkerboard dither for those
semi-transparent decorations. The RGB5A3 decode is verified against Dolphin's
`TextureDecoder_Generic.cpp`, and every coherent element (terrain, pipes,
blocks, coins, hills) comes from the correct atlas. Treated as correct art;
blending is a render-side concern, not an asset-side one.
## Model material colour

Every MDL0 material stores its own RGBA colour at material offset 0x3F4 (the light channel's
material colour). It is white for nearly everything; the plain sky planes (`bgA_0001`, `bgB_0001`,
material `mt_Blueback1`) hold (64, 153, 255). `brres.c` reads it into `BrMaterial.color` and
`r3d.c` multiplies it into the draw tint.

## Sound archive waves

Instrument waves in the RWAR are either DSP-ADPCM (format 2) or uncompressed 16-bit big-endian
PCM (format 1). The jump sound (`SE_PLY_JUMP`, bank 8, program 7) uses format 1, whose loop points
are in samples rather than nibbles. A note whose wave does not loop (a one-shot sample, such as the
stomp `SE_EMY_FUMU_1`) is let play to its end instead of being cut at the note's length.
