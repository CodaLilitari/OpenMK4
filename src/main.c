/*
 * OpenMK4 — Standalone 64-bit Mortal Kombat 4 Engine Entry Point
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "game/omk4_game.h"

#include <stdio.h>

#if defined(_WIN32)
/* Hint Windows NVIDIA Optimus / AMD Switchable Graphics drivers to always
 * select the discrete high-performance GPU (e.g. NVIDIA GeForce RTX 5070 Ti). */
#if defined(_MSC_VER)
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001UL;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#else
__attribute__((dllexport)) unsigned long NvOptimusEnablement = 0x00000001UL;
__attribute__((dllexport)) int AmdPowerXpressRequestHighPerformance = 1;
#endif
#endif

int main(int argc, char **argv)
{
    Omk4GameLaunchOpts opts;
    int parse_rc = omk4_game_parse_cli(&opts, argc, argv);
    if (parse_rc > 0) {
        return 0; /* --help printed */
    }
    if (parse_rc < 0) {
        return 1;
    }

    Omk4Game *game = omk4_game_create(&opts);
    if (!game) {
        fprintf(stderr, "openmk4: initialization failed\n");
        return 1;
    }

    int rc = omk4_game_run(game);
    omk4_game_destroy(game);
    return rc;
}
