# What is left before the port is finished

Ticked items were run in the Azahar emulator with the game's own files. Nothing is
ticked on the strength of compiling alone, and only what is marked "console" has been
seen on a real 3DS.

## Done

- [x] 3D backgrounds, player, enemies and course objects drawn from the disc's models
- [x] Mario's spare hair no longer shows through his cap
- [x] Midway flag and goal flag animations, the walk into the fort
- [x] Moving platforms and blocks carry, lift and push the player
- [x] The disc's own sound effects only
- [x] Music for courses, title, file select and each world map
- [x] Menus from the disc's layouts: file select, map information, map menu, Star Coins,
      pause, yes/no windows, course card, course clear, screen wipes
- [x] Lives, coins and score kept with each save file; a death returns to the map
- [x] Stereoscopic 3D following the slider (both eyes checked in Azahar, not on a console)
- [x] First install on a real 3DS (console; an older build)
- [x] Settings and the first-start screen made from the game's own windows: music and sound
      volume, and all courses open or the story's order
- [x] Backgrounds move at the course's own scroll rates (parallax)
- [x] Haze over far scenery, from each scene's fog file
- [x] Water, lava and poison drawn with the disc's own surfaces
- [x] Lava bursts and sand geysers
- [x] Mario's speeds, jumps and gravity are the numbers in the game's program, and so is
      where he appears at each entrance (exceptions below)
- [x] Mario's animations, ground pound, spin jump, crouching, carrying shells
- [x] Turning, sliding, sinking and bolted platforms, moving nets, crates, water balls
- [x] Rails, with what rides on them: lifts, mushroom cubes, Fuzzies
- [x] The view that scrolls by itself, one for each zone, and the wide zones
- [x] The snake blocks in 3-Castle
- [x] Bob-ombs, Mechakoopas, mice, micro and giant Goombas, giant Dry Bones, Swoops,
      urchins, walking and giant Piranha Plants, ceiling Spinies, iron balls, black Piranha
      Plants, spike pillars and icicles
