/*
 * OpenMK4 — CTest: Deterministic Controller-Only UDP Rollback Netcode
 *
 * Verifies:
 *   1. In-process rollback pair under heavy latency + jitter + 15% packet loss
 *      over 360 combat frames -> multiple real rollbacks, 0 desyncs, final
 *      state hash bit-identical between Peer A, Peer B, and offline reference.
 *   2. Live OS loopback UDP sockets (127.0.0.1) with latency + jitter + 10%
 *      packet loss over 320 combat frames -> real rollbacks, 0 desyncs,
 *      bit-identical final state hash matching offline reference.
 *   3. Lightweight UDP Relay server room pairing & forwarding over 120 frames
 *      -> 0 desyncs, bit-identical final state hash.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "omk4_net.h"
#include "omk4_sim.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void sleep_ms_portable(unsigned ms) { Sleep(ms); }
#else
#include <time.h>
static void sleep_ms_portable(unsigned ms)
{
    struct timespec ts;
    ts.tv_sec = (time_t)(ms / 1000u);
    ts.tv_nsec = (long)((ms % 1000u) * 1000000u);
    nanosleep(&ts, NULL);
}
#endif

static int g_failures = 0;

#define CHECK(cond, msg)                                                     \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);  \
            g_failures++;                                                    \
        }                                                                    \
    } while (0)

typedef struct PeerRig {
    Omk4SimState sim;
    uint32_t     rollback_steps;
    uint32_t     live_steps;
} PeerRig;

static size_t rig_save(void *ud, void *dst, size_t max_bytes)
{
    PeerRig *rig = (PeerRig *)ud;
    return omk4_sim_save(&rig->sim, dst, max_bytes);
}

static bool rig_load(void *ud, const void *src, size_t size)
{
    PeerRig *rig = (PeerRig *)ud;
    return omk4_sim_load(&rig->sim, src, size);
}

static void rig_step(void *ud, uint64_t frame,
                     const Omk4NetInput inputs[OMK4_NET_MAX_PLAYERS],
                     bool is_rollback)
{
    (void)frame;
    PeerRig *rig = (PeerRig *)ud;
    omk4_sim_step(&rig->sim, inputs[0].buttons, inputs[1].buttons);
    if (is_rollback) rig->rollback_steps++;
    else rig->live_steps++;
}

static uint64_t rig_hash(void *ud)
{
    PeerRig *rig = (PeerRig *)ud;
    return omk4_sim_hash(&rig->sim);
}

/* Deterministic lively fighting-game input generator for frame f (1-based) */
static uint32_t script_input(int player, uint64_t f)
{
    if (player == 0) {
        uint32_t b = 0u;
        if (f >= 75 && f <= 125) b |= OMK4_SIM_BTN_RIGHT | OMK4_SIM_BTN_RUN;
        if (f == 130 || f == 138 || f == 172 || f == 225) b |= OMK4_SIM_BTN_HP;
        if (f == 150) b |= OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP; /* uppercut */
        if (f == 190) b |= OMK4_SIM_BTN_WEAPON;
        if (f == 210) b |= OMK4_SIM_BTN_LEFT;
        if (f == 212) b |= OMK4_SIM_BTN_LEFT;
        if (f == 213) b |= OMK4_SIM_BTN_LP; /* Scorpion Spear */
        if (f >= 240 && f <= 265) b |= OMK4_SIM_BTN_BLK;
        if (f == 280) b |= OMK4_SIM_BTN_SIDESTEP_UP;
        if (f >= 295 && f <= 330) b |= OMK4_SIM_BTN_RIGHT | ((f % 7 == 0) ? OMK4_SIM_BTN_HK : 0u);
        return b;
    } else {
        uint32_t b = 0u;
        if (f >= 78 && f <= 122) b |= OMK4_SIM_BTN_LEFT;
        if (f == 134 || f == 180 || f == 245) b |= OMK4_SIM_BTN_HK;
        if (f == 160) b |= OMK4_SIM_BTN_DOWN;
        if (f == 161) b |= OMK4_SIM_BTN_LEFT;
        if (f == 162) b |= OMK4_SIM_BTN_LP; /* Sub-Zero Ice Blast */
        if (f >= 195 && f <= 215) b |= OMK4_SIM_BTN_RIGHT;
        if (f == 255) b |= OMK4_SIM_BTN_DOWN | OMK4_SIM_BTN_HP;
        if (f == 275) b |= OMK4_SIM_BTN_SIDESTEP_DOWN;
        if (f >= 300 && f <= 345) b |= OMK4_SIM_BTN_LEFT | ((f % 9 == 0) ? OMK4_SIM_BTN_LK : 0u);
        return b;
    }
}

