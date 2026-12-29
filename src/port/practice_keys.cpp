/* Practice's on-screen history. A four-place queue for each player feeds
 * the four icons, each drawn as a particle of the strip's only part.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

static void append(uint32_t queue, uint32_t event) {
    for (unsigned i = 0; i < 3; i++) {
        REGISTER(queue + i * 4) = REGISTER(queue + i * 4 + 4);
    }
    REGISTER(queue + 12) = event;
}
PORT(004aa380) { append(c->argument[0], c->argument[1]); }
static void unpack(uint32_t packed) {
    R0 = packed & 0xFFFF;
    R1 = packed >> 16;
}
PORT(004aa3a0) { unpack(c->argument[0]); }

static uint32_t history(unsigned side) { return side ? 0x00541358u : 0x00541318u; }
static void remember(unsigned side) {
    uint32_t queue = history(side);
    uint32_t buttons = REGISTER(0x004D30D4u) >> (8 * side);
    uint32_t other = REGISTER(0x004D30D8u) >> (4 * side);
    if (buttons & 16) append(queue, 11 << 16);
    if (buttons & 64) append(queue, 12 << 16);
    for (unsigned i = 0; i < 3; ++i) {
        if (other & (1u << i)) append(queue, (13 + i) << 16);
    }
    if (buttons & 32) append(queue, 16 << 16);
    if (buttons & 15) append(queue, (buttons & 15) << 16);
}
PORT(004aa3c0) { remember(0); }
PORT(004aa4b0) { remember(1); }

static void strip(void) {
    ref bar = object_create();
    if (!bar) return;
    OBJECT(bar)->flags |= 0x20000;
    show_flat(drawn_fe10, bar, 0xA2);
    if (LEAVE) return;
    ref part = part_create();
    PART(part)->mesh = 0;
    OBJECT(bar)->parts = part;
    PART(part)->siblings.next = bar;
    R0 = 4;
    part_add_particles(part, R0);
    ref first = AR0;
    F1 = -0.1_f;
    while (AR0) {
        struct particle *icon = EDIT(struct particle, AR0);
        AR1 = REF(0x00513724u);
        icon->position = vector{F1, 0.0_f, number_in(AR1)};      /* the third number is its mesh, as for a letter */
        F1 += 0.06_f;
        AR0 = icon->next;
    }
    AR0 = bar;
    AR1 = first;
}
PORT(004aa5a0) { strip(); }

PORT(004aa6e0) {
    unsigned side = AR4 != fighter_1_process;
    uint32_t queue = history(side);
    if (!step_now()) {
        for (unsigned i = 0; i < 4; ++i) {
            REGISTER(queue + 4 * i) = 0;
        }
        strip();
        SELF->local[0] = AR1;
        OBJECT(AR0)->position.x = side ? 120.0_f : -120.0_f;
        OBJECT(AR0)->position.y = 110.0_f;
    }
    remember(side);
    AR0 = SELF->local[0];
    for (unsigned i = 0; i < 4; ++i) {
        unpack(REGISTER(queue + 4 * i));
        AR1 = REF(REGISTER(0x004F1EE0u + 4 * R1));
        *EDIT(ref, AR0 + 3) = AR1;
        AR0 = *VIEW(ref, AR0);
    }
    process_sleep(1, 0x004AA6E0u, 1);
}
