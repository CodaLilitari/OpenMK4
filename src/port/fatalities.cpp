/* The fatalities: what each character does to a loser who can only sway. Their parts are in finish_parts.cpp.
 *
 * Every one begins as a process of the winner's. It brings the loser before him (other_comes), who goes on in a script
 * of his own, and becomes the script of the winner. Some addresses are only known to those scripts.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2, NECK = 3, WAIST = 4 };
enum { THINGS = 38 };                              /* the id of what belongs to a fatality */

static void begins(uint32_t routine, uint32_t id) {
    R2 = id;
    AR2 = routine;
    process_create(AR2);
}

/* ---- which one ---------------------------------------------------------------------------------------------------- */

#define FIRST_ONES  0x004E2E78u                     /* by character */

void fatality_counts(void) {                       /* a player alone counts them */
    int8_t alone = (int8_t)active_player;
    if (alone == 1 && round_winner == 1) fatalities_done++;
    if (alone == 2 && round_winner == 2) fatalities_done++;
}
/* The 1998 program keeps some of its data's addresses apart from the data. It puts them in their places by a list: a
 * place and an address, which is a word address there. The scenes' are put in when a fatality begins. */
static void put_in_addresses(uint32_t list) {
    struct entry { uint32_t place; int32_t address; };
    for (const struct entry *e = VIEW(struct entry, REF(list)); e->place || e->address; e++)
        *EDIT(int32_t, REF(e->place)) |= e->address >> 2;
}
void scenes_get_ready(void) { put_in_addresses(0x004DC3F8u); }
PORT(0041fcc0) { put_in_addresses(c->argument[0]); }
PORT(0041fcf0) { scenes_get_ready(); }
PORT(0041fd00) { put_in_addresses(0x004D6E80u); }

static void finish_him(uint32_t list) {
    fatality_counts();
    R0 = SELF->character = moves_like(SELF->character);
    R0 += 16;
    finishing_move = R0;
    sway();
    if (game_phase == 2) GLOBAL(int8_t, 0x005360C8u) = 1;
    the_loser = round_winner == 1 ? fighter_2_process : fighter_1_process;
    port_go_on(GLOBAL(uint32_t, list + 4 * SELF->character));
}
PORT(0043bdc0) { finish_him(FIRST_ONES); }
PORT(00467d20) {
    scenes_get_ready();
    finish_him(FIRST_ONES);
}
PORT(0043be80) {                           /* Quan Chi's: the loser's own */
    AR0 = SELF->opponent_process;
    R0 = moves_like(VIEW(struct process, AR0)->character);
    if (R0 == QUAN_CHI) {
        port_go_on(0x0043CC00u);
        return;
    }
    AR1 = REF(FIRST_ONES) + R0;
    AR1 = *VIEW(ref, AR1);
    port_go_on(AR1);
}

/* ---- how the two stand ---------------------------------------------------------------------------------------------- */

#define LOSER 0x00466E20u                          /* he goes through a script of his own */
PORT(00466e20) { AR6 = AR4; do_script(0x004E8B20u); }
static void other_comes(fixed near) {
    AR4 = SELF->opponent;
    begins(LOSER, 0);
    AR4 = SELF->opponent;
    AR5 = AR6;
    F6 = near;
    comes_near();
}
/* R5 is 1 or -1: the side the opponent is on. */
static void which_side(void) {
    opponent_on_right();
    AR4 = SELF->opponent;
    F5 = FLAGS & CARRY ? 1.0_f : -1.0_f;
}
static void face_by_side(void) {
    int right = F5 == 1.0_f;
    if (!right) R2 = 0;
    R0 = right ? 0 : 1;
    R1 = right ? 1 : R2;
    R0 |= 0x80000;
    R1 |= 0x80000;
    OBJECT(AR6)->flags = R0;
    OBJECT(AR4)->flags = R1;
}
PORT(0043c380) { face_by_side(); }
static void to_the_camera(void) {
    F0 = 4.71_f;
    OBJECT(AR4)->angles.y = 4.71_f;
    OBJECT(AR6)->angles.y = 4.71_f;
}
PORT(0043c3f0) { to_the_camera(); }

static void sounds(ref which) {         /* AR0 stays */
    ref ar0 = AR0;
    R0 = which;
    play_at();
    if (!LEAVE) AR0 = ar0;
}

/* ---- Liu Kang, Fujin, Shinnok, Reptile, Kai ------------------------------------------------------------------------- */

