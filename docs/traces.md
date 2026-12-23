# Original traces (M6)

Observation traces recorded from the unmodified 1998 CD build of `MK4.EXE`
(SHA-256 `45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5`,
image base `0x00400000`) through the `dsound.dll` hook
([src/hook/trace.c](../src/hook/trace.c)). No gameplay functions are replaced
during M6 recording — the hook only observes `GameLogicStep` (`0x004B1BE0`)
after each tick and optionally drives deterministic virtual-key schedules
through the `GetAsyncKeyState` IAT slot (`0x004D01C0`).

## CD-build state addresses (re-derived from binary + live diffs)

All addresses below are CD-build VAs re-derived directly from disassembly of
`45791cdf…40f5` and cross-checked against live fight memory dumps (frames
850, 1050 and 1180 of the Arcade run) — none were copied from mk4decomp's
unshifted addresses:

| Column | CD VA / derivation | Evidence |
| --- | --- | --- |
| `frame` | `0x007AD810` (`g_frameCounter`) | Incremented at entry of `GameLogicStep` (`0x004B1BE0`: `mov ecx, [0x7ad810]; inc ecx; mov [0x7ad810], ecx`). |
| `fight_tick` | `0x00538418` (`g_gtFightTickCounter`) | Incremented inside `GameTick` (`0x0041FDFB`: `incl 0x538418`) when `g_gameMode == 0`. |
| `timer` | `0x00538698` (`g_roundTimer`) | 6 code references (`0x00421B99`..`0x0047794E`); observed counting `99 -> 94` (Arcade) and `99 -> 91` (Versus), matching the HUD timer. |
| `game_state` | `0x00AB226C` (`g_gameState`) | Read at entry of `GameStateMachine` (`0x004B5740`: `mov ecx, [0xab226c]`). |
| `game_mode` | `0x00541780` (`g_gameMode`) | Checked at entry of `GameTick` (`0x0041FD70`: `mov eax, [0x541780]`; `0` = active fight / attract, nonzero = modal transition). |
| `in_a4`, `in_a8`, `in_b0` | `0x004D30A4`, `0x004D30A8`, `0x004D30B0` | Active-low per-player action accumulators cleared and inverted by `Input_TickPlayers` (`0x004B4C70`); action-bit table at `0x004F2DB0`, default VK table at `0x004F2690`. |
| `p1_hp` | `0x0053865C` | 16.16 fixed-point health (`0x10000` = 65,536 = 100%). 19 code refs paired with `0x00535EAC` (`0x0040332D`, `0x004205CA`, `0x0042152B`, `0x00422691`…). Verified live: `65536 -> 58328` (89.0%) matched Kai's HUD bar in frame capture. |
| `p2_hp` | `0x00535EAC` | 16.16 fixed-point health (`0x10000` = 100%). 17 paired code refs (`0x00403328`, `0x004205D4`, `0x00421569`, `0x004226D1`…). Verified live: `65536 -> 62260` (95.0%) matched Scorpion's HUD bar. |
| `p1_x`, `p1_y`, `p1_z`, `p1_anim` | `(*(u32*)0x005360D8 << 2)` + `0x54`/`0x58`/`0x5C`/`0x28` | `g_player1NodeIdx` (`0x005360D8`, read in `GameTick` at `0x0041FE90`); 16.16 fixed-point XYZ and animation frame index (`+0x28`). |
| `p2_x`, `p2_y`, `p2_z`, `p2_anim` | `(*(u32*)0x005360DC << 2)` + `0x54`/`0x58`/`0x5C`/`0x28` | `g_player2NodeIdx` (`0x005360DC`, read in `GameTick` at `0x0041FF00`). |
| `p1_move_fn`, `p2_move_fn` | `(*(u32*)0x00535FBC << 2) + 0x08`, `(*(u32*)0x00535FB8 << 2) + 0x08` | Combat task-FSM probe nodes (`0x00535FBC` / `0x00535FB8`, read in `GameTick` at `0x0041FEB8` / `0x0041FF1A`). `+0x08` holds the active CD-build move/task handler VA (e.g. `0x00429520`, `0x00438A00`, `0x0045FAB0`). |

