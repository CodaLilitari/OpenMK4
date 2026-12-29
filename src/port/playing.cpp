/* Playing an animation while a move waits for it.
 *
 * A move is a process, and these are routines it calls: each runs over many frames, and then the process goes on where it
 * was called from. A step of theirs lasts one frame. Animations play at one picture a frame, or two.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

typedef void player(void);                    /* shows the next picture; carry is set at the end */

/* The animation is at its end: one frame more, and back. */
#define PLAY_OVER 0x00429670u
static void play_over(void) {
    if (step_now()) process_return();
    else process_sleep(1, PLAY_OVER, 1);
}
PORT(00429670) { play_over(); }

/* Shows the next picture, and goes on in the same routine unless it was the last. */
static void play_one(player *play, uint32_t routine) {
    play();
    if (LEAVE) return;
    if (FLAGS & CARRY) play_over();
    else process_sleep(1, routine, 1);
}

/* It does not go on by itself any more. */
void animation_hold(void) { AR0 = AR6; object_stop(AR0); }

/* ---- to the end ------------------------------------------------------------------------------------------- */

static void play_to_end(player *play, uint32_t routine) {
    if (!step_now()) animation_hold();
    play_one(play, routine);
}
static void to_end(void) { play_to_end(frame_play, 0x00429520u); }
static void to_end_fast(void) { play_to_end(frame_play_fast, 0x00429590u); }
static void to_begin(void) { play_to_end(frame_play_back, 0x00429600u); }
PORT(00429520) { to_end(); }
PORT(00429590) { to_end_fast(); }
PORT(00429600) { to_begin(); }

static void frame_noted(void) { R0 = (uint32_t)OBJECT(AR6)->frame; }
static void from_first(void) { R0 = 0; OBJECT(AR6)->frame = 0; }
void play_from_here(void) { frame_noted(); to_end(); }
void play_from_here_fast(void) { frame_noted(); to_end_fast(); }
void play_back_from_here(void) { frame_noted(); to_begin(); }
void play_from_first(void) { from_first(); to_end(); }
void play_fast(void) { R0 = 0; to_end_fast(); }
PORT(00428d10) { play_from_here(); }
PORT(00429220) { play_fast(); }
PORT(00429200) { play_from_here_fast(); }
PORT(00428d50) { play_from_first(); }

static void back_from(void) { OBJECT(AR6)->frame = (int32_t)R0; to_begin(); }
void play_back(void) {                        /* all of it */
    AR0 = OBJECT(AR6)->animation;
    R0 = *VIEW(uint32_t, AR0 + 1) - 1;
    back_from();
}
PORT(004293a0) { back_from(); }
PORT(00429380) { play_back_from_here(); }
PORT(00429460) { play_back(); }

/* ---- for R5 frames ------------------------------------------------------------------------------------------- */

void play_frames(void) {
    if (!step_now()) {
        animation_hold();
    } else if (--R5) {
    } else {
        process_return();
        return;
    }
    play_one(frame_play, 0x00429490u);
}
PORT(00429490) { play_frames(); }

void play_back_frames(void) {
    if (step_now()) {
        if (!--R5) {
            process_return();
            return;
        }
    }
    play_one(frame_play_back, 0x004293C0u);
}
PORT(004293c0) { play_back_frames(); }

/* The same picture for all of them. */
void show_frame_for(void) {
    if (step_now()) {
        if (!--R5) {
            process_return();
            return;
        }
    }
    frame_go(R5);
    if (!LEAVE) process_sleep(1, 0x004284E0u, 1);
}
PORT(004284e0) { show_frame_for(); }

/* ---- up to frame R5 --------------------------------------------------------------------------------------------- */

