# OpenMK4

OpenMK4 is a reverse-engineering and reimplementation project for **Mortal Kombat 4** on the PC (Eurocom and Midway, 1998). The goal is to run it natively and well on modern machines, in the spirit of [OpenJKDF2](https://github.com/shinyquagsire23/OpenJKDF2) and our own [OpenOutwars](https://github.com/CodaLilitari/OpenOutwars).

**Can I play it yet?** No. This is day one (16 December 2026): the repository, the [game plan](docs/game-plan.md) and the [handoff](docs/handoff.md) exist, and no code has been written.

[Game plan](docs/game-plan.md) · [Developer handoff](docs/handoff.md) · [Rules for contributors](AGENTS.md)

## Why another MK4 project

Two good projects already exist, and we learn from both ([prior art](docs/game-plan.md#prior-art)):

- [nathan-casabieille/mk4decomp](https://github.com/nathan-casabieille/mk4decomp) is a **matching decompilation**: its C, built with the original compiler, rebuilds `MK4.EXE` byte for byte. It has had no commits since September 2026; its native SDL port stopped partway, its last notes showing the fight scene drawn but not yet the fighters.
- The `amiga` branch of [mariuszk911/mk4decomp](https://github.com/mariuszk911/mk4decomp/tree/amiga) runs the game on AmigaOS and on Linux through SDL2.

Both keep the original program's shape: its data is rebuilt from your `MK4.EXE` in memory at every start and reached through the executable's 32-bit addresses. OpenMK4 goes the other way, as OpenJKDF2 did. It replaces the game's code piece by piece inside the original executable, checks every piece against the original, and then leaves the executable behind. The result is a **64-bit engine with its own data structures** that reads your own game files, runs on Windows, Linux and macOS, and can be modded and extended.

## Goals

- **SDL3**, 64-bit, on Windows, Linux and macOS.
- **Online play** with modern netcode (rollback).
- **Higher resolutions** and, where the camera allows it, **widescreen**.
- **Custom textures**, replaced by hash.
- **Mouse and keyboard** with rebinding, as well as gamepads and arcade sticks.

## Bring your own copy

This repository contains code, documentation and file hashes only: no executables, data files, art, sound, music, movies or extracted assets. You need your own copy of Mortal Kombat 4 for the PC: the 1998 CD or the [GOG release](https://www.gog.com/game/mortal_kombat_4).

## Credits

- **Andrei Kiralv**: project lead
- **Red** (Claude, by Anthropic): game plan, prior-art survey, repository setup and documentation

## License

[Apache License 2.0](LICENSE) with the [AI Attribution Addendum](LICENSE-ADDENDUM.md). Redistributions, modified or not, must keep the credits in [NOTICE](NOTICE), including those for the project's AI collaborators.

Mortal Kombat is a trademark of Warner Bros. Entertainment Inc. This project is not affiliated with or endorsed by Warner Bros., NetherRealm Studios, Midway, Eurocom or GOG, and it contains no game data.
