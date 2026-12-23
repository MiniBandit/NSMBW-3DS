# World map data (WorldMap/ on the disc)

Everything the course select shows comes from these files; nothing is generated.

## Files

- `WorldMap/CS_W1.arc` .. `CS_W9.arc`: the map of each world, `model.brres` inside. Model names:
  `CS_W1`, `CS_W2a` + `CS_W2_Palm`, `CS_W3a` + `CS_W3b`, `CS_W4`, `CS_W5` + `CS_W5_Ibara`,
  `CS_W6a` + `CS_W6aCloud`, `CS_W7` + `CS_W7_Cloud` + `CS_W7_MoveCloud01-03`, `CS_W8`, `CS_W9`.
  The models are big (World 1 is 129,129 vertices, World 5 148,557) and carry the paths, the
  blue course discs, trees and props themselves.
- Every stop and every waypoint is a **bone** of the map model. The bone names are the point
  names in the CSVs (`W101`, `W1T0`, `Fb00`, `K021`). A point's position is its bone's world
  position (`brmodel_bone_world`).
- `WorldMap/RouteInfo.arc`: `pointWn.csv` and `routeWn.csv` per map section (`W1`, `W2a`, `W3a`,
  `W3b`, `W4`, `W5`, `W6a`, `W7`, `W8`, `W9`), Shift-JIS.
- `WorldMap/cob*.arc`: props the map places at some bones (castle, tower, ghost house, Toad
  houses, cannon, airship...). The bone's name less its trailing number is the file and model
  name (`cobKinokoRed3` -> `cobKinokoRed`); `cobKoopaShip90` is taken as turned by 90 degrees.
  Toad houses rest below the ground until `cobKinokoAppear` has played, so they are drawn at its
  last frame. `cobBubble##` (World 8) has no file of its own.
- `CS_W2_Palm`, `CS_W3_Palm`, `CS_W4_Palm`: palm trees the game places from its own code. Their
  positions are not in the map files, so they are not drawn.

## Point names

`W101..W108` courses; `WnT0` tower; `WnC0` castle; `WnG0` ghost house; `WnA0` airship; `WnK#`
Toad house; `WnW0` warp cannon; `WnS#` start; `WnX0` Peach's castle (scenery);
`F***` fork (a stop where roads meet, flagged `stop`); `K***` / `Ka00` waypoint on a road.

## routeWn.csv

`R<from><to>,<word>`: one short stretch of road. The word is Shift-JIS: a kanji for walking
(`道`, `氷`, `砂`...) or katakana `ジャンプ` for a jump (first byte `0x83`). Roads are chained through
waypoint (`K`) points; a road between two non-waypoint points is one edge (`wmgraph.c`).

## pointWn.csv

Columns: index, name, flags, `"points made available"`, `"routes opened by clearing"`, ?, ?,
`"routes opened by the secret exit"`. A route name `R<a><b>` names the first and last point of a
route; it may run through forks. Other tokens in those lists (`Kinoko1`, `Block`, `bros`, `Ice0`,
`SandTrap`...) are map events, not roads; they are ignored.

Unlocking (`wg_state`): clearing a point opens the routes it lists (every road of the route);
a road that no list names and that touches a fork opens once one end is reached; a start with
no list opens its own roads. Tested on all nine worlds by clearing everything reachable: every
stop is reached. World 3's second section (`W3b`) is entered at its link points; World 9's
courses open with the star coins of the worlds before.

## Not found on the disc / assumed

- **Which course file a point runs** is not in these CSVs. `wg_course_no` infers it from the
  stage files: `W1nn` -> `0w-nn`, tower -> `-22`, castle -> `-24`, ghost house -> `-21`,
  airship -> `-38`, Toad house `WnK#` -> `-(26+#)`. This matches the tilesets of the stage files
  (`Pa1_toride`, `Pa1_shiro`, `Pa1_obake`, `Pa1_hikousen`, `Pa1_KinokoHouse`) and which numbers
  exist per world, but it is an inference.
- Which game a Toad house holds: `-26` cannons, `-27` matching panels, `-28` the chest, `-29` (where
  there is one) panels, or the chest in worlds 4 and 7, as the sprites in the files say (428 panel, 202 cannon, 412 balloon, 203 chest).
- Stage files `x-33..36`, `x-40..42` (enemy encounters, cannon, finale) are reached by map
  events, not by a stop; not wired up.
- The save keeps one cleared flag per course, so the secret exit is treated as cleared whenever
  the course is.

## Rendering notes (found by reading the map model)

- **Roads** (`mtR<from><to><letter>`) have four texture layers. Layer 0 is an alpha mask
  (`texMask...`), layer 1 is the road picture. Drawing layer 0 as the colour makes the road white;
  `brres.c` / `tools/brres.py` use layer 1 when layer 0 is a mask.
- **Shadows** (`mtKage*`) have no texture. Drawn untextured they come out white; they are drawn
  as a dark, partly transparent tint instead.
- **Closed roads** are made faint by material name: the edge between the two stops is looked up in the
  route graph and the material is nearly clear while that edge is not open.
- **Light**: `Env/Env_world.arc` has the lights of each map and says how they make up its light
  maps; `tools/lightmaps.py` paints them. A light's direction may be meant from the world, from
  the camera, or always from behind (a glow around the edge).
- **Order**: the clouds are drawn before the map, since World 7's roads lie on them and their
  clear parts still write depth.
- **Skies**: World 7's has no picture, only three colours picked by the vertices; World 9's lies
  on the screen, not on the shape.
