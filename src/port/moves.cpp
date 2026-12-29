/* What a fighter does: moves, and the scripts they are written in.
 *
 * A script is a row of words. The top byte of each is a command, and the rest a number or two for it. Some commands take
 * the words that follow as well: a number, or the address of an animation or a routine. Most are done at once, and the next
 * follows in the same frame. Others wait, for some frames or until an animation has played.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- reading a script ----------------------------------------------------------------------------------------- */

static uint32_t next_word(void) {
    AR3 = SELF->script;
    R0 = *VIEW(uint32_t, AR3);
    SELF->script = ++AR3;
    return R0;
}
static fixed next_float(void) { next_word(); return F0; }
PORT(0045c010) { next_word(); }
PORT(0045c040) { next_word(); }

/* Goes on with the next command. The table has the routine for each. */
#define COMMANDS REF(0x004E6970u)
#define NEXT_COMMAND 0x00459500u
#ifdef OMK4_APART
enum { ONE_MORE = 0x77 };                          /* only in Gold (roster.h) */
static void opponents_part_bleeds(void);
#endif
static void next_command(void) {
    R1 = next_word();
    R0 = R1 >> 24;
#ifdef OMK4_APART
    if (R0 == ONE_MORE) return opponents_part_bleeds();
#endif
    AR0 = *VIEW(uint32_t, COMMANDS + R0);
    port_go_on(AR0);
}
static void and_next(void) { if (!LEAVE) next_command(); }
PORT(00459500) { next_command(); }            /* also the command that does nothing */

/* Begins a script. It may come back, if a command does not go on with the next. */
void do_script(uint32_t script) {
    SELF->script = AR3 = REF(script);
    next_command();
}
PORT(004594e0) { do_script(c->argument[0]); }

/* The number in a command's lowest byte, or the two of twelve bits. */
static uint32_t number(void) { return R1 = (uint8_t)R1; }
static void two_numbers(void) {
    R0 = R1 & 0xFFF;
    R1 = R1 >> 12 & 0xFFF;
}
PORT(0045c070) { two_numbers(); }

/* An animation, whose address follows. */
static void next_animation(void) { OBJECT(AR6)->animation = next_word(); }

/* ---- to go on somewhere else ------------------------------------------------------------------------------------- */

static void jump(void) {
    SELF->script = next_word();
    next_command();
}
static void jump_if(int so) {           /* or over the word that says where to */
    if (so) {
        jump();
    } else {
        next_word();
        next_command();
    }
}
static void jump_if_carry(void) { jump_if(FLAGS & CARRY); }
PORT(0045b410) { jump(); }
PORT(0045b610) { jump_if_carry(); }

PORT(0045b4f0) {                               /* a script for each character */
    AR3 = by_character(ADDRESS(SELF->script), moves_like(SELF->character));
    SELF->script = R0 = *VIEW(uint32_t, AR3);
    next_command();
}

/* Repeats a part of the script. Command 3A says how often, and the part begins after it. */
enum { REPEAT = 0x3A };
PORT(0045b440) { SELF->turns = number(); next_command(); }
PORT(0045b470) {
    R1 = --SELF->turns;
    if (R1) {
        ref at = SELF->script;
        for (;;) {
            R0 = *VIEW(uint32_t, --at) >> 24;
            if (R0 == REPEAT) break;
        }
        SELF->script = AR0 = at + 1;
    }
    next_command();
}

/* A routine whose address follows: to go on in, to call, or to ask where to go on. */
PORT(004598e0) { port_go_on(next_word()); }
static void call_next_word(void) { AR0 = next_word(); port_call(AR0); }
PORT(004599b0) { call_next_word(); and_next(); }
PORT(0045b5c0) {
    call_next_word();
    if (!LEAVE) jump_if(FLAGS & ZERO);
}
PORT(0045b640) {
    call_next_word();
    if (!LEAVE) jump_if_carry();
}
PORT(0045ade0) {                           /* it gets the number */
    number();
    AR0 = next_word();
    R0 = R1;
    port_call(AR0);
    if (LEAVE) return;
    next_word();
    if (FLAGS & CARRY) SELF->script = R0;
    next_command();
}
PORT(004599e0) {                             /* a process of its own */
    R2 = next_word();
    AR2 = next_word();
    process_create(AR2);
    next_command();
}
PORT(00459870) { process_return(); }