void play_until(void) {
    uint32_t step = step_now();
    if (step > 1) {
        process_return();
        return;
    }
    if (step) {
        R1 = (uint32_t)OBJECT(AR6)->frame;
        if ((int32_t)R1 >= (int32_t)R5) {
            frame_show();
            if (!LEAVE) process_sleep(1, 0x00428D70u, 2);
            return;
        }
    }
    play_one(frame_play, 0x00428D70u);
}
void play_from_first_until(void) { from_first(); play_until(); }
PORT(00428d70) { play_until(); }
PORT(00428d30) { play_from_first_until(); }

void play_until_fast(void) {
    if (step_now() > 1) {
        process_return();
        return;
    }
    frame_play_fast();
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        play_over();
        return;
    }
    R0 = (uint32_t)OBJECT(AR6)->frame;
    if ((int32_t)R0 >= (int32_t)R5) {
        frame_go(R5);
        if (!LEAVE) process_sleep(1, 0x00429230u, 2);
        return;
    }
    process_sleep(1, 0x00429230u, 1);
}
PORT(00429230) { play_until_fast(); }

void play_back_until(void) {
    if (!step_now()) {
        animation_hold();
    } else {
        R1 = (uint32_t)OBJECT(AR6)->frame;
        if ((int32_t)R1 <= (int32_t)R5) {
            process_return();
            return;
        }
    }
    play_one(frame_play_back, 0x004292F0u);
}
PORT(004292f0) { play_back_until(); }

/* ---- at half the pace --------------------------------------------------------------------------------------------- */

static void back_with_end(void) { process_return(); }
static void back_at_end(void) { FLAGS |= CARRY; back_with_end(); }
PORT(004296d0) { back_with_end(); }
PORT(004296b0) { back_at_end(); }

/* One picture, and one half way to the next. Carry is set if there is no next. */
#define HALF_PACE 0x00429120u
static void one_and_a_half(void) {
    switch (step_now()) {
    case 0:
        frame_show();
        if (!LEAVE) process_sleep(1, HALF_PACE, 1);
        return;
    case 1:
        R1 = (uint32_t)OBJECT(AR6)->frame + 1;
        AR4 = OBJECT(AR6)->animation;
        if ((int32_t)R1 >= (int32_t)*VIEW(uint32_t, AR4 + 1)) {
            back_at_end();
            return;
        }
        F0 = 0.5_f;
        object_blend();
        process_sleep(1, HALF_PACE, 2);
        return;
    default:
        FLAGS &= ~(uint32_t)CARRY;
        process_return();
    }
}
PORT(00429120) { one_and_a_half(); }
void play_faster_until(void) {                /* that way until picture R5 */
    if (step_now()) {
        if (FLAGS & CARRY) {
            back_with_end();
            return;
        }
        frame_next();
        R1 = (uint32_t)OBJECT(AR6)->frame;
        if ((int32_t)R1 >= (int32_t)R5) {
            frame_show();
            if (!LEAVE) process_return();
            return;
        }
    }
    process_call(one_and_a_half, 0x00428F60u, 1);
}
PORT(00428f60) { play_faster_until(); }

void show_last(void) {
    AR0 = OBJECT(AR6)->animation;
    R0 = *VIEW(uint32_t, AR0 + 1) - 1;
    frame_go(R0);
}
PORT(004298d0) { show_last(); }

/* The next picture. The last one stays. */
void frame_go_on(void) {
    AR0 = OBJECT(AR6)->animation;
    R0 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R0 >= VIEW(struct animation, AR0)->count) show_last();
    else frame_go(R0);
}
PORT(004297f0) { frame_go_on(); }

void play_slowly_on(void) {
    if (step_now()) {
        if (!(FLAGS & CARRY)) frame_next();
        if (FLAGS & CARRY) {
            show_last();
            if (!LEAVE) process_return();
            return;
        }
    }
    process_call(one_and_a_half, 0x00428EA0u, 1);
}
void play_slowly(void) { from_first(); play_slowly_on(); }
PORT(00428ea0) { play_slowly_on(); }
PORT(00428e80) { play_slowly(); }

