/*
 * OpenMK4 — Standalone 64-bit Mortal Kombat 4 Engine Entry Point
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "game/omk4_game.h"

#include <stdio.h>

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