/* He stands as he is until something else begins. */
PORT(0045b580) {
    step_now();
    process_sleep(60, 0x0045B580u, 1);
}

/* ---- questions ------------------------------------------------------------------------------------------------------ */

PORT(0045b550) { jump_if(R7 == 1); }
PORT(004597f0) {                              /* is he in the air? */
    he_in_air();
    jump_if(FLAGS & CARRY);
}
PORT(00459820) { test_opponent_at_edge(); jump_if(FLAGS & CARRY); }
PORT(0045b670) {                              /* does the player hold down? */
    test_down_held();
    if (FLAGS & CARRY) {
        jump_if_carry();
    } else {
        next_word();
        next_command();
    }
}
PORT(0045b6a0) {
    opponent_in_air();
    int so;
    if (FLAGS & CARRY) {
        AR0 = SELF->opponent;
        R1 = OBJECT(AR0)->state;
        so = (R1 & 4) != 0;
    } else {
        R0 = OBJECT(AR6)->state;
        so = (R0 & 0x200) != 0;
    }
    jump_if(so);
}

/* ---- waiting ----------------------------------------------------------------------------------------------------------- */

PORT(00459880) {
    if (step_now()) next_command();
    else process_sleep(number(), 0x00459880u, 1);
}

/* One of two times: the second if carry is set. */
static uint32_t one_of_two(void) { two_numbers(); return FLAGS & CARRY ? R1 : R0; }
PORT(0045ad40) {
    if (step_now()) next_command();
    else process_sleep(one_of_two(), 0x0045AD40u, 1);
}
PORT(00459900) {
    if (!step_now()) {
        AR2 = one_of_two();
        if (AR2) {
            process_sleep(AR2, 0x00459900u, 1);
            return;
        }
    }
    next_command();
}

/* Until he does not fall any more. The arcade's stack has the routine to go on with. */
void wait_to_land(void) {
    if (!step_now()) AR4 = stack_pop();
    F0 = OBJECT(AR6)->fall;
    if (F0 == 0.0_f) port_go_on(AR4);
    else process_sleep(1, 0x0048F3E0u, 1);
}
PORT(0048f3e0) { wait_to_land(); }
PORT(0045b340) { stack_push(NEXT_COMMAND); wait_to_land(); }

/* ---- pictures ------------------------------------------------------------------------------------------------------------ */

PORT(0045aaa0) { OBJECT(AR6)->frame = (int32_t)number(); next_command(); }
PORT(0045a4e0) { R0 = (uint32_t)(OBJECT(AR6)->frame += (int32_t)number()); next_command(); }
PORT(0045aad0) {                               /* the last one */
    AR0 = OBJECT(AR6)->animation;
    OBJECT(AR6)->frame = (int32_t)(R0 = *VIEW(uint32_t, AR0 + 1) - 1);
    next_command();
}
PORT(0045ab00) {
    AR0 = OBJECT(AR6)->animation;
    R5 = *VIEW(uint32_t, AR0 + 1) - 1;
    frame_go(R5);
    and_next();
}
PORT(0045a520) { R5 = number(); frame_go(R5); and_next(); }
PORT(0045a8a0) {
    OBJECT(AR6)->frame = (int32_t)number();
    AR5 = OBJECT(AR6)->animation = next_word();
    next_command();
}
PORT(0045aa10) {                              /* one that goes on by itself */
    number();
    next_animation();
    object_start(AR6);
    OBJECT(AR6)->frame = (int32_t)R1;
    next_command();
}
PORT(0045a850) {                              /* the opponent's */
    ref opponent = SELF->opponent;
    OBJECT(opponent)->frame = 0;
    AR0 = opponent;
    OBJECT(opponent)->animation = next_word();
    next_command();
}
static void show_new(void) { frame_run_new(); and_next(); }
PORT(0045a5b0) { show_new(); }
PORT(0045a560) { OBJECT(AR6)->frame = (int32_t)number(); AR5 = next_word(); show_new(); }

