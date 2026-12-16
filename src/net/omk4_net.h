/*
 * OpenMK4 — Deterministic Controller-Only UDP Rollback Netcode
 *
 * Architecture inspired by katana-recomp's deterministic controller-only UDP
 * transport (compact input rings, cumulative acks, periodic state-hash desync
 * checks, and built-in lag/jitter simulation) extended with GGPO-style
 * rollback snapshot management, input prediction, silent re-simulation, and
 * optional lightweight relay/lobby mode.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_NET_H
#define OMK4_NET_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_NET_DEFAULT_PORT      7845u
#define OMK4_NET_MAX_PLAYERS       2u
#define OMK4_NET_MAX_DELAY         6u
#define OMK4_NET_MAX_ROLLBACK      12u
#define OMK4_NET_SNAPSHOT_SLOTS    16u  /* >= OMK4_NET_MAX_ROLLBACK + 2 */
#define OMK4_NET_INPUT_RING        512u
#define OMK4_NET_STATUS_MAX        128u

/* Compact deterministic controller reading sent on the wire (4 bytes). */
typedef struct Omk4NetInput {
    uint32_t buttons; /* deterministic MK4 action bitmask */
} Omk4NetInput;

/* Transport mode: direct P2P host/join or lightweight UDP relay/lobby. */
typedef enum Omk4NetMode {
    OMK4_NET_MODE_NONE = 0,
    OMK4_NET_MODE_HOST,
    OMK4_NET_MODE_JOIN,
    OMK4_NET_MODE_RELAY_CLIENT,
    OMK4_NET_MODE_LOOPBACK /* in-process virtual transport for deterministic tests */
} Omk4NetMode;

/* Fault-injection parameters for testing rollback under real network conditions. */
typedef struct Omk4NetSimFaults {
    uint32_t latency_ms;     /* one-way base latency in ms */
    uint32_t jitter_ms;      /* additional random [0..jitter_ms] delay */
    uint32_t drop_percent;   /* 0..90% packet loss probability */
    uint32_t seed;           /* deterministic PRNG seed for fault generator */
} Omk4NetSimFaults;

/* Runtime telemetry and rollback/desync counters. */
typedef struct Omk4NetStats {
    uint32_t rtt_ms;
    int32_t  frame_advantage;     /* local frames ahead of remote estimate */
    uint32_t input_delay;
    uint32_t max_rollback_frames;
    uint32_t rollbacks_total;
    uint32_t max_rollback_depth;
    uint32_t predicted_frames;
    uint32_t mispredictions;
    uint32_t resimulated_frames;
    uint64_t packets_sent;
    uint64_t packets_recv;
    uint64_t packets_dropped_sim;
    uint64_t confirmed_frame;     /* last frame where all players' inputs are known */
    uint64_t current_frame;
    uint64_t desync_frame;        /* 0 if synchronized, else first mismatched frame */
    uint64_t local_desync_hash;
    uint64_t remote_desync_hash;
} Omk4NetStats;

/* Simulation callbacks supplied by the game engine for rollback & hashing. */
typedef struct Omk4NetCallbacks {
    void *user_data;

    /* Save full deterministic simulation state into dst (max_bytes capacity).
     * Returns bytes written, or 0 on failure. */
    size_t (*save_state)(void *user_data, void *dst, size_t max_bytes);

    /* Restore full deterministic simulation state from src (size bytes).
     * Returns true on success. */
    bool (*load_state)(void *user_data, const void *src, size_t size);

    /* Advance simulation by exactly one deterministic 60 Hz frame using
     * inputs[0] (P1) and inputs[1] (P2). When is_rollback is true, callers
     * suppress audio/screen-flash side effects during silent re-simulation. */
    void (*step_frame)(void *user_data,
                       uint64_t frame,
                       const Omk4NetInput inputs[OMK4_NET_MAX_PLAYERS],
                       bool is_rollback);

    /* Compute 64-bit deterministic state checksum of current simulation state. */
    uint64_t (*hash_state)(void *user_data);
} Omk4NetCallbacks;

/* Opaque rollback session handle. */
typedef struct Omk4NetSession Omk4NetSession;

/* Lightweight UDP relay server handle (forwards packets between 2 room peers). */
typedef struct Omk4NetRelay Omk4NetRelay;

/* Create a P2P host listening on bind_addr (NULL = INADDR_ANY) and UDP port
 * (0 = OS-assigned ephemeral port).
 * - input_delay: 0..OMK4_NET_MAX_DELAY frames
 * - max_rollback: 0..OMK4_NET_MAX_ROLLBACK frames
 * - build_identity: 64-bit compatibility hash (mismatched peers are refused)
 * - state_buf_bytes: max byte size of one Omk4SimState snapshot
 */
