# MinGW-w64 x86_64 Windows cross-compilation toolchain for OpenMK4.
#
# Usage (core/sim/net only):
#   cmake -S . -B /tmp/openmk4-build-win64 -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake
#
# Usage (full openmk4.exe with an unpacked SDL3 MinGW dev archive):
#   cmake -S . -B /tmp/openmk4-build-win64 -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
#         -DOMK4_SDL3_PREFIX=/path/to/SDL3-devel-mingw
#
# Or with explicit SDL3 include dir + DLL/import lib:
#   cmake -S . -B /tmp/openmk4-build-win64 -G Ninja \
#         -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw64.cmake \
#         -DOMK4_SDL3_INCLUDE_DIR=/path/to/sdl3-inc \
#         -DOMK4_SDL3_LIBRARY=/path/to/SDL3.dll
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

set(CMAKE_C_COMPILER x86_64-w64-mingw32-gcc)
set(CMAKE_RC_COMPILER x86_64-w64-mingw32-windres)

set(CMAKE_FIND_ROOT_PATH /usr/x86_64-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
