/*
 * OpenMK4 — Deterministic Controller-Only UDP Rollback Netcode
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET omk4_sock_t;
#define OMK4_NO_SOCK INVALID_SOCKET
#define omk4_close_sock closesocket
#else
#if !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
typedef int omk4_sock_t;
#define OMK4_NO_SOCK (-1)
#define omk4_close_sock close
#endif

#include "omk4_net.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OMK4_NET_MAGIC             0x344B4D4Fu /* "OMK4" */
#define OMK4_NET_PROTO_VER         1u
#define OMK4_NET_HEADER_BYTES      8u
#define OMK4_NET_PER_PACKET_INPUTS 48u
#define OMK4_NET_CHECKSUM_INTERVAL 8u
#define OMK4_NET_CHECK_SLOTS       64u
#define OMK4_NET_HELD_MAX          512u
#define OMK4_NET_RESEND_MS         16u
#define OMK4_NET_KEEPALIVE_MS      200u
#define OMK4_NET_HELLO_MS          100u
#define OMK4_NET_SILENCE_MS        15000u
#define OMK4_NET_JOIN_TIMEOUT_MS   30000u
#define OMK4_NET_MAX_PKT_BYTES     512u

enum {
    OMK4_PKT_HELLO      = 1,
    OMK4_PKT_WELCOME    = 2,
    OMK4_PKT_INPUTS     = 3,
    OMK4_PKT_BYE        = 4,
    OMK4_PKT_FULL       = 5,
    OMK4_PKT_REFUSED    = 6,
    OMK4_PKT_RELAY_JOIN = 7
};

typedef struct Omk4HeldPkt {
    uint64_t due_ms;
    struct sockaddr_storage addr;
    socklen_t addr_len;
    uint16_t size;
    uint8_t  data[OMK4_NET_MAX_PKT_BYTES];
} Omk4HeldPkt;

typedef struct Omk4SnapshotSlot {
    uint64_t frame; /* state BEFORE stepping this frame (0 = empty) */
    size_t   size;
    uint8_t *data;
} Omk4SnapshotSlot;

typedef struct Omk4ChecksumSlot {
    uint64_t frame;
    uint64_t local_hash;
    uint64_t remote_hash;
    uint8_t  have_local;
    uint8_t  have_remote;
} Omk4ChecksumSlot;

typedef struct Omk4LoopQueue {
    Omk4HeldPkt pkts[OMK4_NET_HELD_MAX];
    uint32_t head;
    uint32_t count;
} Omk4LoopQueue;

struct Omk4NetSession {
    Omk4NetMode mode;
    omk4_sock_t sock;
    uint16_t    listening_port;

    bool     ready;
    bool     over;
    uint32_t local_player;   /* 0 = P1, 1 = P2 */
    uint32_t input_delay;    /* 0..OMK4_NET_MAX_DELAY */
    uint32_t max_rollback;   /* 0..OMK4_NET_MAX_ROLLBACK */
    uint64_t build_identity;
    uint32_t relay_room;

    struct sockaddr_storage peer_addr;
    socklen_t               peer_addr_len;
    bool                    peer_connected;

    /* In-process loopback peer wiring */
    struct Omk4NetSession *loop_peer;
    Omk4LoopQueue         *loop_inbox;
    uint64_t               virtual_now_ms;

    /* Callbacks & snapshot ring */
    Omk4NetCallbacks cb;
    size_t           state_buf_bytes;
    Omk4SnapshotSlot snaps[OMK4_NET_SNAPSHOT_SLOTS];

    /* Input history rings (1-based frames) */
    Omk4NetInput inputs[OMK4_NET_MAX_PLAYERS][OMK4_NET_INPUT_RING];
    Omk4NetInput used_remote[OMK4_NET_INPUT_RING];
    uint64_t     frame_hashes[OMK4_NET_INPUT_RING];
    uint64_t     given_ms[OMK4_NET_INPUT_RING];

    uint64_t known[OMK4_NET_MAX_PLAYERS];  /* contiguous known frame per player */
    uint64_t peer_acked_local;             /* highest local frame peer confirmed receiving */
    uint64_t current_frame;                /* last simulated frame */
    uint64_t confirmed_frame;              /* last frame where all inputs known & simmed */
    uint64_t earliest_mispred;             /* 0 if none, else earliest frame needing rollback */

    /* Checksum exchange & desync detection */
    uint64_t         latest_cksum_frame;
    uint64_t         latest_cksum_hash;
    Omk4ChecksumSlot checks[OMK4_NET_CHECK_SLOTS];

    /* Timing & RTT */
    uint64_t started_ms;
    uint64_t last_heard_ms;
    uint64_t last_sent_ms;
    uint64_t last_hello_ms;
    uint64_t remote_newest_ms;
    bool     local_dirty;

    /* Fault injection */
    Omk4NetSimFaults faults;
    uint32_t         fault_rng;
    Omk4LoopQueue   *held_out;

    Omk4NetStats stats;
    char         status[OMK4_NET_STATUS_MAX];
};

/* ---- Endianness helpers ---- */