Omk4NetSession *omk4_net_host(const char *bind_addr,
                              uint16_t port,
                              uint32_t input_delay,
                              uint32_t max_rollback,
                              uint64_t build_identity,
                              size_t state_buf_bytes,
                              const Omk4NetCallbacks *cb,
                              char *err_buf,
                              size_t err_size);

/* Join a P2P host at "host" or "host:port". */
Omk4NetSession *omk4_net_join(const char *host_and_port,
                              uint32_t max_rollback,
                              uint64_t build_identity,
                              size_t state_buf_bytes,
                              const Omk4NetCallbacks *cb,
                              char *err_buf,
                              size_t err_size);

/* Join a match via a lightweight UDP relay/lobby server using a 32-bit room code. */
Omk4NetSession *omk4_net_join_relay(const char *relay_host_and_port,
                                    uint32_t room_code,
                                    uint32_t input_delay,
                                    uint32_t max_rollback,
                                    uint64_t build_identity,
                                    size_t state_buf_bytes,
                                    const Omk4NetCallbacks *cb,
                                    char *err_buf,
                                    size_t err_size);

/* Create an in-process connected pair (peer_a = P1 host, peer_b = P2 guest)
 * using an in-memory packet queue (deterministic virtual clock + faults). */
bool omk4_net_create_loopback_pair(uint32_t input_delay,
                                   uint32_t max_rollback,
                                   uint64_t build_identity,
                                   size_t state_buf_bytes,
                                   const Omk4NetCallbacks *cb_a,
                                   const Omk4NetCallbacks *cb_b,
                                   Omk4NetSession **out_a,
                                   Omk4NetSession **out_b,
                                   char *err_buf,
                                   size_t err_size);

/* Configure artificial latency/jitter/drop fault injection on a session. */
void omk4_net_set_faults(Omk4NetSession *s, const Omk4NetSimFaults *faults);

/* For loopback/unit tests: advance virtual clock explicitly (ms).
 * In real UDP sessions this is a no-op (uses monotonic OS clock). */
void omk4_net_advance_virtual_clock(Omk4NetSession *s, uint64_t delta_ms);

/* Query listening port, readiness, assigned local player slot (0=P1, 1=P2),
 * active input delay, session mode, and human-readable status string. */
uint16_t    omk4_net_listening_port(const Omk4NetSession *s);
bool        omk4_net_is_ready(const Omk4NetSession *s);
bool        omk4_net_is_over(const Omk4NetSession *s);
uint32_t    omk4_net_local_player(const Omk4NetSession *s);
uint32_t    omk4_net_input_delay(const Omk4NetSession *s);
Omk4NetMode omk4_net_mode(const Omk4NetSession *s);
const char *omk4_net_status(const Omk4NetSession *s);
void        omk4_net_get_stats(const Omk4NetSession *s, Omk4NetStats *out_stats);

/* Poll network transport (receive packets, send due/retransmit packets, check
 * timeouts). Returns false when the session has ended (peer left / timeout). */
bool omk4_net_poll(Omk4NetSession *s, uint32_t wait_ms);

/* Submit local controller input for the next frame and execute rollback +
 * simulation advance cleanly:
 *  1. Polls transport and applies any newly confirmed remote inputs.
 *  2. If any previously predicted remote input differs from the confirmed
 *     input, rewinds to the snapshot before the earliest mispredicted frame
 *     and silently re-simulates forward up to current_frame.
 *  3. If local is within max_rollback frames of confirmed remote input,
 *     records local input at (next_frame + input_delay), saves snapshot,
 *     predicts missing remote input (repeat-last), steps simulation by 1
 *     frame, and publishes periodic state checksums for desync detection.
 *  4. Returns true if the simulation advanced by 1 frame, or false if waiting
 *     for handshake/remote catch-up (caller should keep polling).
 */
bool omk4_net_tick(Omk4NetSession *s, Omk4NetInput local_input);

/* Send BYE and destroy session. */
void omk4_net_destroy(Omk4NetSession *s);

/* ---- Lightweight UDP Relay / Lobby Server ---- */

/* Start a lightweight stateless-room UDP relay on bind_addr:port. */
Omk4NetRelay *omk4_net_relay_create(const char *bind_addr,
                                    uint16_t port,
                                    char *err_buf,
                                    size_t err_size);
uint16_t omk4_net_relay_port(const Omk4NetRelay *r);
/* Pump incoming packets and forward between matched room peers. */
void omk4_net_relay_poll(Omk4NetRelay *r, uint32_t wait_ms);
void omk4_net_relay_destroy(Omk4NetRelay *r);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_NET_H */
