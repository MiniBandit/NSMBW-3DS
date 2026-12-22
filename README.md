# NSMBW-3DS

A homebrew port of New Super Mario Bros. Wii to the Nintendo 3DS. The program reads the
game's own data (courses, models, textures, layouts, sound) from a disc dump you supply;
this repository contains no game data and never will.

## What you need

- A legally obtained copy of the game, dumped to `NSMBW/` (gitignored) and extracted for
  the tools (`docs/DISC.md`). The 3DS build reads the files from `sdmc:/nsmbw/files`.
- devkitPro with devkitARM, libctru, citro2d and citro3d, plus Python 3 with numpy and
  Pillow for the asset tools. `docs/BUILDING.md` has the details.

```
make                 # build/nsmbw3ds.3dsx
bash tests/run.sh    # host tests, no 3DS toolchain or game data needed
```

## Layout

- `source/` the 3DS program. `lytcore`, `brres`, `worldmap` and `save` are portable C
  and run on the host in the tests.
- `tools/` the Python tools that turn the disc dump into level packages, sprites, music
  and sound effects (`make` runs them).
- `tests/` host tests. The BRRES reader is checked against `tools/brres.py`, which was
  checked against real game files; the layout and sequencer tests use synthetic files.
- `docs/` build notes, the disc layout, and `STATUS.md` (what works, what is unverified).

## Contributing

See `CONTRIBUTING.md`. In short: never commit anything from the disc, run
`bash tests/run.sh`, and say in the pull request what you tested on real hardware or an
emulator and what you could only compile.

## Licence

No copying: you may read the code and build it for yourself, but not republish it, share builds of it or use it in another project (see `LICENSE`). It covers the code only. The game's data (models, textures, sounds, levels) belongs to Nintendo, is not included and must come from your own copy of the game.
