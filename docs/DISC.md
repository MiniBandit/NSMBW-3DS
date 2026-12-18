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

## Player model archives (checked against the disc dump)

- `Object/Mario.arc`, `Luigi.arc`, `Kinopio.arc` each hold `model.brres` with a body model, a head model and, for Mario and Luigi, a separate cap model. Mario: `SMB/SMH` (small), `MB/MH` (big), `PMB/PMH`, `PLMB/PLMH` (the `PL` heads also carry a `player_plp` bone). Luigi: `SLB/SLH`, `LB/LH`, `PLB/PLH`, `PLLB/PLLH`. Toad: `SKB/SKH`, `KB/KH`, `PKB/PKH`, `PLKB/PLKH`. The head attaches to the body's `face_1` bone.
- The head model already contains the cap. The separate cap model (`*C_model`, one bone `mario_cap`/`luigi_cap`) is for the body's `CapPosition` bone and is not drawn on the head.
- Colour sets are texture suffixes: `player_body.N`, `player_head.N`, `player_eye.N`. Mario and Luigi use 0 (normal), 1 (fire), 2 (ice) and look grey for 3 to 6. Toad has seven sets (0 to 6).
- Animations: `P_rcha.arc` (shared, 262 entries), `L_rcha.arc` (Luigi's own `LB_*`), `K_rcha.arc` (Toad's own `KB_*`), `Y_rcha.arc` (`YB_*`, riding).

## Face eyes: material texture matrix

The eye texture (`player_eye.N`, 32x128) holds one eye. The `mat_player_eye` material stores a texture matrix 0 at material offset 0x1B0 (five floats: scale u, scale v, rotation, translate u, translate v). For Mario's eye this is scale (2, 1) with mirrored wrap, which draws the second eye. Ignoring it gives a one-eyed face. `source/brres.c` now reads these five floats into `BrMaterial.tsrt` and applies scale and translation to the UVs. This is not yet looked at in Azahar (screen capture failed), only checked by reading the data.
