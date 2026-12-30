cmake_minimum_required(VERSION 3.16)

project(OpenMK4
    VERSION 1.1.3
    DESCRIPTION "OpenMK4 - Clean-room portable 64-bit Mortal Kombat 4 engine"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(OMK4_BUILD_TESTS "Build OpenMK4 CTest suites" ON)
option(OMK4_BUILD_PLATFORM "Build SDL3 platform, OpenGL renderer, and standalone game when SDL3 is available" ON)
option(OMK4_ENABLE_VORBISFILE "Enable libvorbisfile OGG decoding in omk4_cdmusic when available" ON)
option(OMK4_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" ON)

# Guard against accidentally building inside the repository on low-space drives.
if("${CMAKE_BINARY_DIR}" STREQUAL "${CMAKE_SOURCE_DIR}")
    message(FATAL_ERROR "In-source builds are not supported. Use an out-of-tree build directory (e.g. /tmp/openmk4-build-linux).")
endif()

# Shared warning helper for all OpenMK4 targets.
function(omk4_apply_warnings target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /W4)
        target_compile_definitions(${target_name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        if(OMK4_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wstrict-prototypes
            -Wmissing-prototypes
        )
        if(OMK4_WARNINGS_AS_ERRORS)
            target_compile_options(${target_name} PRIVATE -Werror)
        endif()
    endif()
    if(MINGW)
        target_compile_definitions(${target_name} PRIVATE __USE_MINGW_ANSI_STDIO=1)
    endif()
endfunction()

# Optional explicit SDL3 paths for cross-compilation (e.g. MinGW-w64 Win64).
set(OMK4_SDL3_PREFIX "" CACHE PATH "Optional SDL3 development archive or install prefix")
set(OMK4_SDL3_INCLUDE_DIR "" CACHE PATH "Optional explicit SDL3 include directory (parent of SDL3/SDL.h)")
set(OMK4_SDL3_LIBRARY "" CACHE FILEPATH "Optional explicit SDL3 link library (libSDL3.dll.a, SDL3.lib, or SDL3.dll)")
set(OMK4_SDL3_DLL "" CACHE FILEPATH "Optional SDL3.dll to copy beside Windows executables")

# Optional pkg-config / dependency discovery.
find_package(PkgConfig QUIET)

set(OMK4_HAVE_VORBISFILE OFF)
if(OMK4_ENABLE_VORBISFILE AND PkgConfig_FOUND AND NOT CMAKE_CROSSCOMPILING)
    pkg_check_modules(VORBISFILE QUIET IMPORTED_TARGET vorbisfile)
    if(VORBISFILE_FOUND)
        set(OMK4_HAVE_VORBISFILE ON)
    endif()
endif()

# SDL3 discovery for platform/render/game targets.
set(OMK4_HAVE_SDL3 OFF)
if(OMK4_BUILD_PLATFORM)
    set(_omk4_sdl3_inc "${OMK4_SDL3_INCLUDE_DIR}")
    set(_omk4_sdl3_lib "${OMK4_SDL3_LIBRARY}")
    set(_omk4_sdl3_dll "${OMK4_SDL3_DLL}")

    if(OMK4_SDL3_PREFIX)
        foreach(_sub "x86_64-w64-mingw32" "")
            if(_sub STREQUAL "")
                set(_cand "${OMK4_SDL3_PREFIX}")
            else()
                set(_cand "${OMK4_SDL3_PREFIX}/${_sub}")
            endif()
            if(EXISTS "${_cand}/include/SDL3/SDL.h")
                set(_omk4_sdl3_inc "${_cand}/include")
                if(EXISTS "${_cand}/lib/libSDL3.dll.a")
                    set(_omk4_sdl3_lib "${_cand}/lib/libSDL3.dll.a")
                elseif(EXISTS "${_cand}/lib/x64/SDL3.lib")
                    set(_omk4_sdl3_lib "${_cand}/lib/x64/SDL3.lib")
                elseif(EXISTS "${_cand}/lib/SDL3.lib")
                    set(_omk4_sdl3_lib "${_cand}/lib/SDL3.lib")
                elseif(EXISTS "${_cand}/bin/SDL3.dll")
                    set(_omk4_sdl3_lib "${_cand}/bin/SDL3.dll")
                endif()
                if(NOT _omk4_sdl3_dll)
                    if(EXISTS "${_cand}/bin/SDL3.dll")
                        set(_omk4_sdl3_dll "${_cand}/bin/SDL3.dll")
                    elseif(EXISTS "${_cand}/lib/x64/SDL3.dll")
                        set(_omk4_sdl3_dll "${_cand}/lib/x64/SDL3.dll")
                    endif()
                endif()
                break()
            endif()
        endforeach()
    endif()

    if(_omk4_sdl3_inc AND _omk4_sdl3_lib AND EXISTS "${_omk4_sdl3_inc}/SDL3/SDL.h" AND EXISTS "${_omk4_sdl3_lib}")
        if(NOT TARGET SDL3::SDL3)
            add_library(SDL3::SDL3 INTERFACE IMPORTED)
            target_include_directories(SDL3::SDL3 SYSTEM INTERFACE "${_omk4_sdl3_inc}")
            target_link_libraries(SDL3::SDL3 INTERFACE "${_omk4_sdl3_lib}")
        endif()
        if(NOT _omk4_sdl3_dll AND _omk4_sdl3_lib MATCHES "\\.[Dd][Ll][Ll]$")
            set(_omk4_sdl3_dll "${_omk4_sdl3_lib}")
        endif()
        set(OMK4_RESOLVED_SDL3_DLL "${_omk4_sdl3_dll}")
        set(OMK4_HAVE_SDL3 ON)
    else()
        find_package(SDL3 QUIET)
        if(SDL3_FOUND AND TARGET SDL3::SDL3)
            set(OMK4_HAVE_SDL3 ON)
        elseif(PkgConfig_FOUND AND NOT CMAKE_CROSSCOMPILING)
            pkg_check_modules(SDL3_PKG QUIET IMPORTED_TARGET sdl3)
            if(SDL3_PKG_FOUND)
                if(NOT TARGET SDL3::SDL3)
                    add_library(SDL3::SDL3 INTERFACE IMPORTED)
                    target_link_libraries(SDL3::SDL3 INTERFACE PkgConfig::SDL3_PKG)
                endif()
                set(OMK4_HAVE_SDL3 ON)
            endif()
        endif()
    endif()
endif()

# ---------------------------------------------------------------------------
# libchdr (third_party/libchdr): reads .chd images of the player's copy of Mortal Kombat Gold
# ---------------------------------------------------------------------------
add_library(omk4_chdr STATIC third_party/libchdr/unity.c)
target_include_directories(omk4_chdr
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libchdr/include"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libchdr"
)
set_target_properties(omk4_chdr PROPERTIES C_EXTENSIONS ON)
if(MSVC)
    target_compile_options(omk4_chdr PRIVATE /w)
else()
    target_compile_options(omk4_chdr PRIVATE -w)
endif()

# ---------------------------------------------------------------------------
# Core static library: omk4_core (portable 64-bit C11, zero SDL/GL deps)
# ---------------------------------------------------------------------------
add_library(omk4_core STATIC
    src/core/omk4_fsys.c
    src/core/omk4_esf.c
    src/core/omk4_ecm.c
    src/core/omk4_assets.c
    src/core/omk4_config.c
    src/core/omk4_cdmusic.c
    src/core/omk4_importer.c
    src/core/omk4_gold.c
    src/core/omk4_gold_film.c
    src/core/omk4_gold_ours.c
    src/core/omk4_lost.c
    src/core/omk4_proto.c
)

target_include_directories(omk4_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/core"
)

target_link_libraries(omk4_core PRIVATE omk4_chdr)
if(NOT WIN32)
    target_link_libraries(omk4_core PUBLIC m)
endif()

if(OMK4_HAVE_VORBISFILE)
    target_compile_definitions(omk4_core PRIVATE OMK4_HAVE_VORBISFILE=1)
    target_link_libraries(omk4_core PUBLIC PkgConfig::VORBISFILE)
endif()

omk4_apply_warnings(omk4_core)

# ---------------------------------------------------------------------------
# Modular subdirectories (conditionally included so sibling workers never
# need to modify root CMakeLists.txt)
# ---------------------------------------------------------------------------
if(OMK4_HAVE_SDL3 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/CMakeLists.txt")
    add_subdirectory(src/platform)
endif()

if(OMK4_HAVE_SDL3 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/render/CMakeLists.txt")
    add_subdirectory(src/render)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/net/CMakeLists.txt")
    add_subdirectory(src/net)
endif()

add_subdirectory(src/port)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/game/CMakeLists.txt")
    add_subdirectory(src/game)
endif()

# Fallback standalone executable definition if src/main.c exists and
# src/game/CMakeLists.txt did not already define the `openmk4` target.
if(NOT TARGET openmk4
   AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/main.c"
   AND TARGET omk4_game
   AND TARGET omk4_render
   AND TARGET omk4_platform
   AND TARGET omk4_net)
    add_executable(openmk4 src/main.c)
    target_link_libraries(openmk4 PRIVATE
        omk4_game
        omk4_port
        omk4_net
        omk4_render
        omk4_platform
        omk4_core
    )
    omk4_apply_warnings(openmk4)
endif()

# Copy SDL3.dll alongside openmk4.exe on Windows when an explicit DLL path was resolved.
if(WIN32 AND TARGET openmk4 AND OMK4_RESOLVED_SDL3_DLL AND EXISTS "${OMK4_RESOLVED_SDL3_DLL}")
    add_custom_target(omk4_copy_sdl3_dll ALL
        DEPENDS openmk4
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${OMK4_RESOLVED_SDL3_DLL}"
            "$<TARGET_FILE_DIR:openmk4>/SDL3.dll"
        COMMENT "Copying SDL3.dll beside openmk4.exe"
    )
endif()

# ---------------------------------------------------------------------------
# CTest suites
# ---------------------------------------------------------------------------
if(OMK4_BUILD_TESTS)
    include(CTest)
    enable_testing()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/core/CMakeLists.txt")
        add_subdirectory(tests/core)
    endif()

    if(OMK4_HAVE_SDL3 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/render/CMakeLists.txt")
        add_subdirectory(tests/render)
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/port/CMakeLists.txt")
        add_subdirectory(tests/port)
    endif()

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/game/CMakeLists.txt")
        add_subdirectory(tests/game)
    endif()
endif()