static void put_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void put_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void put_u64(uint8_t *p, uint64_t v)
{
    put_u32(p, (uint32_t)(v & 0xFFFFFFFFu));
    put_u32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static uint64_t get_u64(const uint8_t *p)
{
    return (uint64_t)get_u32(p) | ((uint64_t)get_u32(p + 4) << 32);
}

static uint64_t widen_frame(uint32_t low, uint64_t around)
{
    uint64_t f = (around & ~UINT64_C(0xFFFFFFFF)) | (uint64_t)low;
    if (f + UINT64_C(0x80000000) < around) {
        f += UINT64_C(0x100000000);
    } else if (f > around + UINT64_C(0x80000000) && f >= UINT64_C(0x100000000)) {
        f -= UINT64_C(0x100000000);
    }
    return f;
}

static uint64_t os_now_ms(void)
{
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
#endif
}

static uint64_t session_now_ms(const Omk4NetSession *s)
{
    if (s->mode == OMK4_NET_MODE_LOOPBACK) {
        return s->virtual_now_ms;
    }
    return os_now_ms();
}

static uint32_t fault_rand(Omk4NetSession *s)
{
    uint32_t x = s->fault_rng;
    if (x == 0) {
        x = 0x9E3779B9u;
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s->fault_rng = x;
    return x;
}

static bool net_platform_init(char *err_buf, size_t err_size)
{
#ifdef _WIN32
    static bool wsa_started = false;
    if (!wsa_started) {
        WSADATA wsa;
        if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
            if (err_buf && err_size) {
                snprintf(err_buf, err_size, "WSAStartup failed");
            }
            return false;
        }
        wsa_started = true;
    }
#else
    (void)err_buf;
    (void)err_size;
#endif
    return true;
}

static bool same_sockaddr(const struct sockaddr_storage *a,
                          const struct sockaddr_storage *b)
{
    if (a->ss_family != b->ss_family || a->ss_family != AF_INET) {
        return false;
    }
    const struct sockaddr_in *ia = (const struct sockaddr_in *)a;
    const struct sockaddr_in *ib = (const struct sockaddr_in *)b;
    return ia->sin_port == ib->sin_port &&
           ia->sin_addr.s_addr == ib->sin_addr.s_addr;
}

static void set_status(Omk4NetSession *s, const char *msg)
{
    snprintf(s->status, sizeof(s->status), "%s", msg ? msg : "");
}

static void end_session(Omk4NetSession *s, const char *reason)
{
    if (!s->over) {
        set_status(s, reason);
    }
    s->over = true;
}

static void write_hdr(uint8_t *p, uint8_t type, uint8_t sender, uint8_t count)
{
    put_u32(p, OMK4_NET_MAGIC);
    p[4] = (uint8_t)OMK4_NET_PROTO_VER;
    p[5] = type;
    p[6] = sender;
    p[7] = count;
}

static void seed_delay_frames(Omk4NetSession *s)
{
    for (uint32_t p = 0; p < OMK4_NET_MAX_PLAYERS; p++) {
        for (uint32_t f = 0; f <= s->input_delay; f++) {
            s->inputs[p][f % OMK4_NET_INPUT_RING].buttons = 0u;
        }
        s->known[p] = s->input_delay;
    }
    s->peer_acked_local = s->input_delay;
}

static bool alloc_snapshots(Omk4NetSession *s, size_t state_buf_bytes,
                            char *err_buf, size_t err_size)
{
    s->state_buf_bytes = state_buf_bytes;
    if (state_buf_bytes == 0) {
        return true;
    }
    for (uint32_t i = 0; i < OMK4_NET_SNAPSHOT_SLOTS; i++) {
        s->snaps[i].data = (uint8_t *)calloc(1, state_buf_bytes);
        if (!s->snaps[i].data) {
            if (err_buf && err_size) {
                snprintf(err_buf, err_size, "out of memory allocating rollback snapshots");
            }
            return false;
        }
        s->snaps[i].frame = 0;
        s->snaps[i].size = 0;
    }
    return true;
}

static void free_snapshots(Omk4NetSession *s)
{
    for (uint32_t i = 0; i < OMK4_NET_SNAPSHOT_SLOTS; i++) {
        free(s->snaps[i].data);
        s->snaps[i].data = NULL;
        s->snaps[i].frame = 0;
        s->snaps[i].size = 0;
    }
}

/* ---- Transport send / fault injection ---- */

static void deliver_raw_now(Omk4NetSession *s,
                            const struct sockaddr_storage *addr,
                            socklen_t addr_len,
                            const uint8_t *data,
                            size_t size)
{
    if (size > OMK4_NET_MAX_PKT_BYTES) {
        return;
    }
    s->stats.packets_sent++;
    if (s->mode == OMK4_NET_MODE_LOOPBACK) {
        Omk4NetSession *peer = s->loop_peer;
        if (!peer || !peer->loop_inbox) {
            return;
        }
        Omk4LoopQueue *q = peer->loop_inbox;
        if (q->count >= OMK4_NET_HELD_MAX) {
            return;
        }
        uint32_t idx = (q->head + q->count) % OMK4_NET_HELD_MAX;
        q->pkts[idx].due_ms = session_now_ms(s);
        q->pkts[idx].size = (uint16_t)size;
        memcpy(q->pkts[idx].data, data, size);
        q->count++;
        return;
    }
    if (s->sock != OMK4_NO_SOCK && addr && addr_len > 0) {
        (void)sendto(s->sock, (const char *)data, (int)size, 0,
                     (const struct sockaddr *)addr, addr_len);
    }
}

static void flush_held_packets(Omk4NetSession *s, uint64_t now, bool flush_all)
{
    if (!s->held_out || s->held_out->count == 0) {
        return;
    }
    Omk4LoopQueue *q = s->held_out;
    /* Scan and emit any packet whose due_ms <= now (supports out-of-order jitter). */
    uint32_t remaining = 0;
    Omk4HeldPkt kept[OMK4_NET_HELD_MAX];
    for (uint32_t i = 0; i < q->count; i++) {
        uint32_t idx = (q->head + i) % OMK4_NET_HELD_MAX;
        Omk4HeldPkt *p = &q->pkts[idx];
        if (flush_all || p->due_ms <= now) {
            deliver_raw_now(s, &p->addr, p->addr_len, p->data, p->size);
        } else {
            kept[remaining++] = *p;
        }
    }
    q->head = 0;
    q->count = remaining;
    for (uint32_t i = 0; i < remaining; i++) {
        q->pkts[i] = kept[i];
    }
}

static void send_packet(Omk4NetSession *s,
                        const struct sockaddr_storage *addr,
                        socklen_t addr_len,
                        const uint8_t *data,
                        size_t size)
{
    if (size > OMK4_NET_MAX_PKT_BYTES) {
        return;
    }

    /* Fault injection: probabilistic packet drop (never drop BYE). */
    uint8_t pkt_type = (size >= OMK4_NET_HEADER_BYTES) ? data[5] : 0u;
    if (s->faults.drop_percent > 0 && pkt_type != OMK4_PKT_BYE) {
        uint32_t pct = s->faults.drop_percent > 90u ? 90u : s->faults.drop_percent;
        if ((fault_rand(s) % 100u) < pct) {
            s->stats.packets_dropped_sim++;
            return;
        }
    }

    if (s->faults.latency_ms == 0 && s->faults.jitter_ms == 0) {
        deliver_raw_now(s, addr, addr_len, data, size);
        return;
    }

    if (!s->held_out) {
        s->held_out = (Omk4LoopQueue *)calloc(1, sizeof(*s->held_out));
        if (!s->held_out) {
            deliver_raw_now(s, addr, addr_len, data, size);
            return;
        }
    }
    if (s->held_out->count >= OMK4_NET_HELD_MAX) {
        flush_held_packets(s, session_now_ms(s), true);
    }

    uint64_t due = session_now_ms(s) + (uint64_t)s->faults.latency_ms;
    if (s->faults.jitter_ms > 0) {
        due += (uint64_t)(fault_rand(s) % (s->faults.jitter_ms + 1u));
    }
    uint32_t idx = (s->held_out->head + s->held_out->count) % OMK4_NET_HELD_MAX;
    Omk4HeldPkt *h = &s->held_out->pkts[idx];
    h->due_ms = due;
    if (addr && addr_len > 0) {
        memcpy(&h->addr, addr, (size_t)addr_len);
        h->addr_len = addr_len;
    } else {
        memset(&h->addr, 0, sizeof(h->addr));
        h->addr_len = 0;
    }
    h->size = (uint16_t)size;
    memcpy(h->data, data, size);
    s->held_out->count++;
}

/* ---- Checksum & desync tracking ---- */

static void record_checksum(Omk4NetSession *s, uint64_t frame, uint64_t hash, bool is_local)
{
    if (frame == 0) {
        return;
    }
    uint32_t slot = OMK4_NET_CHECK_SLOTS;
    uint32_t oldest = 0;
    for (uint32_t i = 0; i < OMK4_NET_CHECK_SLOTS; i++) {
        if ((s->checks[i].have_local || s->checks[i].have_remote) &&
            s->checks[i].frame == frame) {
            slot = i;
            break;
        }
        if (s->checks[i].frame < s->checks[oldest].frame) {
            oldest = i;
        }
    }
    if (slot == OMK4_NET_CHECK_SLOTS) {
        slot = oldest;
        if (s->checks[slot].frame > frame) {
            return;
        }
        memset(&s->checks[slot], 0, sizeof(s->checks[slot]));
        s->checks[slot].frame = frame;
    }

    if (is_local) {
        s->checks[slot].local_hash = hash;
        s->checks[slot].have_local = 1;
        s->latest_cksum_frame = frame;
        s->latest_cksum_hash = hash;
    } else {
        s->checks[slot].remote_hash = hash;
        s->checks[slot].have_remote = 1;
    }

    if (s->checks[slot].have_local && s->checks[slot].have_remote &&
        s->checks[slot].local_hash != s->checks[slot].remote_hash) {
        if (s->stats.desync_frame == 0 || frame < s->stats.desync_frame) {
            s->stats.desync_frame = frame;
            s->stats.local_desync_hash = s->checks[slot].local_hash;
            s->stats.remote_desync_hash = s->checks[slot].remote_hash;
            char msg[OMK4_NET_STATUS_MAX];
            snprintf(msg, sizeof(msg),
                     "DESYNC at frame %llu (local=%016llx remote=%016llx)",
                     (unsigned long long)frame,
                     (unsigned long long)s->checks[slot].local_hash,
                     (unsigned long long)s->checks[slot].remote_hash);
            set_status(s, msg);
        }
    }
}

/* ---- Protocol packets ---- */

static void send_welcome(Omk4NetSession *s, uint32_t assigned_player)
{
    uint8_t pkt[OMK4_NET_HEADER_BYTES + 12u];
    write_hdr(pkt, OMK4_PKT_WELCOME, (uint8_t)s->local_player, 0u);
    pkt[8]  = (uint8_t)assigned_player;
    pkt[9]  = (uint8_t)s->input_delay;
    pkt[10] = (uint8_t)s->max_rollback;
    pkt[11] = 0u;
    put_u64(pkt + 12, s->build_identity);
    send_packet(s, &s->peer_addr, s->peer_addr_len, pkt, sizeof(pkt));
}

static void send_hello(Omk4NetSession *s)
{
    if (s->mode == OMK4_NET_MODE_RELAY_CLIENT) {
        uint8_t pkt[OMK4_NET_HEADER_BYTES + 16u];
        write_hdr(pkt, OMK4_PKT_RELAY_JOIN, 0u, 0u);
        put_u32(pkt + 8, s->relay_room);
        pkt[12] = (uint8_t)s->input_delay;
        pkt[13] = (uint8_t)s->max_rollback;
        put_u16(pkt + 14, 0u);
        put_u64(pkt + 16, s->build_identity);
        send_packet(s, &s->peer_addr, s->peer_addr_len, pkt, sizeof(pkt));
        return;
    }
    uint8_t pkt[OMK4_NET_HEADER_BYTES + 8u];
    write_hdr(pkt, OMK4_PKT_HELLO, 0u, 0u);
    put_u64(pkt + 8, s->build_identity);
    send_packet(s, &s->peer_addr, s->peer_addr_len, pkt, sizeof(pkt));
}

static void send_inputs_packet(Omk4NetSession *s)
{
    /* Layout:
     *   [0..7]   header (type=OMK4_PKT_INPUTS, sender=local_player, count=N)
     *   [8..11]  ack_remote_frame (u32: highest contiguous frame we have of remote)
     *   [12..15] first_frame (u32: frame of inputs[0])
     *   [16..19] cksum_frame (u32: latest confirmed checksum frame, 0 if none)
     *   [20..27] cksum_hash  (u64)
     *   [28..31] desync_frame (u32: first detected desync frame, 0 if none)
     *   [32..]   N * 4-byte Omk4NetInput buttons
     */
    const uint32_t remote = 1u - s->local_player;
    uint64_t first = s->peer_acked_local + 1u;
    uint64_t last = s->known[s->local_player];
    uint32_t count = 0u;
    if (last >= first) {
        if (last - first + 1u > OMK4_NET_PER_PACKET_INPUTS) {
            last = first + OMK4_NET_PER_PACKET_INPUTS - 1u;
        }
        count = (uint32_t)(last - first + 1u);
    }

    uint8_t pkt[32u + OMK4_NET_PER_PACKET_INPUTS * 4u];
    write_hdr(pkt, OMK4_PKT_INPUTS, (uint8_t)s->local_player, (uint8_t)count);
    put_u32(pkt + 8,  (uint32_t)s->known[remote]);
    put_u32(pkt + 12, (uint32_t)first);
    put_u32(pkt + 16, (uint32_t)s->latest_cksum_frame);
    put_u64(pkt + 20, s->latest_cksum_hash);
    put_u32(pkt + 28, (uint32_t)s->stats.desync_frame);

    for (uint32_t i = 0; i < count; i++) {
        uint64_t f = first + i;
        put_u32(pkt + 32u + (size_t)i * 4u,
                s->inputs[s->local_player][f % OMK4_NET_INPUT_RING].buttons);
    }

    send_packet(s, &s->peer_addr, s->peer_addr_len, pkt, 32u + (size_t)count * 4u);
}

static void handle_inputs_packet(Omk4NetSession *s, const uint8_t *data, size_t size)
{
    if (size < 32u) {
        return;
    }
    const uint32_t count = data[7];
    if (count > OMK4_NET_PER_PACKET_INPUTS || size < 32u + (size_t)count * 4u) {
        return;
    }

    const uint32_t local = s->local_player;
    const uint32_t remote = 1u - local;
    const uint64_t now = session_now_ms(s);

    /* Process remote's acknowledgement of our local inputs & measure RTT. */
    uint64_t ack = widen_frame(get_u32(data + 8), s->peer_acked_local);
    if (ack > s->peer_acked_local && ack <= s->known[local]) {
        if (ack > s->input_delay && ack + OMK4_NET_INPUT_RING > s->known[local]) {
            uint64_t given = s->given_ms[ack % OMK4_NET_INPUT_RING];
            if (given > 0 && now >= given && (now - given) < 5000u) {
                uint32_t sample = (uint32_t)(now - given);
                s->stats.rtt_ms = s->stats.rtt_ms
                    ? (uint32_t)((7u * s->stats.rtt_ms + sample + 4u) / 8u)
                    : sample;
            }
        }
        s->peer_acked_local = ack;
    }

    /* Process checksum from remote peer. */
    uint32_t ck_low = get_u32(data + 16);
    if (ck_low != 0u) {
        uint64_t ck_frame = widen_frame(ck_low, s->current_frame);
        uint64_t ck_hash = get_u64(data + 20);
        record_checksum(s, ck_frame, ck_hash, false);
    }

    /* Process remote desync notification. */
    uint32_t desync_low = get_u32(data + 28);
    if (desync_low != 0u && s->stats.desync_frame == 0u) {
        s->stats.desync_frame = widen_frame(desync_low, s->current_frame);
        char msg[OMK4_NET_STATUS_MAX];
        snprintf(msg, sizeof(msg), "Peer reported DESYNC at frame %llu",
                 (unsigned long long)s->stats.desync_frame);
        set_status(s, msg);
    }

    /* Ingest contiguous remote inputs and detect mispredictions. */
    if (count > 0u) {
        uint64_t first = widen_frame(get_u32(data + 12), s->known[remote]);
        for (uint32_t i = 0; i < count; i++) {
            uint64_t f = first + i;
            if (f != s->known[remote] + 1u) {
                continue;
            }
            Omk4NetInput in;
            in.buttons = get_u32(data + 32u + (size_t)i * 4u);
            s->inputs[remote][f % OMK4_NET_INPUT_RING] = in;
            s->known[remote] = f;
            s->remote_newest_ms = now;

            if (f <= s->current_frame) {
                if (s->used_remote[f % OMK4_NET_INPUT_RING].buttons != in.buttons) {
                    s->stats.mispredictions++;
                    if (s->earliest_mispred == 0u || f < s->earliest_mispred) {
                        s->earliest_mispred = f;
                    }
                }
            }
        }
    }
}

static void process_incoming_packet(Omk4NetSession *s,
                                    const uint8_t *data,
                                    size_t size,
                                    const struct sockaddr_storage *from,
                                    socklen_t from_len)
{
    if (size < OMK4_NET_HEADER_BYTES) {
        return;
    }
    if (get_u32(data) != OMK4_NET_MAGIC || data[4] != OMK4_NET_PROTO_VER) {
        return;
    }
    s->stats.packets_recv++;

    uint8_t type = data[5];
    uint64_t now = session_now_ms(s);

    if (s->mode == OMK4_NET_MODE_HOST) {
        if (type == OMK4_PKT_HELLO) {
            if (size < OMK4_NET_HEADER_BYTES + 8u ||
                get_u64(data + 8) != s->build_identity) {
                uint8_t rep[OMK4_NET_HEADER_BYTES];
                write_hdr(rep, OMK4_PKT_REFUSED, 0u, 0u);
                send_packet(s, from, from_len, rep, sizeof(rep));
                return;
            }
            if (s->peer_connected) {
                if (same_sockaddr(&s->peer_addr, from)) {
                    send_welcome(s, 1u);
                    return;
                }
                uint8_t rep[OMK4_NET_HEADER_BYTES];
                write_hdr(rep, OMK4_PKT_FULL, 0u, 0u);
                send_packet(s, from, from_len, rep, sizeof(rep));
                return;
            }
            memcpy(&s->peer_addr, from, (size_t)from_len);
            s->peer_addr_len = from_len;
            s->peer_connected = true;
            s->last_heard_ms = now;
            s->ready = true;
            send_welcome(s, 1u);
            char msg[OMK4_NET_STATUS_MAX];
            snprintf(msg, sizeof(msg), "Connected as P1 (delay=%u, rollback=%u)",
                     s->input_delay, s->max_rollback);
            set_status(s, msg);
            return;
        }
        if (!s->peer_connected || !same_sockaddr(&s->peer_addr, from)) {
            return;
        }
        s->last_heard_ms = now;
        if (type == OMK4_PKT_INPUTS) {
            handle_inputs_packet(s, data, size);
        } else if (type == OMK4_PKT_BYE) {
            end_session(s, "Remote player disconnected");
        }
        return;
    }

    /* Guest, relay client, or loopback */
    if (s->mode != OMK4_NET_MODE_LOOPBACK) {
        if (!same_sockaddr(&s->peer_addr, from)) {
            return;
        }
    }
    s->last_heard_ms = now;

    if (type == OMK4_PKT_WELCOME && size >= OMK4_NET_HEADER_BYTES + 12u && !s->ready) {
        if (get_u64(data + 12) != s->build_identity) {
            end_session(s, "Build identity mismatch with host");
            return;
        }
        uint32_t assigned = data[8];
        uint32_t delay = data[9];
        uint32_t rb = data[10];
        if (assigned >= OMK4_NET_MAX_PLAYERS || delay > OMK4_NET_MAX_DELAY ||
            rb > OMK4_NET_MAX_ROLLBACK) {
            end_session(s, "Invalid session parameters from host");
            return;
        }
        s->local_player = assigned;
        s->input_delay = delay;
        if (rb < s->max_rollback) {
            s->max_rollback = rb;
        }
        s->stats.input_delay = s->input_delay;
        s->stats.max_rollback_frames = s->max_rollback;
        seed_delay_frames(s);
        s->ready = true;
        char msg[OMK4_NET_STATUS_MAX];
        snprintf(msg, sizeof(msg), "Connected as P%u (delay=%u, rollback=%u)",
                 s->local_player + 1u, s->input_delay, s->max_rollback);
        set_status(s, msg);
    } else if (type == OMK4_PKT_INPUTS && s->ready) {
        handle_inputs_packet(s, data, size);
    } else if (type == OMK4_PKT_BYE) {
        end_session(s, "Peer disconnected");
    } else if (type == OMK4_PKT_FULL) {
        end_session(s, "Host session is full");
    } else if (type == OMK4_PKT_REFUSED) {
        end_session(s, "Connection refused (build mismatch)");
    }
}

/* ---- Socket creation ---- */

static Omk4NetSession *create_socket_session(const char *bind_addr,
                                             uint16_t port,
                                             size_t state_buf_bytes,
                                             const Omk4NetCallbacks *cb,
                                             char *err_buf,
                                             size_t err_size)
{
    if (!net_platform_init(err_buf, err_size)) {
        return NULL;
    }

    struct sockaddr_in bind_in;
    memset(&bind_in, 0, sizeof(bind_in));
    bind_in.sin_family = AF_INET;
    bind_in.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_in.sin_port = htons(port);

    if (bind_addr && bind_addr[0]) {
        struct addrinfo hints;
        struct addrinfo *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(bind_addr, NULL, &hints, &res) != 0 || !res) {
            if (err_buf && err_size) {
                snprintf(err_buf, err_size, "cannot resolve bind address '%s'", bind_addr);
            }
            return NULL;
        }
        bind_in.sin_addr = ((const struct sockaddr_in *)(const void *)res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }

    Omk4NetSession *s = (Omk4NetSession *)calloc(1, sizeof(*s));
    if (!s) {
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "out of memory");
        }
        return NULL;
    }
    s->sock = OMK4_NO_SOCK;
    if (cb) {
        s->cb = *cb;
    }
    if (!alloc_snapshots(s, state_buf_bytes, err_buf, err_size)) {
        free(s);
        return NULL;
    }

    s->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s->sock == OMK4_NO_SOCK ||
        bind(s->sock, (struct sockaddr *)&bind_in, sizeof(bind_in)) != 0) {
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "cannot bind UDP port %u", (unsigned)port);
        }
        if (s->sock != OMK4_NO_SOCK) {
            omk4_close_sock(s->sock);
        }
        free_snapshots(s);
        free(s);
        return NULL;
    }

