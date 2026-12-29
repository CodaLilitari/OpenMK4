# Gold's fighters

Mortal Kombat Gold, the Dreamcast version, has six fighters whom Mortal Kombat 4 does not have: **Kitana, Baraka, Mileena, Cyrax, Kung Lao and Sektor**. If you have its disc, OpenMK4 lets them into the 1998 game. With them come [three of our own](#smoke-cyber-sub-zero-and-meat), Smoke, Cyber Sub-Zero and human Smoke, and Meat as a costume for everybody.

**To turn it on:** Options, **NEW IN OPENMK4**, **GOLD'S FIGHTERS**. OpenMK4 then asks for an image of your disc, a `.chd` or `.gdi` file, unless it has one already for the [Dreamcast graphics](dreamcast-graphics.md). In the settings it is `gold_fighters = 1`, with `gold_disc = PATH`, under `[play]`. The disc has to be the **US version, V1.006**. OpenMK4 only reads from it, and copies nothing. The option is off by default, and then the game is the one of 1998. A change counts from the main menu on, not in the middle of a match.

![The board where the fighters are chosen, with four more on each side](screenshots/gold-fighters-choose.png)
![Baraka against Scorpion](screenshots/gold-fighters-fight.png)

It goes with or without the Dreamcast graphics. Without them the six look as on the Dreamcast, and everybody else as in 1998.

**What the six have:** all of their special moves, weapons, throws and combos, both finishing moves and those of the two arenas that have one, their voices, both costumes, and their endings as the films from Gold's disc. The ladder, two against two, endurance, teams, tournaments, practice and the Kombat Theater have them as well, and the computer knows their moves.

**Where they stand:** on both sides of the board. Go left from its left edge, or right from its right one. In teams and tournaments they come after the fifteen others.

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

## Smoke, Cyber Sub-Zero and Meat

No version of Mortal Kombat 4 has these. Coda made them for [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/local-robots.md), and OpenMK4 has them from there. They are put together from what is on your disc of Gold, so they need it, and come and go with the same option.

![Smoke fires his harpoon at Cyber Sub-Zero](screenshots/our-fighters-harpoon.png)

- **Smoke**, the cyborg, is below Baraka. He comes in charcoal, purple, silver and violet.
- **Cyber Sub-Zero** is below Sektor, in blue and in ice blue.
- **Human Smoke** is hidden: choose the box **HIDDEN**, go to Smoke, and take him with Block and Run together. His other costume has silver gloves and legs.
- **Meat** is not a fighter, but the last costume of everybody on the board. Whoever wears it keeps his name and his moves.

**To change a costume**, hold Start and press any of the six buttons. The tile turns round, and shows Smoke, Cyber Sub-Zero and Meat as they will be. A fighter of 1998 has two or three costumes before Meat comes, one of Gold's six has two. In a pair nobody is Meat, as in the 1998 game. If both players choose the same fighter in the same costume, the second one gets another.

| | Smoke | Human Smoke | Cyber Sub-Zero |
| --- | --- | --- | --- |
| Weapon | Forward, Forward, High Kick | Forward, Forward, High Kick | Down, Forward, High Kick |
| From afar | Harpoon: Back, Back, Low Punch | Spear: Back, Back, Low Punch | Ice: Down, Forward, Low Punch |
| | Fire: Down, Forward, Low Punch | Fire: Down, Forward, Low Punch | Ice bomb: Down, Back, Low Punch |
| Nearer | Teleport punch: Down, Back, High Punch | Teleport punch: Down, Back, High Punch | Slide: Low Punch, Block and Low Kick together |
| Teleport uppercut | Forward, Forward, Low Kick | | Forward, Forward, Low Kick |
| Flying grab | Down, Forward, Block, then Low Punch | | Down, Forward, Block, then Low Punch |
| Invisibility | Block and High Kick together | Block and High Kick together | |
| In the air | Throw: Block | Throw: Block | |
| Finishing moves | those of Scorpion | those of Scorpion | those of Sub-Zero |

The bomb freezes whoever is near when it goes off. The pause menu has a page for each of them.

![Meat and Cyber Sub-Zero before a match of two](screenshots/our-fighters-meat.png)

They have no story and no ending.

## Plates and oil

Two more things that Coda made for OpenMKGold, for the four cyborgs: Cyrax, Sektor, Smoke and Cyber Sub-Zero.

![Smoke's harpoon has hit Cyrax, who loses oil](screenshots/gold-fighters-oil.png)

- **Plates on the chest.** When a cyborg fires something from his chest, two plates open there, and a short barrel comes out between them. That goes for Cyrax's net and bombs, Sektor's rockets, Smoke's harpoon and Cyber Sub-Zero's bomb, and for one finishing move each of Cyrax's and Sektor's. In Gold it all comes out of a closed chest.
- **Black oil.** Cyborgs bleed oil. Whoever fights them still bleeds blood, and so do human Smoke and Meat. If you would rather have red blood everywhere, change **CYBORG BLOOD**, below GOLD'S FIGHTERS, to RED, or write `cyborg_oil = 0` under `[play]` in the settings. **BLOOD**, the option of 1998, turns off both.

## What is different from Gold

- The rules are those of the 1998 game: how much a blow takes off, how the computer decides, when a round is over.
- **GROUP**, the box that lets chance choose among some of the fighters, stays with the fifteen. RANDOM may bring any of them.
- **Shinnok** can't take the shape of one of the new ones. In Gold he has five more moves for that.
- **Randper Kombat**, the kode with which the fighters turn into others, turns nobody into one of them.

## How it works

Both programs come from the arcade's, and go the same way: the same routines, the same scripts for the moves, the same tables with a row for each character. The PC version's tables end with character 17, Gold's with 23.

- **What everybody does** is the PC version's. The six use the same routines as all others.
- **What only they have** are some 240 routines, for their special moves, weapons and finishing moves. They come from [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold)'s port, where they agree with Gold's program call by call, and stand at the end of the file for their kind ([`shots.cpp`](../src/port/shots.cpp), [`specials.cpp`](../src/port/specials.cpp) and so on). They are called by the address that they have in Gold, without its first byte.
- **What these need**, scripts, animations, blows, lists of buttons and rows of the tables, is read from Gold's program, `1ST_READ.BIN`, when the option is turned on ([`roster.cpp`](../src/port/roster.cpp)). It has a place of its own in the game's memory, always at the same distance from where it is on the Dreamcast. What is different is changed on the way: Gold has floating-point numbers, and its angles are written in another way. [`roster_tables.h`](../src/port/roster_tables.h) says what lies where.
- **Models, voices and films** come from Gold's files. [file-formats.md](file-formats.md#mortal-kombat-golds-models) describes them.
- **Smoke, Cyber Sub-Zero and human Smoke** are three more numbers after Gold's. Where a table has no row for them, they have that of Scorpion or Sub-Zero. What is their own is put together in Gold's format, in a place right below Gold's data ([`ours.cpp`](../src/port/ours.cpp)): Sektor's or Sub-Zero's body with another texture file, lists of buttons, the harpoon and its script, the bomb. The files behind that are made from the disc's when they are wanted ([`omk4_gold_ours.c`](../src/core/omk4_gold_ours.c)): other colours for armour and cloth, portraits, names from the letters of others, a picture of Meat, the fork and its coiled rope, and the announcer's "Smoke" and "Cyber Sub-Zero", cut from what he says of others.
- **The plates** are made with a cyborg's body when it is read: 16 more meshes behind its own, each of them a little farther open. Which one is drawn goes by the picture of his movement. The game itself knows nothing of it.
- **For the oil**, the renderer makes the game's pictures of blood black. They are the same for everybody, and the game does not remember whom they come from. So OpenMK4 writes it into two bits of an object's flags that the 1998 program does not use, and hands it on to whatever flies off him ([`ours.cpp`](../src/port/ours.cpp)). What has no such note is the loser's.

One rule of Gold's was needed for the six alone. In a throw, one command waits until the thrower is at a certain picture of his movement. In Gold it is enough if either of the two is (`0x8C0E02C0`; `0x0045BB60` on the PC). Baraka's never gets as far as his script says, and without that he held on to his opponent for ever.

## What was checked

- **Each move, blow, throw and finishing move** has been looked at, picture by picture.
- **The computer against itself:** each of the six against all 21, and each of the fifteen against the six, 216 matches of up to 9,000 frames. **Finishing moves:** both of each of the six on all 21, and both of each of the fifteen on the six.
- **Random buttons and random menus:** more than 500 sessions, most of them of 150,000 frames, almost 300 hours of play, with this option alone and with all of them, some in which the options kept changing, and some with Kombat Kodes on. In the last 300 or so a guard was on the addresses that the 1998 program does not have, and another one told when somebody was stuck or had left the arena. What they found has been [mended](port.md#where-the-1998-program-stops), and in the last 220, with our three, they found nothing.
- **Ours:** the computer against itself, each of the three against everybody, 141 matches of 12,000 frames, and as many shorter ones with all options on. All of their finishing moves on everybody, and everybody's on them, 282 in all. The guard found nothing there. Every move and finishing move has been looked at, and done with its buttons.
- **Plates and oil:** every finishing move of all 26 on Cyrax and Sektor, those of seven fighters on Smoke and Cyber Sub-Zero, and 48 sessions of random buttons, 60,000 frames each, with a watch on blood that is red although a cyborg takes part. What it still finds in a fight is a human's. With red blood chosen, 26 fights went as they had gone before there were plates and oil, and 25 of them ended with the very same picture. In the other one Cyber Sub-Zero's plates were open. The guard found nothing in 24 more sessions, 104 matches of the computer against itself and everybody's finishing moves on the four. Whose blood it is and how far the plates are open has [a test](../tests/port/test_roster.cpp) that needs no disc.
- **A damaged disc** does no harm: what is made for ours was made 1,500 times from files with wrong or missing bytes, and the bodies with their plates 600 times.
- **With the option off**, the pictures are the same as before, and the [comparison with the original](port.md#how-it-is-checked) agrees.

Nobody has played it at a real PC yet.