PORT(0043bef0) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x0043BEF0u, 1);
        return;
    }
    sway();
    do_script(0x004E2EB8u);
}
PORT(0043bf90) {
    if (!step_now()) process_call(finish_in_middle, 0x0043BF90u, 1);
    else do_script(0x004E2EF0u);
}
PORT(0043c030) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x0043C030u, 1);
        return;
    }
    which_side();
    struct object *he = OBJECT(AR6), *other = OBJECT(AR4);
    F0 = 0.0_f;
    other->position.z = 0.0_f;
    he->position.z = 0.0_f;
    he->position.x = 0.0_f;
    other->position.x = F5;
    GLOBAL(fixed, 0x00538734u) = GLOBAL(fixed, 0x00533CE8u) = 0.0_f;
    GLOBAL(fixed, 0x0053FCE8u) = GLOBAL(fixed, 0x00533CE0u) = -1.0_f;
    to_the_camera();
    face_by_side();
    F5 = F5 * 5.0_f;
    other->position.x = F5;
    R0 = 0;
    GLOBAL(uint32_t, 0x005386B0u) = 0;
    do_script(0x004E2F70u);
}
PORT(0043c190) {                            /* fire comes down on him */
    uint32_t step = step_now();
    if (step > 1) {
        object_free_quietly(AR6);
        process_end_self();
        return;
    }
    if (!step) {
        missile_begins();
        missile_from(0x004E2FD0u);
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            process_end_self();
            return;
        }
        AR6 = AR0;
        struct object *fire = OBJECT(AR6);
        fire->angles.z = 5.88_f;
        AR4 = SELF->opponent;
        F4 = OBJECT(AR4)->position.x;
        F5 = OBJECT(AR4)->position.z;
        towards_place();
        F4 = F4 * 0.3_f;
        fire->velocity.x = F4;
        fire->velocity.y = F0 = 0.08_f;
    } else {
        F0 = OBJECT(AR4)->position.x;
        F1 = OBJECT(AR6)->position.x - F0;
        if (F1 < 0.0_f) F1 = -F1;
        if (!(F1 > 1.3_f)) {
            R0 = 178;
            opponent_reacts();
            if (!LEAVE) process_sleep(15, 0x0043C190u, 2);
            return;
        }
    }
    process_sleep(1, 0x0043C190u, 1);
}

PORT(0043c420) {
    if (!step_now()) {
        process_call(finish_here, 0x0043C420u, 1);
        return;
    }
    which_side();
    OBJECT(AR4)->position.x = F5;
    OBJECT(AR6)->position.x = 0.0_f;
    F0 = arena_radius - 1.0_f;
    OBJECT(AR6)->position.z = F0;
    OBJECT(AR4)->position.z = F0;
    face_by_side();
    to_the_camera();
    sway();
    do_script(0x004E2FE0u);
}
PORT(0043c550) {
    animation_hold();
    opponent_calls(0x004E3000u /* 00406BA0 */);
    if (!LEAVE) do_script(0x004E3008u);
}
PORT(0043c590) {                            /* a fireball from far off, at the camera */
    if (!step_now()) {
        missile_begins();
        missile_from(0x004E3060u);
        if (LEAVE) return;
        AR6 = AR0;
        AR1 = the_camera;
        OBJECT(AR1)->position.y = F0 = OBJECT(AR1)->position.y - 0.5_f;
        AR1 += offsetof(struct object, position) / 4;
        F1 = 1.0_f;
        F2 = 0.0_f;
        thrown_to();
        AR1 = the_camera;
        OBJECT(AR1)->position.y = OBJECT(AR1)->position.y + 0.5_f;
        OBJECT(AR6)->angles.y = 4.71_f;
        OBJECT(AR6)->angles.z = F0 = 0.5_f;
    } else {
        F0 = OBJECT(AR6)->position.z;
        AR1 = the_camera;
        F1 = OBJECT(AR1)->position.z - F0;
        if (F1 < 0.0_f) F1 = -F1;
        if (!(F1 > 2.5_f)) {
            object_free_quietly(AR6);
            R0 = 177;
            opponent_reacts();
            if (!LEAVE) wait_forever();
            return;
        }
    }
    process_sleep(1, 0x0043C590u, 1);
}

