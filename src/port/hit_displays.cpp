/* Marks left by a blow, flashes and the damage limit sign.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* A mark on the ground. The options setting is honoured even if the
 * caller has already chosen the position. */
PORT(00427380) {
    if (!blood_is_on) return;
    struct pointers saved = POINTERS;
    ref he = AR6;
    if (object_from_script(REF(0x004E0760u))) {
        struct object *mark = OBJECT(AR6);
        bleeds(AR6, he);
        mark->kind = 604;
        mark->position = vector{F3, -0.01_f, F4};
        AR0 = mark->parts;
        PART(AR0)->angles.x = F0 = 1.5_f;
        show_in_world();
    }
    if (!LEAVE) POINTERS = saved;
}

/* Three neighbouring entries are empty in this version. */

PORT(00427b70) {
    R2 = 619;
    AR2 = 0x00427B90u;
    process_create(AR2);
}

PORT(00427b90) {
    motions_start_over();
    if (LEAVE) return;
    parts_find_places();
    if (LEAVE) return;
    R0 = 10;
    motion_with(R0);
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        AR2 = AR1;
        ref body = AR6;
        if (object_from_script(REF(0x004E0778u))) {
            struct object *flash = OBJECT(AR6);
            flash->kind = R0 = 154;
            flash->position = MOTION(AR2)->place;
            object_sized();
            MOTION(AR1)->size = F0 = 1.3_f;
            show_in_world();
        }
        if (LEAVE) return;
        AR6 = body;
        play_from_list(SOUNDS_2, 25);
        if (LEAVE) return;
    }
    AR4 = OBJECT(AR6)->light;
    OBJECT(AR4)->brightness = F0 = 0.99_f;
    AR0 = OBJECT(AR4)->owner;
    EDIT(struct process, AR0)->number[2] = F0 = -1.0_f;
    process_end();
}

/* A sound identified by a word in one of the game's tables. The sound
 * option and signed pointer are checked before that word is fetched. */

/* Maximum damage. Each entry in the sign's list gives its speed in
 * depth and the time to hold it. A duration of zero ends the display. */
PORT(00427b50) { process_start(0x00427CF0u, 618); }
PORT(00427cf0) {
    if (!step_now()) {
        R0 = REF(0x004E08BCu);
        port_call(0x0048A010u);
        if (LEAVE) return;
        AR1 = REF(0x0050FD64u);
        object_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end();
            return;
        }
        AR6 = AR0;
        struct object *sign = OBJECT(AR6);
        sign->kind = 654;
        sign->position.x = 0.0_f;
        sign->position.y = F0 = -60.0_f;
        show_flat(drawn_fe10, AR0, 0xA2);
        if (LEAVE) return;
        sign->position.z = F0 = 10.0_f;
        AR4 = REF(0x004E05F0u);
    }

    R0 = *VIEW(uint32_t, AR4);
    ++AR4;
    OBJECT(AR6)->velocity.z = F0;
    AR2 = *VIEW(uint32_t, AR4);
    ++AR4;
    set_flag(ZERO, !AR2);
    if (AR2) {
        process_sleep(AR2, 0x00427CF0u, 1);
        return;
    }
    AR0 = AR6;
    set_flag(ZERO, !AR0);
    object_free(AR0);
    if (!LEAVE) process_end();
}