#ifdef _WIN32
    u_long nonblock = 1;
    ioctlsocket(s->sock, FIONBIO, &nonblock);
#else
    int flags = fcntl(s->sock, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(s->sock, F_SETFL, flags | O_NONBLOCK);
    }
#endif

    struct sockaddr_in actual;
    socklen_t actual_len = sizeof(actual);
    if (getsockname(s->sock, (struct sockaddr *)&actual, &actual_len) == 0) {
        s->listening_port = ntohs(actual.sin_port);
    }

    s->started_ms = os_now_ms();
    s->last_heard_ms = s->started_ms;
    return s;
}

static bool parse_host_port(const char *spec,
                            char *host_out,
                            size_t host_cap,
                            uint16_t *port_out,
                            char *err_buf,
                            size_t err_size)
{
    if (!spec || !spec[0]) {
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "empty host address");
        }
        return false;
    }
    const char *colon = strrchr(spec, ':');
    unsigned long port = OMK4_NET_DEFAULT_PORT;
    size_t host_len = colon ? (size_t)(colon - spec) : strlen(spec);
    if (colon) {
        char *endp = NULL;
        port = strtoul(colon + 1, &endp, 10);
        if (!colon[1] || *endp != '\0' || port == 0 || port > 65535ul) {
            if (err_buf && err_size) {
                snprintf(err_buf, err_size, "invalid port in '%s'", spec);
            }
            return false;
        }
    }
    if (host_len == 0 || host_len >= host_cap) {
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "invalid host in '%s'", spec);
        }
        return false;
    }
    memcpy(host_out, spec, host_len);
    host_out[host_len] = '\0';
    *port_out = (uint16_t)port;
    return true;
}