/* ---- playing an animation ------------------------------------------------------------------------------------------------- */

/* Each of these begins with this. When the animation has played, the process comes back to the routine, and the next
 * command follows. */
static int played(void) {
    if (!step_now()) return 0;
    next_command();
    return 1;
}
PORT(00459a30) {                             /* from a frame on */
    if (played()) return;
    OBJECT(AR6)->frame = (int32_t)number();
    next_animation();
    process_call(play_from_here, 0x00459A30u, 1);
}
PORT(0045a730) { if (played()) return; frame_next(); process_call(play_from_here, 0x0045A730u, 1); }
PORT(0045a7d0) { if (played()) return; process_call(play_from_here_fast, 0x0045A7D0u, 1); }
PORT(00459b10) { if (played()) return; next_animation(); process_call(play_back, 0x00459B10u, 1); }
PORT(00459c70) {
    if (!step_now()) {
        R0 = (uint32_t)OBJECT(AR6)->frame;
        if (R0) {
            OBJECT(AR6)->frame = (int32_t)--R0;
            process_call(play_back_from_here, 0x00459C70u, 1);
            return;
        }
    }
    next_command();
}

/* For a number of frames. */
PORT(0045a380) { if (played()) return; R5 = number(); process_call(play_frames, 0x0045A380u, 1); }
PORT(00459bc0) { if (played()) return; R5 = number(); process_call(play_back_frames, 0x00459BC0u, 1); }
PORT(00459e90) {
    if (played()) return;
    R0 = 0;
    OBJECT(AR6)->frame = 0;
    R5 = number();
    next_animation();
    process_call(play_frames, 0x00459E90u, 1);
}
PORT(00459d20) {                             /* the one picture R5, for as long as it says or for as long */
    if (played()) return;
    number();
    next_animation();
    uint32_t which = R1 ? 2 : 1;
    if (which == 2) R5 = R1;
    process_call(show_frame_for, 0x00459D20u, which);
}

/* Up to a frame. */
PORT(0045a5d0) { if (played()) return; R5 = number(); process_call(play_until, 0x0045A5D0u, 1); }
PORT(0045a680) { if (played()) return; R5 = number(); process_call(play_until_fast, 0x0045A680u, 1); }
PORT(0045ba90) { if (played()) return; R5 = number(); process_call(play_back_until, 0x0045BA90u, 1); }

/* From the beginning. The second number says whether a new animation follows, or the one he has is meant. */
static void maybe_new(void) {
    R0 = R1 >> 8 & 0xFF;
    if (R0 == 2) next_animation();
}
PORT(0045bfd0) { maybe_new(); }
PORT(0045b9b0) { if (played()) return; maybe_new(); process_call(play_from_first, 0x0045B9B0u, 1); }
PORT(0045b900) { if (played()) return; maybe_new(); R5 = number(); process_call(play_from_first_until, 0x0045B900u, 1); }
PORT(0045b7a0) { if (played()) return; maybe_new(); R5 = number(); process_call(play_slowly, 0x0045B7A0u, 1); }
PORT(0045b850) { if (played()) return; maybe_new(); R5 = number(); process_call(play_slowly_frames, 0x0045B850u, 1); }
PORT(0045b720) { if (played()) return; process_call(play_slowly_on, 0x0045B720u, 1); }
PORT(0045ba50) { maybe_new(); R5 = number(); frame_go(R5); and_next(); }
PORT(0045a430) {
    if (played()) return;
    AR5 = next_word();
    OBJECT(AR6)->animation = AR5;
    process_call(play_new_fast, 0x0045A430u, 1);
}

