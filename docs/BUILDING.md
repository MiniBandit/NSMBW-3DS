# Building NSMBW-3DS

## The easy way
Double-click `Build NSMBW CIA.bat` (Windows) or `Build NSMBW CIA.command` (macOS; on Linux
run it with bash). It checks the tools, unpacks your disc image and runs `make cia`.
`HOW TO BUILD.txt` explains it for people who only want to play. The same thing from a
terminal: `python3 tools/build_cia.py "<disc image>"`.

What it guards against, so that a build either works or says why:
- the wrong disc, a damaged dump or one with mods: every file is compared with
  `tools/disc_usa.json` (digests only; `tools/check_disc.py`)
- a newer builder unzipped over an old folder, a build that was stopped, times in the
  future: each step is kept only if its scripts, its disc and its results still match
  (`tools/fresh.py`, `build/made.json`)
- files held by a virus scanner, or too little memory: fewer jobs, and a failed step is
  tried once more, one at a time
- synced folders, paths Windows tools can't read, little disk space, an old devkitPro,
  missing Python packages: said at the start
- on Windows, a devkitPro whose installer was cut short and has no `make`: installed first,
  once you agree
- a click in the Windows console freezing the build, macOS's `._` files on USB sticks,
  a Python that can't check certificates

`tests/builder_test.py` covers these; the "Builder check" workflow runs it on Windows,
macOS and Linux.

The rest of this page is for working on the code.

## What you need
- **devkitPro** with its 3DS tools (`3ds-dev`), in `/opt/devkitpro` or where `DEVKITPRO` says.
- **Python 3.10 or newer** with the packages in `requirements.txt`.
- **Azahar** emulator for testing.

## Build the test homebrew (.3dsx)
```
make
```
Produces `build/nsmbw3ds.elf` and `build/nsmbw3ds.3dsx`.

`make clean` removes `build/`.

## Put the game files on the SD card
The courses are packed into the `.3dsx`, but the 3D models, parallax backgrounds, menus
and world maps are read from `sdmc:/nsmbw/files` while the game runs. Without them
everything falls back to flat pictures.
```
make sd                      # Azahar's SD card
make sd SD=/Volumes/3DS      # a real card
```

## Run it
- **In Azahar:** File → Open, pick `build/nsmbw3ds.3dsx` (or drag the file onto the
  emulator window). Press START in the emulator to exit the homebrew.
- **On a New 3DS XL** (later, once FBI is installed on the console): install the CIA
  built from the same ELF. See "Build a CIA" below.

## Build a CIA (installable on hardware)
`make cia` writes `build/nsmbw3ds.cia` (about 218 MB). It needs `makerom`
(github.com/3DSGuy/Project_CTR) and `bannertool`, on the PATH or in `tools/bin/`
(gitignored). `tools/build_cia.py` downloads both and checks them (`tools/toolchain.json`).

The CIA carries the disc files the game reads (`tools/ciafiles.py`), so nothing else
has to go on the SD card. Files in `sdmc:/nsmbw/files` are used first if they are there.
**It contains game data: keep it to yourself, like `extracted/`.** The `.3dsx` still
needs `make sd`.

The console needs custom firmware and FBI. To install over Wi-Fi, with the console on
the same network (a phone hotspot will do):
```
python3 tools/qrserve.py
```
Then in FBI: Remote Install > Scan QR Code, and scan `build/install-qr.png`. Every run
makes a new address, and so does changing network, so use the newest picture. Ctrl+C stops it.

## The console lock
A CIA is built for up to three consoles. A console is known by a code: a hash of its folder
name on the SD card (`Nintendo 3DS/<32 letters and digits>`), which can't be turned back
into it. The program shows its own console's code when it isn't one of them.

- `tools/build_cia.py --console CODE` (up to three times), or it looks for a card, or asks.
  The codes are kept in `build/consoles.txt`, the key in `build/lock.key`.
- `make cia` uses the same two files. Without `build/consoles.txt` it stops.
- `tools/vault.py` scrambles every file past the first course (`FREE` lists what stays
  open), each with its own key stream; `lock.bin` holds the key once for each console.
  `source/vault.c` is the 3DS's half: `vault_read()` instead of `fread()` for anything out
  of the game's files.
- `make` and `make update` have no lock: neither holds disc files for others to copy.
- `tests/vault_test.py` and `tests/vault_test.c` check the halves against each other.

## Quick update
`make update` writes the same title with only the program in it: no game data, so this one
may be put in a release. The first start of a full build copies what the program needs to
`sdmc:/3ds/nsmbw-3ds/data`, and an updated program reads it from there.

- `VERSION` is the version number of both. Raise it for every release:
  the HOME Menu keeps showing the old icon if the version is the same (`tools/titlever.py`).
- `DATA_VERSION` in `source/gamefiles.h` goes up when the files made from the disc change
  (levels, sprites, music). An older set is then refused with a message, and the release
  has to say that a full build is needed.
- The update's own icon and banner are plain, and say that the real ones come once the game
  has been opened. It holds the same program a second time
  (`romfs:/again.cia`); at the first start `source/homeart.c` draws the title screen's logo
  from the player's files into that one, and `main.c` installs it. Only the outer one may
  install titles (`am:net`). `icon-tried.txt` on the card stops a second try
  of the same build, and goes once the pictures are in.
- `tools/checkupdate.py` runs at the end and fails if anything but the program and its
  plain icon and banner is inside.

## Notes
- The Makefile is self-contained: libctru ships no Makefile template, so the rules
  live in the repo.
- Compiler flags: `-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft`,
  `-DARM11 -D_3DS`. These are the standard New 3DS homebrew settings.

## NKit images

`python3 tools/nkit.py NSMBW/<image>.nkit.iso` extracts an NKit Wii image into
`extracted/files`. Other image types need `wit extract`.

## Looking at the game without playing it

`make DEMO=1` builds a version that plays the script in
`sdmc:/3ds/nsmbw-3ds/demo/script.txt` and saves screenshots next to it. The commands
are listed in `source/demo.h`. Delete `build/*.o` when switching `DEMO` on or off, so everything is recompiled.