/* ---- Public constructors ---- */

Omk4NetSession *omk4_net_host(const char *bind_addr,
                              uint16_t port,
                              uint32_t input_delay,
                              uint32_t max_rollback,
                              uint64_t build_identity,
                              size_t state_buf_bytes,
                              const Omk4NetCallbacks *cb,
                              char *err_buf,
                              size_t err_size)
{
    if (input_delay > OMK4_NET_MAX_DELAY) {
        input_delay = OMK4_NET_MAX_DELAY;
    }
    if (max_rollback > OMK4_NET_MAX_ROLLBACK) {
        max_rollback = OMK4_NET_MAX_ROLLBACK;
    }
    Omk4NetSession *s = create_socket_session(bind_addr, port, state_buf_bytes,
                                              cb, err_buf, err_size);
    if (!s) {
        return NULL;
    }
    s->mode = OMK4_NET_MODE_HOST;
    s->local_player = 0u;
    s->input_delay = input_delay;
    s->max_rollback = max_rollback;
    s->build_identity = build_identity;
    s->stats.input_delay = input_delay;
    s->stats.max_rollback_frames = max_rollback;
    seed_delay_frames(s);
    snprintf(s->status, sizeof(s->status),
             "Hosting on UDP port %u (waiting for P2...)",
             (unsigned)s->listening_port);
    return s;
}

