# NSMBW-3DS

A homebrew port of New Super Mario Bros. Wii to the Nintendo 3DS. The program reads the
game's own data (courses, models, textures, layouts, sound) from a disc dump you supply;
this repository contains no game data and never will.

## Get the game on your 3DS

You need a 3DS with custom firmware and FBI, and your own copy of New Super Mario Bros.
Wii (USA) as a disc image (ISO, WBFS, RVZ or NKit).

1. Download the builder from the
   [latest release](https://github.com/MiniBandit/NSMBW-3DS/releases/latest) and unzip it.
2. Double-click `Build NSMBW CIA.bat` (Windows) or `Build NSMBW CIA.command` (macOS), and
   drag your disc image into the window. It asks for your 3DS's code unless that 3DS's SD
   card is in the computer; `HOW TO BUILD.txt` says how to see it.
3. Install `build/nsmbw3ds.cia` with FBI.

## The lower screen

In a course it shows the lives, coins and star coins, and a small map of the course with
Mario, the midway flag and the goal. In the middle is an item in reserve: touch it or press
**SELECT** and it comes down from the top of the screen. On the world map it shows your
items; touch them to use one. The Wii game has no reserve, that part is as on the DS.

## Quick updates (no rebuilding)

Once you have built 0.3.0 or newer and let its first start copy the game files to the SD
card (choose **A**), a new version is a small update of half a megabyte. In FBI choose
Remote Install, then Scan QR Code:

<img src="docs/update-qr.png" width="160" alt="QR code of the newest update">

The code always gets the newest one. You can also install `NSMBW-3DS-Update.cia` from the
[latest release](https://github.com/MiniBandit/NSMBW-3DS/releases/latest) yourself. It
holds only the program and keeps your saves. At its first start it takes the game's logo from
your own files, puts it on the HOME Menu and starts again. If a
version needs newer game files, the game says so when it starts: build again then. Chose
**B** at the first start? Install your own build again, start it holding Y and choose A.

The CIA you build holds files from your disc. Keep it to yourself. It is made for your own
3DS (up to three): on any other it stops after the first course.

This is unfinished: `docs/ROADMAP.md` lists what works and what is missing.

## Working on the code

devkitPro with its 3DS tools (devkitARM, libctru, citro2d, citro3d) and Python 3.10 or
newer with the packages in `requirements.txt`. `docs/BUILDING.md` has the details.

```
make                 # build/nsmbw3ds.3dsx
make cia             # build/nsmbw3ds.cia, with your disc's files in it
make update          # the quick update, without any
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