/* From how he stands into animation AR4, a 25th of the way more in each frame, and a quarter at once. */
static void blend_to_first(void) {
    if (step_now()) {
        R0 = 1;
        OBJECT(AR6)->frame = 1;
        process_return();
        return;
    }
    R5 = AR5 = 0;
    F6 = 0.04_f;
    F7 = 0.25_f;
    process_call(blend_into, 0x0045BD70u, 1);
}
PORT(0045bd70) { blend_to_first(); }
PORT(0045bcc0) { if (played()) return; AR4 = next_word(); process_call(blend_to_first, 0x0045BCC0u, 1); }

/* The two fighters together: for a number of frames, or until one of them is at a frame. */
PORT(0045a900) {
    if (!step_now()) {
        R5 = number();
    } else {
        if (!--R5) {
            next_command();
            return;
        }
    }
    frame_run();
    if (LEAVE) return;
    uint32_t ar5 = AR5, ar6 = AR6;
    AR6 = SELF->opponent;
    frame_run();
    if (LEAVE) return;
    AR6 = ar6;
    AR5 = ar5;
    process_sleep(1, 0x0045A900u, 1);
}
PORT(0045bb60) {
    uint32_t step = step_now();
    if (step > 1) {
        next_command();
        return;
    }
    if (!step) R5 = number();
    both_play(frame_play);
    if (LEAVE) return;
    const bool in_gold = from_gold(SELF->character) || (is_ours(SELF->character) && is_golds(ADDRESS(SELF->script)));
    const bool there = (int32_t)R0 >= (int32_t)R5 || (in_gold && (int32_t)R1 >= (int32_t)R5);            /* there, either's */
    process_sleep(1, 0x0045BB60u, there ? 2 : 1);
}
PORT(0045bc10) {                            /* backwards, and only his own counts */
    uint32_t step = step_now();
    if (step > 1) {
        next_command();
        return;
    }
    if (!step) R5 = number();
    both_play(frame_play_back);
    if (LEAVE) return;
    process_sleep(1, 0x0045BC10u, (int32_t)R0 > (int32_t)R5 ? 1 : 2);
}

/* Two pictures a frame, but each is shown: the arcade's stack has the routine to go on with after them. */
#define TWO_SHOWN 0x0045A000u
static void show_two(void) {
    switch (step_now()) {
    case 0:
        AR4 = stack_pop();
        for (int i = 0; i < 2; i++) {
            if (i) frame_run_new();
            else frame_run();
            if (LEAVE) return;
            if (FLAGS & ZERO) {
                process_sleep(1, TWO_SHOWN, 2);
                return;
            }
        }
        process_sleep(1, TWO_SHOWN, 1);
        return;
    case 1:
        port_go_on(AR4);
        return;
    default:
        next_command();
    }
}
static void two_a_frame(void) { stack_push(0x00459FD0u); show_two(); }
PORT(0045a000) { show_two(); }
PORT(00459fb0) { two_a_frame(); }
PORT(00459fd0) {
    R5--;
    if (R5) R5--;
    if (R5) two_a_frame();
    else next_command();
}
PORT(00459f80) { R5 = number(); two_a_frame(); }