static Omk4NetSession *join_remote_common(const char *host_and_port,
                                          Omk4NetMode mode,
                                          uint32_t room_code,
                                          uint32_t input_delay,
                                          uint32_t max_rollback,
                                          uint64_t build_identity,
                                          size_t state_buf_bytes,
                                          const Omk4NetCallbacks *cb,
                                          char *err_buf,
                                          size_t err_size)
{
    char host[256];
    uint16_t port = OMK4_NET_DEFAULT_PORT;
    if (!parse_host_port(host_and_port, host, sizeof(host), &port, err_buf, err_size)) {
        return NULL;
    }
    if (!net_platform_init(err_buf, err_size)) {
        return NULL;
    }

    struct addrinfo hints;
    struct addrinfo *res = NULL;
    char port_str[16];
    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    snprintf(port_str, sizeof(port_str), "%u", (unsigned)port);
    if (getaddrinfo(host, port_str, &hints, &res) != 0 || !res) {
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "cannot resolve '%s'", host);
        }
        return NULL;
    }

    const struct sockaddr_in *dst = (const struct sockaddr_in *)(const void *)res->ai_addr;
    bool is_loopback = (ntohl(dst->sin_addr.s_addr) >> 24) == 127u;

    Omk4NetSession *s = create_socket_session(is_loopback ? "127.0.0.1" : NULL, 0u,
                                              state_buf_bytes, cb, err_buf, err_size);
    if (!s) {
        freeaddrinfo(res);
        return NULL;
    }

    s->mode = mode;
    s->local_player = 1u;
    s->input_delay = input_delay > OMK4_NET_MAX_DELAY ? OMK4_NET_MAX_DELAY : input_delay;
    s->max_rollback = max_rollback > OMK4_NET_MAX_ROLLBACK ? OMK4_NET_MAX_ROLLBACK : max_rollback;
    s->build_identity = build_identity;
    s->relay_room = room_code;
    s->stats.input_delay = s->input_delay;
    s->stats.max_rollback_frames = s->max_rollback;

    memcpy(&s->peer_addr, res->ai_addr, res->ai_addrlen);
    s->peer_addr_len = (socklen_t)res->ai_addrlen;
    s->peer_connected = true;
    freeaddrinfo(res);

    snprintf(s->status, sizeof(s->status), "Connecting to %s...", host_and_port);
    send_hello(s);
    s->last_hello_ms = s->started_ms;
    return s;
}

Omk4NetSession *omk4_net_join(const char *host_and_port,
                              uint32_t max_rollback,
                              uint64_t build_identity,
                              size_t state_buf_bytes,
                              const Omk4NetCallbacks *cb,
                              char *err_buf,
                              size_t err_size)
{
    return join_remote_common(host_and_port, OMK4_NET_MODE_JOIN, 0u, 0u,
                              max_rollback, build_identity, state_buf_bytes,
                              cb, err_buf, err_size);
}

Omk4NetSession *omk4_net_join_relay(const char *relay_host_and_port,
                                    uint32_t room_code,
                                    uint32_t input_delay,
                                    uint32_t max_rollback,
                                    uint64_t build_identity,
                                    size_t state_buf_bytes,
                                    const Omk4NetCallbacks *cb,
                                    char *err_buf,
                                    size_t err_size)
{
    return join_remote_common(relay_host_and_port, OMK4_NET_MODE_RELAY_CLIENT,
                              room_code, input_delay, max_rollback,
                              build_identity, state_buf_bytes, cb,
                              err_buf, err_size);
}

bool omk4_net_create_loopback_pair(uint32_t input_delay,
                                   uint32_t max_rollback,
                                   uint64_t build_identity,
                                   size_t state_buf_bytes,
                                   const Omk4NetCallbacks *cb_a,
                                   const Omk4NetCallbacks *cb_b,
                                   Omk4NetSession **out_a,
                                   Omk4NetSession **out_b,
                                   char *err_buf,
                                   size_t err_size)
{
    if (!out_a || !out_b) {
        return false;
    }
    if (input_delay > OMK4_NET_MAX_DELAY) {
        input_delay = OMK4_NET_MAX_DELAY;
    }
    if (max_rollback > OMK4_NET_MAX_ROLLBACK) {
        max_rollback = OMK4_NET_MAX_ROLLBACK;
    }

    Omk4NetSession *a = (Omk4NetSession *)calloc(1, sizeof(*a));
    Omk4NetSession *b = (Omk4NetSession *)calloc(1, sizeof(*b));
    if (!a || !b) {
        free(a);
        free(b);
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "out of memory");
        }
        return false;
    }

    a->sock = OMK4_NO_SOCK;
    b->sock = OMK4_NO_SOCK;
    a->mode = OMK4_NET_MODE_LOOPBACK;
    b->mode = OMK4_NET_MODE_LOOPBACK;
    a->local_player = 0u;
    b->local_player = 1u;
    a->input_delay = b->input_delay = input_delay;
    a->max_rollback = b->max_rollback = max_rollback;
    a->build_identity = b->build_identity = build_identity;
    a->stats.input_delay = b->stats.input_delay = input_delay;
    a->stats.max_rollback_frames = b->stats.max_rollback_frames = max_rollback;
    if (cb_a) {
        a->cb = *cb_a;
    }
    if (cb_b) {
        b->cb = *cb_b;
    }

    a->loop_inbox = (Omk4LoopQueue *)calloc(1, sizeof(*a->loop_inbox));
    b->loop_inbox = (Omk4LoopQueue *)calloc(1, sizeof(*b->loop_inbox));
    if (!a->loop_inbox || !b->loop_inbox ||
        !alloc_snapshots(a, state_buf_bytes, err_buf, err_size) ||
        !alloc_snapshots(b, state_buf_bytes, err_buf, err_size)) {
        omk4_net_destroy(a);
        omk4_net_destroy(b);
        return false;
    }

    a->loop_peer = b;
    b->loop_peer = a;
    a->peer_connected = b->peer_connected = true;
    a->ready = b->ready = true;
    seed_delay_frames(a);
    seed_delay_frames(b);
    set_status(a, "Loopback P1 ready");
    set_status(b, "Loopback P2 ready");

    *out_a = a;
    *out_b = b;
    return true;
}

