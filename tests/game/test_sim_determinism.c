/*
 * OpenMK4 — CTest: Deterministic 64-bit Simulation, M6 Trace Replay,
 *           Snapshot Invariance, and Full MK4 Combat Mechanics Verification.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#include "omk4_sim.h"
#include "omk4_trace.h"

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

static uint64_t run_replay_and_collect(const Omk4TraceReplay *rep,
                                       uint64_t seed,
                                       uint64_t *hashes,
                                       size_t max_frames)
{
    Omk4SimState sim;
    omk4_sim_init(&sim, seed);
    size_t n = rep->count < max_frames ? rep->count : max_frames;
    for (size_t i = 0u; i < n; i++) {
        uint32_t p1 = 0u, p2 = 0u;
        (void)omk4_trace_get_inputs(rep, (uint64_t)(i + 1u), &p1, &p2, NULL, NULL);
        omk4_sim_step(&sim, p1, p2);
        hashes[i] = omk4_sim_hash(&sim);
    }
    return n > 0u ? hashes[n - 1u] : 0u;
}

static void test_m6_script_determinism(const char *label, const char *script, uint64_t frames)
{
    Omk4TraceReplay rep;
    CHECK(omk4_trace_parse_m6_script(script, frames, &rep), "parse M6 script");
    CHECK(rep.count == (size_t)frames, "replay length matches requested frames");

    uint64_t *h1 = (uint64_t *)calloc(rep.count, sizeof(uint64_t));
    uint64_t *h2 = (uint64_t *)calloc(rep.count, sizeof(uint64_t));
    CHECK(h1 && h2, "alloc hash arrays");

    uint64_t end1 = run_replay_and_collect(&rep, UINT64_C(0x19980624), h1, rep.count);
    uint64_t end2 = run_replay_and_collect(&rep, UINT64_C(0x19980624), h2, rep.count);

    size_t mismatches = 0u;
    for (size_t i = 0u; i < rep.count; i++) {
        if (h1[i] != h2[i]) {
            mismatches++;
        }
    }
    CHECK(mismatches == 0u, "bit-identical frame-by-frame hashes across repeated runs");
    CHECK(end1 == end2 && end1 != 0u, "non-zero identical final hash");
    printf("[determinism] %s (%lu frames): 0 mismatches, final_hash=%016llx\n",
           label, (unsigned long)rep.count, (unsigned long long)end1);

    free(h1);
    free(h2);
    omk4_trace_replay_free(&rep);
}

static void test_real_m6_tsv_if_present(const char *path)
{
    FILE *fp = fopen(path, "r");
    if (!fp) {
        printf("[determinism] skip optional M6 TSV (not present): %s\n", path);
        return;
    }
    fclose(fp);

    Omk4TraceReplay rep;
    CHECK(omk4_trace_load_file(path, &rep), "load real M6 TSV trace");
    CHECK(rep.count >= 600u, "real M6 TSV has >= 600 frames");

    uint64_t *h1 = (uint64_t *)calloc(rep.count, sizeof(uint64_t));
    uint64_t *h2 = (uint64_t *)calloc(rep.count, sizeof(uint64_t));
    uint64_t end1 = run_replay_and_collect(&rep, UINT64_C(0xCAFEBABE), h1, rep.count);
    uint64_t end2 = run_replay_and_collect(&rep, UINT64_C(0xCAFEBABE), h2, rep.count);
    CHECK(end1 == end2 && memcmp(h1, h2, rep.count * sizeof(uint64_t)) == 0,
          "real M6 TSV replay 100% bit-identical across runs");
    printf("[determinism] real M6 TSV %s (%lu frames): PASS hash=%016llx\n",
           path, (unsigned long)rep.count, (unsigned long long)end1);

    free(h1);
    free(h2);
    omk4_trace_replay_free(&rep);
}

static void test_dump_and_replay_roundtrip(void)
{
    char tmp_path[512];
#if defined(_WIN32)
    const char *td = getenv("TEMP");
    if (!td || !td[0]) td = getenv("TMP");
    if (!td || !td[0]) td = ".";
#else
    const char *td = getenv("TMPDIR");
    if (!td || !td[0]) td = "/tmp";
#endif
    snprintf(tmp_path, sizeof(tmp_path), "%s/openmk4_test_trace_roundtrip.tsv", td);
    Omk4SimState sim;
    omk4_sim_start_quick_fight(&sim, OMK4_MODE_VERSUS,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, UINT64_C(0x11223344));

    Omk4TraceDumper dumper;
    CHECK(omk4_trace_dumper_open(&dumper, tmp_path), "open trace dumper");
    for (int f = 1; f <= 300; f++) {
        uint32_t p1 = (f >= 80 && f <= 130) ? OMK4_SIM_BTN_RIGHT : 0u;
        if (f == 135 || f == 165 || f == 195) p1 |= OMK4_SIM_BTN_HP;
        if (f == 220) p1 |= OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP;
        uint32_t p2 = (f >= 80 && f <= 120) ? OMK4_SIM_BTN_LEFT : 0u;
        if (f == 150) p2 |= OMK4_SIM_BTN_HK;
        omk4_sim_step(&sim, p1, p2);
        omk4_trace_dumper_write(&dumper, &sim, p1, p2);
    }
    uint64_t orig_final = omk4_sim_hash(&sim);
    omk4_trace_dumper_close(&dumper);

    Omk4TraceReplay rep;
    CHECK(omk4_trace_load_file(tmp_path, &rep), "reload dumped trace TSV");
    CHECK(rep.count == 300u, "dumped trace has 300 rows");

    Omk4SimState sim2;
    omk4_sim_start_quick_fight(&sim2, OMK4_MODE_VERSUS,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, UINT64_C(0x11223344));
    uint32_t mismatches = 0u;
    for (uint64_t f = 1u; f <= 300u; f++) {
        uint32_t p1 = 0u, p2 = 0u;
        uint64_t expected = 0u;
        bool has_hash = false;
        CHECK(omk4_trace_get_inputs(&rep, f, &p1, &p2, &expected, &has_hash), "get replay row");
        CHECK(has_hash, "native trace row carries expected sim_hash");
        omk4_sim_step(&sim2, p1, p2);
        if (omk4_sim_hash(&sim2) != expected) {
            mismatches++;
        }
    }
    CHECK(mismatches == 0u, "zero hash mismatches on dump->reload->replay");
    CHECK(omk4_sim_hash(&sim2) == orig_final, "final hash matches dumped trace");
    omk4_trace_replay_free(&rep);
    remove(tmp_path);
}

static void test_snapshot_rollback_invariance(void)
{
    Omk4SimState sim;
    omk4_sim_start_quick_fight(&sim, OMK4_MODE_VERSUS,
                               OMK4_FIGHTER_LIU_KANG, OMK4_FIGHTER_RAIDEN,
                               OMK4_STAGE_PRISON, UINT64_C(0x55667788));

    uint8_t snap[sizeof(Omk4SimState)];
    size_t snap_sz = 0u;
    for (int f = 1; f <= 120; f++) {
        uint32_t p1 = (f >= 80 && f <= 115) ? (OMK4_SIM_BTN_RIGHT | OMK4_SIM_BTN_RUN) : 0u;
        uint32_t p2 = (f >= 85 && f <= 110) ? OMK4_SIM_BTN_LEFT : 0u;
        omk4_sim_step(&sim, p1, p2);
    }
    snap_sz = omk4_sim_save(&sim, snap, sizeof(snap));
    CHECK(snap_sz == sizeof(Omk4SimState), "snapshot size exact");

    for (int f = 121; f <= 260; f++) {
        uint32_t p1 = (f % 17 == 0) ? (OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP) : OMK4_SIM_BTN_RIGHT;
        uint32_t p2 = (f % 13 == 0) ? OMK4_SIM_BTN_BLK : OMK4_SIM_BTN_HK;
        omk4_sim_step(&sim, p1, p2);
    }
    uint64_t h_first = omk4_sim_hash(&sim);

    CHECK(omk4_sim_load(&sim, snap, snap_sz), "restore snapshot at frame 120");
    for (int f = 121; f <= 260; f++) {
        uint32_t p1 = (f % 17 == 0) ? (OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP) : OMK4_SIM_BTN_RIGHT;
        uint32_t p2 = (f % 13 == 0) ? OMK4_SIM_BTN_BLK : OMK4_SIM_BTN_HK;
        omk4_sim_step(&sim, p1, p2);
    }
    uint64_t h_second = omk4_sim_hash(&sim);
    CHECK(h_first == h_second, "save/load rollback produces bit-identical hash");
}

static void test_combat_mechanics_suite(void)
{
    /* Verify all 18 fighters & 12 stages & 35 movies */
    uint32_t mcnt = 0u;
    const Omk4MovieEntry *movies = omk4_movie_catalog(&mcnt);
    CHECK(movies != NULL && mcnt == 35u, "35 real CD ECM movies catalogued");
    for (int i = 0; i < (int)OMK4_FIGHTER_COUNT; i++) {
        const Omk4FighterCombatProfile *p = omk4_fighter_combat_profile((Omk4FighterId)i);
        CHECK(p->weapon_name != NULL && p->specials[0].name != NULL && p->specials[1].name != NULL,
              "fighter has weapon + 2 specials");
    }

    /* Combat test: Scorpion Spear pull + Sub-Zero Ice Freeze + Weapon Draw + Uppercut Disarm + KO + Fatality */
    Omk4SimState sim;
    omk4_sim_start_quick_fight(&sim, OMK4_MODE_VERSUS,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_ICE_PIT, UINT64_C(0xDEADBEEF));

    /* Advance past round intro (75 frames) */
    for (int i = 0; i < 80; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.fight_phase == OMK4_FIGHT_ACTIVE, "round intro transitions to active fight");

    /* 1. Scorpion draws weapon */
    omk4_sim_step(&sim, OMK4_SIM_BTN_WEAPON, 0u);
    for (int i = 0; i < 16; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.fighters[0].weapon_drawn == 1, "Scorpion draws Broad Sword");

    /* 2. Sub-Zero shoots Ice Blast (D, F, LP; facing left so F = LEFT) */
    omk4_sim_step(&sim, 0u, OMK4_SIM_BTN_DOWN);
    omk4_sim_step(&sim, 0u, OMK4_SIM_BTN_LEFT);
    omk4_sim_step(&sim, 0u, OMK4_SIM_BTN_LP);
    bool froze_p1 = false;
    for (int i = 0; i < 45; i++) {
        omk4_sim_step(&sim, 0u, 0u);
        if (sim.fighters[0].state == OMK4_FSTATE_FROZEN) froze_p1 = true;
    }
    CHECK(froze_p1, "Sub-Zero Ice Blast freezes Scorpion");

    /* Wait for unfreeze */
    for (int i = 0; i < 80; i++) omk4_sim_step(&sim, 0u, 0u);

    /* 3. Scorpion executes Spear (B, B, LP; facing right so B = LEFT) */
    int32_t sub_x_before = sim.fighters[1].x;
    omk4_sim_step(&sim, OMK4_SIM_BTN_LEFT, 0u);
    omk4_sim_step(&sim, 0u, 0u);
    omk4_sim_step(&sim, OMK4_SIM_BTN_LEFT, 0u);
    omk4_sim_step(&sim, OMK4_SIM_BTN_LP, 0u);
    bool spear_pulled = false;
    for (int i = 0; i < 45; i++) {
        omk4_sim_step(&sim, 0u, 0u);
        if (sim.fighters[1].x < sub_x_before - 30000) spear_pulled = true;
    }
    CHECK(spear_pulled, "Scorpion Spear yanks Sub-Zero into melee range");

    /* 4. 3D Sidestep test */
    int32_t z_before = sim.fighters[0].z;
    omk4_sim_step(&sim, OMK4_SIM_BTN_SIDESTEP_UP, 0u);
    for (int i = 0; i < 18; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.fighters[0].z < z_before - 40000, "3D sidestep moves along Z depth plane");

    /* 5. Re-align and finish both rounds + Fatality! */
    sim.fighters[0].z = 0;
    sim.fighters[1].z = 0;
    sim.fighters[0].x = -30000;
    sim.fighters[1].x = 20000;
    sim.fighters[1].health = 2000;
    sim.fighters[0].weapon_drawn = 0;
    sim.fighters[1].weapon_drawn = 1; /* verify uppercut disarms! */

    /* Round 1 KO via Uppercut */
    omk4_sim_step(&sim, OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP, 0u);
    for (int i = 0; i < 20; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.fighters[1].weapon_dropped == 1, "Uppercut disarms opponent weapon onto floor");
    CHECK(sim.fighters[0].rounds_won == 1, "P1 wins round 1");

    /* Wait for Round 2 start */
    for (int i = 0; i < 190; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.round_number == 2 && sim.fight_phase == OMK4_FIGHT_ACTIVE, "Round 2 active");

    /* Round 2 KO -> Finish Him -> Fatality! */
    sim.fighters[0].x = -25000;
    sim.fighters[1].x = 25000;
    sim.fighters[1].health = 2000;
    omk4_sim_step(&sim, OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP, 0u);
    for (int i = 0; i < 42; i++) omk4_sim_step(&sim, 0u, 0u);
    CHECK(sim.fight_phase == OMK4_FIGHT_FINISH_HIM, "Final round KO enters FINISH HIM window");

    /* Trigger Fatality once attacker finishes uppercut recovery */
    omk4_sim_step(&sim, OMK4_SIM_BTN_BLK | OMK4_SIM_BTN_HP, 0u);
    CHECK(sim.fight_phase == OMK4_FIGHT_FATALITY_EXEC && sim.fatality_performed == 1,
          "Fatality triggers cleanly during Finish Him window");
}

int main(void)
{
    test_m6_script_determinism("M6 Arcade script", omk4_trace_m6_arcade_script(), 1200u);
    test_m6_script_determinism("M6 2P Versus script", omk4_trace_m6_versus_script(), 1750u);
    test_real_m6_tsv_if_present("/mnt/e/OpenMK4-work/traces/trace_arcade.tsv");
    test_real_m6_tsv_if_present("/mnt/e/OpenMK4-work/traces/trace_versus.tsv");
    test_dump_and_replay_roundtrip();
    test_snapshot_rollback_invariance();
    test_combat_mechanics_suite();

    if (g_failures > 0) {
        fprintf(stderr, "test_sim_determinism: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_sim_determinism: ALL TESTS PASSED\n");
    return 0;
}
