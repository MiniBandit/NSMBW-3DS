# Building NSMBW-3DS

## What you need
- **devkitPro** at `/opt/devkitPro` (devkitARM + libctru). Already installed on this Mac.
- **Azahar** emulator for testing: `/Applications/Azahar.app`.

## Build the test homebrew (.3dsx)
```
make
```
Produces `build/nsmbw3ds.elf` and `build/nsmbw3ds.3dsx`.

`make clean` removes `build/`.

## Run it
- **In Azahar:** File → Open, pick `build/nsmbw3ds.3dsx` (or drag the file onto the
  emulator window). Press START in the emulator to exit the homebrew.
- **On a New 3DS XL** (later, once FBI is installed on the console): install the CIA
  built from the same ELF. See "Build a CIA" below.

## Build a CIA (installable on hardware)
Needs `makerom` (devkitPro `tools/bin/makerom`). **Not installed yet** — it needs a
sudo password to install via pacman, and it is only required at the CIA stage, not for
the emulator test loop. When it's time:
```
/opt/devkitPro/pacman/bin/pacman -S makerom
```
(the `cia` make target gets added with that task).

## Notes
- The Makefile is self-contained: libctru ships no Makefile template, so the rules
  live in the repo.
- Compiler flags: `-march=armv6k -mtune=mpcore -mfloat-abi=hard -mtp=soft`,
  `-DARM11 -D_3DS`. These are the standard New 3DS homebrew settings.