void omk4_net_set_faults(Omk4NetSession *s, const Omk4NetSimFaults *faults)
{
    if (!s) {
        return;
    }
    if (!faults) {
        memset(&s->faults, 0, sizeof(s->faults));
        return;
    }
    s->faults = *faults;
    s->fault_rng = faults->seed ? faults->seed : 0xA5A55A5Au;
}

void omk4_net_advance_virtual_clock(Omk4NetSession *s, uint64_t delta_ms)
{
    if (!s || s->mode != OMK4_NET_MODE_LOOPBACK) {
        return;
    }
    s->virtual_now_ms += delta_ms;
}

/* ---- Queries ---- */

uint16_t omk4_net_listening_port(const Omk4NetSession *s) { return s ? s->listening_port : 0u; }
bool omk4_net_is_ready(const Omk4NetSession *s) { return s ? s->ready : false; }
bool omk4_net_is_over(const Omk4NetSession *s) { return s ? s->over : true; }
uint32_t omk4_net_local_player(const Omk4NetSession *s) { return s ? s->local_player : 0u; }
uint32_t omk4_net_input_delay(const Omk4NetSession *s) { return s ? s->input_delay : 0u; }
Omk4NetMode omk4_net_mode(const Omk4NetSession *s) { return s ? s->mode : OMK4_NET_MODE_NONE; }
const char *omk4_net_status(const Omk4NetSession *s) { return s ? s->status : ""; }

void omk4_net_get_stats(const Omk4NetSession *s, Omk4NetStats *out_stats)
{
    if (!out_stats) {
        return;
    }
    memset(out_stats, 0, sizeof(*out_stats));
    if (!s) {
        return;
    }
    *out_stats = s->stats;
    out_stats->confirmed_frame = s->confirmed_frame;
    out_stats->current_frame = s->current_frame;
    uint32_t remote = 1u - s->local_player;
    out_stats->frame_advantage = (int32_t)((int64_t)s->current_frame - (int64_t)s->known[remote]);
}

/* ---- Polling ---- */

bool omk4_net_poll(Omk4NetSession *s, uint32_t wait_ms)
{
    if (!s || s->over) {
        return false;
    }

    if (s->mode == OMK4_NET_MODE_LOOPBACK) {
        uint64_t now = session_now_ms(s);
        flush_held_packets(s, now, false);
        while (s->loop_inbox && s->loop_inbox->count > 0) {
            uint32_t idx = s->loop_inbox->head;
            Omk4HeldPkt pkt = s->loop_inbox->pkts[idx];
            s->loop_inbox->head = (s->loop_inbox->head + 1u) % OMK4_NET_HELD_MAX;
            s->loop_inbox->count--;
            process_incoming_packet(s, pkt.data, pkt.size, NULL, 0);
        }
        bool need_send = s->local_dirty ||
                         (s->peer_acked_local < s->known[s->local_player] &&
                          now - s->last_sent_ms >= OMK4_NET_RESEND_MS) ||
                         (now - s->last_sent_ms >= OMK4_NET_KEEPALIVE_MS);
        if (s->ready && need_send) {
            send_inputs_packet(s);
            s->last_sent_ms = now;
            s->local_dirty = false;
        }
        flush_held_packets(s, now, false);
        return !s->over;
    }

    if (wait_ms > 0u) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(s->sock, &rfds);
        struct timeval tv;
        tv.tv_sec = (long)(wait_ms / 1000u);
        tv.tv_usec = (long)((wait_ms % 1000u) * 1000u);
        (void)select((int)s->sock + 1, &rfds, NULL, NULL, &tv);
    }

    /* Drain all available UDP datagrams. */
    uint8_t buf[OMK4_NET_MAX_PKT_BYTES];
    for (;;) {
        struct sockaddr_storage from;
        socklen_t from_len = sizeof(from);
        int got = (int)recvfrom(s->sock, (char *)buf, (int)sizeof(buf), 0,
                                (struct sockaddr *)&from, &from_len);
        if (got < 0) {
            break;
        }
        if (got >= (int)OMK4_NET_HEADER_BYTES) {
            process_incoming_packet(s, buf, (size_t)got, &from, from_len);
        }
    }

    uint64_t now = session_now_ms(s);
    if (!s->ready) {
        if ((s->mode == OMK4_NET_MODE_JOIN || s->mode == OMK4_NET_MODE_RELAY_CLIENT) &&
            now - s->last_hello_ms >= OMK4_NET_HELLO_MS) {
            send_hello(s);
            s->last_hello_ms = now;
        }
        if (s->mode != OMK4_NET_MODE_HOST && now - s->started_ms > OMK4_NET_JOIN_TIMEOUT_MS) {
            end_session(s, "Connection timed out");
        }
    } else {
        bool has_unacked = s->peer_acked_local < s->known[s->local_player];
        bool resend_due = has_unacked && (now - s->last_sent_ms >= OMK4_NET_RESEND_MS);
        bool keepalive_due = (now - s->last_sent_ms >= OMK4_NET_KEEPALIVE_MS);
        if (s->local_dirty || resend_due || keepalive_due || s->stats.desync_frame != 0u) {
            send_inputs_packet(s);
            s->last_sent_ms = now;
            s->local_dirty = false;
        }
        if (now - s->last_heard_ms > OMK4_NET_SILENCE_MS) {
            end_session(s, "Peer timed out (15s silence)");
        }
    }

    flush_held_packets(s, now, false);
    return !s->over;
}

/* ---- Rollback & Tick Execution ---- */

static Omk4NetInput predict_remote_input(const Omk4NetSession *s)
{
    uint32_t remote = 1u - s->local_player;
    if (s->known[remote] > 0u) {
        return s->inputs[remote][s->known[remote] % OMK4_NET_INPUT_RING];
    }
    Omk4NetInput neutral = {0u};
    return neutral;
}

static bool save_snapshot_for_frame(Omk4NetSession *s, uint64_t frame)
{
    if (!s->cb.save_state || s->state_buf_bytes == 0) {
        return true;
    }
    Omk4SnapshotSlot *slot = &s->snaps[frame % OMK4_NET_SNAPSHOT_SLOTS];
    size_t written = s->cb.save_state(s->cb.user_data, slot->data, s->state_buf_bytes);
    if (written == 0) {
        return false;
    }
    slot->frame = frame;
    slot->size = written;
    return true;
}

static void advance_confirmed_checksums(Omk4NetSession *s)
{
    uint64_t all_known = s->known[0] < s->known[1] ? s->known[0] : s->known[1];
    uint64_t target = s->current_frame < all_known ? s->current_frame : all_known;
    while (s->confirmed_frame < target) {
        s->confirmed_frame++;
        if ((s->confirmed_frame % OMK4_NET_CHECKSUM_INTERVAL) == 0u && s->cb.hash_state) {
            uint64_t h = s->frame_hashes[s->confirmed_frame % OMK4_NET_INPUT_RING];
            record_checksum(s, s->confirmed_frame, h, true);
        }
    }
}

