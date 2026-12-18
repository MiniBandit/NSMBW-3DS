# Status

Written for contributors. "Compiled" means it builds with the devkitARM toolchain;
"host-tested" means it ran on a PC against synthetic files; "verified" means it ran
against the real game's files. Nothing in the list below has been run on a console yet,
and the 3DS-facing code (drawing, input, audio) was only compiled.

| Area | State |
| --- | --- |
| Layout engine (`lytcore.c`, `layout.c`): materials, windows, text through the game's fonts, BRLAN animation | Parsers host-tested on files built to the formats as read from the project's other tools; drawing compiled |
| Menus (`menus.c`): title (the game's own layout), file select, world map, pause, clear, game over, time up, debug list behind SELECT+START, layout inspector | Compiled. Only the title uses a real layout; the other screens are native, in the game's style, because the pane and animation names of the real layouts are not known here. The inspector (debug menu, X) lists them on a console |
| HUD (`hud.c`) | Native strip. It switches to a game layout automatically if a `gameScene`-style arc is found with text panes named like life/coin/score/time; unverified |
| Save slots (`save.c`) | Compiled; three files, the old single save loads as slot 1 |
| BRRES models, textures, CHR0 animation (`brres.c`) | Host-tested: identical output to `tools/brres.py` on a synthetic model using every track format, primitive type, envelopes and rigid bones |
| 3D drawing (`r3d.c`, `act3d.c`, `r3d.v.pica`) | Compiled and linked; the shader assembles. Never run. Mario (body + head on `face_1`), the Goomba and both background layers (`bgA_`/`bgB_` models) draw through it, with the pre-rendered sprites as fallback. L toggles it in a course. Parallax speeds for the far layer and the Mario/Goomba scales are copied from the sprite tools or guessed |
| World map (`worldmap.c`) | Host-tested graph logic. The layout is generated from the course list, not read from the game's map files |
| Sound sequencer (`tools/rseq.py`, `tools/mksfx.py`) | Host-tested on hand-written sequences. The command set follows the NW4R format from memory and is unverified against the game; the jump and stomp sound names are guesses (`mksfx.py --find`, `--name jump=SE_...`); envelope times are approximations |
| Missing enemies and objects (Kamek, Bowser Jr., Bowser, chain platforms, gears, rarer sprites) | Partly done: `source/extras.c` has the behaviour for Kamek, Bowser Jr., Bowser and spinning gears (placeholder shapes unless a model is configured), but the sprite ids are not in this repository, so they are mapped in `sdmc:/3ds/nsmbw-3ds/sprites.cfg` (see below). Chain platforms are not done. Compile-checked and linked only; the config parser is host-tested |
| Hardware playthroughs | Not done |
| 3DS remote-control app | Not started |

## Things to try first on a console

1. `make`, run, and look at the bottom screen during a course: it prints whether the Mario
   and Goomba models loaded.
2. Press L in a course to compare the 3D models with the sprites.
3. Debug menu (SELECT+START on the title) → X → look through the layout inspector and note
   pane and animation names.
4. `python3 tools/mksfx.py --find JUMP` and `--find FUMU` to find the real effect names.

## Mapping missing sprites (`sprites.cfg`)

Every sprite id the game does not handle is appended to `sdmc:/3ds/nsmbw-3ds/unhandled.txt` when a course area loads (course, position and count). Find the ids of the bosses by where they appear (tower and castle courses), then map them in `sdmc:/3ds/nsmbw-3ds/sprites.cfg`, one per line:

    <sprite id> <kind> [<arc> <brres file> <model> [<animation>]]

Kinds are `kamek`, `bowserjr`, `bowser` and `gear`. A `#` starts a comment. Without the model part the actor is drawn as a simple shape. Please send the ids you confirm as a pull request so they can be built in.
