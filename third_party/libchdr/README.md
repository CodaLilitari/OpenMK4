# libchdr, vendored

The engine reads CHD images of the player's own copy of Mortal Kombat Gold ([Dreamcast graphics](../../docs/dreamcast-graphics.md)) through [libchdr](https://github.com/rtissera/libchdr), a C library for MAME's "Compressed Hunks of Data" format. These files are an unmodified subset of upstream commit `72db197125ab29f1ef3bec4066884ec0e10851c8` (28 November 2026): what `unity.c` needs to build the reader in one translation unit. Left out: the build files, tests, the C++ FLAC decoder and the ports to small boards in `contrib/`.

| Part | Files | Licence |
|---|---|---|
| libchdr (from MAME's CHD code, Aaron Giles and Romain Tisserand) | `unity.c`, `src/`, `include/libchdr/` | BSD-3-Clause, `LICENSE.txt` |
| dr_flac (David Reid) | `include/dr_libs/dr_flac.h` | public domain or MIT-0, at the end of the file |
| LZMA SDK decoder (Igor Pavlov) | `deps/lzma-26.02/` | public domain, `deps/lzma-26.02/LICENSE` |
| miniz 3.1.2 (Rich Geldreich, RAD Game Tools, Valve Software) | `deps/miniz-3.1.2/` | MIT, `deps/miniz-3.1.2/LICENSE` |
| Zstandard decoder 1.6.0 (Meta Platforms) | `deps/zstd-1.6.0/` | BSD-3-Clause, `deps/zstd-1.6.0/LICENSE` (zstd is offered under BSD or GPL-2.0; this project takes BSD) |

libchdr carries no licence file for miniz or zstd, so `deps/miniz-3.1.2/LICENSE` and `deps/zstd-1.6.0/LICENSE` were taken from those projects at the same versions (`richgel999/miniz` tag 3.1.2, `facebook/zstd` tag v1.6.0). All of these are permissive and may be combined with this project's Apache-2.0 licence. A program that includes them must reproduce their notices in its documentation: a release does that with `LICENSE-libchdr.txt`, which is all of these licence files in one (`.github/workflows/release.yml`).

OpenMKGold's toolkit has the same files (`katana-recomp/third_party/libchdr`), and these were copied from there.

To update: copy the same files from a newer upstream commit, record the commit here, and run `ctest`: `tests/core/test_gold.c` checks the reader on a small CHD that it writes itself.