PORT(0043c720) {
    if (!step_now()) {
        process_call(finish_here, 0x0043C720u, 1);
        return;
    }
    place_find();
    R1 = R0;
    AR0 = REF(0x005091D0u);
    model_read_into();
    if (LEAVE) return;
    which_side();
    OBJECT(AR4)->position.x = F5;
    F0 = 0.0_f;
    OBJECT(AR6)->position.x = 0.0_f;
    OBJECT(AR6)->position.z = 0.0_f;
    OBJECT(AR4)->position.z = 0.0_f;
    face_by_side();
    to_the_camera();
    do_script(0x004E3070u);
}
/* Two huge hands come out of the ground and close on him. */
static void hands_open(void) { port_go_on(0x00455330u); }
PORT(0043c870) {
    uint32_t step = step_now();
    if (!step) {
        AR4 = AR6;
        director_begins();
        process_call(hands_open, 0x0043C870u, 1);
        return;
    }
    if (step == 1) {
        finish_is_over = R0 = 1;
        AR4 = SELF->opponent;
        process_start(0x0043CA20u, THINGS);
        process_start(0x0043CA50u, THINGS);
        process_sleep(300, 0x0043C870u, 2);
        return;
    }
    R0 = 52;
    after_finish(0x004E19D8u /* 00431700 */);
    port_go_on(0x004551E0u);
}
PORT(0043c9a0) {                            /* the hole in the ground */
    port_call(0x00456590u);
    if (LEAVE) return;
    AR0 = OBJECT(AR6)->parts;
    many(2);
    OBJECT(AR6)->position.x = OBJECT(AR4)->position.x;
    OBJECT(AR6)->position.z = OBJECT(AR4)->position.z;
    process_end_self();
}
static void hand_there(void) {
    AR1 = REF(0x0050B3B4u);
    object_from_model_numbered();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        wait_forever();
        return;
    }
    AR6 = AR0;
    object_draw_solid();
    object_show_world(AR0);
    if (LEAVE) return;
    struct object *hand = OBJECT(AR6);
    F4 = 0.0_f;
    hand->position.z = 0.0_f;
    hand->angles.y = OBJECT(AR5)->angles.y;
    R1 = OBJECT(AR5)->flags & MIRRORED;
    R0 = (hand->flags & ~(uint32_t)MIRRORED) | R1 | 0x81000;
    hand->flags = R0;
    hand->light = effect_light;
    hand->position.x = F3 = OBJECT(AR4)->position.x;
}
PORT(0043caf0) { hand_there(); }
PORT(0043ca20) {
    process_start(0x0043C9A0u, THINGS);
    hand_there();
    if (!LEAVE) do_script(0x004E30A0u);
}
PORT(0043ca50) {
    hand_there();
    if (LEAVE) return;
    turn_over();
    do_script(0x004E30C8u);
}
PORT(0043ca80) {
    ref ar6 = AR6;
    AR6 = AR4;
    R0 = OBJECT(AR6)->flags |= HIDDEN;
    blood_runs();
    AR6 = ar6;
    do_script(0x004E30E0u);
}

/* ---- Raiden ---------------------------------------------------------------------------------------------------------- */

