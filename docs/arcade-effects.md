# Arcade effects

Mortal Kombat 4 was an arcade game first, and the PC version of 1998 shows less than the cabinet did. OpenMK4 can bring it back. It needs nothing but your CD: almost all of it is still in `MK4.EXE`, and nothing there uses it. [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/arcade-effects.md) did the same for the Dreamcast game first.

**To turn it on:** Options, **NEW IN OPENMK4**, **ARCADE EFFECTS**, or `arcade_effects = 1` under `[play]` in the settings. It is off by default, and then the game is the one of 1998.

> [!WARNING]
> The explosion flash runs through white, yellow and red in about a tenth of a second. Leave the effects off if flashing pictures can harm you or someone watching.

| On | Off |
| --- | --- |
| ![A fighter explodes: the arena flashes white, organs fly, and the winner is thrown back](screenshots/arcade-effects-on.png) | ![The same moment without the effects](screenshots/arcade-effects-off.png) |
| ![The Prison with a lantern over each fighter and steam from the floor](screenshots/arcade-prison-on.png) | ![The Prison of the PC version](screenshots/arcade-prison-off.png) |

| Effect | What you see |
| --- | --- |
| Explosion flash | The whole scene blinks white, yellow and red behind the fire when a fighter blows up |
| Raiden's lightning | The arena goes dark around him in his victory pose, then flares three times |
| Organs | They fly, along with the blood and limbs |
| All of the blood | A burst has as many drops as on the arcade. The PC version makes a sixth of them |
| Winner blown off his feet | The blast knocks him flying instead of leaving him standing |
| Blood on the lens | Drops that come close enough pass in front of the life bars |
| Things that fade | Smoke, fire, frost and beams of light get weaker before they go, instead of staying bright to the end |
| Lanterns in the Prison | One floats over each fighter, with a beam, and lights him |
| Steam in the Prison | It drifts up from the floor in bursts |
| Glittering ice clone | Light keeps moving across Sub-Zero's clone for as long as it stands |

**To see an explosion**, enter the Kombat Kode for Explosive Kombat, `050-050`, in a two-player match, and win a round.

## Where they went

The PC version was made from the arcade's program, routine by routine, and so was Gold. Holding the three side by side shows what each has lost. Addresses are the 1998 CD build's.

| Effect | In `MK4.EXE` | What OpenMK4 does |
| --- | --- | --- |
| Flash, lightning | Both still run (`0x00410210`, `0x00410390`), with the arcade's colours (`0x004D4E20`, `0x004D4DA0`). They set the colour and the light of a square as large as the screen, `0x004D37F8`. But the drawing code only knows the four squares of the life bars (`0x004BC040`) | What is older than the flash gets its colour, and is up to twice as bright |
| Organs | Two scripts for bursts of them, `0x00540088` and `0x00540098`, and all that these need. No code refers to them | Starts both right after the blood (`0x0041A370`) |
| Blood | A burst takes a third of the drops it is told to (`0x0049D930`), and then half (`0x0049D070`). And a solid piece is drawn once, where the arcade and Gold draw it for every particle (`0x004BAA60`) | Takes and draws them all. There is room for 800 at a time, as in Gold, and not for 400 |
| Winner's fall | `0x00421500` notes who has exploded in R4 and R5 and never clears them first. It finds something else in them, takes it for two explosions, and leaves the winner alone | Clears both first |
| Blood on the lens | All drops of a burst are drawn at the depth of its middle, and the life bars in front of them | A drop that is nearer than the bars is drawn in front of them |
| Things that fade | `0x004B94C0` works out how bright a part has become and stores that at `0x00AB2D1C`. Nothing ever reads it. The part is drawn by the number beside it, `0x00AB2D20`, which gets full light | Puts it there too, as Gold does |
| Lanterns | The model is there (`0x005039D8`), and nothing refers to it. The Prison only starts its fan (`0x0042ACD0`). It is the one arena that has no light for each fighter in its table (`0x004E0948`) | Starts two |
| Steam | The 22 pictures and their script, `0x004E0EA8`. Nothing refers to it | Starts it |
| Ice clone | A light circles the clone, but loses 0.05 of its strength on each of 75 ticks (`0x0047FB60`). It starts at 1, so it is out after 20. And the clone is drawn without any light at all | Takes off a 36th of that, and lights the clone by it |

The routines for the organs, the steam and the lanterns come from OpenMKGold's port, because Gold's program still has them. They work with the PC version's own data ([`extras.cpp`](../src/port/extras.cpp)). In `MK4.EXE` there is no code of that kind, so they have the free addresses behind the last routine, from `0x004CFEC0` on.

## What was checked

- **Off means off.** With the switch off, the [comparison with the original](port.md#how-it-is-checked) finds no difference: 508,470 calls to 4,176 routines and 2,160 moves with the new code in place, and both recorded fights.
- **On, for hours.** `alone --random SEED --with arcade --with skull` pressed anything at all for a million frames, four and a half hours of play, without a crash.
- **Beside the arcade.** We have pictures of the arcade version's Prison and of an explosion there, from MAME. The flash has the same colours in the same order, and the steam and the lanterns look alike. The beams add 91, 90, 61, 67 and 77 (of 255) to the wall behind them, measured on five lines from top to bottom, and ours 86, 82, 76, 70 and 66.
- `python3 -B tools/port test` covers the switch without the game.

## Known differences

- **Behind the Prison's wheel** the arcade and Gold have a lit room. The PC version's model has nothing there.
- **The clone's light** can't be compared: MAME does not show the light on models.
- **Very close blood is left out**, where MAME fills the screen with it for a moment: what is nearer than 0.3 (the bars are at 1), and flat pictures that are much larger than the screen.
- **The end of the last opponent** (`0x004175D0`) uses the same square to darken the scene. That comes with the rest, but we have not seen it on screen yet.
