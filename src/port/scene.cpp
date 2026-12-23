/* Everything on the screen: clearing it for the next scene, and the text that is not part of one.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* ---- the menus' lines of text --------------------------------------------------------------------------------- */

#define line_count GLOBAL(int32_t, 0x005416C8u)
#define line(i)    GLOBAL(ref, 0x005416D0u + 4 * (uint32_t)(i))
#define cursor     GLOBAL(ref, 0x00541770u)
static void lines_free(void) {
    for (int32_t i = 0; i < line_count; i++) {
        AR0 = line(i);
        object_free(AR0);
        line(i) = 0;
    }
    AR0 = cursor;
    cursor = 0;
    object_free(AR0);
    line_count = 0;
}
PORT(004a1e90) { lines_free(); }

/* ---- the next scene ----------------------------------------------------------------------------------------------- */

static void objects_reset(void) {
    objects_init();
    R0 = fighter_1 = fighter_2 = 0;
    heap_init();
    lights_init();
    camera_begin();
}
PORT(00428020) { objects_reset(); }

/* Ends everything but the running process, which goes on to show something else. */
PORT(004265c0) {
    lines_free();
    buttons_reset();
    port_call(0x00401370u);                        /* the frames that are unpacked */
    GLOBAL(uint32_t, 0x0053867Cu) = 0;
    glow_reset();
    process_kill_others();
    objects_reset();
    uint32_t r1 = R1;
    sounds_let_go();
    R1 = r1;
    R0 = 0;
    GLOBAL(uint32_t, 0x005414D0u) = 256;           /* all of the light */
}
PORT(004ac180) { GLOBAL(uint32_t, 0x0053867Cu) = R0; }

/* A picture that fades: as much as the scene says off its light in each frame. */
PORT(00426180) {
    int32_t left = (int32_t)(MOTION(AR1)->shade - GLOBAL(uint32_t, 0x00538304u));
    R0 = left < 0 ? 0 : (uint32_t)left;
    GLOBAL(uint32_t, 0x005414D0u) = 2 * R0;
    MOTION(AR1)->shade = R0;
    part_shade(AR1);
}