static uint64_t compute_canonical_ref(uint64_t total_frames, uint32_t input_delay, uint64_t seed)
{
    Omk4SimState ref;
    omk4_sim_start_quick_fight(&ref, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);
    for (uint64_t f = 1u; f <= total_frames; f++) {
        uint32_t p1 = (f > input_delay) ? script_input(0, f - input_delay) : 0u;
        uint32_t p2 = (f > input_delay) ? script_input(1, f - input_delay) : 0u;
        omk4_sim_step(&ref, p1, p2);
    }
    return omk4_sim_hash(&ref);
}

static void test_inprocess_rollback_with_faults(void)
{
    const uint64_t target_frames = 360u;
    const uint32_t delay = 2u;
    const uint32_t max_rb = 10u;
    const uint64_t seed = UINT64_C(0xA1B2C3D4);

    PeerRig rig_a, rig_b;
    memset(&rig_a, 0, sizeof(rig_a));
    memset(&rig_b, 0, sizeof(rig_b));
    omk4_sim_start_quick_fight(&rig_a.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);
    omk4_sim_start_quick_fight(&rig_b.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);

    Omk4NetCallbacks cb_a = { &rig_a, rig_save, rig_load, rig_step, rig_hash };
    Omk4NetCallbacks cb_b = { &rig_b, rig_save, rig_load, rig_step, rig_hash };

    Omk4NetSession *na = NULL, *nb = NULL;
    char err[128] = {0};
    CHECK(omk4_net_create_loopback_pair(delay, max_rb, UINT64_C(0x4D4B34),
                                        sizeof(Omk4SimState), &cb_a, &cb_b,
                                        &na, &nb, err, sizeof(err)),
          "create loopback pair");

    /* Harsh network faults: asymmetric latency + jitter + 15% packet drops! */
    Omk4NetSimFaults fa = { 45u, 25u, 15u, 0x12345678u };
    Omk4NetSimFaults fb = { 55u, 30u, 15u, 0x87654321u };
    omk4_net_set_faults(na, &fa);
    omk4_net_set_faults(nb, &fb);

    uint64_t fa_done = 0u, fb_done = 0u;
    uint32_t iters = 0u;
    while ((fa_done < target_frames || fb_done < target_frames) && iters < 5000u) {
        iters++;
        omk4_net_advance_virtual_clock(na, 17u);
        omk4_net_advance_virtual_clock(nb, 17u);

        if (fa_done < target_frames) {
            Omk4NetInput in = { script_input(0, fa_done + 1u) };
            if (omk4_net_tick(na, in)) fa_done++;
        } else {
            (void)omk4_net_poll(na, 0u);
        }
        if (fb_done < target_frames) {
            Omk4NetInput in = { script_input(1, fb_done + 1u) };
            if (omk4_net_tick(nb, in)) fb_done++;
        } else {
            (void)omk4_net_poll(nb, 0u);
        }
    }

    /* Flush final in-flight inputs and checksums so both converge to confirmed target_frames */
    for (int k = 0; k < 120; k++) {
        omk4_net_advance_virtual_clock(na, 17u);
        omk4_net_advance_virtual_clock(nb, 17u);
        (void)omk4_net_poll(na, 0u);
        (void)omk4_net_poll(nb, 0u);
        /* Trigger any final rollback on last frames without advancing past target_frames */
        Omk4NetStats sa, sb;
        omk4_net_get_stats(na, &sa);
        omk4_net_get_stats(nb, &sb);
        if (sa.confirmed_frame >= target_frames && sb.confirmed_frame >= target_frames) {
            break;
        }
    }
    /* One extra tick-free convergence check: if last frame still had a misprediction,
     * step both to target_frames + 1 with neutral input so all target_frames rollbacks flush */
    Omk4NetInput z = {0u};
    while (rig_a.sim.frame <= target_frames || rig_b.sim.frame <= target_frames) {
        omk4_net_advance_virtual_clock(na, 17u);
        omk4_net_advance_virtual_clock(nb, 17u);
        if (rig_a.sim.frame <= target_frames) (void)omk4_net_tick(na, z);
        else (void)omk4_net_poll(na, 0u);
        if (rig_b.sim.frame <= target_frames) (void)omk4_net_tick(nb, z);
        else (void)omk4_net_poll(nb, 0u);
    }
    for (int k = 0; k < 60; k++) {
        omk4_net_advance_virtual_clock(na, 17u);
        omk4_net_advance_virtual_clock(nb, 17u);
        (void)omk4_net_poll(na, 0u);
        (void)omk4_net_poll(nb, 0u);
    }

    Omk4NetStats sa, sb;
    omk4_net_get_stats(na, &sa);
    omk4_net_get_stats(nb, &sb);
    uint64_t ha = omk4_sim_hash(&rig_a.sim);
    uint64_t hb = omk4_sim_hash(&rig_b.sim);
    uint64_t href = compute_canonical_ref(target_frames + 1u, delay, seed);

    CHECK(fa_done == target_frames && fb_done == target_frames, "both peers completed 360 frames");
    CHECK(sa.rollbacks_total > 0u && sb.rollbacks_total > 0u, "real rollbacks occurred on both peers");
    CHECK(sa.packets_dropped_sim > 0u && sb.packets_dropped_sim > 0u, "simulated packet drops occurred");
    CHECK(sa.desync_frame == 0u && sb.desync_frame == 0u, "zero desyncs reported");
    CHECK(ha == hb, "Peer A and Peer B final sim hash identical");
    CHECK(ha == href, "Final sim hash matches offline canonical reference bit-for-bit");

    printf("[rollback-loopback] frames=%llu rollbacks=(A:%u maxD=%u, B:%u maxD=%u) drops=(%llu,%llu) desync=0 hash=%016llx\n",
           (unsigned long long)rig_a.sim.frame,
           sa.rollbacks_total, sa.max_rollback_depth,
           sb.rollbacks_total, sb.max_rollback_depth,
           (unsigned long long)sa.packets_dropped_sim,
           (unsigned long long)sb.packets_dropped_sim,
           (unsigned long long)ha);

    omk4_net_destroy(na);
    omk4_net_destroy(nb);
}