/* For R5 pictures. */
void play_slowly_frames(void) {
    if (step_now()) {
        if (FLAGS & CARRY || !--R5) {
            back_with_end();
            return;
        }
        AR0 = OBJECT(AR6)->animation;
        frame_next();
        if (FLAGS & CARRY) {
            process_return();
            return;
        }
    }
    process_call(one_and_a_half, 0x00429040u, 1);
}
PORT(00429040) { play_slowly_frames(); }

/* ---- from one animation into another --------------------------------------------------------------------------------- */

/* From how he stands into picture R5 of AR4, R6 of the way more in each frame, beginning at R7. AR5 is a routine to call
 * every frame, or 0. */
static void blend_begin(void) {
    animation_hold();
    AR0 = OBJECT(AR6)->animation;
    int32_t count = *VIEW(int32_t, AR0 + 1);
    R0 = (uint32_t)OBJECT(AR6)->frame;
    if ((int32_t)R0 >= count) R0 = (uint32_t)(count - 1);
    OBJECT(AR6)->frame = (int32_t)R0;
    frame_show();
}
PORT(00428bc0) { blend_begin(); }

void blend_into(void) {
    if (!step_now()) {
        blend_begin();
        if (LEAVE) return;
    } else {
        F7 = F6 + F7;
        if (F7 > 1.0_f) {
            process_return();
            return;
        }
    }
    R0 = R7;
    R1 = R5;
    object_blend();
    if (AR5) port_call(AR5);
    if (!LEAVE) process_sleep(1, 0x00428B10u, 1);
}
PORT(00428b10) { blend_into(); }

/* Two pictures of animation AR5 a frame, but shown one after the other. */
void play_new_fast(void) {
    uint32_t step = step_now();
    if (step > 1) {
        process_return();
        return;
    }
    if (!step) {
        animation_hold();
        R0 = 0;
        OBJECT(AR6)->frame = 0;
    }
    for (int i = 0; i < 2; i++) {
        frame_run_new();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_sleep(1, 0x004283A0u, 2);
            return;
        }
    }
    process_sleep(1, 0x004283A0u, 1);
}
PORT(004283a0) { play_new_fast(); }

/* The number of the next picture. Zero is set if there is none. */
void frame_count_up(void) {
    struct object *o = OBJECT(AR6);
    R0 = (uint32_t)++o->frame;
    AR0 = o->animation;
    set_flag(ZERO, *VIEW(int32_t, AR0 + 1) == o->frame);
}
PORT(00428550) { frame_count_up(); }

/* A new one, from the beginning or back from its end. */
void play_from_frame(void) { OBJECT(AR6)->frame = (int32_t)R1; to_end(); }
void play_from_next(void) { R1 = (uint32_t)OBJECT(AR6)->frame + 1; play_from_frame(); }
void play_new(void) { R1 = 0; OBJECT(AR6)->animation = AR1; play_from_frame(); }
void play_new_back(void) { OBJECT(AR6)->animation = AR1; play_back(); }
void play_three(void) { R5 = 3; play_frames(); }
PORT(00428e60) { play_from_frame(); }
PORT(00428cf0) { play_from_next(); }
PORT(00428e30) { play_new(); }
PORT(00429440) { play_new_back(); }
PORT(00428ce0) { play_three(); }
void show_last_of(ref animation) {
    AR0 = OBJECT(AR6)->animation = animation;
    show_last();
}
PORT(00428720) {
    AR3 = REF(c->argument[0]);
    show_last_of(*VIEW(ref, AR3++));
}
void show_first(void) { R0 = 0; frame_go(0); }
PORT(00429940) { show_first(); }
void changes_to_ar1(void) { OBJECT(AR6)->animation = AR1; }
void show_last_picture(ref animation) { AR1 = animation; changes_to_ar1(); show_last(); }
void show_first_picture(ref animation) { AR1 = animation; changes_to_ar1(); show_first(); }
PORT(004298b0) { changes_to_ar1(); show_last(); }
PORT(00429900) { changes_to_ar1(); frame_go(R0); }
PORT(00429920) { changes_to_ar1(); show_first(); }

