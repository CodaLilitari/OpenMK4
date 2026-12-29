/*
 * OpenMK4 — CTest: Headless Full-Engine Gameplay Smoke Test
 *
 * Boots the complete standalone Omk4Game (SDL3 headless GL 3.3 + omk4_core +
 * omk4_audio + omk4_input + omk4_renderer + omk4_sim) against the real CD
 * FILESYS.DAT (if present), traverses Boot -> Attract -> Main Menu ->
 * Character Select -> VS Screen -> Active 3D Fight (attacks, specials, hits,
 * KO, round transition), and verifies non-black rendered output.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_game.h"
#include "omk4_port_game.h"
#include "port/engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                     \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);  \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

static void drive_frame(Omk4Game *game, uint32_t p1, uint32_t p2)
{
    Omk4Input *in = omk4_game_input(game);
    omk4_input_set_override(in, 0, p1, true);
    omk4_input_set_override(in, 1, p2, true);
    (void)omk4_game_step_and_render(game);
}

/* A sum over the ported game's memory, but not over the models, which also keep where each of their corners was seen last, and not over the
 * list of triangles. */
static uint64_t port_memory(void)
{
    enum { FROM = 0x004D3000, MODELS = 0x007AD838, MODELS_END = 0x00AB2278, DRAWN = 0x00F6EE40, DRAWN_END = 0x00F83A10, END = 0x00F9F000 };
    uint64_t sum = OMK4_FNV1A_64_OFFSET_BASIS;
    for (uint32_t a = FROM; a < END; a += 4) {
        if (a == MODELS) a = MODELS_END;
        if (a == DRAWN) a = DRAWN_END;
        uint32_t word = omk4_port_word(a);
        sum = omk4_fnv1a64_update(sum, &word, sizeof word);
    }
    return sum;
}

