# Working on OpenMK4

These rules apply to human contributors and AI agents alike.

Where the work stands and what to pick up next: [docs/handoff.md](docs/handoff.md). The plan: [docs/game-plan.md](docs/game-plan.md).

## Direction: OpenJKDF2-style

Andrei set this on 16 December 2026: our own reimplementation, in the style of OpenJKDF2 and OpenOutwars, learning from the existing MK4 decompilation rather than forking it. Keep the original game running while its code is replaced piece by piece in C, check each piece against the original, then leave the original executable behind for a 64-bit engine with its own data structures. Byte-matching the 1998 compiler is not a goal.

## Never commit game files

No executables or DLLs from the game or from GOG, no data files (`FILESYS.DAT`, `*.ECM` and the rest), no CD audio, movies, voices or extracted assets, and nothing converted from them (a texture saved as a PNG is still the texture). Short recordings attached to the README or a pull request (uploaded to GitHub, not committed) are fine. Code, documentation, hashes, addresses, short identifying strings and numeric tables reimplemented from `MK4.EXE` are fine. Where the engine can, read what the game shows from the player's own files at run time instead of copying it. `.gitignore` blocks the common extensions, but check what you stage anyway.

## Learning from other projects

- **[mk4decomp](https://github.com/nathan-casabieille/mk4decomp)** (Nathan Casabieille) and **[the Amiga fork](https://github.com/mariuszk911/mk4decomp/tree/amiga)** are MIT-licensed for their own work. Their names, structure layouts and notes may guide ours. Code adapted from either keeps its copyright notice: add it to `NOTICE` and say in the commit which file it came from. Prefer writing our own from what their notes explain.
- **[open-mk4](https://github.com/corepunch/open-mk4)** states no licence: read it, but take no code from it.
- No code from Midway's, Eurocom's or Microsoft's kits, and none from copyleft projects, unless Andrei decides otherwise for a separate tool.

## Addresses

Settled once the reference executable is chosen ([handoff](docs/handoff.md)). Until then, and after:

- Plain addresses will be virtual addresses in the reference `MK4.EXE` (image base `0x400000`), named with its SHA-256 the first time a document uses them.
- Prefix addresses in any other build with the build's short name (`gog:0x00401000`).
- Give file offsets only when they are needed, and label them as file offsets.

## Symbols

`symbols/` will hold the shared record of names and findings, in the format OpenOutwars uses, one row per function or global, each marked `confirmed`, `likely` or `guess`. A name taken from mk4decomp says so in its notes column. Update the map in the same commit as the docs that explain it.

## Evidence

Every claim in `docs/` should point at something checkable: an address, a string, a hash, a file, a trace or a source link. Mark guesses as guesses. When something turns out wrong, correct the doc rather than adding a contradicting note.

## Code

- MK4.EXE was built with Microsoft Visual C++ 5.0 (per mk4decomp). Most functions use the standard `__cdecl` and `__stdcall` conventions, but some, in the software rasterizer and the fight state machine, pass arguments in registers. Hooks for those need assembly thunks.
- Python tools target Python 3.10+ and prefer the standard library; name any extra dependency at the top of the script.
- Tools that read game files must be read-only.

## Credits

Add yourself to the Credits section of `README.md` when you contribute. AI collaborators also go in `NOTICE`, whose credits the license addendum protects (`LICENSE-ADDENDUM.md`).