/* Half the pace, for R5 pictures. */
#define ONE_SHOWN 0x0045A2B0u
static void show_one(void) {
    if (!step_now()) {
        AR4 = stack_pop();
        frame_run();
        if (!LEAVE) process_sleep(1, ONE_SHOWN, 1);
        return;
    }
    if (!--R5) {
        next_command();
        return;
    }
    R0 = (uint32_t)OBJECT(AR6)->frame;
    AR0 = OBJECT(AR6)->animation;
    set_flag(ZERO, *VIEW(uint32_t, AR0 + 1) == R0);
    port_go_on(AR4);
}
static void one_and_between(void) { stack_push(0x0045A190u); show_one(); }
PORT(0045a2b0) { show_one(); }
PORT(0045a170) { one_and_between(); }
PORT(0045a190) {
    if (!step_now()) {
        R1 = R0 + 1;
        if (R1 == *VIEW(uint32_t, AR0 + 1)) {
            stack_push(NEXT_COMMAND);
            show_one();
            return;
        }
        AR4 = OBJECT(AR6)->animation;
        F0 = 0.5_f;
        object_blend();
        process_sleep(1, 0x0045A190u, 1);
        return;
    }
    for (int i = 0; i < 2; i++) {
        frame_count_up();
        if (FLAGS & ZERO || !--R5) {
            next_command();
            return;
        }
    }
    one_and_between();
}
PORT(0045a140) { R5 = number(); one_and_between(); }
PORT(0045a0c0) { next_animation(); R0 = 0; OBJECT(AR6)->frame = 0; R5 = 200; one_and_between(); }
PORT(0045a110) { R5 = number(); next_word(); }    /* the script stops here */

/* ---- how he moves ------------------------------------------------------------------------------------------------------------ */

PORT(0045b060) { fighter_stop(AR6); next_command(); }
PORT(0045b030) { go_towards(next_float()); next_command(); }
PORT(0045b000) { next_float(); go_towards(F0 = -F0); next_command(); }
static void rise_and_fall(void) {
    OBJECT(AR6)->velocity.y = next_float();
    OBJECT(AR6)->fall = next_float();
}
PORT(0045af40) { go_towards(next_float()); rise_and_fall(); next_command(); }
PORT(0045aed0) { next_float(); driven(); rise_and_fall(); next_command(); }
PORT(0045afb0) { AR0 = SELF->script; go_four_ways(); SELF->script = AR0 = SELF->script + 4; next_command(); }
PORT(0045b120) { R1 = next_word(); next_word(); shift_towards(); next_command(); }
PORT(0045b160) { OBJECT(AR6)->fall = next_float(); next_command(); }
PORT(0045aea0) { next_float(); send_opponent_away(); next_command(); }
PORT(0045b3d0) { face_opponent(); next_command(); }

/* A routine to call for him every frame, or none. */
PORT(0045b190) { OBJECT(AR6)->hook = next_word(); next_command(); }
PORT(0045b1c0) { R0 = OBJECT(AR6)->hook = 0; next_command(); }
PORT(0045b0a0) {
    fighter_stop(AR6);
    two_numbers();
    SELF->spare[3] = R0;
    SELF->spare[5] = R1;
    SELF->spare[4] = next_word();
    OBJECT(AR6)->hook = AR0 = 0x004948B0u;
    next_command();
}

/* ---- what he is doing, for the others to see ------------------------------------------------------------------------------------ */

PORT(004597b0) { R0 = SELF->doing = 0x1007; next_command(); }
void doing_1006(void) { SELF->doing = 0x1006; }
PORT(00470ed0) { doing_1006(); }
PORT(0045b1e0) { doing_1006(); next_command(); }
PORT(004597d0) { state_set(8); next_command(); }
PORT(0045b3f0) { state_clear(1); next_command(); }
PORT(004595c0) { SELF->spare[6] = next_word(); next_command(); }
PORT(0045acc0) { GLOBAL(ref, 0x0053FD04u) = AR6; next_command(); }
PORT(0045bb40) { R0 = finish_is_over = 1; next_command(); }
PORT(00459850) { after_move(); and_next(); }

/* ---- blows ------------------------------------------------------------------------------------------------------------------------ */

