/* Process-driven button repeat for the arcade ladder and the initials wheel.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* The wheel and the ladder each supply eight mask/action pairs. An
 * action gets a fresh process on the press, then every thirteen frames.
 * A release needs four clear samples to count. */
#define edge_timers GLOBAL(ref, 0x0053FF6Cu)        /* press and release for each button */
#define key_timers  GLOBAL(ref, 0x0053FF70u)        /* next repeat */
#define keys_shown  GLOBAL(ref, 0x0053FF74u)
#define keys_down   GLOBAL(ref, 0x0053FF78u)
#define counter(base, i) (*EDIT(uint32_t, (base) + (i)))

enum { KEY_COUNT = 8, REPEAT = 12, RELEASE = 3 };

static void keys_reset(void) {
    for (int i = 0; i < KEY_COUNT; i++) {
        counter(edge_timers, 2 * i) = 0;
        counter(edge_timers, 2 * i + 1) = RELEASE;
        counter(key_timers, i) = REPEAT;
        counter(keys_shown, i) = 0;
        counter(keys_down, i) = 0;
    }
    R0 = 0;
}
PORT(00428120) { keys_reset(); }

static void key_reset(void) {
    counter(AR4, IR1) = REPEAT;
    counter(AR3, IR0) = 0;
    counter(AR3, IR0 + 1) = R0 = RELEASE;
}
PORT(00427ac0) { key_reset(); }

static void key_action(void) {
    registers_aside();
    AR2 = *VIEW(uint32_t, AR1 + ++IR0);
    R2 = 17;
    process_create(AR2);
    if (!LEAVE) registers_back();
}

static void key_down(void) {
    R0 = counter(AR6, IR1);
    if (R0) {
        R0 = --counter(AR4, IR1);
        if ((int32_t)R0 >= 0) return;
        counter(AR4, IR1) = R0 = REPEAT;
    } else {
        R0 = counter(AR3, IR0) - 1;
        if ((int32_t)R0 >= 0) {
            counter(AR3, IR0) = R0;
            ++IR0;
            counter(AR3, IR0) = RELEASE;
            counter(AR4, IR1) = R0 = REPEAT;
            return;
        }
        counter(AR5, IR1) = counter(AR6, IR1) = R0 = 1;
        key_reset();
    }
    key_action();
}

static void key_up(void) {
    R0 = counter(AR6, IR1);
    if (!R0) return;
    R0 = counter(AR3, IR0 + 1) - 1;
    if ((int32_t)R0 >= 0) {
        counter(AR3, IR0 + 1) = R0;
        counter(AR3, IR0) = 0;
        counter(AR4, IR1) = R0 = REPEAT;
    } else {
        counter(AR5, IR1) = counter(AR6, IR1) = R0 = 0;
        key_reset();
    }
}

PORT(00427770) {
    if (!step_now()) {
        AR1 = AR6;
        keys_reset();
        AR3 = edge_timers;
        AR4 = key_timers;
        AR5 = keys_shown;
        AR6 = keys_down;
    } else {
        registers_back();
        if (LEAVE) return;
    }

    IR1 = KEY_COUNT - 1;
    do {
        IR0 = 2 * IR1;
        R3 = *VIEW(uint32_t, AR1 + IR0);
        read_buttons();
        if (LEAVE) return;
        TESTED = R3 & R0;
        if (R3 & R0) key_down();
        else key_up();
        if (LEAVE) return;
    } while (IR1--);
    registers_aside();
    if (!LEAVE) process_sleep(1, 0x00427770u, 1);
}