- [x] Cloud trampolines, tilting lifts in 7-4 and 6-Castle (with
      the console's tilt sensor), hidden blocks, pipes
      that grow and shrink, Bloopers, Fire and Boomerang Bros.
- [x] The floors of the boss rooms, and Kamek on his blocks
- [x] The opening, the ending and the scene after the credits, from the disc's own models,
      cameras, sounds and effects
- [x] The credits as a course: the names rise as bricks to stand on and break, with coins
- [x] The scene on the roof after each castle: Bowser Jr., the airship and Peach
- [x] Each area's own light on Mario, enemies, coins and items
- [x] The whole end of a course: down the pole, the hop, the cap, the walk into the fort
- [x] The jump sounds and Mario's voice
- [x] Blocks jump when they are hit, coins come out of them, bricks go to pieces
- [x] The sounds and animations of every enemy that is in, walking, hit and knocked out
- [x] Sliding down slopes (speeds from the game's program)
- [x] Fireballs, fire bars, enemy fire and the bosses' magic as the disc's own effects
- [x] The three games of the Toad houses, played to their end; the item stock, and Items on the
      map (Mushroom, Fire Flower and Star can be used)
- [x] The map's own camera, its water, lava and course panels, and the entry into a course
- [x] Peach's castle at the start of World 1 can be entered
- [x] A build is for its owner's consoles only (console; `docs/BUILDING.md`)
- [x] Yoshi: his egg, riding, treading the air, tongue and fruit
- [x] Propeller, Ice, Penguin and Mini Mario; enemies in blocks of ice
- [x] Boss fights: the Koopalings, Kamek, Bowser Jr. and Bowser, and the scenes around them
- [x] Many of the missing enemies, lifts, cannons and launchers
- [x] World 3's second section, and World 9 with its star coin gates
- [x] Springs, bounce blocks, moving, falling and sinking lifts, fire bars, Boos, Swoops and
      Hammer Bros. by the numbers of the game's program
- [x] The map's camera goes and stops where each world's own marks say, and World 7's clouds
      stand where they belong
- [x] Courses open in the story's order for everyone, unless Settings says otherwise
- [x] Cogs are round to the touch; mushrooms give under Mario and slope at their ends
- [x] Every size of Mario has his own proportions and is drawn as big as in the game
- [x] A lower screen: the lives, coins, star coins, and an item
      in reserve (touch it or press SELECT); the item stock on the world map
- [x] Quick update: a small CIA with only the program in it (tested in Azahar)

## Courses

- [ ] Every course can be finished from start to goal
- [ ] Remaining objects: about 80 kinds, most of them in one or two courses each
- [x] Each zone is seen from as far away as on the Wii (14 to 28 tiles high), backdrops too
- [x] Piranha Plants are cut off at the mouth of their pipe
- [x] Areas where the front layer turns see-through around Mario, or he stays in front of it
- [ ] Dark areas lit only around the player (6 courses)
- [ ] Ice blocks: in place, but they can't be carried, slid or melted yet
- [ ] Bob-ombs: the explosion's picture and sound, breaking blocks
- [ ] Giant fire Piranha Plants, and the bite of the walking ones
- [ ] The shine on icicles, black Piranha Plants and iron balls (its average for now)
- [ ] Sinking in quicksand
- [ ] Platforms, springs, POW blocks and cannons as 3D models (flat pictures now)
- [ ] 45 exits that leave the course, and the odd one in 05-02 area 2
- [ ] Coins stay collected when an area is entered again
- [ ] The sky line in 6-2
- [x] Scene lighting: the game's own light maps, made from its lights (`Env/*.blight`, `*.blmap`)
- [ ] The slow drift of the water, lava and poison pictures
- [ ] Bosses checked against the game: Kamek, Bowser Jr., Bowser and the castle bosses

## Player

- [ ] Compare size, pose, animation speed and shading with the real game
- [x] Picking up and throwing POW blocks, barrels, springs, and Bob-ombs and Mechakoopas lying down
- [ ] Carrying glow blocks, propeller blocks and sliding ice blocks
- [ ] Two to four players

## Numbers not found in the game's program yet

Worked out by eye or by reasoning; each needs its place in the program found.

- [ ] Belts, the wall of spikes, how far a spring is pressed down
- [ ] The punch on a fence, and how fast Mario falls after a Toad house cannon
- [ ] Venus fireballs, the pause between a Hammer Bro's throws, some of what the bosses do
- [ ] The death hop, the blink after a hit, the camera, coming out of pipes
- [ ] How long a Mechakoopa lies still, how iron balls gain speed on each slope, how long
      an icicle shakes, how a kicked Bob-omb bounces

## World map

- [x] The game's camera lens, light, skies, start pad and faint roads on all nine maps
- [ ] View Map
- [ ] 3D world-select screen
- [ ] Enemies that walk the map and their battles
- [ ] Toad houses close once they were played (they stay open now); the rescue houses
- [ ] Using a Propeller Mushroom, Ice Flower, Penguin Suit or Mini Mushroom from the stock
- [ ] Moving clouds, palms, World 8's lava bubbles

## Screens, sound and story

- [ ] The title screen's demo after a wait: `Replay/title` has 15 courses played by four players
- [ ] Continue and game over, time up, copy and erase checked against the game
- [ ] Hint movies in Peach's castle
- [ ] The high score of the credits kept in the save file
- [ ] Coin filter and POW sound effects on the music

## Building and updating

- [ ] The Windows builder tried on a Windows PC
- [x] A public place for the builder and the quick update: the releases page

## On a real 3DS

- [ ] The tilt sensor: which way the lifts lean
- [ ] Frame rate with 3D on, on both the old and the New 3DS
- [ ] Depth comfortable at full slider
- [ ] Walking speed on the map
- [ ] The lower screen: easy to touch, and no slower with it
- [ ] Sounds judged by ear
- [ ] A full playthrough of every world