/* The next picture of AR5, and then on in the routine on top of the arcade's stack: zero says that it was the last. */
#define ONE_NEW 0x00428670u
void show_one_new(void) {
    if (!step_now()) {
        AR4 = stack_pop();
        frame_run_new();
        if (!LEAVE) process_sleep(1, ONE_NEW, 1);
        return;
    }
    R0 = (uint32_t)OBJECT(AR6)->frame;
    AR5 = OBJECT(AR6)->animation;
    set_flag(ZERO, *VIEW(uint32_t, AR5 + 1) == R0);
    port_go_on(AR4);
}
PORT(00428670) { show_one_new(); }

/* From how he stands into his own way to stand. AR5 is a routine to call every frame, or 0. */
void blend_into_stand(void) {
    if (!step_now()) {
        blend_begin();
        if (LEAVE) return;
        AR4 = own_animations();
    } else {
        F7 = F6 + F7;
        if (F7 > 1.0_f) {
            process_return();
            return;
        }
    }
    R0 = R7;
    R1 = 0;
    object_blend();
    if (AR5) port_call(AR5);
    if (!LEAVE) process_sleep(1, 0x00428C10u, 1);
}
PORT(00428c10) { blend_into_stand(); }

/* The same into picture R4 of animation AR4. */
void blend_to(void) {
    if (!step_now()) {
        frame_show();
        if (LEAVE) return;
        F7 = 0.0_f;
    } else if (1.0_f > F7) {
    } else {
        process_return();
        return;
    }
    F7 = F6 + F7;
    if (!(1.0_f > F7)) F7 = 1.0_f;
    R0 = R7;
    R1 = R4;
    object_blend();
    process_sleep(1, 0x0048FE30u, 1);
}
PORT(0048fe30) { blend_to(); }

/* ---- waiting ---------------------------------------------------------------------------------------------------------- */

/* Nothing more happens in this process, until another one gives it something to do. */
void wait_forever(void) {
    step_now();
    process_sleep(40, WAIT_FOREVER, 1);
}
PORT(004314e0) { wait_forever(); }

/* Until he is as high as R6, or does not rise any more. The arcade's stack has the routine to go on with. Heights are
 * negative. */
void wait_for_height(void) {
    if (!step_now()) {
        AR4 = stack_pop();
    } else {
        F0 = OBJECT(AR6)->position.y;
        if (!(F6 > F0)) {
            port_go_on(AR4);
            return;
        }
    }
    process_sleep(1, 0x0048F460u, 1);
}
PORT(0048f460) { wait_for_height(); }
void wait_to_fall(void) {
    if (!step_now()) {
        AR4 = stack_pop();
    } else {
        F0 = OBJECT(AR6)->velocity.y;
        if (!(0.0_f > F0)) {
            port_go_on(AR4);
            return;
        }
    }
    process_sleep(1, 0x0048F4E0u, 1);
}
PORT(0048f4e0) { wait_to_fall(); }

/* These return when it is so. */
void wait_until_rising(void) {
    if (step_now()) {
        F0 = OBJECT(AR6)->velocity.y;
        if (0.0_f > F0) {
            process_return();
            return;
        }
    }
    process_sleep(1, 0x0048F560u, 1);
}
PORT(0048f560) { wait_until_rising(); }
static void glow_until(int higher, uint32_t routine) {
    if (step_now()) {
        glow_add(0x201000);
        glow_from(AR6);
        F0 = OBJECT(AR6)->position.y;
        if (!(higher ? F6 > F0 : F0 > F6)) {
            process_return();
            return;
        }
    }
    process_sleep(1, routine, 1);
}
void glow_until_lower(void) { glow_until(1, 0x0048F5C0u); }
PORT(0048f5c0) { glow_until_lower(); }
void glow_while_above(void) { glow_until(0, 0x0048F640u); }
PORT(0048f640) { glow_while_above(); }