static void run_pending_rollback(Omk4NetSession *s)
{
    if (s->earliest_mispred == 0u || s->earliest_mispred > s->current_frame) {
        s->earliest_mispred = 0u;
        return;
    }

    uint64_t rb_frame = s->earliest_mispred;
    s->earliest_mispred = 0u;

    Omk4SnapshotSlot *slot = &s->snaps[rb_frame % OMK4_NET_SNAPSHOT_SLOTS];
    if (!s->cb.load_state || slot->frame != rb_frame || slot->size == 0) {
        end_session(s, "Rollback snapshot missing (window exceeded)");
        return;
    }

    if (!s->cb.load_state(s->cb.user_data, slot->data, slot->size)) {
        end_session(s, "Failed to restore rollback snapshot");
        return;
    }

    uint32_t depth = (uint32_t)(s->current_frame - rb_frame + 1u);
    s->stats.rollbacks_total++;
    if (depth > s->stats.max_rollback_depth) {
        s->stats.max_rollback_depth = depth;
    }

    const uint32_t local = s->local_player;
    const uint32_t remote = 1u - local;

    for (uint64_t f = rb_frame; f <= s->current_frame; f++) {
        if (f > rb_frame) {
            (void)save_snapshot_for_frame(s, f);
        }
        Omk4NetInput pair[OMK4_NET_MAX_PLAYERS];
        pair[local] = s->inputs[local][f % OMK4_NET_INPUT_RING];
        if (f <= s->known[remote]) {
            pair[remote] = s->inputs[remote][f % OMK4_NET_INPUT_RING];
        } else {
            pair[remote] = predict_remote_input(s);
        }
        s->used_remote[f % OMK4_NET_INPUT_RING] = pair[remote];

        if (s->cb.step_frame) {
            s->cb.step_frame(s->cb.user_data, f, pair, true);
        }
        s->stats.resimulated_frames++;
        if (s->cb.hash_state) {
            s->frame_hashes[f % OMK4_NET_INPUT_RING] = s->cb.hash_state(s->cb.user_data);
        }
    }
}

bool omk4_net_tick(Omk4NetSession *s, Omk4NetInput local_input)
{
    if (!s || s->over) {
        return false;
    }

    (void)omk4_net_poll(s, 0u);
    if (!s->ready || s->over) {
        return false;
    }

    /* 1. Apply any rollback triggered by newly arrived remote inputs. */
    run_pending_rollback(s);
    if (s->over) {
        return false;
    }

    /* 2. Publish checksums for newly confirmed frames. */
    advance_confirmed_checksums(s);

    /* 3. Queue local input for (next_frame + input_delay) if not yet recorded. */
    const uint32_t local = s->local_player;
    const uint32_t remote = 1u - local;
    const uint64_t next_frame = s->current_frame + 1u;
    const uint64_t target_frame = next_frame + s->input_delay;

    if (s->known[local] < target_frame) {
        s->inputs[local][target_frame % OMK4_NET_INPUT_RING] = local_input;
        s->given_ms[target_frame % OMK4_NET_INPUT_RING] = session_now_ms(s);
        s->known[local] = target_frame;
        s->local_dirty = true;
    }

    /* 4. Check rollback horizon: never advance further than max_rollback ahead
     *    of confirmed remote input. */
    if (next_frame > s->known[remote] + s->max_rollback) {
        (void)omk4_net_poll(s, 0u);
        return false;
    }

    /* 5. Save snapshot BEFORE stepping next_frame. */
    if (!save_snapshot_for_frame(s, next_frame)) {
        end_session(s, "Failed to save rollback snapshot");
        return false;
    }

    /* 6. Gather inputs (confirmed or predicted) and advance simulation 1 tick. */
    Omk4NetInput pair[OMK4_NET_MAX_PLAYERS];
    pair[local] = s->inputs[local][next_frame % OMK4_NET_INPUT_RING];
    if (next_frame <= s->known[remote]) {
        pair[remote] = s->inputs[remote][next_frame % OMK4_NET_INPUT_RING];
    } else {
        pair[remote] = predict_remote_input(s);
        s->stats.predicted_frames++;
    }
    s->used_remote[next_frame % OMK4_NET_INPUT_RING] = pair[remote];

    if (s->cb.step_frame) {
        s->cb.step_frame(s->cb.user_data, next_frame, pair, false);
    }
    s->current_frame = next_frame;

    if (s->cb.hash_state) {
        s->frame_hashes[next_frame % OMK4_NET_INPUT_RING] = s->cb.hash_state(s->cb.user_data);
    }

    advance_confirmed_checksums(s);
    (void)omk4_net_poll(s, 0u);
    return true;
}

void omk4_net_destroy(Omk4NetSession *s)
{
    if (!s) {
        return;
    }
    if (!s->over && s->peer_connected) {
        uint8_t bye[OMK4_NET_HEADER_BYTES];
        write_hdr(bye, OMK4_PKT_BYE, (uint8_t)s->local_player, 0u);
        for (int i = 0; i < 3; i++) {
            send_packet(s, &s->peer_addr, s->peer_addr_len, bye, sizeof(bye));
        }
        flush_held_packets(s, session_now_ms(s), true);
    }
    if (s->mode == OMK4_NET_MODE_LOOPBACK && s->loop_peer) {
        s->loop_peer->loop_peer = NULL;
    }
    if (s->sock != OMK4_NO_SOCK) {
        omk4_close_sock(s->sock);
    }
    free(s->loop_inbox);
    free(s->held_out);
    free_snapshots(s);
    free(s);
}

/* ---- Lightweight UDP Relay / Lobby Server ---- */

#define OMK4_RELAY_MAX_ROOMS 32u

typedef struct Omk4RelayRoom {
    bool                    active;
    uint32_t                room_code;
    uint32_t                input_delay;
    uint32_t                max_rollback;
    uint64_t                identity;
    bool                    has_peer[2];
    struct sockaddr_storage peer_addr[2];
    socklen_t               peer_len[2];
    uint64_t                last_seen_ms;
} Omk4RelayRoom;

struct Omk4NetRelay {
    omk4_sock_t   sock;
    uint16_t      port;
    Omk4RelayRoom rooms[OMK4_RELAY_MAX_ROOMS];
};

Omk4NetRelay *omk4_net_relay_create(const char *bind_addr,
                                    uint16_t port,
                                    char *err_buf,
                                    size_t err_size)
{
    if (!net_platform_init(err_buf, err_size)) {
        return NULL;
    }

    struct sockaddr_in bind_in;
    memset(&bind_in, 0, sizeof(bind_in));
    bind_in.sin_family = AF_INET;
    bind_in.sin_addr.s_addr = htonl(INADDR_ANY);
    bind_in.sin_port = htons(port);

    if (bind_addr && bind_addr[0]) {
        struct addrinfo hints;
        struct addrinfo *res = NULL;
        memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_INET;
        hints.ai_socktype = SOCK_DGRAM;
        if (getaddrinfo(bind_addr, NULL, &hints, &res) != 0 || !res) {
            if (err_buf && err_size) {
                snprintf(err_buf, err_size, "cannot resolve relay bind addr");
            }
            return NULL;
        }
        bind_in.sin_addr = ((const struct sockaddr_in *)(const void *)res->ai_addr)->sin_addr;
        freeaddrinfo(res);
    }

    Omk4NetRelay *r = (Omk4NetRelay *)calloc(1, sizeof(*r));
    if (!r) {
        return NULL;
    }
    r->sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (r->sock == OMK4_NO_SOCK ||
        bind(r->sock, (struct sockaddr *)&bind_in, sizeof(bind_in)) != 0) {
        if (r->sock != OMK4_NO_SOCK) {
            omk4_close_sock(r->sock);
        }
        free(r);
        if (err_buf && err_size) {
            snprintf(err_buf, err_size, "cannot bind relay UDP port %u", (unsigned)port);
        }
        return NULL;
    }
#ifdef _WIN32
    u_long nonblock = 1;
    ioctlsocket(r->sock, FIONBIO, &nonblock);
#else
    int flags = fcntl(r->sock, F_GETFL, 0);
    if (flags >= 0) {
        (void)fcntl(r->sock, F_SETFL, flags | O_NONBLOCK);
    }
#endif
    struct sockaddr_in actual;
    socklen_t len = sizeof(actual);
    if (getsockname(r->sock, (struct sockaddr *)&actual, &len) == 0) {
        r->port = ntohs(actual.sin_port);
    }
    return r;
}