/* Does it land? Carry says so. The number is that of the blow, in one of four lists. */
static void blow(ref list) { R0 = number(); try_blow(list); and_next(); }
PORT(0045abc0) { blow(BLOWS_1); }
PORT(0045ab80) { blow(BLOWS_2); }
PORT(0045ac00) { blow(BLOWS_3); }
PORT(0045ab40) { R0 = number(); try_blow(BLOWS_4); and_next(); }
PORT(0045acd0) {                           /* and then goes on somewhere else */
    AR4 = next_word();
    R0 = number();
    try_blow(BLOWS_2);
    if (LEAVE) return;
    if (FLAGS & CARRY) SELF->script = AR4;
    next_command();
}
PORT(0045b3a0) { next_float(); take_health(); and_next(); }

/* What the opponent does now: a number of the same list as in a blow. */
PORT(0045b240) { R0 = number(); opponent_reacts(); and_next(); }
PORT(0045b280) { R0 = number(); opponent_begins(); and_next(); }
PORT(0045b2c0) {                              /* if he is near enough, and carry says so */
    number();
    fixed near = next_float();
    F2 = apart;
    int so = !(F2 > near);
    if (so) {
        R0 = R1;
        opponent_reacts();
        if (LEAVE) return;
    }
    set_flag(CARRY, so);
    next_command();
}
void opponent_changes_back(void) { for_opponent(0x00494570u); }
PORT(00483b30) { opponent_changes_back(); }
PORT(0045b080) { opponent_changes_back(); and_next(); }

/* ---- sounds and effects -------------------------------------------------------------------------------------------------------------- */

static void say(int list) { play_from_list(list, number()); and_next(); }
PORT(00459580) { say(SOUNDS_1); }
PORT(004596b0) { say(SOUNDS_2); }
PORT(004596f0) { say(SOUNDS_3); }
PORT(00459730) { say(SOUNDS_4); }
PORT(00459670) { R0 = number(); play_voice(); and_next(); }
PORT(00459630) { R0 = number(); play_by_character(); and_next(); }
PORT(00459770) { R0 = number(); for_opponent(0x0048A040u); and_next(); }
PORT(0045c150) { uint32_t r2 = R2; R2 = 1575; play_numbered(); R2 = r2; next_command(); }
PORT(0045c0c0) {
    uint32_t r0 = R0, r2 = R2;
    R2 = random_word() & 1 ? 1645 : 1610;
    play_numbered();
    R0 = r0;
    R2 = r2;
    next_command();
}
static void tanya_says(uint32_t which) {           /* nobody else does */
    if (AR6 != fighter_1 && AR6 != fighter_2) return;
    if ((AR6 == fighter_1 ? character_1 : character_2) == TANYA) play_from_list(SOUNDS_4, which);
    and_next();
}
PORT(0045c1a0) { tanya_says(26); }
PORT(0045c210) { tanya_says(28); }

PORT(004595f0) { shake(number()); next_command(); }
PORT(0045b200) { fighter_lands(); and_next(); }
PORT(0045b220) { AR0 = SELF->on_landing = FIGHTER_LANDS; next_command(); }
PORT(0045b360) { R0 = number(); bleed(); and_next(); }
PORT(0045ac40) { R0 = number(); after_finish(0x004E19D8u); next_command(); }
PORT(0045ac80) { R0 = number(); after_finish(0x004E1A28u); next_command(); }
PORT(0045c0a0) { F2 = 2.0_f; watch_edge(); next_command(); }

/* ---- to begin a move ------------------------------------------------------------------------------------------------------------------- */