/* The new animation AR5, for R5 pictures or to its end. */
static void new_picture(void) { stack_push(0x004284B0u); show_one_new(); }
void play_new_frames(void) { animation_hold(); new_picture(); }
PORT(00428490) { new_picture(); }
PORT(00428470) { play_new_frames(); }
PORT(004284b0) {
    if (!(FLAGS & ZERO) && --R5) new_picture();
    else process_return();
}

/* The new animation AR5 to its end. */
static void new_to_end(void) { stack_push(0x00428380u); show_one_new(); }
PORT(00428360) { new_to_end(); }
PORT(00428380) { if (FLAGS & ZERO) process_return(); else new_to_end(); }
static void hold_and_new(void) { animation_hold(); new_to_end(); }
PORT(00428340) { hold_and_new(); }
static void new_from(uint32_t frame) { OBJECT(AR6)->frame = (int32_t)(R0 = frame); hold_and_new(); }
PORT(00428320) { new_from(R0); }
void play_new_from_first(void) { OBJECT(AR6)->animation = AR5; new_from(0); }
PORT(004282f0) { play_new_from_first(); }

/* Picture R1 and on, while the computer may already begin something else. */
#define PLAYS_ON 0x00428940u
static void one_or_thinks(void);
static void plays_on(void) {
    if (step_now()) one_or_thinks();
    else process_sleep(1, PLAYS_ON, 1);
}
PORT(00428940) { plays_on(); }
static void goes_on(void) {                   /* a player's stick begins it by itself */
    if (is_human(AR6)) {
        plays_on();
    } else {
        stack_push(PLAYS_ON);
        look_and_go_on();
    }
}
static void one_or_thinks(void) {
    frame_play();
    if (LEAVE) return;
    if (FLAGS & CARRY) play_over();
    else goes_on();
}
PORT(00428840) { one_or_thinks(); }
void play_or_think(void) { animation_hold(); OBJECT(AR6)->frame = (int32_t)R1; one_or_thinks(); }
PORT(00428810) { play_or_think(); }

/* The same, and the stick may too. */
#define BY_STICK_THEN 0x004E0908u
void play_unless_moved(void);
static void one_unless_moved(void) {
    frame_play();
    if (LEAVE) return;
    if (FLAGS & CARRY) {
        play_over();
        return;
    }
    by_stick(BY_STICK_THEN);
    if (!LEAVE) goes_on();
}
PORT(004288d0) { one_unless_moved(); }
void play_unless_moved(void) { animation_hold(); OBJECT(AR6)->frame = (int32_t)R1; one_unless_moved(); }
PORT(004288a0) { play_unless_moved(); }

/* Unlike blend_into, this takes its starting pose from another animation.
 * Keep the animation and frame in the object, and pass just the pose in AR3. */
PORT(00428980) {
    if (!step_now()) {
        struct object *body = OBJECT(AR6);
        const ref animation = body->animation;
        const int32_t frame = body->frame;
        R0 = 0;
        AR1 = AR4;
        object_animate(AR6, AR1, 0);
        if (LEAVE) return;
        body->frame = frame;
        body->animation = R0 = animation;
        R4 = body->pose;
        animation_hold();
        if (LEAVE) return;
        AR0 = body->animation;
    } else {
        F7 = F6 + F7;
        if (F7 > 1.0_f) {
            process_return();
            return;
        }
    }
    R0 = R7;
    R1 = R5;
    AR3 = R4;
    port_call(0x00407D50u);
    if (LEAVE) return;
    if (AR5) port_call(AR5);
    if (!LEAVE) process_sleep(1, 0x00428980u, 1);
}