Notes and open items:

- **`g_player1State` (`0x00538360`) / `g_player2State` (`0x00538680`)** remain `0`
  throughout live round-1 combat in this build; live memory diffing pinned the
  actual 16.16 health scalars to `0x0053865C` (P1) and `0x00535EAC` (P2)
  instead.
- **The two move columns are swapped.** The process at `0x00535FB8` is fighter
  1's and the one at `0x00535FBC` fighter 2's: at frame 1000 of the `arcade`
  fight, the first has `0x0014893C` in its AR6 (`+0x2C`), the object that
  `0x005360D8` points to, and the second `0x0014895D`, that of `0x005360DC`. So
  `p1_move_fn` is what fighter 2 is doing, and the other way round. The columns
  stay as they are, because the recorded traces and their hashes have them so.
- **Move handler VA (`+0x08` on `0x00535FBC`/`0x00535FB8`)**: confirmed to
  change across stances, movement, attacks and hitstun (10–17 distinct CD
  `.text` addresses per fighter per round); exact per-address move names are
  still to be catalogued from `symbols/mk4_cd.csv`.

## Recording command

```sh
python3 -B tools/record_original_traces.py \
    --install E:\OpenMK4-work\install \
    --cue "E:\OpenMK4-work\cd\image\Mortal Kombat 4 (USA).cue" \
    --out-dir E:\OpenMK4-work\traces \
    --scenario all
```

The lab of `tools/port` ([port.md](port.md#how-it-is-checked)) plays the same two
scenarios on Linux, without Windows, to the same traces, line ends apart:
`python3 -B tools/port check GAME --work FOLDER` starts with that.

`tools/record_original_traces.py` checks `MK4.EXE`'s SHA-256 read-only before
launch, sets `OMK4_CD_CUE`, `OMK4_TRACE_OUT`, `OMK4_INPUT_SCRIPT` and
`OMK4_STOP_FRAME`, and writes numeric TSVs outside the checkout.

## Recorded scenarios (16 December 2026, CD build, Renderer 4)

| Scenario | Frames | Active fight | Timer | P1 HP | P1 X (16.16) | P1 moves | P2 HP | P2 X (16.16) | P2 moves | P1/P2 input frames | Trace SHA-256 |
| --- | ---: | ---: | --- | --- | --- | ---: | --- | --- | ---: | --- | --- |
| `arcade` | 1,200 | 376 (`825..1200`) | `99 -> 94` | `65536 -> 58328` | `[-98419, -30148]` | 10 | `65536 -> 62260` | `[25563, 85196]` | 13 | `241 / 0` | `bf5ff83130e25c49…` |
| `versus` | 1,750 | 476 (`1275..1750`) | `99 -> 91` | `65536 -> 57017` | `[-85196, -2624]` | 17 | `65536 -> 58983` | `[22284, 85196]` | 15 | `252 / 213` | `08ed60cb7a4e948c…` |

Screenshot of the scripted `arcade` run (Kai vs Scorpion, Renderer 4 320×240
windowed software renderer, captured live via `PrintWindow` from the running
original with only the M5/M6 observation hook active):

![CD MK4.EXE arcade fight capture](screenshots/arcade-fight-cd.png)

## Determinism note

Because the original engine's wall-clock pacing in `MainLoopStep`
(`0x004B1C60`) and the background ECM movie decoder thread (`ECM_PlayThread`)
run on host wall time while `GetAsyncKeyState` is polled per frame, frame
counts during intro skip are deterministic for the scripted ranges (`190-200`,
`245-260`, `290-305`) and fight-state transitions match across runs; full
bit-exact repeatability across M7 shadow/active runs should be checked on the
fight columns and replacement mismatch counters rather than assuming
wall-clock thread timing cannot drift by a tick.
