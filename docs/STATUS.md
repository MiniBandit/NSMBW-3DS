# Status

What is left to do is listed in [ROADMAP.md](ROADMAP.md).

Written for contributors. "Compiled" means it builds with the devkitARM toolchain;
"host-tested" means it ran on a PC against synthetic files; "verified" means it ran
against the real game's files. An older build was installed on a real 3DS; the current one
has only been run in the Azahar emulator. Where this table and ROADMAP.md disagree, go by
ROADMAP.md, which is newer.

| Area | State |
| --- | --- |
| Layout engine (`lytcore.c`, `layout.c`): materials, windows, text through the game's fonts, BRLAN animation | Parsers host-tested on files built to the formats as read from the project's other tools; drawing compiled |
| Menus (`menus.c`): title (the game's own layout), file select, world map, pause, clear, game over, time up, debug list behind SELECT+START, layout inspector | Compiled. Only the title uses a real layout; the other screens are native, in the game's style, because the pane and animation names of the real layouts are not known here. The inspector (debug menu, X) lists them on a console |
| HUD (`hud.c`) | Native strip. It switches to a game layout automatically if a `gameScene`-style arc is found with text panes named like life/coin/score/time; unverified |
| Save slots (`save.c`) | Compiled; three files, the old single save loads as slot 1 |
| BRRES models, textures, CHR0 animation (`brres.c`) | Host-tested: identical output to `tools/brres.py` on a synthetic model using every track format, primitive type, envelopes and rigid bones |
| 3D drawing (`r3d.c`, `act3d.c`, `r3d.v.pica`) | Run in Azahar with the game's files (USA Rev 2). Materials follow the file: two-colour ramps (skies, water), vertex colours, blend modes, texture layer and UV set, palette textures. Light maps are replaced by one soft light; extra additive and environment layers are not drawn. Not yet tried on a real 3DS. L toggles 3D in a course |
| Parallax backgrounds (`course.py`, `act3d.c`) | Each zone uses its own bgA / bgB and the scroll rates stored in the course (blocks 4, 5 and 9). Every background model named in the 261 areas exists on the disc and the rates read as sensible values; the vertical position comes from the course file as well |
| World map (`worldmap.c`) | Host-tested graph logic. The layout is generated from the course list, not read from the game's map files |
| 3D world map (`wm3d.c`) | Worlds 1 to 8 open in Azahar with ground, water, paths and buildings (castles, towers, ghost and Toad houses, cannons, airships). World 6's white surround is the game's own fog sheet. Palm trees and World 8's lava bubbles are missing, and the camera is not the game's. The map and a course are not kept in memory together, so returning to the map reloads it (2.6 s for World 1 in Azahar) |
| Water, lava, poison (`objects.c`) | Each pool fills its own zone or the area named in its settings, drawn with `obj_waterhalf`, `obj_magma` and `obj_poisonwater`. The pictures don't drift yet |
| Story scenes (`movie.c`, `filmcue.c`, `filmfx.c`, `r3d.c`) | Opening, ending and after the credits run in Azahar in both console modes, posed on the GPU. The effects are worked out at build time (`tools/mkfx.py`); that a particle's size is half its width is an assumption |
| Credits (`staff.c`) | Run in Azahar: names, bricks, coins, high score, the last card |
| Castle roof scene (`rooftop.c`) | Worlds 1 and 4 (the ship leaves without Bowser Jr. there and in 6) run in Azahar; steps, places and times are the game program's |
| Toad houses (`house.c`, `housedraw.c`) | The rules are host-tested; the three games were played to their end in Azahar. The length of a punch is a guess |
| Short effects of a course (`bits.c`, `mkfx.py`) | Run in Azahar. An endless effect (a shot, a fire bar) is stored as a loop of 44 or 16 frames |
| Console lock (`vault.c`, `lockscreen.c`, `tools/vault.py`) | Host-tested, and tried on a real 3DS |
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

## Two-screen UI

The top screen shows the course (or the menu in the game's style). The bottom screen is touch-driven: every menu has tap buttons that act as the matching key (file slots, erase, world arrows and D-pad on the course map, pause / restart / exit, continue). During a course it shows lives, coins, star coins, score, time, a minimap with the visible span, the goal and Mario, and Pause / 3D / Restart buttons. Hit testing and the minimap columns are in `source/uicore.c` and host-tested. The layout is my own design in the game's colours: the real game has no bottom-screen UI to copy. Untested on a console.

## Enemy models (`models.cfg`)

Koopa, Buzzy Beetle, Spiny and Dry Bones (`nokonokoA`, `met`, `togezo`, `karon`), the course objects and the items draw as live 3D models, falling back to the sprites if none load. The names are the ones `tools/mksprites.py` renders the sprites from; the table is `PROPS` in `source/act3d.c`. Models are lit from their own normals. Compiled, not yet run. To use other enemy models without rebuilding, add lines to `sdmc:/3ds/nsmbw-3ds/models.cfg`:

    <koopa|buzzy|spiny|drybones> <arc> <brres file> <model> [<animation> [<scale>]]

On your own machine, `python3 tools/findmodels.py --models-cfg models.cfg --bosses` scans `extracted/files/Object` and writes the `models.cfg` lines for you (copy it to `sdmc:/3ds/nsmbw-3ds/models.cfg`), and prints candidate archives for Kamek, Bowser Jr., Bowser and the gears. Add `--list` to see every archive with its models and animations.

