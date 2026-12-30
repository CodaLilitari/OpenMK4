# The port: the game's own code in C++

Started 23 December 2026. [`src/port/`](../src/port) holds routines of `MK4.EXE` (the 1998 CD build, SHA-256 `45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5`), rewritten by hand and compared with the original call by call. This page is for anyone who works on it: what is there, what the game's code is like, how a routine is replaced, and how it is checked.

**What it is for.** The port is the game itself: the scripts its moves are written in, what a blow does, what may follow what, how the computer thinks, what a scene looks like, and everything from the title to the credits. [The engine plays it](#in-the-engine) when the CD's `MK4.EXE` lies beside `FILESYS.DAT`. The fight that the engine had before (`src/game/omk4_sim.c`) is of its own making. It looks like Mortal Kombat 4, but does not play by its rules, and is only there for players without that file, and for online play until the port can do that.

## What is there

**4,233 routines.** 4,137 of them are all of the code that MK4 took over from the arcade game: 667,594 of its 668,090 bytes. The two that are missing are a helper for unpacking animations, which has become part of its caller, and a place that the original jumps to inside another routine. The other 96 are the PC version's own: how it draws, reads models, unpacks animations and keeps its settings. `python3 -B tools/port coverage GAME` counts again.

| Files in `src/port/` | What they do | Routines |
| --- | --- | ---: |
| `process.cpp`, `lists.cpp`, `heap.cpp`, `stack.cpp` | The scheduler's processes, linked lists, memory blocks, the arcade's software stack | 64 |
| `objects.cpp`, `animation.cpp`, `playing.cpp` | Objects and their parts, animations, and playing one while a move waits for it | 196 |
| `vectors.cpp`, `chance.cpp` | Angles, vectors, rotations, and random numbers | 41 |
| `particles.cpp`, `projectiles.cpp`, `hits.cpp`, `lights.cpp` | Sparks and dust, projectiles, blood, the glow of explosions | 52 |
| `effects.cpp`, `effects_moves.cpp`, `explosion.cpp` | Fire, smoke, rings, lightning, acid, and a man blown to pieces | 195 |
| `camera.cpp`, `ring.cpp`, `scene.cpp` | What the camera is made of, how the two stand to each other and the edge of the arena, clearing a scene | 45 |
| `camera_work.cpp` | Where the camera goes: following the fight, the views before it, the curves in a finishing scene | 62 |
| `match.cpp`, `buttons.cpp`, `sounds.cpp` | Who fights and which round it is, what a button starts, which sound plays when | 147 |
| `moves.cpp`, `blows.cpp` | The scripts moves are written in, and what happens when a blow lands | 156 |
| `fighters.cpp`, `stances.cpp`, `states.cpp`, `air.cpp`, `throws.cpp` | What a fighter does himself | 534 |
| `reactions.cpp` | What is done to him: the reactions to blows, blocking, falling, getting up | 350 |
| `specials.cpp`, `goro.cpp`, `own_moves.cpp` | The characters' special moves, what only Goro does, and states that only some have a use for | 278 |
| `shots.cpp` | Everything that is thrown or shot | 146 |
| `weapons.cpp` | Taking a weapon out, losing it, picking it up, and the blows with each | 106 |
| `drone.cpp`, `thinking.cpp`, `drone_moves.cpp`, `answers.cpp` | The fighter the computer plays: what he sees, what he is up to, and how he answers each move | 299 |
| `fatalities.cpp`, `finish_parts.cpp`, `scenes.cpp` | How a match ends: win poses, the first fatalities, and what a scene is made of | 277 |
| `second_fatalities.cpp`, `seconds1.cpp`–`seconds8.cpp` | The second fatalities, the fan and the spikes | 521 |
| `last_foe.cpp`, `places.cpp` | The end of the last opponent, and the places for models that are read during a fight | 35 |
| `tick.cpp`, `rounds.cpp`, `results.cpp`, `messages.cpp` | A frame of the game; the course of a match from the first round to the last; the words on the screen | 72 |
| `bars.cpp`, `hit_displays.cpp`, `texts.cpp` | Health, clock and rounds won, rows of blows, and how a text is made of letters | 33 |
| `arenas.cpp`, `looks.cpp` | What moves in the arenas, and the costumes | 52 |
| `kodes.cpp`, `start_buttons.cpp`, `button_repeat.cpp`, `practice_keys.cpp` | Kombat Kodes, joining with a button, and buttons that repeat | 77 |
| `choosing.cpp`, `selection.cpp`, `versus.cpp` | Choosing a character, and the screen before a match of two players | 110 |
| `ladder.cpp`, `continues.cpp` | The towers of the arcade mode, and what comes after a match: the fall, the countdown, the next one | 67 |
| `endurance.cpp`, `teams.cpp`, `tournament.cpp` | Endurance, teams and tournaments | 44 |
| `front.cpp`, `attract.cpp`, `credits.cpp`, `theatre.cpp`, `best.cpp` | Opening, title, what is shown while nobody plays, the makers, the theatre, the best players | 79 |
| `menus.cpp`, `options.cpp`, `pause.cpp` | The menus, practice, the cheats, and the pause | 98 |
| `turns.cpp` | How each part of an object is turned and where it is, in whole numbers | 29 |
| `drawing.cpp` | What a scene is on the screen: from the lists of objects to a list of triangles | 42 |
| `memory.cpp`, `unpacking.cpp` | Models and their pages of textures, and the frames of the animations | 21 |
| `start.cpp`, `settings.cpp` | What is done once, what is done for each frame, and what is kept from one day to the next | 5 |
| `game.h`, `port.h` and a few more | The game's structures; its registers, its memory and its numbers | |
| `outside.h` | [What the port asks for](#what-the-port-asks-for) | |
| `engine.cpp`, `engine.h` | The port as a part of the engine: a memory of its own, and answers to what it asks for | |
| `install.cpp`, `install.h`, `outside_exe.cpp` | The port inside of MK4.EXE: it takes the place of the original's code, and the original answers | |
| `extras.cpp`, `extras.h` | [What OpenMK4 adds](#what-openmk4-adds), each with a switch of its own | |
| `gold.cpp`, `gold.h` | [The Dreamcast game's graphics](dreamcast-graphics.md): which of Gold's meshes stands for which of these, and its arenas. Only in the engine's build | |
| `roster.cpp`, `roster.h`, `roster_tables.h`, `wings.cpp`, `ours.cpp` | [Gold's fighters](gold-fighters.md): how their data gets from Gold's program into the game's memory, their places on the board, and Smoke, Cyber Sub-Zero, human Smoke and Meat, plates and oil. Only in the engine's build | |

Not ported is what only Windows needs: the window, its menus, films, sound cards, three ways to get triangles onto a screen, and the C library.

**Where it comes from.** Mortal Kombat 4 for the PC and Mortal Kombat Gold for the Dreamcast were both translated from the arcade game's assembly, routine by routine. [OpenMKGold](https://github.com/CodaLilitari/OpenMKGold) has [rewritten all of Gold's](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/port.md) (Red and Coda, 22 to 28 December 2026). Its C became the first version of most of this, and the comparison with the original showed [where the two games differ](#where-pc-and-gold-differ). What Gold does not have was written from the original alone. Work on one of the two games is most of the work for the other.

## What the game's code is like

It still works the arcade's way:

- **Registers are memory.** Values pass from routine to routine in the arcade CPU's registers (a TMS320C32), which are words at fixed addresses.
- **Pointers count words**: `address / 4`. The port calls such a pointer a `ref`.
- **Numbers have 16 bits before the point and 16 behind it.** Products and constants are cut off, never rounded. The port's `fixed` does the same, and `0.2_f` is a constant.
- **Everything is a process.** A fighter's move, a flame and a menu are each one of up to 64 processes. Every frame, each one whose wait is over gets a turn, which ends when it sets `LEAVE`. Its routine then starts again from the top on the next turn and goes on at the step it noted down.

| Address | In `src/port/` | Arcade register, and what it holds |
| --- | --- | --- |
| `0x0053FFC4`–`FFE0` | `AR0`–`AR7` | Pointers. `AR7` is the running process, `AR6` mostly its object. |
| `0x0053FFEC`–`0x00540008` | `R0`–`R7`, `F0`–`F7` | Values, whole or with a fraction |
| `0x0053FDEC` | `LEAVE` | Set when the running process gives up the CPU. Every routine on the way out returns at once. |
| `0x0054000C` | `FLAGS` | Status: `CARRY` 1, `ZERO` 4 |
| `0x004D37AC` | `SP` | Software stack pointer. The stack, `0x005360E8`–`0x005380E8`, grows upwards. |
| `0x00533DC8`, `0x00533DD0` | `IR0`, `IR1` | Index registers |
| `0x0053812C` | | Repeat counter. The port has none: no routine uses the count that another has left. |

mk4decomp's notes call several of these something else (`g_walkCallback` is R0, `g_framePauseFlag` is `LEAVE`), so read them with this table beside you.

| Address | What |
| --- | --- |
| `0x0053C2E8` | The 64 processes, 232 bytes each (`struct process` in [`game.h`](../src/port/game.h)). `0x00528ABC` points to the first one to run. |
| `0x0041F570` | Runs them all. `0x0041FD70` is the frame's logic around it. |
| `0x0053FE04`–`FE1C` | The lists objects are drawn from. `0x0053FE20`: those that move by themselves. |
| `0x005360D8`, `0x005360DC` | The two fighters' objects. `0x00535FB8` and `0x00535FBC` are their processes. |
| `0x004D30A4`, `0x004D30A8`, `0x004D30B0` | What the players press, a bit for each button, 0 while it is held |
| `0x004D3100`, `0x004D3104` | The state of the random numbers |
| `0x0045F640` | `do_move`: begins a move by its number. The upper half of the number is a bit for the list. |
| `0x004E9EE0`, `0x004F0810`, `0x004EB8F8`, `0x004E9FF0`, `0x004E2C78` | The lists of moves (bits 1, 2, 4, 8 and 32) |
| `0x004ED4D0` | The reactions to a blow, 216 of them |
| `0x004F11D8` | Names of the 18 characters, in the order of their numbers |

How [a move](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/port.md#how-a-move-works) and [a fatality](https://github.com/CodaLilitari/OpenMKGold/blob/main/docs/port.md#how-a-fatality-works) work is explained on OpenMKGold's page. All of it holds here.

## Where PC and Gold differ

Found by comparing, each at the address given.

**The fight**

- **Characters.** MK4 has 18. Kitana (16) borrows Sonya's moves and throws and Reptile's voice (`0x0048A040`), Noob Saibot (17) Reiko's moves and Sub-Zero's throws.
- **Weapons** are objects of the kinds 96 to 111. In Gold they are 208 and up.
- **Particles.** A new cloud has half as many as asked for, if that is more than two (`0x0049D070`), and a burst takes a third first (`0x0049D930`). Gold makes them all.
- **Angles of animated parts** are whole numbers, 4,096 to a turn (`0x00407C00`). Those of all others are radians.
- **Tables instead of values.** Where Gold hands over two or three numbers, many PC routines get the address of a small table, and leave `AR3`, `AR0` or `AR4` just behind it.
- **An uppercut can end the match in three ways** (`0x0046CD20`: `0x005416B8`, `0x005416BC`, `0x005416C0`). Gold's low punch has a check of that kind too, MK4's has not (`0x0046DCF0`).
- **`allow_if_held`** (`0x0045F300`) also says yes while `0x00540440` is set. The routines that ask for a fatality's buttons copy that from `0x00541A00`, one of the [cheats](#where-pc-and-gold-differ) that the PC version has.
- **When the next man of a pair comes in** (`0x004694B0`), a picture asks for patience while the disc is read, and everything else stands still (`0x004AA830`). Gold reads without one.

**The finishing moves**

- **Kitana and Noob Saibot have none of their own.** Kitana does Sonya's, Noob Saibot Reiko's (`0x0043BDC0`, `0x00467D30`). In Gold, Kitana has both.
- **Both fighters are read from the disc again** before one (`0x0048BCE0`, which only works while the byte `0x0054169C` is set). They have memory of their own. Gold keeps them in the four places for models that a scene also uses.
- **The scenes' tables are filled in only then.** The 1998 program can't store the address of its own data as a word address, so it has lists of places and addresses that it goes through (`0x0041FCC0`). The list for the scenes, 301 entries at `0x004DC3F8`, waits for the first finishing move (`0x0041FCF0`). All others are gone through at the start.

**Around the fight**

- **The Skull is still in there**, an arena that Gold does not have. It is number 10 in every table that goes by the arena: the scene (`0x004E0948`), the music (`0x004DDD18`), the radius of the ground (`0x004DDD48`) and the name (`0x004F11A0`). But the game goes from 9 back to 0 (`0x00422070`, and `0x004A3080` and `0x004A30A0` in the practice menu), so nobody gets there. Its model has no floor either: with the arena's number written into memory it appears as it should, burning eyes included, but over a black ground. Three scenes from endings are left over as well ([more arenas](more-arenas.md#what-the-1998-game-has)).
- **A cheat menu.** In the practice menu, whoever holds two buttons for ten seconds on the line for the difficulty gets it (`0x004A4CD0`): all endings, and fatalities at the push of a button. It also opens Goro and Noob Saibot. In the theatre, ten seconds on the first face of the third row earn all films.
- **Goro and Noob Saibot** are otherwise earned with Shinnok and Reiko (`0x004A98A0`), Noob Saibot with a kode as well.
- **No options page.** The settings are in the window's menus. The routines of Gold's page are there, but nothing leads to it. The pause, too, is a menu of the window.
- **What is shown while nobody plays** has a title of its own (`0x00402540`) and sixteen films that take turns (`0x00404920`). The two computer players are drawn from the first twelve characters. A film gives back 10 when somebody has skipped it, but the opening asks for 9, so the next one begins all the same.
- **The ladder** has one set of five towers. The opponents' faces are drawn by the PC's own code (`0x004BA320`).
- **The shaft** after a lost match has one list of ten walls. Gold has two.
- **A picture asks for patience** before every match of a game (`0x004AA830`), while the disc is read.
- **Teams and tournaments** go through fifteen faces. Before each match of a tournament its two players press a button. The menus for both and for endurance ask whether somebody wants to go back, and the answer is always no (`0x004A1C10`).
- **A test of the makers** is left over: everybody against everybody, played by the computer, with a count of who wins (`0x004A97D0`). Nothing leads there. So are a move that nobody has the buttons for (`0x004807C0`), a row of sounds (`0x004653E0`), and a throw out of a run (`0x00437C00`).

**Numbers**

- **Products that go wrong.** Where a factor is known, the compiler sometimes made shifts and sums of the multiplication. Those have only 32 bits, so from a certain size on the result is wrong. The port has `times_constant` for them, because the game does play by those numbers.
- **Mistakes the port keeps.** `0x004094D0` copies five of the nine numbers of a rotation. `0x0049D300` puts a particle at `F0`, `F1`, `F2`, though its callers have the place in `F1`, `F2`, `F3`. `0x0049D420` lays only the first particle of a cloud down.
- **What the original forgets on its stack.** When a process gives up the CPU in the middle of a routine that has saved registers, they stay on the software stack until it is emptied (`0x004049C0`). Nothing ever reads them. The port keeps such things in variables and leaves nothing there.

## How a replacement fits in

```cpp
PORT(00409870) { list_append(AR1, AR0); }
```

This line in `lists.cpp` says that `list_append` is the game's routine at `0x00409870`. The work is an ordinary function, and the rest of the port calls it directly. `port_install` ([`install.h`](../src/port/install.h)) writes a jump at each such address in MK4.EXE's code, so that the original's callers arrive here too. Both kinds of code work on the same memory, which is why a game that is only partly ours still runs. 
It is C++20, for literals like `0.2_f`, numbers with a type of their own, and lists of routines that build themselves. No exceptions, no library beyond C's.

**There are two builds of it.** Inside of MK4.EXE, for the comparison, it has to be 32-bit, because the game's pointers are its addresses. The engine's build (`OMK4_APART`) is 64-bit. There the game's memory is one block of 20 MB (`the_memory`), and `PLACE(address)` is a place in it. The block starts out with the data of the player's own `MK4.EXE`: tables, scripts and texts. Nothing of its code is copied, let alone run. Where the game calls an address, `port_call` looks up our routine for it.

### What the port asks for

Files, sounds, films, the window: [`outside.h`](../src/port/outside.h) is all of it, 14 functions. Inside of MK4.EXE the original's routines answer (`outside_exe.cpp`), in the engine `engine.cpp` does. It works out what the game's numbers mean: which file a sound is and how loud, which track of the CD and after how many seconds it begins again, which film and up to which picture. That leaves [`engine.h`](../src/port/engine.h) for the program around it. It gives the port its files, plays what it names, hands in the buttons 60 times a second, and gets a list of triangles.

## In the engine

[`omk4_port_game.c`](../src/game/omk4_port_game.c) is that program. It plays the port when it finds the 1998 CD's `MK4.EXE`, and says so on the console when it can't. GOG's `mk4.exe` won't do yet: it was linked again, so all of its data are at other addresses.

**The picture.** The PC version draws up to 3,000 triangles over one another, the farthest first, each with a texture from one of sixteen pages (256 by 256 texels, 5 bits for a colour). It has three ways to bring them onto the screen, and the engine has three looks for them (F2):

| Look | |
| --- | --- |
| Software | 320 by 240, hard texels. The original's software renderer is the model. The pictures are alike, but not equal to the last pixel. |
| 3dfx card | 640 by 480, the calls of the original's Glide renderer: smoothed textures, and what is mixed in halves is really mixed |
| Enhanced | As many points as the window has. The port keeps each corner's place before it is rounded, and how far away it is. So nothing jitters, and textures lie in perspective. A window that is wider than 4:3 shows more of the arena on both sides. All of them go on far enough there, to 21:9 at least. The game itself does not notice. |

With the [Dreamcast graphics](dreamcast-graphics.md) on there is a second list: meshes, each with its turn, its place and its light. The engine draws them with a depth buffer. The triangles go into the same picture by how far away they are.

**The pause** and the options are menus of the 1998 window, so they had to be made again. They use the letters and the dragon from the original's own page. One line is new: the original has code to begin a match again (`0x004A4170`), but no line in its menu that leads there.

**For tests**, `openmk4 --headless --headless-frames 1000 --port-keys "350-360:31,…" --screenshot picture.png` plays by a script, in the notation of [traces.md](traces.md). 1,000 frames take less than half a second. `alone --random SEED` ([`tools/port/alone`](../tools/port/alone/alone.c), with `--with arcade` and `--with lost` for the options) presses anything at all, for as long as you like: 4.8 million frames, 22 hours of play, ended without the game asking for something that is not there.

### What OpenMK4 adds

Nothing, unless somebody turns it on (Options, NEW IN OPENMK4). The comparison runs without it.

- **[Arcade effects](arcade-effects.md)**: what the arcade machine showed and the PC version does not. Most of it hangs on a few numbers in routines that are there anyway. Steam and lanterns are processes of their own, and a process needs an address. They have free ones, `0x004CFEC0` and `0x004CFED0`, behind the original's last routine, and the comparison leaves these out. The flash is not drawn as the square it is: whatever it falls on carries a mark (`OMK4_PORT_FLASHED`), and the picture says what colour and light such things get. So they keep their places in front of and behind each other.
- **[More arenas](more-arenas.md)** come after the ten others wherever the game goes on to the next one, and practice can choose them: The Skull, which 1998 left out, a cliff and hell from the scenes for endings, and four that only Gold has. For all but The Skull `lost.cpp` puts a record together, as the game has one for each of its own.
- **The Skull** has no floor of its own. The game reads two models for an arena, but The Skull names its own twice. So the second one can be the Well's, whose ground becomes the floor. With that there are more pages of textures than the original has room for, and a fighter would lose his. The engine's build has sixteen more, which are only used when the original's fifteen are full.
- **[The Dreamcast game's graphics](dreamcast-graphics.md)**, from the player's own disc. Where the port is about to turn a mesh into triangles, `gold.cpp` looks for its twin among Gold's models, and the engine gets that one instead. The game goes on reading its own models, and whatever it takes from them is what it was. The arenas can also be those of a [prototype for the Dreamcast](dreamcast-graphics.md#finer-arenas-from-a-prototype), which has the finest pictures.
- **[Gold's fighters](gold-fighters.md)**, from the same disc: their data in a place of their own in the game's memory, their moves as routines with Gold's addresses. Smoke, Cyber Sub-Zero and human Smoke, whom no disc has, are put together from the same data, and Meat is one more costume. The plates on a cyborg's chest are only drawn. For a cyborg's oil, whatever flies off a fighter carries a note whose it is, in two bits that the 1998 program does not use.

### Where the 1998 program stops

Long sessions of random keys, with a guard on all addresses that the 1998 program does not have, found places where `MK4.EXE` ends with an error or draws rubbish. The engine's build goes on there. The build for the comparison leaves them as they are.

- **Randper Kombat**, the kode with which the fighters keep turning into others (`0x0048CA90`), reads one fighter after another and gives none back before the match is over. After about six of them the fifteen places for textures are taken, and the next ones wear whatever is on another's page. After about twenty the three megabytes for models are full, and the game ends with "Mem_Malloc()". The engine has room for twice as many. When that is full as well, those leave whom nobody looks like at the moment.
- **Nobody may turn after the round is over** or in the middle of a jump: `0x0048C500` finds out and says no in `R0`. But the caller (`0x0048C560`) looks at the zero flag, which the PC version's compiler has left out there. So somebody could turn into Raiden while he was bursting. The new body was then taken apart as well, and Raiden's sparks looked for limbs that had flown off. Here nobody turns after the round or while he bursts.
- **Raiden's sparks** (`0x00414CF0`) are parts, each with a process that moves it. When the limb goes, so does the spark, but not its process, and that goes on with a part that is somebody else's by then. Here the process ends with it.
- **Bursting twice.** With the kode for explosions both can lose at once and burst. When the round is over the kode wants them to burst again (`0x0041A370`), but there is no head any more that could fly into the camera. Here nothing happens.
- **Lists.** When there is no part with the number that is asked for, its address is 0, and what should hang on it is put on a list there (`0x00409970`). Here it is put on none.

## Adding routines

You need Linux (WSL will do) with `gcc`, `g++` and their 32-bit libraries (`g++-multilib`), Python 3.10 or newer with `capstone`, and `GAME`: a folder with `MK4.EXE` and `FILESYS.DAT` of the 1998 CD, such as its `DATA` folder or an installed game. The tools only read it. The work folder has to be outside the checkout, because what lands there is made from the game.

1. **Choose from the bottom up.** Take a routine whose calls are in the port already, or go to code you are replacing too.
2. **Look for its twin in OpenMKGold.** [Its map](https://github.com/CodaLilitari/OpenMKGold/blob/main/symbols/mkg_us_v1.006-routines.csv) has the PC address of each of Gold's routines. If Gold's port has it, carry its C over and let the comparison say what is different.
3. **Otherwise read the original**, in Ghidra or a disassembler, with [`symbols/mk4_cd.csv`](../symbols/mk4_cd.csv) and mk4decomp's notes beside you. Write down what it does, not what each instruction does: use the structures in `game.h` and give things names. No program listing or decompiler output comes into the repository.
4. **Add its `PORT` line and check it**: `python3 -B tools/port check GAME --work FOLDER --only 0046cd20,hits.cpp`. Everything together before you commit.

What the C++ has to respect:

- **Build it with `-fno-dse`** if you use GCC. A register and its upper half are often written and read as one address, and GCC (13.3 at least) then forgets writes: after `R0 = x`, `R0 >> 16` may read the old value. Clang does not need this.
- **Don't rely on the order in which operands are worked out.** GCC and Clang differ. `*place_of(x) = y{…, AR0}` reads `AR0` before `place_of` has changed it, or after, as the compiler likes. Two lines instead of one settle it. `CC=clang CXX=clang++ python3 -B tools/port check …` runs the comparison with Clang's build and finds such things.
- **Floating-point numbers have 53 bits**, as on Windows in 1998, and a product is not joined with the sum behind it (`-ffp-contract=off`). Few routines use them: the PC version's drawing does.
- **Leave what others read.** Some code goes on with values a routine left in the arcade's registers. The port's routine must leave the same there. Registers that nobody reads any more are free, and the check knows which.
- **Return at once when `LEAVE` is set** after calling something that may set it.
- **Draw as many random numbers as the original**, in the same order.
- **Let a process wait with the helpers.** `process_sleep(frames, routine, step)` gives up the CPU. `process_call(function, routine, step)` runs something that takes several frames, and the process then goes on in `routine` at that step.
- **Call what is still MK4.EXE's** through `port_call(address)`. Going on in another routine is `port_go_on`, as the very last thing.

## How it is checked

`python3 -B tools/port check GAME --work FOLDER` builds the **lab** ([`tools/port/lab`](../tools/port/lab)): a program that loads `MK4.EXE` at its own addresses inside a 32-bit Linux process and stands in for the 139 Windows functions it imports. Time is made up, so every run is the same. It needs no Windows, no screen and no emulator, and plays both fights of [traces.md](traces.md) in about two seconds. The check has four parts:

1. **The two recorded fights.** The lab plays them with the original's code and then with the port in its place. Then a small program ([`alone.c`](../tools/port/alone/alone.c)) plays them with the engine's 64-bit build of the port, without any of the original's code in the process. The trace of each has to be the one that was recorded from the unmodified game on Windows, all 1,200 and 1,750 frames of it.
2. **Call by call.** Whenever the game calls a routine the port has, the original runs first. Then the memory is put back, ours runs, and everything that either of them wrote is compared. The game goes on from the original's work, so a check never changes a run. The two fights get to a small part of the routines only, so there are **trials** too: every 50 frames, thousands of calls on what is there at the moment, with a fighter and his process, objects, parts and small numbers. In a third of them the process is one of a finishing scene, with both fighters in its own words. A routine with code that no comparison has reached yet gets more of them, with one of the two in the air, with a weapon, at another step, or with exactly the number in a field that the routine compares it with. What leads to new code is built upon. While the characters are being chosen there are no fighters. Then the trials are for that screen alone. Menus, ladder, teams and the way after a match get what they go by: a lit line and its texts, a list of those who take part, a tower. A second round then goes only to the routines that still have something left. When the original crashes, never comes back, opens a window or ends the game, the trial is given up. Files may be read: where the Windows stand-ins are in a file, and what they have of the heap, is put back and compared as the memory is.
3. **Moves.** A fighter begins one of the game's 228 moves and reactions, now and then with a weapon in his hand, and the game's logic plays on for 60 frames with random buttons. Or he becomes one of the 18 characters and begins one of the finishing moves. Those get 960 frames, in the last round of a match, so that the scene comes to its end, and what they need is read from the disc. All of it is done once by the original alone and once with the port in place, and a sum over all the memory it has changed has to be the same. Then the calls within such moves are compared one by one.
4. **Random keys.** They lead through the menus and into every kind of game, for thousands of frames. What takes a player long is there at once, now and then: a fighter with hardly any health left, a kode, the top of the ladder, a cheat. One more session goes by without any key, to see what is shown while nobody plays. Each is played once by the original and once by the port, and every ten frames a sum over all of the game's memory has to be the same, with the list of all that is drawn.

**What counts as the same.** Every word of the game's memory, and every arcade register that somebody may read afterwards. [`analyse.py`](../tools/port/analyse.py) finds out which those are. It follows all paths through the whole program, and where a call goes through a pointer, it counts every routine whose address is used anywhere. `eax` counts where a caller reads it. These may differ:

- registers that nobody reads any more, and what lies above the top of a stack;
- *private* words, which the original writes only for itself, as `analyse.py` shows for each. The port may leave one alone, but not write something else there. It leaves about 20 of them alone, most of which are the edges of the two boxes in the test whether a blow lands (`0x0048D7A0`);
- after a process has given up the CPU, the registers that the scheduler does not keep, and the stack pointer (see above);
- 4 of the 28 bytes of each entry in the list of what is to be drawn (`0x00F6F1E0`), 4 more if it is an upright rectangle, which has two corners and not three, and 2 of the 28 that belong to each of the 2,200 sounds (`0x00F8D9A0`). The original copies them from its stack without having set them.

**The result of 29 December 2026**, with four seeds, 900 trials at a time and long sessions of random keys (`--seeds 1,2,3,4 --trials 900 --wander 20000`, a quarter of an hour on two cores):

| Part | Compared | Differences |
| --- | --- | ---: |
| The two fights | all 2,950 frames, with the original's code, with the port, and with the port alone in 64 bits | 0 |
| Call by call | 508,126 calls to 4,177 routines | 0 |
| Moves | 2,160, a quarter of them finishing moves | 0 |
| Call by call within moves | 53,166 calls to 43 routines, those that still had code left to see | 0 |
| Random keys | five sessions, 100,000 frames in all | 0 |

149,047 of the 152,691 instructions of the original routines ran in one of these comparisons, 97.6%. Twenty more sessions of random keys, 400,000 frames, agreed as well.

**What no comparison has reached** has been read beside the original instead, all of it: 54 routines, and the branches in others that `unseen.txt` lists. Much of that can't happen. The PC version's compiler left the code behind tests whose answer is always the same (`0x00405420`, `0x004A1C10`). One routine ends the game (`0x004A2780`), and with two others the original itself crashes in every trial. The rest needs something that nothing has hit upon, such as a certain part of a certain model.

**Seven mistakes** had slipped through the calls and the moves. Random keys and that reading found them on 29 December:

- The next man of a pair stepped in with the wrong register, and the game crashed (`0x00420300`).
- When time ran out in a fight of pairs and nobody's partner had been used up, nobody won (`0x004218B0`).
- Fujin's second fatality went on at the wrong place of a script and stopped the game (`0x0044F670`).
- Lightning, explosions and other pictures that are added to what is behind them were drawn in a checkered pattern (`0x004BB180`).
- On screens that are drawn list by list, such as the one for choosing a fighter, two lists lay in the wrong order (`0x004B9230`).
- With the cheat for the arenas' fatalities on, each screen before a match of two players gave everybody a large head (`0x00492A90`).
- One register in the list of the best players ended up wrong, but nobody reads it (`0x00459020`).

**What this can't show.** A branch that never ran in a comparison proves nothing. The check writes the list of those into `unseen.txt`; most are for things that take more than a few changed values to set up. A trial need not make sense: now and then one overwrites a table or jumps into the middle of something, and the two then go wrong in different ways. A difference "in a trial" has to be looked at, but need not be a fault. One without these words always is.

### When something differs

`check` names the routine, its source line, the first word that differs and the registers it was called with. To look closer, run the lab itself. `python3 -B tools/port lab GAME --work FOLDER arcade` lists its options.

- **One routine:** `lab GAME --work FOLDER versus --check report.tsv --trials 600 --seed 3 --step 46cd20 steps.txt` writes the first call that differs into `steps.txt`, both ways, with the registers at every call and return on the way.
- **A move that ends otherwise:** `--moves 60 --rounds 60 --seed 3 --move 217 --port --log ours.txt` lists all calls to our routines in move 217 with a sum of the memory at each. The same with `--original` instead of `--port` gives the original's list. The first line that differs shows where they part. `--changes FILE` writes down what the move has changed in the end, and `--watch ADDRESS` tells who writes to a word.

The tests that need no game are `python3 -B tools/port test` and `tests/test_port_tools.py`.

## Next

- **The [options](game-plan.md#andreis-goals)** of 28 December are there: The Skull (and six [more arenas](more-arenas.md) since), the arcade effects, the Dreamcast game's graphics, its other characters, and OpenMKGold's additions to them (Smoke, Cyber Sub-Zero, human Smoke and Meat). All of them are off by default, and the comparison runs without them.
- **Online.** Rollback needs the game's memory kept and put back several times in a frame. With the port that is one block, but a big one.
- **GOG's `mk4.exe`**, with a table that says where each piece of its data belongs.
- **Use it in the 1998 game on Windows.** The hook DLL ([replacements](replacements.md)) could call `port_install`. It is C and built with Microsoft's compiler, which has not seen this code yet. 16 of the hook's 66 replacements stand at addresses the port has as well.
