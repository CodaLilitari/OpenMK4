# Dreamcast graphics

Mortal Kombat Gold is Mortal Kombat 4 for the Dreamcast, a year younger and much better looking. If you have its disc, OpenMK4 can show Gold's fighters, weapons and arenas in the 1998 game. How they fight stays as it was: Gold's disc only changes what you see.

**To turn it on:** Options, **NEW IN OPENMK4**, **DREAMCAST GRAPHICS**. OpenMK4 then asks for an image of your disc, a `.chd` or `.gdi` file. You can also drop the file onto the window, start with `--gold PATH`, or write `gold_graphics = 1` and `gold_disc = PATH` under `[play]` in the settings. A folder with the disc's files will do as well.

It has to be the **US version, V1.006**, the one that [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold) is made for. OpenMK4 only reads from it, and copies nothing. The option is off by default, and then the game looks as it did in 1998.

| Dreamcast graphics | 1998 |
| --- | --- |
| ![Raiden and Shinnok in the Tomb, with Gold's models](screenshots/dreamcast-tomb-on.png) | ![The same moment as the PC version drew it](screenshots/dreamcast-tomb-off.png) |
| ![Sonya and Reptile in the Living Forest, with Gold's models](screenshots/dreamcast-forest-on.png) | ![The same moment as the PC version drew it](screenshots/dreamcast-forest-off.png) |

| | 1998 | Dreamcast |
| --- | --- | --- |
| A fighter | 1,350 to 2,350 triangles, a texture of 256 by 256 | 11,000 to 17,300 triangles, 512 by 256 |
| An arena | 500 to 1,400 triangles, three textures of 256 by 256 | 1,400 to 20,600 triangles, two of 512 by 512 |

**What comes from Gold:** the fighters in all their costumes, the weapons, the ten arenas, and what flies about in a fight or a finishing move: fireballs, organs, limbs, Scorpion's scorpion and Liu Kang's dragon. The fighters' stories and endings are the films from Gold's disc, too, with twice as many pictures a second.

**What does not:**

- Everything flat: menus, portraits, letters, life bars, fire, smoke and light.
- **The Skull.** Gold doesn't have this arena. Its fighters and weapons are Gold's all the same.
- What Gold has nothing for: the skulls and masks on the ground of some arenas, the spikes, and the PC version's Kitana, whose model in Gold is another one. With [Gold's fighters](gold-fighters.md) on, she is Gold's.

It goes with the three looks (`F2`), with wide screens and with the [arcade effects](arcade-effects.md).

## How it works

Both games come from the arcade's. Their fighters have the same bones and make the same movements, and most of their models have the same file names. So the 1998 game goes on as ever, and where it is about to draw a mesh that has a twin on the disc, the twin is drawn at the same place ([`gold.cpp`](../src/port/gold.cpp)).

- **Twins.** The two games' lists of parts were compared: the same bone, at the same place, with a mesh of the same size. In many models the numbers are the same. In others Gold has split a part in two (Liu Kang's shirt, Johnny Cage's glasses) or joined two, and a short list says which is which.
- **Arenas** are Gold's as a whole. Their parts, where each of them is, and which picture a flame or a screen shows when, stand in lists in Gold's program, `1ST_READ.BIN`: ten records at `0x8C31B828`. OpenMK4 reads them from there.
- **What is in front.** The 1998 game has no depth buffer. It sorts all triangles and draws the farthest first. Gold's models have too many triangles for that, and are drawn with one. The 1998 game's own triangles go into the same picture by how far away they are, still in their order among themselves.
- **Light** is the 1998 game's: two lamps for each fighter, and how bright the scene is. The Dreamcast works it out for each corner of a mesh, and so do we.
- **Walls in the way.** The camera often gets behind a wall. Gold's walls can be seen from both sides, so Gold leaves out a part whose middle is nearer than six units, which can make a hole. The PC version doesn't draw the backs of walls. Here both hold: walls are seen from the front only, and a part that is too near only fills what would be a hole. Goro's Lair is dark all around, so there it is left out.
- **The Ice Pit** is larger in the PC version: the fighters get ten units away from its middle, and seven in Gold. Gold's is drawn 10/7 as large, so nobody walks through a wall.

[file-formats.md](file-formats.md#mortal-kombat-golds-models) describes the files.

## What was checked

- **The game stays the same.** Fights with random buttons, with the option on and off: every ten frames, all of the game's memory was equal, apart from the models themselves and the list of triangles.
- **Reading.** A `.gdi`, a `.chd` and a folder give the same models. Images that are cut off or damaged are turned down ([`test_gold.c`](../tests/core/test_gold.c)).
- **Looking.** All 18 fighters in every costume, beside the PC version's. The ten arenas, beside pictures of Gold itself. 30 finishing moves from beginning to end, in both looks. In 40 fights with random buttons, how much of the two fighters something else hides: nothing, except for one picture in which it is 8%.

With the switch off, the picture and the [comparison with the original](port.md#how-it-is-checked) are what they were.

## Known differences

- **Quan Chi's second fatality** shows a thin staff on the ground. In the PC version it is there as well, but something hides it (we think it is the order in which that draws).
- **Nobody has seen it on a real graphics card yet.** All of this ran on Linux, where the processor draws the picture.