PORT(00464840) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x00464840u, 1);
        return;
    }
    place_find();
    R1 = R0;
    AR0 = REF(0x0050F2A8u);
    model_read_into();
    if (LEAVE) return;
    which_side();
    face_by_side();
    other_comes(1.25_f);
    do_script(0x004E86B0u);
}
PORT(004649b0) {
    if (!step_now()) {
        AR4 = REF(0x004FE330u);
        R5 = GLOBAL(uint32_t, 0x004FE334u) - 1;
        AR5 = 0;
        F6 = 0.05_f;
        F7 = 0.1_f;
        process_call(blend_into, 0x004649B0u, 1);
        return;
    }
    OBJECT(AR6)->animation = AR4;
    OBJECT(AR6)->frame = (int32_t)R5;
    do_script(0x004E86C0u);
}
PORT(00464ab0) {
    R0 = 18;
    weapon_by_character();
    if (!LEAVE) do_script(0x004E86D8u);
}
PORT(00464ae0) { do_script(0x004E8710u); }
static int all_of_kind_go(uint32_t kind) {
    for (;;) {
        object_free_kind(kind);
        if (LEAVE) return 0;
        object_find_kind(kind);
        if (LEAVE) return 0;
        if (FLAGS & ZERO) return 1;
    }
}
PORT(00464af0) {                           /* the lightning stops */
    if (!all_of_kind_go(145) || !all_of_kind_go(193)) return;
    static const uint16_t stop[] = {621, 623, 193, 192, 622};
    for (unsigned i = 0; i < 5; i++) process_kill_all_of(stop[i]);
    begins(0x00464D50u, 619);
    do_script(0x004E8728u);
}
PORT(00464c00) { do_script(0x004E8748u); if (!LEAVE) process_end(); }
PORT(00464c20) { process_sleep(1, 0x00464C20u, 1); }
PORT(00464d50) {                           /* it thunders, and he falls to the ground */
    switch (step_now()) {
    case 0: process_sleep(38, 0x00464D50u, 1); return;
    case 1:
        sounds(REF(0x004E08C0u));
        if (!LEAVE) process_sleep(15, 0x00464D50u, 2);
        return;
    default:
        sounds(REF(0x004E08D4u));
        if (LEAVE) return;
        fighter_lands();
        if (!LEAVE) process_end();
    }
}
/* Is the character R0 a woman? Carry is set if so. */
void is_woman(void) {
    ref ar0 = AR0;
    AR0 = REF(0x004E63D0u);
    for (;;) {
        R1 = *VIEW(uint32_t, AR0++);
        if (!R1 || R1 == R0) break;
    }
    set_flag(CARRY, !!R1);
    AR0 = ar0;
}
PORT(00457790) { is_woman(); }
PORT(00464c60) {
    if (!step_now()) {
        process_sleep(10, 0x00464C60u, 1);
        return;
    }
    R0 = AR4;
    is_woman();
    sounds(FLAGS & CARRY ? REF(0x004E08FCu) : REF(0x004E08F8u));
    if (!LEAVE) process_end();
}
static void like_the_winner(void) {
    AR5 = SELF->opponent;
    AR4 = AR6;
    turned_like(AR4, AR5);
    stands_like(AR4, AR5);
}
PORT(00464e80) {
    like_the_winner();
    begins(0x00464C60u, 619);
    AR4 = SELF->character;
    if (AR4 == GORO) AR4 = CAGE;
    if (AR4 == KITANA) AR4 = SONYA;
    EDIT(struct process, AR0)->ar4 = AR4;
    do_script(0x004E8758u);
}
PORT(00464f30) {
    AR4 = AR6;
    AR5 = SELF->opponent;
    begins(0x004670F0u, 621);
    do_script(0x004E8770u);
}
/* Lightning runs through him: four pictures of it on two of his parts, and sparks, more and more of them. */
enum { ON_WAIST_OTHER = 3, CHEST_AT = 4, WAIST_AT = 5, ON_CHEST = 6, ON_WAIST = 7, ON_CHEST_OTHER = 8 };   /* of the process's own words */
static void lightning_on(void) {              /* a picture where the motion AR1 is */
    if (!object_from_script(R0) || LEAVE) return;
    struct object *it = OBJECT(AR0);
    it->kind = 145;
    object_show_world(AR0);
    if (LEAVE) return;
    it->position = MOTION(AR1)->place;
    F0 = it->position.z;
}
PORT(004677f0) { lightning_on(); }
static void lightning_here(void) { R0 = REF(0x004E36D8u); lightning_on(); }
PORT(004677b0) { lightning_here(); }
PORT(004677d0) { lightning_here(); }
static void other_way_round(void) { R0 = OBJECT(AR0)->flags |= MIRRORED; }
PORT(00467790) { other_way_round(); c->result = R0; }
static void both_scripts(ref first, ref second, ref script, ref other) {
    AR6 = first;
    motion_with(R0 = 1);
    AR2 = AR1;
    AR6 = second;
    motion_with(R0 = 1);
    MOTION(AR1)->script = MOTION(AR1)->next = script;
    MOTION(AR2)->script = MOTION(AR2)->next = R0 = other;
}
static int lightning_begins(void) {
    struct process *self = SELF;
    self->local[FIRST] = AR4;
    self->local[SECOND] = AR5;
    AR6 = AR4;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return 0;
    motion_with(R0 = 3);
    self->local[CHEST_AT] = AR1;
    motion_with(R0 = 4);
    self->local[WAIST_AT] = AR1;
    static const uint8_t pictures[] = {ON_CHEST, ON_WAIST, ON_CHEST_OTHER, ON_WAIST_OTHER};
    for (unsigned i = 0; i < 4; i++) {
        if (i == 2) AR1 = self->local[CHEST_AT];
        lightning_here();
        if (LEAVE) return 0;
        if (FLAGS & ZERO) {
            process_end_self();
            return 0;
        }
        if (i > 1) other_way_round();
        self->local[pictures[i]] = AR0;
    }
    return 1;
}
PORT(004670f0) {
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        if (lightning_begins()) process_sleep(5, 0x004670F0u, 1);
        return;
    }
    if (step == 1) {
        both_scripts(self->local[ON_CHEST], self->local[ON_CHEST_OTHER], REF(0x004E3700u), REF(0x004E3718u));
        both_scripts(self->local[ON_WAIST], self->local[ON_WAIST_OTHER], REF(0x004E3760u), REF(0x004E3778u));
        AR4 = self->local[FIRST];
        AR5 = self->local[SECOND];
        begins(0x004675F0u, 622);
        R4 = 4;
    } else {
        if (++R4 > 120) R4 = 120;
    }
    R5 = R4 >> 2;
    AR1 = self->local[CHEST_AT] + offsetof(struct motion, place) / 4;
    not_busy();
    R1 = REF(0x004EA1A0u);
    bursts_if_few();
    R1 = REF(0x004EA120u);
    bursts_if_few();
    AR1 = self->local[WAIST_AT] + offsetof(struct motion, place) / 4;
    R1 = REF(0x004EA1A0u);
    bursts_if_few();
    not_busy();
    R1 = REF(0x004EA120u);
    bursts_if_few();
    process_sleep(3, 0x004670F0u, 2);
}
PORT(004675f0) {                            /* and what is heard */
    if (!step_now()) {
        SELF->local[FIRST] = AR4;
        SELF->local[SECOND] = AR5;
        R0 = 12;
        first_speaks();
        if (LEAVE) return;
        begins(0x00467700u, 623);
        R0 = 44;
        scene_sound();
        if (LEAVE) return;
        GLOBAL(uint32_t, 0x00538494u) = GLOBAL(uint32_t, 0x005386F0u);
        process_sleep(211, 0x004675F0u, 1);
        return;
    }
    R0 = 30;
    scene_sound();
    if (!LEAVE) process_sleep(47, 0x004675F0u, 2);
}
PORT(00467700) {
    R0 = random_below(3) + 31;
    scene_sound();
    if (LEAVE) return;
    R0 = random_below(15) + 15;
    process_sleep(R0, 0x00467700u, 1);
}

/* ---- Tanya ------------------------------------------------------------------------------------------------------------ */