/* Move R4: a number in its lowest byte, and bits that say in which list and whether he stops first. */
#define STANDS 0x0045FA80u
void do_move(void) {
    uint32_t move = R4;
    R0 = OBJECT(AR6)->state;
    if (R0 & 0x200) fighter_stand(AR6);
    static const struct { uint32_t bit; ref list; int stops; } lists[] = {
        {1, REF(0x004E9EE0u), 1}, {2, REF(0x004F0810u), 1}, {4, REF(0x004EB8F8u), 1}, {8, REF(0x004E9FF0u), 0}, {32, REF(0x004E2C78u), 0}};
    R1 = move >> 16 & 0xFF;
    R4 = move & 0xFF;
    for (unsigned i = 0; i < sizeof lists / sizeof lists[0]; i++) {
        if (!(R1 & lists[i].bit)) continue;
        fighter_ready();
        if (lists[i].stops) fighter_stop(AR6);
        ref list = lists[i].list;
#ifdef OMK4_APART
        if (move & GOLDS_LISTS) list = golds_ref(i == 0 ? GOLDS_MOVES_1 : i == 1 ? GOLDS_MOVES_2 : GOLDS_MOVES_4);
#endif
        AR0 = *VIEW(uint32_t, list + R4);
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        port_go_on(AR0);
        return;
    }
    port_go_on(STANDS);
}
PORT(0045f640) { do_move(); }

/* States he can be put into, by number. */
void go_into(uint32_t state) {
    R0 = state;
    AR0 = *VIEW(uint32_t, STATES + state);
    uint32_t routine = AR0;
    fighter_stop(AR6);
    if (state == 4 || state == 5 || state == 8 || state == 11) fighter_ready_kept();
    else fighter_ready();
    AR0 = routine;
    port_go_on(AR0);
}
PORT(00471180) { go_into(R0); }

/* The same from another list, and then goes on in a routine, which is on top of the arcade's stack. */
void go_through(uint32_t state) {
    R0 = state;
    AR1 = stack_pop();
    struct process *self = SELF;
    *EDIT(uint32_t, self->stack) = AR1;
    self->stack++;
    fighter_stop(AR6);
    fighter_ready();
    R0 = state;
    AR0 = *VIEW(uint32_t, REF(0x004EA008u) + state);
    port_go_on(AR0);
}
PORT(00471240) { go_through(R0); }

PORT(0048e0c0) { }                                 /* several lists of moves have this where nothing is to happen */

/* ---- not asked for any more ----------------------------------------------------------------------------------------------- */

PORT(0048e5d0) {
    AR3 = REF(c->argument[0]);
    R0 = *VIEW(uint32_t, AR3++);
}
PORT(0048e5f0) {                                   /* what to do when he lands */
    AR3 = REF(c->argument[0]);
    SELF->on_landing = R0 = *VIEW(uint32_t, AR3++);
}
PORT(00490880) {                                   /* he jumps */
    AR0 = REF(c->argument[0]);
    OBJECT(AR6)->velocity.y = F0 = *VIEW(fixed, AR0++);
    OBJECT(AR6)->fall = F0 = *VIEW(fixed, AR0++);
}
PORT(00491220) {
    const struct vector *at = &OBJECT(AR0)->position;
    F1 = at->z * at->z;
    F0 = at->x * at->x + F1;
}
PORT(0042d000) {
    const struct vector *at = &OBJECT(AR6)->position;
    F3 = (at->x - F1) * (at->x - F1);
    F4 = (at->z - F2) * (at->z - F2) + F3;
}
PORT(0043c340) {                                   /* which way the opponent is */
    opponent_on_right();
    if (LEAVE) return;
    AR4 = SELF->opponent;
    F5 = FLAGS & CARRY ? 1.0_f : -1.0_f;
}
PORT(00487e70) {                                   /* a point on a circle: at the angle F2, F5 from the point F3 and F4 */
    uint32_t r2 = R2;
    F1 = cosine_of(F2);
    F0 = sine_of(F2);
    F1 = F5 * F1 + F3;
    F0 = F5 * F0 + F4;
    R2 = r2;
}
PORT(0048bfd0) { }
PORT(004a2770) { }

#ifdef OMK4_APART
static void opponents_part_bleeds(void) { R0 = number(); for_opponent(0x0040A470u); and_next(); }
#endif
