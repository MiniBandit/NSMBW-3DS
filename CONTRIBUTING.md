# Contributing

- **No game data.** Nothing extracted from the disc may be committed: archives, models,
  textures, layouts, audio, level files, or screenshots that show them at length.
  `NSMBW/`, `extracted/`, `assets/` and `build/` are gitignored; keep them that way.
- **Tests.** `bash tests/run.sh` must pass. Parsers get a host test with a synthetic file
  (see `tests/make_lyt_samples.py` and `tests/make_brres_sample.py`).
- **Say what you ran.** The project is developed partly without a console or the game
  files. State what you checked on hardware or in an emulator and what only compiled.
- **Unknowns.** If a file format, sprite id or layout name is a guess, say so in the
  code or in `docs/STATUS.md` rather than presenting it as fact.
- **Where help is most useful:** real-device runs, `tools/spritestats.py` output from a
  full build (which course sprites are still unhandled), the names inside the game's
  layouts (the debug menu's layout inspector shows them), and sound effect names
  (`python3 tools/mksfx.py --find JUMP`).