static void in_front(void) {                        /* the two are drawn before everything else */
    R0 = 0;
    picture_set_layer(R0);
    keep_side = R0 = 500;
}
PORT(00464f80) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x00464F80u, 1);
        return;
    }
    in_front();
    which_side();
    face_by_side();
    other_comes(1.0_f);
    OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y - 0.15_f;
    sway();
    fighter_stand(AR6);
    do_script(0x004E8780u);
}
PORT(00465100) {
    AR4 = SELF->opponent;
    R0 = OBJECT(AR4)->moving.previous;
    if (R0 == 1) R0 = character_1;
    if (R0 != 1) R0 = character_2;
    is_woman();
    if (FLAGS & CARRY) OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y + 0.08_f;
    do_script(0x004E87A8u);
}
PORT(00465180) {
    if (!step_now()) {
        own_animations();
        AR1 = R0;
        R0 = 0;
        object_animate(AR6, AR1, 0);
        sway();
        face_opponent();
        process_sleep(120, 0x00465180u, 1);
        return;
    }
    face_away();
    picture_set_layer(R0 = 6);
    do_script(0x004E9A28u);
}
PORT(00465250) { like_the_winner(); do_script(0x004E8808u); }
PORT(004652a0) { do_script(0x004E8848u); if (!LEAVE) wait_forever(); }
PORT(004652c0) {                                   /* two of the blows can be heard */
    uint32_t step = step_now();
    if (!step) {
        process_sleep(33, 0x004652C0u, 1);
        return;
    }
    sounds(step == 1 ? REF(0x004E08E4u) : REF(0x004E08E0u));
    if (LEAVE) return;
    if (step == 1) process_sleep(20, 0x004652C0u, 2);
    else process_end();
}

/* ---- Johnny Cage (and Goro, who has none of his own) -------------------------------------------------------------------- */