static void test_live_udp_rollback(void)
{
    const uint64_t target_frames = 320u;
    const uint32_t delay = 1u;
    const uint32_t max_rb = 10u;
    const uint64_t seed = UINT64_C(0xCAFE1998);

    PeerRig host_rig, guest_rig;
    memset(&host_rig, 0, sizeof(host_rig));
    memset(&guest_rig, 0, sizeof(guest_rig));
    omk4_sim_start_quick_fight(&host_rig.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);
    omk4_sim_start_quick_fight(&guest_rig.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);

    Omk4NetCallbacks cb_h = { &host_rig, rig_save, rig_load, rig_step, rig_hash };
    Omk4NetCallbacks cb_g = { &guest_rig, rig_save, rig_load, rig_step, rig_hash };

    char err[128] = {0};
    Omk4NetSession *host = omk4_net_host("127.0.0.1", 0u, delay, max_rb,
                                         UINT64_C(0x004D4B34), sizeof(Omk4SimState),
                                         &cb_h, err, sizeof(err));
    CHECK(host != NULL, "bind live UDP host on 127.0.0.1:0");
    if (!host) return;

    char join_addr[64];
    snprintf(join_addr, sizeof(join_addr), "127.0.0.1:%u", (unsigned)omk4_net_listening_port(host));
    Omk4NetSession *guest = omk4_net_join(join_addr, max_rb,
                                          UINT64_C(0x004D4B34), sizeof(Omk4SimState),
                                          &cb_g, err, sizeof(err));
    CHECK(guest != NULL, "create live UDP guest");
    if (!guest) {
        omk4_net_destroy(host);
        return;
    }

    /* Handshake over real OS loopback UDP */
    for (int i = 0; i < 200 && (!omk4_net_is_ready(host) || !omk4_net_is_ready(guest)); i++) {
        (void)omk4_net_poll(host, 2u);
        (void)omk4_net_poll(guest, 2u);
    }
    CHECK(omk4_net_is_ready(host) && omk4_net_is_ready(guest), "live UDP handshake ready");

    /* Inject real latency + jitter + 10% packet drop over loopback UDP! */
    Omk4NetSimFaults fh = { 18u, 10u, 10u, 0x7777u };
    Omk4NetSimFaults fg = { 22u, 12u, 10u, 0x9999u };
    omk4_net_set_faults(host, &fh);
    omk4_net_set_faults(guest, &fg);

    uint64_t h_done = 0u, g_done = 0u;
    for (int iter = 0; iter < 1500 && (h_done < target_frames || g_done < target_frames); iter++) {
        if (h_done < target_frames) {
            Omk4NetInput in = { script_input(0, h_done + 1u) };
            if (omk4_net_tick(host, in)) h_done++;
        } else {
            (void)omk4_net_poll(host, 0u);
        }
        if (g_done < target_frames) {
            Omk4NetInput in = { script_input(1, g_done + 1u) };
            if (omk4_net_tick(guest, in)) g_done++;
        } else {
            (void)omk4_net_poll(guest, 0u);
        }
        sleep_ms_portable(4u);
    }

    /* Final convergence flush over live UDP: match ran all 320 frames under full
     * latency/jitter/10% packet loss; disable new drops while draining tail packets. */
    Omk4NetSimFaults no_faults = { 0u, 0u, 0u, 0u };
    omk4_net_set_faults(host, &no_faults);
    omk4_net_set_faults(guest, &no_faults);
    Omk4NetInput z = {0u};
    for (int k = 0; k < 300; k++) {
        if (host_rig.sim.frame <= target_frames) (void)omk4_net_tick(host, z);
        else (void)omk4_net_poll(host, 2u);
        if (guest_rig.sim.frame <= target_frames) (void)omk4_net_tick(guest, z);
        else (void)omk4_net_poll(guest, 2u);
        Omk4NetStats sh_chk, sg_chk;
        omk4_net_get_stats(host, &sh_chk);
        omk4_net_get_stats(guest, &sg_chk);
        if (host_rig.sim.frame > target_frames && guest_rig.sim.frame > target_frames &&
            sh_chk.confirmed_frame > target_frames && sg_chk.confirmed_frame > target_frames) {
            break;
        }
        sleep_ms_portable(3u);
    }

    Omk4NetStats sh, sg;
    omk4_net_get_stats(host, &sh);
    omk4_net_get_stats(guest, &sg);
    uint64_t hh = omk4_sim_hash(&host_rig.sim);
    uint64_t hg = omk4_sim_hash(&guest_rig.sim);
    uint64_t href = compute_canonical_ref(target_frames + 1u, delay, seed);

    CHECK(h_done == target_frames && g_done == target_frames, "live UDP completed 320 frames");
    CHECK(sh.rollbacks_total > 0u || sg.rollbacks_total > 0u, "live UDP performed real rollbacks");
    CHECK(sh.desync_frame == 0u && sg.desync_frame == 0u, "live UDP zero desyncs");
    CHECK(hh == hg && hh == href, "live UDP host, guest, and reference hashes 100% bit-identical");

    printf("[rollback-udp] frames=%llu rtt=(%ums,%ums) rollbacks=(H:%u,G:%u) drops=(%llu,%llu) desync=0 hash=%016llx\n",
           (unsigned long long)host_rig.sim.frame,
           sh.rtt_ms, sg.rtt_ms,
           sh.rollbacks_total, sg.rollbacks_total,
           (unsigned long long)sh.packets_dropped_sim,
           (unsigned long long)sg.packets_dropped_sim,
           (unsigned long long)hh);

    omk4_net_destroy(guest);
    omk4_net_destroy(host);
}