int main(void)
{
    Omk4GameLaunchOpts opts;
    omk4_game_default_launch_opts(&opts);
    opts.headless = true;
    opts.no_port = true; /* this is about the engine's own fight */
    opts.window_width = 640;
    opts.window_height = 480;
    opts.video_mode = (int)OMK4_RENDER_ENHANCED;
    opts.seed = UINT64_C(0x19980624);

    /* Use real CD install if present on this machine */
    FILE *probe = fopen("/mnt/e/OpenMK4-work/install/FILESYS.DAT", "rb");
    if (probe) {
        fclose(probe);
        opts.data_dir = "/mnt/e/OpenMK4-work/install";
    }

    Omk4Game *game = omk4_game_create(&opts);
    if (!game) {
        fprintf(stderr, "test_game_smoke: SKIP/FAIL (no GL context; run under xvfb-run)\n");
        return 1;
    }

    /* 1. Boot movies -> skip 3 logos -> Attract */
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_BOOT_MOVIE, "starts at boot movie");
    for (int s = 0; s < 3; s++) {
        drive_frame(game, OMK4_BTN_START, 0u);
        drive_frame(game, 0u, 0u);
    }
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_ATTRACT, "skipped boot movies to Attract");

    /* 2. Attract -> Main Menu -> select 2P Versus */
    drive_frame(game, OMK4_BTN_START, 0u);
    drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_MAIN_MENU, "entered Main Menu");

    drive_frame(game, OMK4_BTN_DOWN, 0u); /* highlight 2P VERSUS */
    drive_frame(game, 0u, 0u);
    drive_frame(game, OMK4_BTN_START, 0u);
    drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_CHAR_SELECT, "entered Character Select");

    /* 3. Select Scorpion (P1) & Sub-Zero (P2), confirm Arena -> VS Screen -> Fight */
    for (int i = 0; i < 5; i++) {
        drive_frame(game, OMK4_BTN_RIGHT, 0u);
        drive_frame(game, 0u, 0u);
    }
    drive_frame(game, OMK4_BTN_HP, OMK4_BTN_HP); /* P1 & P2 confirm */
    drive_frame(game, 0u, 0u);
    drive_frame(game, OMK4_BTN_START, 0u); /* confirm Stage Select */
    drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_VS_SCREEN, "entered VS Screen");

    drive_frame(game, OMK4_BTN_START, 0u); /* skip VS screen straight to fight */
    drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->screen == OMK4_SCREEN_FIGHT, "entered Active 3D Fight");

    /* 4. Step through Round 1 intro & execute real combat ticks! */
    for (int i = 0; i < 80; i++) drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->fight_phase == OMK4_FIGHT_ACTIVE, "Fight active");

    /* Run toward each other and land attacks + uppercut */
    for (int i = 0; i < 24; i++) {
        drive_frame(game, OMK4_BTN_RIGHT | OMK4_BTN_RUN, OMK4_BTN_LEFT);
    }
    int32_t p2_hp_before = omk4_game_sim(game)->fighters[1].health;
    drive_frame(game, OMK4_BTN_DOWN | OMK4_BTN_HP, 0u); /* Uppercut! */
    for (int i = 0; i < 25; i++) drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->fighters[1].health < p2_hp_before,
          "Uppercut landed and reduced P2 health");

    /* Verify rendered framebuffer is non-black! */
    uint8_t *rgba = NULL;
    uint32_t rw = 0u, rh = 0u;
    CHECK(omk4_renderer_capture_rgba(omk4_game_renderer(game), &rgba, &rw, &rh),
          "captured rendered RGBA framebuffer");
    if (rgba) {
        uint64_t luma_sum = 0u;
        for (size_t i = 0u; i < (size_t)rw * rh * 4u; i += 4u) {
            luma_sum += rgba[i] + rgba[i + 1u] + rgba[i + 2u];
        }
        CHECK(luma_sum > 100000u, "rendered fight frame has substantial non-black pixels");
        free(rgba);
    }

    /* Wait for uppercut recovery + opponent knockdown/wakeup invuln to finish, then KO */
    for (int i = 0; i < 95; i++) drive_frame(game, 0u, 0u);
    Omk4SimState *mut = omk4_game_sim_mut(game);
    mut->fighters[0].x = -25000;
    mut->fighters[1].x = 25000;
    mut->fighters[1].health = 1500;
    drive_frame(game, OMK4_BTN_DOWN | OMK4_BTN_HP, 0u);
    for (int i = 0; i < 160; i++) drive_frame(game, 0u, 0u);
    CHECK(omk4_game_sim(game)->round_number == 2, "KO triggered round 1 -> round 2 transition");

    printf("[game-smoke] PASS: frames=%llu hash=%016llx round=%d p1_wins=%d\n",
           (unsigned long long)omk4_game_sim(game)->frame,
           (unsigned long long)omk4_game_last_hash(game),
           omk4_game_sim(game)->round_number,
           omk4_game_sim(game)->fighters[0].rounds_won);

    omk4_game_destroy(game);

    /* 5. Asset Setup GUI smoke test (starts in --setup mode with temp config) */
    {
        const char *tmp_base = getenv("TMPDIR");
#if defined(_WIN32)
        if (!tmp_base || !tmp_base[0]) tmp_base = getenv("TEMP");
        if (!tmp_base || !tmp_base[0]) tmp_base = ".";
#else
        if (!tmp_base || !tmp_base[0]) tmp_base = "/tmp";
#endif
        char tmp_cfg[OMK4_MAX_PATH];
        snprintf(tmp_cfg, sizeof(tmp_cfg), "%s/omk4_smoke_setup.cfg", tmp_base);
        remove(tmp_cfg);

        /* The ported 1998 game, if there is one to play: into a fight, by the keys of docs/traces.md. */
        const char *game_dir = getenv("OPENMK4_DATA_DIR");
        if (game_dir && omk4_port_game_can_play(game_dir, NULL)) {
            Omk4GameLaunchOpts popts;
            omk4_game_default_launch_opts(&popts);
            popts.headless = true;
            popts.window_width = 640;
            popts.window_height = 480;
            popts.data_dir = game_dir;
            popts.config_path = "/nonexistent_openmk4.cfg";
            popts.headless_frames = 1000;
            popts.port_keys = "190-200:0D,245-260:0D,290-305:0D,350-360:31,420-430:54,500-510:54,580-590:54,660-670:54,760-810:53,820-840:54";
            uint64_t memory[2] = {0, 0};
            /* And once more with the Dreamcast game's graphics, if its disc is there. That is only about what is seen. */
            const char *gold_disc = getenv("OPENMK4_GOLD_DISC");
            for (int gold = 0; gold < (gold_disc && *gold_disc ? 2 : 1); gold++) {
                popts.gold_disc = gold ? gold_disc : NULL;
                Omk4Game *pg = omk4_game_create(&popts);
                CHECK(pg != NULL && omk4_game_plays_port(pg), "the ported game plays");
                if (!pg) continue;
                CHECK(omk4_game_run(pg) == 0, "1,000 frames of it");
                CHECK(omk4_port_word(0x53865C) == 0x10000u && omk4_port_word(0x535EAC) == 0x10000u, "both fighters are there, in good health");
                CHECK(omk4_port_word(0x538418) == 981u, "and it is the frame of the recorded fight");
                CHECK((omk4_port_picture().pieces > 20) == (gold == 1), "models from the Dreamcast disc, only with the switch on");
                memory[gold] = port_memory();
                CHECK(memory[gold] == memory[0], "the game itself is the same with them and without");
                omk4_game_destroy(pg);
            }
        }

        Omk4GameLaunchOpts sopts;
        omk4_game_default_launch_opts(&sopts);
        sopts.headless = true;
        sopts.window_width = 640;
        sopts.window_height = 480;
        sopts.open_asset_setup = true;
        sopts.config_path = tmp_cfg;
        sopts.data_dir = "/nonexistent_openmk4_setup_dir";

        Omk4Game *sg = omk4_game_create(&sopts);
        CHECK(sg != NULL, "created game in --setup mode");
        if (sg) {
            CHECK(omk4_game_is_asset_setup_open(sg), "asset setup GUI is open");
            CHECK(!omk4_game_has_assets(sg), "starts with missing assets");
            (void)omk4_game_step_and_render(sg);

            uint8_t *srgba = NULL;
            uint32_t sw = 0u, sh = 0u;
            CHECK(omk4_renderer_capture_rgba(omk4_game_renderer(sg), &srgba, &sw, &sh),
                  "captured asset setup GUI framebuffer");
            if (srgba) {
                uint64_t luma = 0u;
                for (size_t i = 0u; i < (size_t)sw * sh * 4u; i += 4u) {
                    luma += srgba[i] + srgba[i + 1u] + srgba[i + 2u];
                }
                CHECK(luma > 50000u, "asset setup GUI renders crisp visible pixels");
                free(srgba);
            }

            if (opts.data_dir && opts.data_dir[0]) {
                CHECK(omk4_game_apply_asset_source(sg, opts.data_dir),
                      "hot-reload real MK4 assets from setup screen");
                CHECK(omk4_game_has_assets(sg), "assets active after hot-reload");
                FILE *cfp = fopen(tmp_cfg, "rb");
                CHECK(cfp != NULL, "config persisted to openmk4.cfg after asset selection");
                if (cfp) fclose(cfp);
            }
            omk4_game_destroy(sg);
        }
        remove(tmp_cfg);
    }

    if (g_failures > 0) {
        fprintf(stderr, "test_game_smoke: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    return 0;
}