/* A row of sounds that nothing starts any more. */
PORT(004653e0) {
    static const struct { uint32_t sound; uint8_t wait; } row[] = {
        {0, 45}, {1, 12}, {1, 8}, {0x004E08E8u, 20}, {0x004E08ECu, 23}, {0x004E08F0u, 13}, {0x004E08D4u, 15}, {0x004E08E8u, 20},
        {0x004E08E8u, 33}, {0x004E08D0u, 0}};
    enum { STEPS = sizeof row / sizeof *row };
    uint32_t step = step_now();
    if (step >= STEPS) step = STEPS - 1;
    if (row[step].sound == 1) {
        play_random_step();
    } else if (row[step].sound) {
        ref ar0 = AR0;
        R0 = REF(row[step].sound);
        play_at();
        if (LEAVE) return;
        AR0 = ar0;
    }
    if (LEAVE) return;
    if (step == STEPS - 1) process_end();
    else process_sleep(row[step].wait, 0x004653E0u, step + 1);
}
PORT(004657e0) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x004657E0u, 1);
        return;
    }
    other_comes(0.85_f);
    do_script(0x004E8858u);
}
static void cage_ducks(void) {
    show_ducked();
    do_script(0x004E8868u);
}
PORT(00465920) { cage_ducks(); }
PORT(004658f0) {
    R0 = 0;
    stack_push(0x00465920u);
    go_through(R0);
}
PORT(00465940) {                            /* three blows from below, and one more */
    uint32_t step = step_now();
    switch (step) {
    case 0:
        R4 = 3;
        break;
    case 1:
        R5 = 8;
        process_call(play_until, 0x00465940u, 2);
        return;
    case 2:
        if (!--R4) {
            process_call(play_from_here, 0x00465940u, 3);
            return;
        }
        break;
    default:
        do_script(0x004E88C0u);
        return;
    }
    R5 = 6;
    process_call(play_back_until, 0x00465940u, 1);
}
PORT(00465ad0) {                           /* the head is off */
    part_hides_with(HEAD);
    begins(0x00465BF0u, 619);
    R0 = 4;
    bleed();
    if (LEAVE) return;
    AR4 = AR6;
    begins(0x00455EF0u, 619);
    do_script(0x004E88E8u);
}
PORT(00465b60) {
    if (step_now()) {
        wait_forever();
        return;
    }
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = HEAD);
    pool_under();
    if (!LEAVE) process_sleep(80, 0x00465B60u, 1);
}
/* What a character's neck looks like goes onto AR6: the first fighter's if AR4 is 0, or the second one's. */
void neck_of(void) {
    ref ar0 = AR0, ar1 = AR1, ar6 = AR6;
    R0 = AR4 ? character_2 : character_1;
    AR1 = *VIEW(ref, REF(0x005402F8u) + R0);
    parts_from_model();
    if (!(FLAGS & ZERO)) {
        F0 = 0.0_f;
        PART(AR0)->angles = PART(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
        AR1 = OBJECT(AR6)->parts;
        part_attach();
        set_flag(ZERO, !AR0);
    }
    AR6 = ar6;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0043e3d0) { neck_of(); }
static void head_there(void) {
    AR0 = part_with(AR6, R0 = HEAD);
    AR1 = PART(AR0)->mesh;
    object_from_model_numbered();
    if (LEAVE || FLAGS & ZERO) return;
    object_draw_solid();
    show_in_world();
    if (LEAVE) return;
    struct object *head = OBJECT(AR6);
    const struct object *his = VIEW(struct object, AR4);
    head->position = vector{his->position.x, his->position.y - 0.6_f, his->position.z};
    head->angles = his->angles;
    head->flags = R0 = his->flags ^ MIRRORED;
    head->light = his->light;
    AR0 = head->parts;
    PART(AR0)->position = vector{0.0_f, 0.0_f, 0.0_f};
    F0 = 0.0_f;
    neck_of();
}
PORT(00466e60) { head_there(); }
static void head_bounces(void) {              /* three times. For process_call */
    if (!step_now()) {
        AR4 = 3;
        F6 = 0.01_f;
    }
    struct object *head = OBJECT(AR6);
    for (;;) {
        F0 = head->position.y;
        if (!(F0 > -0.05_f)) {
            head->velocity.y = F0 = F6 + head->velocity.y;
            process_sleep(1, 0x00466FB0u, 1);
            return;
        }
        head->velocity.y = 0.0_f;
        head->position.y = -0.06_f;
        F0 = head->spin.x;
        if (F0 > 0.0_f) {
            F0 = F0 - 0.2_f;
            if (!(F0 > 0.05_f)) F0 = 0.0_f;
        } else if (F0 != 0.0_f) {
            F0 = 0.2_f + F0;
            if (!(-0.05_f > F0)) F0 = 0.0_f;
        }
        head->spin.x = F0;
        if (!--AR4) break;
        head->velocity.y = F0 = -0.07_f;
    }
    F0 = 0.0_f;
    head->velocity.x = 0.0_f;
    process_return();
}
PORT(00466fb0) { head_bounces(); }
PORT(00465bf0) {
    if (!step_now()) {
        AR4 = AR6;
        head_there();
        if (LEAVE) return;
        OBJECT(AR6)->spin.x = 0.425_f;
        OBJECT(AR6)->velocity.x = 0.03_f;
        OBJECT(AR6)->velocity.y = F0 = -0.15_f;
        process_call(head_bounces, 0x00465BF0u, 1);
        return;
    }
    F0 = OBJECT(AR6)->position.x;
    F1 = OBJECT(AR6)->position.z;
    pool_at();
    if (!LEAVE) process_end();
}
PORT(00466e40) { object_start(AR6); process_end(); }

/* ---- Sonya ------------------------------------------------------------------------------------------------------------- */

#define turns_left GLOBAL(uint32_t, 0x005381B8u)    /* how often she still does it */
#define his_character GLOBAL(uint32_t, 0x00535F1Cu)

PORT(00465d00) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x00465D00u, 1);
        return;
    }
    in_front();
    which_side();
    face_by_side();
    other_comes(1.5_f);
    sway();
    do_script(0x004E8918u);
}
PORT(00465e60) { sounds(REF(0x004E08C4u)); if (!LEAVE) do_script(0x004E8928u); }
static void once_more(void) { do_script(0x004E8948u); }
PORT(00465ee0) { once_more(); }
PORT(00465ec0) { R0 = turns_left = 2; once_more(); }
static uint32_t own_pop(void) {
    struct process *self = SELF;
    AR0 = --self->stack;
    return R0 = *VIEW(uint32_t, AR0);
}
static void own_push(uint32_t value) {
    struct process *self = SELF;
    AR0 = self->stack;
    *EDIT(uint32_t, AR0) = value;
    self->stack = ++AR0;
}
static void turn_begins(void) {                    /* the camera goes somewhere else each time */
    own_push(R0);
    R0--;
    if ((int32_t)R0 >= 0) {
        AR3 = R0 + REF(0x004E8B30u);
        R0 = *VIEW(uint32_t, AR3);
        after_finish(0x004E1A28u /* 00431670 */);
    }
    own_pop();
}
PORT(004660c0) { turn_begins(); }
static void turn_kick(void) {
    turn_begins();
    own_push(R0);
    do_script(0x004E8978u);
}
PORT(00465ff0) { turn_kick(); }
PORT(00465ef0) {
    R0 = turns_left;
    if (R0 == 1) turn_kick();
    else do_script(0x004E8968u);
}
static void turn_over_or_again(void) {
    R0 = turns_left = R0 - 1;
    if (R0) {
        once_more();
        return;
    }
    picture_set_layer(R0 = 6);
    do_script(0x004E8990u);
}
PORT(00466080) { turn_over_or_again(); }
PORT(00466050) { own_pop(); turn_over_or_again(); }
PORT(00465f20) {
    if (!step_now()) {
        R0 = turns_left;
        turn_begins();
        own_push(R0);
        process_sleep(15, 0x00465F20u, 1);
        return;
    }
    own_pop();
    turn_over_or_again();
}
PORT(00466160) {
    his_character = R0 = moves_like(SELF->character);
    like_the_winner();
    do_script(0x004E89B0u);
}

/* He is cut in two: the lower half stands, and the upper one is a model of its own. Each has a process, which goes
 * through its script twice, and blood runs between the two. */
