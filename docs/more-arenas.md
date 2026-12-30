# More arenas

Mortal Kombat 4 has ten arenas. OpenMK4 can add seven, all of them from files that you have: three that the 1998 game brings along but never shows, and four from Mortal Kombat Gold.

| | From | |
| --- | --- | --- |
| **The Skull** | the 1998 game | An arena that was almost done. Only its floor is missing, and here it gets the Well's. |
| **The Cliff** | the 1998 game | Made for an ending: grass on top of a rock. Here it stands in Wind World's mountains. |
| **Hell** | the 1998 game | Made for an ending, too: lava, and pillars of skeletons behind it. |
| **The Church** | Mortal Kombat Gold | |
| **Netherealm** | Mortal Kombat Gold | With the same pillars, lava and rock as Hell. |
| **The Soul Chamber** | Mortal Kombat Gold | Its sky turns. |
| **The Ladder** | Mortal Kombat Gold | The tower from between the matches. In Gold only a kode leads there (363-363). |

**To turn them on:** Options, **NEW IN OPENMK4**, **LOST ARENAS** for the first three and **GOLD'S ARENAS** for the other four, which need [your disc of Mortal Kombat Gold](dreamcast-graphics.md). Or write `lost_arenas = 1` and `gold_arenas = 1` under `[play]` in the settings. Both are off by default. Then the new arenas come after the ten others wherever the game goes on to the next one, and practice can choose them.

| The Cliff | Hell |
| --- | --- |
| ![Raiden and Fujin on grass, with mountains behind them](screenshots/arena-cliff.png) | ![Scorpion and Quan Chi in front of lava and pillars of skeletons](screenshots/arena-hell.png) |

| The Church | Netherealm |
| --- | --- |
| ![A fight in the Church](screenshots/arena-church.png) | ![A fight in Netherealm](screenshots/arena-netherealm.png) |

| The Soul Chamber | The Ladder |
| --- | --- |
| ![A fight in the Soul Chamber](screenshots/arena-soul-chamber.png) | ![A fight on top of the Ladder's tower](screenshots/arena-ladder.png) |

## What the 1998 game has

The arcade machine shows its endings with its own models. The PC version has Midway's films instead, but some of the scenes are still in its files, and in `MK4.EXE` there are lists of what stands where in them:

- **The Skull** is number 10 in every table that goes by the arena (`0x004E0948`, `0x004DDD18`, `0x004DDD48`, `0x004F11A0`). But the game goes from 9 back to 0.
- **The cliff** is the model `cliff_ge.geo` (record `0x00501204`, list `0x005022A8`), with nothing around it. We think it is the one where Sonya's, Jax's and Jarek's stories end.
- **Hell** is the last of the scenes in `endings_.geo` (record `0x00504BDC`, list `0x00504F80`): a strip of rock, lava and a wall behind it, 25 units wide. Andrei knew it from Scorpion's ending.

Johnny Cage's stage with its microphone is there as well (`cage_end.geo`, list `0x00502CB8`), but only the front of it. A [prototype for the Dreamcast](dreamcast-graphics.md#finer-arenas-from-a-prototype), which has names for all of this, calls the three `_cliff`, `_hell` and `_cage_end`. Mortal Kombat Gold made its Netherealm out of the same pictures as Hell.

## How it works

An arena is a record of 16 words (its models, a list of parts, where the light comes from) and a radius for the fighters. For the new ones [`lost.cpp`](../src/port/lost.cpp) puts such a record together, below the memory that the game uses, when the game asks for one that it doesn't have. In all of the game's other tables they count as The Skull.

- **The Cliff** is the first 17 parts of Wind World's list, its sky and mountains, and then the cliff. It gets Wind World's lightning, too, but not its rain. The fighters get six units from the middle.
- **Hell** has to go all the way round. [`omk4_lost.c`](../src/core/omk4_lost.c) lays the five pictures from `endings_.geo` on other shapes: a wall of sixteen pieces in a ring, each the mirror of the one beside it, lava in front of that, a shore, and a floor. It writes them down as a `.GEO` file, in memory, with the pictures of the player's own file, and that is what the game reads. Every second row and column of the floor is mirrored, so that there are no edges.
- **Gold's** four have nothing in the PC version. The game only gets their light, from Gold's records (`0x8C31B828`), and an empty list of parts. What is seen is Gold's, as with the [Dreamcast graphics](dreamcast-graphics.md), and the fighters look as you have chosen.

The computer's opponents, the camera, weapons on the ground and finishing moves work as in all other arenas. The two finishing moves that belong to an arena stay in Goro's Lair and in the Prison.

## What was checked

- **They are closed.** From the middle of Hell a line in any direction meets the floor, the lava or the wall, and every triangle looks inwards ([`test_proto.c`](../tests/core/test_proto.c)). Which arenas are open under which switch, and the records: [`test_arenas.cpp`](../tests/port/test_arenas.cpp).
- **Looking.** Fights with random buttons in all seventeen, up to the edges and all the way round.
- **The game stays the same.** With both switches off the [comparison with the original](port.md#how-it-is-checked) is what it was.
