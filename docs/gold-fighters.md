# Gold's fighters

Mortal Kombat Gold, the Dreamcast version, has six fighters whom Mortal Kombat 4 does not have: **Kitana, Baraka, Mileena, Cyrax, Kung Lao and Sektor**. If you have its disc, OpenMK4 lets them into the 1998 game.

**To turn it on:** Options, **NEW IN OPENMK4**, **GOLD'S FIGHTERS**. OpenMK4 then asks for an image of your disc, a `.chd` or `.gdi` file, unless it has one already for the [Dreamcast graphics](dreamcast-graphics.md). In the settings it is `gold_fighters = 1`, with `gold_disc = PATH`, under `[play]`. The disc has to be the **US version, V1.006**. OpenMK4 only reads from it, and copies nothing. The option is off by default, and then the game is the one of 1998. A change counts from the main menu on, not in the middle of a match.

![The board where the fighters are chosen, with three more on each side](screenshots/gold-fighters-choose.png)
![Baraka against Scorpion](screenshots/gold-fighters-fight.png)

It goes with or without the Dreamcast graphics. Without them the six look as on the Dreamcast, and everybody else as in 1998.

**What they have:** all of their special moves, weapons, throws and combos, both finishing moves and those of the two arenas that have one, their voices, both costumes, and their endings as the films from Gold's disc. The ladder, two against two, endurance, teams, tournaments, practice and the Kombat Theater have them as well, and the computer knows their moves.

**Where they stand:** three on each side of the board. Go left from its left edge, or right from its right one. In teams and tournaments they come after the fifteen others.

**Their moves** are in the pause menu's list. The pages are Gold's own. For Sektor there is none on the disc, so OpenMK4 has made one. The buttons are those that Gold's program looks for:

| Sektor | |
| --- | --- |
| Weapon | Back, Forward, High Kick |
| Rocket | Forward, Forward, Low Punch |
| Homing rocket | Forward, Down, Back, High Punch |
| Two rockets | Back, Back, Forward, Low Punch |
| Teleport punch | Forward, Forward, Low Kick |
| Finishing moves | Forward, Forward, Down, Forward, Block; Forward, Forward, Forward, Back, Block |
| In the two arenas that have one | Down, Forward, Back, Low Kick; Back, Forward, Forward, High Kick |

## What is different from Gold

- The rules are those of the 1998 game: how much a blow takes off, how the computer decides, when a round is over.
- **GROUP**, the box that lets chance choose among some of the fighters, stays with the fifteen. RANDOM may bring any of them.
- **Shinnok** can't take the shape of one of the six. In Gold he has five new moves for that.
- **Randper Kombat**, the kode with which the fighters turn into others, turns nobody into one of them.
- OpenMKGold's own additions, such as Smoke and Cyber Sub-Zero, are not here yet.

## How it works

Both programs come from the arcade's, and go the same way: the same routines, the same scripts for the moves, the same tables with a row for each character. The PC version's tables end with character 17, Gold's with 23.

- **What everybody does** is the PC version's. The six use the same routines as all others.
- **What only they have** are some 240 routines, for their special moves, weapons and finishing moves. They come from [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold)'s port, where they agree with Gold's program call by call, and stand at the end of the file for their kind ([`shots.cpp`](../src/port/shots.cpp), [`specials.cpp`](../src/port/specials.cpp) and so on). They are called by the address that they have in Gold, without its first byte.
- **What these need**, scripts, animations, blows, lists of buttons and rows of the tables, is read from Gold's program, `1ST_READ.BIN`, when the option is turned on ([`roster.cpp`](../src/port/roster.cpp)). It has a place of its own in the game's memory, always at the same distance from where it is on the Dreamcast. What is different is changed on the way: Gold has floating-point numbers, and its angles are written in another way. [`roster_tables.h`](../src/port/roster_tables.h) says what lies where.
- **Models, voices and films** come from Gold's files. [file-formats.md](file-formats.md#mortal-kombat-golds-models) describes them.

One rule of Gold's was needed for the six alone. In a throw, one command waits until the thrower is at a certain picture of his movement. In Gold it is enough if either of the two is (`0x8C0E02C0`; `0x0045BB60` on the PC). Baraka's never gets as far as his script says, and without that he held on to his opponent for ever.

## What was checked

- **Each move, blow, throw and finishing move** has been looked at, picture by picture.
- **The computer against itself:** each of the six against all 21, and each of the fifteen against the six, 216 matches of up to 9,000 frames. **Finishing moves:** both of each of the six on all 21, and both of each of the fifteen on the six.
- **Random buttons and random menus:** more than 300 sessions, most of them of 150,000 frames, more than 200 hours of play, with this option alone and with all of them, and some in which the options kept changing. In the last 100 or so a guard was on the addresses that the 1998 program does not have, and another one told when somebody was stuck or had left the arena.
- **With the option off**, the pictures are the same as before, and the [comparison with the original](port.md#how-it-is-checked) agrees.

Nobody has played it at a real PC yet.