enum { TIMES = 0, LOWER = 1, HE = 2, HIMSELF = 3 };    /* of a half's own words */
static void lower_sways(void) {
    AR4 = SELF->local[LOWER];
    AR5 = SELF->local[HE];
    AR6 = SELF->local[HIMSELF];
    AR4 = AR6;
    begins(0x0044EA10u, 615);
    do_script(0x004E89C0u);
}
static void lower_falls(void) { do_script(0x004E8A08u); }
PORT(004662d0) { lower_sways(); }
PORT(00466480) { lower_falls(); }
PORT(004661e0) {
    begins(0x00466490u, 620);
    if (FLAGS & CARRY) {
        lower_falls();
        return;
    }
    EDIT(struct process, AR0)->ar4 = AR7;
    part_hides_with(11);
    part_hides_with(12);
    part_alone_hides_with(WAIST);
    struct process *self = SELF;
    self->local[TIMES] = AR2 = 2;
    self->local[LOWER] = AR4;
    self->local[HE] = AR5;
    self->local[HIMSELF] = AR6;
    lower_sways();
}
PORT(00466330) {
    OBJECT(AR6)->animation = R0 = REF(0x004FF7B8u);
    do_script(0x004E89D8u);
}
static void lower_again(void) {
    R0 = SELF->local[TIMES] - 1;
    if (!R0) {
        lower_falls();
        return;
    }
    SELF->local[TIMES] = R0;
    lower_sways();
}
PORT(00466450) { lower_again(); }
PORT(00466360) {
    if (step_now()) {
        lower_again();
        return;
    }
    R0 = SELF->local[TIMES];
    int last = R0 == 1;
    process_kill_all_of(615);
    if (last) do_script(0x004E89E8u);
    else process_sleep(15, 0x00466360u, 1);
}
PORT(004663f0) {
    AR4 = SELF->local[LOWER];
    AR5 = SELF->local[HE];
    AR6 = SELF->local[HIMSELF];
    AR4 = AR6;
    begins(0x0044EA10u, 615);
    do_script(0x004E89F8u);
}

static void cut_sounds(void) {
    R0 = 0;
    scene_sound();
    if (LEAVE) return;
    R0 = his_character;
    is_woman();
    sounds(FLAGS & CARRY ? REF(0x004E08CCu) : REF(0x004E08C8u));
}
PORT(004667e0) { cut_sounds(); }
#define BLOOD_BETWEEN 0x004678A0u
static void upper_sways(void) {
    AR2 = SELF->local[TIMES];
    AR4 = SELF->local[LOWER];
    AR5 = SELF->local[HE];
    AR6 = SELF->local[HIMSELF];
    begins(BLOOD_BETWEEN, 619);
    AR6 = AR4;
    part_withdraws_with(NECK);
    cut_sounds();
    if (!LEAVE) do_script(0x004E8A10u);
}
static void upper_falls(void) {
    F0 = OBJECT(AR6)->angles.y - 0.3_f;
    OBJECT(AR4)->angles.y = F0;
    do_script(0x004E8A58u);
}
PORT(004665a0) { upper_sways(); }
PORT(00466790) { upper_falls(); }
PORT(00466490) {
    double_of();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        upper_falls();
        return;
    }
    AR5 = VIEW(struct process, AR4)->opponent;
    struct object *half = OBJECT(AR0);
    half->position.y = OBJECT(AR6)->position.y;
    half->light = OBJECT(AR6)->light;
    half->angles.y = OBJECT(AR6)->angles.y;
    half->kind = 126;
    object_show_world(AR0);
    if (LEAVE) return;
    AR4 = AR0;
    struct process *self = SELF;
    AR2 = 2;
    self->local[LOWER] = AR4;
    self->local[TIMES] = 2;
    self->local[HE] = AR5;
    self->local[HIMSELF] = AR6;
    upper_sways();
}
PORT(00466640) { do_script(0x004E8A28u); }
static void upper_again(void) {
    R0 = SELF->local[TIMES] - 1;
    if (!R0) {
        upper_falls();
        return;
    }
    SELF->local[TIMES] = R0;
    upper_sways();
}
PORT(00466760) { upper_again(); }
static void blood_stops(void) {
    static const uint8_t kinds[] = {123, 124, 125, 119, 193};
    for (unsigned i = 0; i < 5; i++)
        if (!all_of_kind_go(kinds[i])) return;
    process_kill_all_of(192);
    process_kill_all_of(193);
    process_kill_all_of(194);
    process_kill_all_of(619);
}
PORT(004668a0) { blood_stops(); }
PORT(00466650) {
    if (step_now()) {
        upper_again();
        return;
    }
    R0 = SELF->local[TIMES];
    int last = R0 == 1;
    blood_stops();
    if (LEAVE) return;
    if (last) do_script(0x004E8A38u);
    else process_sleep(15, 0x00466650u, 1);
}
PORT(004666f0) {
    AR5 = SELF->local[HE];
    AR6 = SELF->local[HIMSELF];
    begins(BLOOD_BETWEEN, 619);
    cut_sounds();
    if (LEAVE) return;
    AR6 = SELF->local[LOWER];
    do_script(0x004E8A48u);
}
PORT(004667d0) { process_end(); }