uint16_t omk4_net_relay_port(const Omk4NetRelay *r) { return r ? r->port : 0u; }

static void relay_send_welcome(Omk4NetRelay *r, Omk4RelayRoom *rm, uint32_t slot)
{
    uint8_t pkt[OMK4_NET_HEADER_BYTES + 12u];
    write_hdr(pkt, OMK4_PKT_WELCOME, 0u, 0u);
    pkt[8]  = (uint8_t)slot;
    pkt[9]  = (uint8_t)rm->input_delay;
    pkt[10] = (uint8_t)rm->max_rollback;
    pkt[11] = 0u;
    put_u64(pkt + 12, rm->identity);
    (void)sendto(r->sock, (const char *)pkt, (int)sizeof(pkt), 0,
                 (const struct sockaddr *)&rm->peer_addr[slot], rm->peer_len[slot]);
}

void omk4_net_relay_poll(Omk4NetRelay *r, uint32_t wait_ms)
{
    if (!r || r->sock == OMK4_NO_SOCK) {
        return;
    }
    if (wait_ms > 0u) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(r->sock, &rfds);
        struct timeval tv;
        tv.tv_sec = (long)(wait_ms / 1000u);
        tv.tv_usec = (long)((wait_ms % 1000u) * 1000u);
        (void)select((int)r->sock + 1, &rfds, NULL, NULL, &tv);
    }

    uint64_t now = os_now_ms();
    uint8_t buf[OMK4_NET_MAX_PKT_BYTES];
    for (;;) {
        struct sockaddr_storage from;
        socklen_t from_len = sizeof(from);
        int got = (int)recvfrom(r->sock, (char *)buf, (int)sizeof(buf), 0,
                                (struct sockaddr *)&from, &from_len);
        if (got < 0) {
            break;
        }
        if (got < (int)OMK4_NET_HEADER_BYTES ||
            get_u32(buf) != OMK4_NET_MAGIC || buf[4] != OMK4_NET_PROTO_VER) {
            continue;
        }
        uint8_t type = buf[5];
        if (type == OMK4_PKT_RELAY_JOIN && got >= (int)(OMK4_NET_HEADER_BYTES + 16u)) {
            uint32_t room_code = get_u32(buf + 8);
            uint32_t delay = buf[12];
            uint32_t rb = buf[13];
            uint64_t ident = get_u64(buf + 16);

            Omk4RelayRoom *rm = NULL;
            Omk4RelayRoom *free_rm = NULL;
            for (uint32_t i = 0; i < OMK4_RELAY_MAX_ROOMS; i++) {
                if (r->rooms[i].active && r->rooms[i].room_code == room_code) {
                    rm = &r->rooms[i];
                    break;
                }
                if (!r->rooms[i].active && !free_rm) {
                    free_rm = &r->rooms[i];
                }
            }
            if (!rm) {
                if (!free_rm) {
                    continue;
                }
                rm = free_rm;
                memset(rm, 0, sizeof(*rm));
                rm->active = true;
                rm->room_code = room_code;
                rm->input_delay = delay > OMK4_NET_MAX_DELAY ? OMK4_NET_MAX_DELAY : delay;
                rm->max_rollback = rb > OMK4_NET_MAX_ROLLBACK ? OMK4_NET_MAX_ROLLBACK : rb;
                rm->identity = ident;
            }
            rm->last_seen_ms = now;

            if (rm->has_peer[0] && same_sockaddr(&rm->peer_addr[0], &from)) {
                if (rm->has_peer[1]) {
                    relay_send_welcome(r, rm, 0u);
                }
                continue;
            }
            if (rm->has_peer[1] && same_sockaddr(&rm->peer_addr[1], &from)) {
                relay_send_welcome(r, rm, 1u);
                continue;
            }
            if (!rm->has_peer[0]) {
                rm->has_peer[0] = true;
                memcpy(&rm->peer_addr[0], &from, (size_t)from_len);
                rm->peer_len[0] = from_len;
            } else if (!rm->has_peer[1]) {
                if (rm->identity != ident) {
                    uint8_t rep[OMK4_NET_HEADER_BYTES];
                    write_hdr(rep, OMK4_PKT_REFUSED, 0u, 0u);
                    (void)sendto(r->sock, (const char *)rep, (int)sizeof(rep), 0,
                                 (const struct sockaddr *)&from, from_len);
                    continue;
                }
                rm->has_peer[1] = true;
                memcpy(&rm->peer_addr[1], &from, (size_t)from_len);
                rm->peer_len[1] = from_len;
                relay_send_welcome(r, rm, 0u);
                relay_send_welcome(r, rm, 1u);
            } else {
                uint8_t rep[OMK4_NET_HEADER_BYTES];
                write_hdr(rep, OMK4_PKT_FULL, 0u, 0u);
                (void)sendto(r->sock, (const char *)rep, (int)sizeof(rep), 0,
                             (const struct sockaddr *)&from, from_len);
            }
            continue;
        }

        /* Forward game packets between matched peers. */
        for (uint32_t i = 0; i < OMK4_RELAY_MAX_ROOMS; i++) {
            Omk4RelayRoom *rm = &r->rooms[i];
            if (!rm->active || !rm->has_peer[0] || !rm->has_peer[1]) {
                continue;
            }
            int dst_slot = -1;
            if (same_sockaddr(&rm->peer_addr[0], &from)) {
                dst_slot = 1;
            } else if (same_sockaddr(&rm->peer_addr[1], &from)) {
                dst_slot = 0;
            }
            if (dst_slot >= 0) {
                rm->last_seen_ms = now;
                (void)sendto(r->sock, (const char *)buf, got, 0,
                             (const struct sockaddr *)&rm->peer_addr[dst_slot],
                             rm->peer_len[dst_slot]);
                if (type == OMK4_PKT_BYE) {
                    rm->active = false;
                }
                break;
            }
        }
    }

    /* Expire idle rooms after 60 seconds. */
    for (uint32_t i = 0; i < OMK4_RELAY_MAX_ROOMS; i++) {
        if (r->rooms[i].active && now - r->rooms[i].last_seen_ms > 60000u) {
            r->rooms[i].active = false;
        }
    }
}

void omk4_net_relay_destroy(Omk4NetRelay *r)
{
    if (!r) {
        return;
    }
    if (r->sock != OMK4_NO_SOCK) {
        omk4_close_sock(r->sock);
    }
    free(r);
}