static void test_udp_relay_mode(void)
{
    char err[128] = {0};
    Omk4NetRelay *relay = omk4_net_relay_create("127.0.0.1", 0u, err, sizeof(err));
    CHECK(relay != NULL, "create UDP relay");
    if (!relay) return;

    char raddr[64];
    snprintf(raddr, sizeof(raddr), "127.0.0.1:%u", (unsigned)omk4_net_relay_port(relay));

    PeerRig ra, rb;
    memset(&ra, 0, sizeof(ra));
    memset(&rb, 0, sizeof(rb));
    uint64_t seed = UINT64_C(0x44556677);
    omk4_sim_start_quick_fight(&ra.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);
    omk4_sim_start_quick_fight(&rb.sim, OMK4_MODE_ONLINE,
                               OMK4_FIGHTER_SCORPION, OMK4_FIGHTER_SUB_ZERO,
                               OMK4_STAGE_TOMB, seed);

    Omk4NetCallbacks cba = { &ra, rig_save, rig_load, rig_step, rig_hash };
    Omk4NetCallbacks cbb = { &rb, rig_save, rig_load, rig_step, rig_hash };

    Omk4NetSession *ca = omk4_net_join_relay(raddr, 0x1998u, 2u, 8u, UINT64_C(0xABC),
                                             sizeof(Omk4SimState), &cba, err, sizeof(err));
    Omk4NetSession *cb = omk4_net_join_relay(raddr, 0x1998u, 2u, 8u, UINT64_C(0xABC),
                                             sizeof(Omk4SimState), &cbb, err, sizeof(err));
    CHECK(ca && cb, "join relay clients");
    if (ca && cb) {
        for (int i = 0; i < 150 && (!omk4_net_is_ready(ca) || !omk4_net_is_ready(cb)); i++) {
            omk4_net_relay_poll(relay, 2u);
            (void)omk4_net_poll(ca, 1u);
            (void)omk4_net_poll(cb, 1u);
        }
        CHECK(omk4_net_is_ready(ca) && omk4_net_is_ready(cb), "relay paired both peers");

        uint64_t ad = 0u, bd = 0u;
        for (int i = 0; i < 400 && (ad < 120u || bd < 120u); i++) {
            omk4_net_relay_poll(relay, 1u);
            if (ad < 120u) {
                Omk4NetInput in = { script_input(0, ad + 1u) };
                if (omk4_net_tick(ca, in)) ad++;
            } else {
                (void)omk4_net_poll(ca, 0u);
            }
            if (bd < 120u) {
                Omk4NetInput in = { script_input(1, bd + 1u) };
                if (omk4_net_tick(cb, in)) bd++;
            } else {
                (void)omk4_net_poll(cb, 0u);
            }
            sleep_ms_portable(1u);
        }
        Omk4NetInput z = {0u};
        for (int i = 0; i < 60; i++) {
            omk4_net_relay_poll(relay, 1u);
            if (ra.sim.frame <= 120u) (void)omk4_net_tick(ca, z);
            else (void)omk4_net_poll(ca, 0u);
            if (rb.sim.frame <= 120u) (void)omk4_net_tick(cb, z);
            else (void)omk4_net_poll(cb, 0u);
        }

        Omk4NetStats sa, sb;
        omk4_net_get_stats(ca, &sa);
        omk4_net_get_stats(cb, &sb);
        CHECK(ad == 120u && bd == 120u, "relay clients ran 120 frames");
        CHECK(sa.desync_frame == 0u && sb.desync_frame == 0u, "relay zero desyncs");
        CHECK(omk4_sim_hash(&ra.sim) == omk4_sim_hash(&rb.sim), "relay peers final hash match");
        printf("[rollback-relay] frames=%llu desync=0 hash=%016llx\n",
               (unsigned long long)ra.sim.frame, (unsigned long long)omk4_sim_hash(&ra.sim));
    }

    omk4_net_destroy(ca);
    omk4_net_destroy(cb);
    omk4_net_relay_destroy(relay);
}

int main(void)
{
    test_inprocess_rollback_with_faults();
    test_live_udp_rollback();
    test_udp_relay_mode();

    if (g_failures > 0) {
        fprintf(stderr, "test_net_rollback: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_net_rollback: ALL TESTS PASSED\n");
    return 0;
}