/* Drops fly from one half to the other: from the first, and from high above the second. */
enum { UPPER = 7 };                                /* of the own words of a process that has FIRST and SECOND as well */
static void from_upper(void) {
    AR6 = SELF->local[UPPER];
    motions_start_over();
    parts_find_places();
    R0 = 2;
    R3 = 3;
}
static void from_lower(void) {
    AR6 = SELF->local[FIRST];
    motions_start_over();
    motion_with(R0 = 2);
    MOTION(AR1)->flags |= PLACED;
    MOTION(AR1)->point.y = 10.0_f;
    parts_find_places();
    R0 = 2;
    R3 = 3;
}
PORT(0044ba20) { from_upper(); }
PORT(00467c20) { from_upper(); }
PORT(00467c90) { from_lower(); }
PORT(0044ba90) { from_lower(); }
static void drop_from_upper(void) { from_upper(); if (!LEAVE) drop_between(); }
static void drop_from_lower(void) { from_lower(); if (!LEAVE) drop_between(); }
PORT(0044ba00) { drop_from_upper(); }
PORT(00467c00) { drop_from_upper(); }
PORT(00467c70) { drop_from_lower(); }
PORT(0044ba70) { drop_from_lower(); }
static void blood_between(uint32_t routine, uint32_t pools, uint32_t many_frames, uint32_t frames) {
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        self->local[FIRST] = AR4;
        self->local[SECOND] = AR5;
        self->local[UPPER] = AR6;
        if (pools == 0x00467AA0u) {
            begins(0x004745D0u, 0);
            begins(pools, 0);
        } else {
            process_start_as_this(0x004745D0u);
            process_start_as_this(pools);
        }
        AR4 = many_frames;
    } else if (step == 1) {
        if ((int32_t)--AR4 < 0) {
            AR4 = frames;
            step = 2;
        }
    } else {
        if ((int32_t)--AR4 < 0) {
            process_end_self();
            return;
        }
    }
    ref ar4 = AR4;
    if (step < 2) not_busy();
    drop_from_upper();
    if (LEAVE) return;
    drop_from_lower();
    if (LEAVE) return;
    AR4 = ar4;
    if (step < 2) process_sleep(1, routine, 1);
    else process_sleep(2, routine, 2);
}
PORT(004678a0) { blood_between(0x004678A0u, 0x00467AA0u, 8, 15); }
PORT(0044b6d0) { blood_between(0x0044B6D0u, 0x0044B8A0u, 15, 110); }
static void pool_of(ref half) {
    AR6 = half;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = 3);
    pool_under();
}
static void pools_of_both(uint32_t routine, uint32_t after) {
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        self->local[FIRST] = AR4;
        self->local[SECOND] = AR5;
        self->local[UPPER] = AR6;
        process_sleep(after, routine, 1);
        return;
    }
    pool_of(step == 1 ? AR4 : self->local[UPPER]);
    if (LEAVE) return;
    if (step == 1) {
        process_sleep(4, routine, 2);
    } else {
        process_end_self();
    }
}
PORT(00467aa0) { pools_of_both(0x00467AA0u, 120); }
PORT(0044b8a0) { pools_of_both(0x0044B8A0u, 243); }

/* ---- Jax ------------------------------------------------------------------------------------------------------------------ */

PORT(00466a10) {
    if (!step_now()) {
        process_call(finish_in_middle, 0x00466A10u, 1);
        return;
    }
    AR4 = SELF->opponent;
    begins(LOSER, 0);
    do_script(0x004E8A68u);
}
PORT(00466ae0) {
    if (!step_now()) {
        AR4 = SELF->opponent;
        AR5 = AR6;
        F6 = 0.85_f;
        comes_near();
        process_sleep(15, 0x00466AE0u, 1);
        return;
    }
    begins(0x00466CA0u, 0);
    do_script(0x004E8A80u);
}
PORT(00466b90) {
    part_hides_with(HEAD);
    R0 = 4;
    bleed();
    if (LEAVE) return;
    AR4 = AR6;
    begins(0x00455EF0u, 619);
    do_script(0x004E8AF8u);
}
PORT(00466c00) {
    if (step_now()) {
        process_kill_all_of(619);
        wait_forever();
        return;
    }
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = HEAD);
    pool_under();
    if (!LEAVE) process_sleep(20, 0x00466C00u, 1);
}
PORT(00466ca0) {
    uint32_t step = step_now();
    switch (step) {
    case 0: process_sleep(64, 0x00466CA0u, 1); return;
    case 1: process_sleep(5, 0x00466CA0u, 2); return;
    case 2:
        process_sleep(64, 0x00466CA0u, 3);
        return;
    default:
        sounds(REF(0x004E08D0u));
        if (LEAVE) return;
        if (step == 3) process_sleep(75, 0x00466CA0u, 4);
        else process_end();
    }
}
