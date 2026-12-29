/* How the second fatalities begin, the pieces more than one of them uses, and the two that belong to an arena: the fan and
 * the spikes. Each is a scene with a director (scenes.cpp). The ones by character are in seconds1.cpp to seconds5.cpp.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"
#include "scenes.h"

/* ---- how they begin -------------------------------------------------------------------------------------------------- */

#define model_place_1 GLOBAL(uint32_t, 0x0052B698u)   /* the two places for models that the scene has (places.cpp) */
#define model_place_2 GLOBAL(uint32_t, 0x0052B69Cu)

static void waits_on(uint32_t routine) { process_sleep(100, routine, 1); }
static void no_place(void) {                       /* nothing comes of it */
    if (step_now()) {
        (void)step_now();
    }
    waits_on(0x0043D030u);
}
PORT(0043d030) { no_place(); }

PORT(00446910) { drop_weapon(); if (LEAVE) return; process_sleep(40, 0x00446930u, 1); }
PORT(00446930) { (void)step_now(); process_sleep(40, 0x00446930u, 1); }
static void others_stop(void) {                    /* the two lose their weapons and wait, and the camera is the scene's */
    camera_does(0x004E3468u /* 1: 00446910 */);
    camera_does(0x004E3470u /* 2: the same */);
    camera_does(0x004E3478u /* 18: 00446930 */);
}
static void no_more_fight(void) {
    R0 = game_phase;
    if (R0 != 2) R0 = game_phase = 11;
    R0 = may_touch = 4095;
}
PORT(00446890) {
    no_more_fight();
}
static void scene_is_on(void) {
    others_stop();
    no_more_fight();
}
PORT(004468b0) { scene_is_on(); }

/* The two come to the middle. Then what the character needs is read from the disc, and his scene begins. */
#define SCENE 0x0043CD50u
static void scene(void) {
    enum { MODELS = REF(0x00540280u), SCENES = REF(0x004E3480u) };     /* by character: two words, and one */
    if (!step_now()) {
        process_call(to_the_middle, SCENE, 1);
        return;
    }
    places_for_two();
    place_find();
    if ((int32_t)R0 < 0) {
        no_place();
        return;
    }
    model_place_1 = R1 = R0;
    place_keep();
    place_find();
    if ((int32_t)R0 < 0) {
        no_place();
        return;
    }
    model_place_2 = R1 = R0;
    place_keep();
    R1 = character_1;
    R0 = fighter_1;
    if (AR5 != R0) R1 = character_2;
#ifdef OMK4_APART
    const bool sektors = R1 == SEKTOR;
    if (from_gold(R1)) R1 = sektors ? SCORPION : TANYA;                                  /* Sektor and Kitana. The others have none like this */
    R1 = original_of(R1);
#endif
    if (R1 == NOOB_SAIBOT) R1 = REIKO;
    if (R1 > CAGE) R1 = CAGE;                      /* nobody behind him has one (Goro) */
    uint32_t who = R1;
    AR1 = 2 * who + MODELS;
    R1 = 2 * who;
    models_go(2);
    fighters_read();
    if (LEAVE) return;
    AR0 = VIEW(ref, AR1)[1];
    set_flag(ZERO, !AR0);
    if (AR0) {
        R1 = model_place_1;
        model_read_into();
        if (LEAVE) return;
    }
    R1 = model_place_2;
    AR0 = REF(0x005091DCu);
    model_read_into();
    if (LEAVE) return;
    R1 = who;
    AR0 = R1 + SCENES;
    AR0 = *VIEW(uint32_t, AR0);
#ifdef OMK4_APART
    if (sektors) AR0 = 0x000C2FA0;                 /* seconds2.cpp */
#endif
    the_loser = round_winner == 1 ? fighter_2_process : fighter_1_process;
    port_go_on(AR0);
}
PORT(0043cd50) { scene(); }
#define BEGINS_SCENE 0x0043CCC0u
PORT(0043ccc0) {
    keep_two();
    bars_away();
    burns_no_more();
    AR6 = AR4;
    burns_no_more();
    processes_stop(R0 = 128);
    scene_is_on();
    scene();
}
PORT(0043cc00) {                           /* the winner: which one it is, is in R0 */
    if (!step_now()) {
        if (game_phase == 2) film_over = 1;
        finishing_move = R0;
        sway();
        finish_music();
        if (LEAVE) return;
        AR5 = AR6;
        AR4 = SELF->opponent;
        process_start(BEGINS_SCENE, 144);
    }
    waits_on(0x0043CC00u);
}
PORT(00467d30) {                           /* the state it begins with */
    uint32_t step = step_now();
    if (!step) {
        fatality_counts();
#ifdef OMK4_APART
        if (from_gold(SELF->character) && SELF->character != KITANA && SELF->character != SEKTOR) {
            finish_him_again();
            return;
        }
#endif
        R0 = 172;
        opponent_reacts();
        if (LEAVE) return;
        drop_weapon();
        if (LEAVE) return;
        fighter_stand(AR6);
        sway();
        process_sleep(8, 0x00467D30u, 1);
        return;
    }
    if (step == 1) {
        object_stop(AR0 = AR6);
        SELF->character = moves_like(SELF->character);
        R0 = SELF->character + 1;
#ifdef OMK4_APART
        if (from_gold(SELF->character)) R0 += GOLDS_FINISH;
#endif
    }
    scenes_get_ready();
    port_go_on(0x0043CC00u);
}

/* ---- pieces that fly ------------------------------------------------------------------------------------------------- */

enum { PIECE = 116, PIECE_FALLS = 117, HEAD_OFF = 121 };       /* kinds of objects */

/* What hangs over the arena rises out of the picture, and comes back when the scene has begun, unseen. */
void hangings_rise(void) {
    process_kill_id(131);
    for (;;) {
        R0 = 69;
        find_kind();
        if (LEAVE || FLAGS & ZERO) return;
        struct object *it = OBJECT(AR0);
        it->kind = 122;
        it->velocity.y = -0.08_f;
        it->velocity.x = F0 = 0.0_f;
        it->velocity.z = 0.0_f;
    }
}
PORT(0043d770) { hangings_rise(); }
void hangings_back(void) {
    for (;;) {
        R0 = 122;
        find_kind();
        if (LEAVE || FLAGS & ZERO) return;
        OBJECT(AR0)->kind = 69;
        OBJECT(AR0)->velocity.x = F0 = 0.0_f;
        AR0 = OBJECT(AR0)->parts;
        part_hides();
    }
}
PORT(0043d820) { hangings_back(); }

void spin_times(fixed times) {                     /* the object AR0 */
    F1 = times;
    struct object *it = OBJECT(AR0);
    it->spin.x = F1 * it->spin.x;
    it->spin.y = F1 * it->spin.y;
    it->spin.z = F0 = F1 * it->spin.z;
}
void falls_faster(void) {
    F0 = OBJECT(AR0)->velocity.y;
    F1 = OBJECT(AR0)->fall;
    OBJECT(AR0)->velocity.y = F0 = F1 + F0;
}
PORT(004406d0) { falls_faster(); }

/* A drop of blood from the piece AR0, R0 times in a thousand. The place is written over two parts of the velocity it was
 * to have: the drop flies off in a direction that comes from where the piece is. */
static void drips(void) {
    random_chance(R0);
    if (!(FLAGS & CARRY)) return;
    ref ar0 = AR0, ar2 = AR2, ar5 = AR5;
    const struct object *it = VIEW(struct object, AR0);
    AR2 = REF(0x0052B698u);
    AR5 = REF(0x0052B6C0u);
    *VECTOR(AR2) = it->velocity;
    *VECTOR(AR5) = it->position;
    F0 = it->position.z;
    drop_flies_slowly();
    if (LEAVE) return;
    AR5 = ar5;
    AR2 = ar2;
    AR0 = ar0;
}
PORT(00440720) { drips(); }
void drips_now_and_then(void) { R0 = 45; drips(); }
void drips_often(void) { R0 = 500; drips(); }
PORT(00440710) { drips_now_and_then(); }
PORT(00440700) { drips_often(); }

/* Part number R0 of AR6 as an object of its own: AR0. */
void part_flies(void) {
    AR0 = part_with(AR6, R0);
    AR1 = PART(AR0)->mesh;
    AR5 = PART(AR0)->motion;
    port_call(R0 == 2 ? 0x00407030u : 0x00407400u);     /* a head is a model, everything else only a mesh (guess) */
}
PORT(00440980) { part_flies(); }
void piece_there(void) {               /* where the part is whose motion is AR5 */
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    takes_pose();
    struct object *it = OBJECT(AR0);
    it->position = MOTION(AR5)->place;
    it->kind = R0 = PIECE;
    object_show_world(AR0);
    if (LEAVE) return;
    object_draw_solid();
}
PORT(004409d0) { piece_there(); }
void piece_thrown(void) {              /* its part R0 is shifted by R1; as fast as the process says, more or less */
    AR2 = R0;
    PART(AR2)->position.x = 0.0_f;
    PART(AR2)->position.z = 0.0_f;
    PART(AR2)->position.y = F1;
    OBJECT(AR0)->spin.z = random_float(0.3_f);
    OBJECT(AR0)->spin.y = random_around(0.01_f);
    R3 = SELF->local[15];
    R4 = SELF->local[17];
    F2 = random_around(0.06_f);
    turned_left();
    if (LEAVE) return;
    OBJECT(AR0)->velocity.x = F3;
    OBJECT(AR0)->velocity.z = F4;
}
PORT(00440a90) { piece_thrown(); }
/* All that for number R0, shifted by R1. It falls by so much. 0 if there is no such piece. */
static int piece_comes_off(fixed fall) {
    stack_push(R1);                                /* and there it stays if there is no room for the piece */
    part_flies();
    if (LEAVE || FLAGS & ZERO) return 0;
    OBJECT(AR0)->fall = F0 = fall;
    if (object_number_parts(AR0)) object_add_motions(AR0);
    if (FLAGS & ZERO) return 0;
    piece_there();
    if (LEAVE) return 0;
    R1 = stack_pop();
    R0 = OBJECT(AR0)->parts;
    if (!R0) return 0;
    piece_thrown();
    return !LEAVE;
}
static void piece_goes_up(fixed speed) {
    OBJECT(AR0)->velocity.y = F0 = speed;
    AR0 += offsetof(struct object, velocity) / 4;
    F2 = 0.2_f;
    vector_long();
    AR0 -= offsetof(struct object, velocity) / 4;
}
static void piece_flies(void) { if (piece_comes_off(0.01_f)) piece_goes_up(SELF->number[16]); }
void flesh_flies(void) { if (piece_comes_off(0.004_f)) piece_goes_up(-0.139_f); }
PORT(00440870) { flesh_flies(); }
PORT(0043e840) { piece_flies(); }

/* ---- the arrow for a camera -------------------------------------------------------------------------------------------- */

/* The line from the winner to the loser, as a vector in the director's own words. */
#define LINE (AR7 + offsetof(struct process, local[3]) / 4)
void arrow_between(void) {
    const struct vector *he = &VIEW(struct object, AR4)->position, *winner = &VIEW(struct object, AR5)->position;
    F1 = winner->z;
    *VECTOR(LINE) = vector{he->x - winner->x, 0.0_f, he->z - F1};
    AR0 = LINE;
    vector_normalize();
    arrow_there();
}
PORT(0044cac0) { arrow_between(); }
static void place_on_line(void) {                  /* R2 from AR5: x and z in R1 and R2. AR0 is the arrow */
    vector_long();
    AR0 = look_at;
    F1 = SELF->number[3] + VIEW(struct object, AR5)->position.x;
    F2 = SELF->number[5] + VIEW(struct object, AR5)->position.z;
}
PORT(0044cce0) { place_on_line(); }
void place_on_line_too(void) {                     /* the line may have got longer */
    stack_push(R2);
    AR0 = LINE;
    vector_normalize();
    AR0 = LINE;
    R2 = stack_pop();
    place_on_line();
}
PORT(0044cc40) { place_on_line_too(); }
static void line_and_place(void) { AR0 = LINE; place_on_line(); }
PORT(0044ccc0) { line_and_place(); }
void arrow_goes(fixed away, fixed height) {
    F2 = away;
    uint32_t r1 = R1, r2 = R2;
    line_and_place();
    F0 = height;
    OBJECT(AR0)->position = vector{F1, F0, F2};
    R1 = r1;
    R2 = r2;
}
PORT(0044cb70) { arrow_goes(F2, F0); }

/* What many of the scenes do. */
void ready_from_1(uint32_t routine, uint32_t step, ref animation) {     /* steps 1 and 2 */
    if (step == 1) {
        AR6 = AR4;
        process_call(faces_him, routine, 2);
    } else {
        AR4 = animation;
        process_call(changes_on_ground, routine, 3);
    }
}
int gets_ready(uint32_t routine, ref animation) {
    uint32_t step = step_now();
    if (!step) {
        keep_two();
        process_sleep(11, routine, 1);
        return 0;
    }
    if (step < 3) {
        ready_from_1(routine, step, animation);
        return 0;
    }
    stands_like(AR4, AR5);
    AR6 = AR4;
    return 1;
}
void goes_to_point(void) {
    if (step_now()) {
        OBJECT(AR6)->velocity = vector{0.0_f, 0.0_f, 0.0_f};
        F0 = 0.0_f;
        process_return();
        return;
    }
    AR1 = AR7 + offsetof(struct process, local[15]) / 4;
    *VECTOR(AR1) = vector{F6, F1, F7};
    F2 = 0.0_f;
    F1 = 0.01_f;
    thrown_to();
    R1 = (uint32_t)fixed_whole(F1);
    process_sleep(R1, 0x004492E0u, 1);
}
void camera_along(ref curve, fixed by, uint32_t routine, uint32_t step) {
    AR5 = curve;
    AR4 = curve_from;
    F4 = 0.0_f;
    F7 = by;
    process_call(curve_looking, routine, step);
}
void sound_then(uint32_t frame, uint32_t sound, uint32_t then) {
    if (frame) OBJECT(AR6)->frame = (int32_t)(R0 = frame);
    R0 = sound;
    scene_sound();
    if (LEAVE) return;
    do_script(then);
}
void falls_down(uint32_t how, uint32_t then) {
    if (LEAVE) return;
    shake(R4 = how);
    do_script(then);
}

/* ---- the fan ------------------------------------------------------------------------------------------------------------ */

/* The winner turns him over his head and throws him into it. It is behind the wall of one of the arenas. */
#define the_fan      GLOBAL(struct vector, 0x00528A48u)        /* where it is */
#define towards_fan  GLOBAL(fixed, 0x00538320u)                /* the angle from the winner to it */
#define fan_turns_left GLOBAL(int32_t, 0x00538254u)
#define fan_arrow    GLOBAL(ref, 0x00535E1Cu)                  /* the camera's curves are laid out from this object */
#define fan_itself   GLOBAL(ref, 0x00538728u)

static void one_of_two(unsigned which, uint32_t address) {      /* a process for the first or the second */
    keep_two();
    AR6 = SELF->local[which];
    do_script(address);
}
static fixed half_turned(fixed angle) {            /* between half a turn back and half a turn on */
    while (angle > half_turn) angle = angle - full_turn;
    while (!(angle > GLOBAL(fixed, 0x004D332Cu))) angle = angle + full_turn;
    return angle;
}
PORT(0042afb0) { c->result = (uint32_t)(half_turned(number_in(c->argument[0]))).bits; }
fixed within_turn(fixed angle) {                   /* between none and a whole one */
    for (; angle > full_turn;) angle = angle - full_turn;
    for (; 0.0_f > angle;) angle = full_turn + angle;
    return angle;
}
PORT(0042aff0) { c->result = (uint32_t)(within_turn(number_in(c->argument[0]))).bits; }

#define FAN_SCENE 0x0043D130u
static void fan_begins(void) {
    if (!step_now()) {
        the_loser = SELF->opponent_process;
        finishing_move = R0 = 31;
        sway();
        if (game_phase == 2) film_over = 1;
        process_start(FAN_SCENE, 144);
    }
    waits_on(0x0043D090u);
}
PORT(0043d090) { fan_begins(); }
PORT(00467e50) {                           /* the state it begins with */
    fatality_counts();
    scenes_get_ready();
    if (game_phase == 2) film_over = 1;
    finish_music();
    if (LEAVE) return;
    AR5 = AR6;
    AR4 = SELF->opponent;
    fan_begins();
}
PORT(0043d130) {                           /* the director */
    uint32_t step = step_now();
    if (!step) {
        keep_two();
        bars_away();
        AR6 = AR5;
        burns_no_more();
        AR6 = AR4;
        burns_no_more();
        processes_stop(R0 = 128);
        places_for_two();
        place_find();
        if ((int32_t)R0 < 0) {
            no_place();
            return;
        }
        R1 = R0;
        place_keep();
        AR0 = REF(0x005091DCu);
        model_read_into();
        if (LEAVE) return;
        scene_is_on();
        R5 = 31;
        the_fan = vector{0.0_f, -3.0_f, 12.25_f};
        F0 = 12.25_f;
        fan_turns_left = 31;
        process_start(0x0043E9F0u, 146);
        process_start(0x0043D9D0u, 145);
        process_start(0x004729F0u, 147);
        hangings_rise();
        if (LEAVE) return;
        AR6 = AR5;
        F6 = 1.1_f;
        comes_near();
        process_sleep(11, FAN_SCENE, 1);
        return;
    }
    if (step == 1) {
        hangings_back();
        if (LEAVE) return;
        AR2 = AR5 + offsetof(struct object, position) / 4;
        AR1 = REF(0x00528A48u) + 2;
        F0 = VIEW(struct object, AR5)->position.x * 0.5_f;
        F2 = the_fan.x - F0;
        F0 = VIEW(struct object, AR5)->position.z * 0.5_f;
        F3 = the_fan.z - F0;
        direction_of(F2, F3);
        R2 = VIEW(struct object, AR5)->flags;
        TESTED = R2 & MIRRORED;
        if (R2 & MIRRORED) {
            F1 = half_turn;
            F0 = within_turn(F1 - F0);
        }
        towards_fan = F0;
        AR4 = REF(0x004FF0E0u);
        process_call(changes_to, FAN_SCENE, 2);
        return;
    }
    R0 = 48;
    scene_sound();
    if (!LEAVE) do_script(0x004E3100u);
}

/* He turns him round until he looks at it. */
static void lifts(void) { script(0x004E3120u); }
PORT(0043d570) { lifts(); }
static void lifts_him(void) {
    second_body();
    if (FLAGS & ZERO) {
        lifts();
        return;
    }
    OBJECT(AR6)->animation = REF(0x004FF0D4u);
    OBJECT(AR6)->frame = (int32_t)(R0 = 0);
    do_script(0x004E3110u);
}
PORT(0043d500) { lifts_him(); }
PORT(0043d4b0) {
    R0 = 5;
    first_speaks();
    if (LEAVE) return;
    OBJECT(AR6)->spin.y = F0 = -0.22_f;
    process_start(0x0043D8F0u, 145);
    lifts_him();
}
#define LETS_GO 0x0043D610u
static void lets_go(void) {                   /* when the angle R6 has gone by */
    uint32_t step = step_now();
    F0 = OBJECT(AR6)->angles.y;
    F0 = half_turned(F0 - F6);
    if (step < 2) {
        if (!(F0 > 0.0_f)) {
            process_sleep(1, LETS_GO, 1);
            return;
        }
        F0 = OBJECT(AR6)->angles.y;
        F0 = half_turned(F0 - F6);
    }
    if (F0 > 0.0_f) {
        process_sleep(1, LETS_GO, 2);
        return;
    }
    R0 = 10;
    second_speaks();
    if (LEAVE) return;
    process_kill_id(145);
    process_start(0x0043DB60u, 145);
    do_script(0x004E3130u);
}
PORT(0043d610) { lets_go(); }
static void one_more_turn(void) {
    R0 = (uint32_t)--fan_turns_left;
    if (R0) {
        lifts_him();
        return;
    }
    OBJECT(AR6)->animation = REF(0x004FF0E0u);
    OBJECT(AR6)->frame = (int32_t)(R0 = 69);
    process_start(0x0043D8B0u, 145);
    F6 = towards_fan + 4.3_f;
    F6 = within_turn(F6);
    lets_go();
}
PORT(0043d590) { one_more_turn(); }
PORT(0043d580) { one_more_turn(); }
PORT(0043d560) { one_more_turn(); }
PORT(0043d740) { OBJECT(AR6)->spin.y = F0 = 0.0_f; do_script(0x004E3140u); }

/* And the one he turns: the processes with number 145. */
PORT(0043d9d0) {
    uint32_t step = step_now();
    if (!step) {
        keep_two();
        process_sleep(6, 0x0043D9D0u, 1);
    } else if (step == 1) {
        AR6 = AR4;
        process_call(faces_him, 0x0043D9D0u, 2);
    } else if (step == 2) {
        AR4 = REF(0x004FF0ECu);
        process_call(changes_on_ground, 0x0043D9D0u, 3);
    } else {
        stands_like(AR4, AR5);
        AR6 = AR4;
        do_script(0x004E3170u);
    }
}
PORT(0043d8b0) { one_of_two(SECOND, 0x004E3160u); }
PORT(0043db60) { one_of_two(FIRST, 0x004E3188u); }
PORT(0043d8f0) {                              /* both turn, a little faster every frame */
    if (!step_now()) {
        keep_two();
        AR6 = SELF->local[FIRST];
        AR4 = 60;
    } else if ((int32_t)--AR4 < 0) {
        ends();
        return;
    } else {
    }
    F0 = OBJECT(AR5)->spin.y * 1.005_f;
    OBJECT(AR5)->spin.y = F0;
    OBJECT(AR6)->spin.y = F0;
    process_sleep(1, 0x0043D8F0u, 1);
}
PORT(0043dba0) {                            /* he flies */
    process_kill_id(146);
    process_start(0x0043EBD0u, 146);
    no_edge = R0 = 4095;
    OBJECT(AR6)->spin.y = F0 = -0.22_f;
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    motion_with(R0 = 3);
    OBJECT(AR6)->position = MOTION(AR1)->place;
    R0 = 1;
    first_speaks();
    if (LEAVE) return;
    process_kill_id(147);
    do_script(0x004E3198u);
}

/* He is in it. A list says which parts fly off and how far each is shifted; the head comes last, towards the camera. */
#define IN_PIECES 0x0043DE90u
static void head_flies(void) {
    ref ar6 = AR6;
    AR6 = AR0;
    AR4 = SELF->local[FIRST];
    neck_of();
    struct object *it = OBJECT(AR0);
    it->spin.x = it->spin.x * 0.6_f;
    it->spin.y = it->spin.y * 0.6_f;
    it->spin.z = it->spin.z * 0.6_f;
    AR1 = the_camera + offsetof(struct object, position) / 4;
    F1 = 0.17_f;
    F2 = 0.0005_f;
    thrown_to();
    AR6 = ar6;
}
PORT(0043e2c0) { head_flies(); }
static void piece_falls(void) {
    OBJECT(AR0)->velocity.z = -0.2_f;
    OBJECT(AR0)->velocity.y = F0 = -0.16_f;
    AR0 += offsetof(struct object, velocity) / 4;
    F2 = 0.2_f;
    vector_about();
    AR0 -= offsetof(struct object, velocity) / 4;
}
PORT(0043e260) { piece_falls(); }
static void in_pieces(void) {
    switch (step_now()) {
    case 0:
        for (;;) {
            R0 = *VIEW(uint32_t, AR3++);
            if (!R0) break;
            R1 = *VIEW(uint32_t, AR3++);
            piece_flies();
            if (LEAVE) return;
            OBJECT(AR0)->spin.z = F0 = OBJECT(AR0)->spin.z * 1.73_f;
        }
        is_gone(AR4);
        process_start_as_this(0x0043E550u);
        process_start_as_this(0x0043E690u);
        process_start_as_this(0x0043E7B0u);
        process_start_as_this(0x004745D0u);
        AR4 = 25;
        break;
    case 1:
        if ((int32_t)--AR4 >= 0) {
            break;
        }
        R0 = PIECE;
        find_kind();
        if (LEAVE) return;
        if (FLAGS & ZERO) {
            ends();
            return;
        }
        OBJECT(AR0)->kind = R0 = HEAD_OFF;
        head_flies();
        AR6 = AR0;
        process_sleep(3, IN_PIECES, 2);
        return;
    case 2: {
        AR2 = AR6 + offsetof(struct object, position) / 4;
        depth_of_place();
        if (-1.2_f > F0) {
            process_sleep(3, IN_PIECES, 2);
            return;
        }
        F0 = OBJECT(AR6)->position.x;              /* it hits the glass */
        F1 = OBJECT(AR6)->position.y;
        F2 = OBJECT(AR6)->position.z;
        ref head = AR6;
        blood_picture();
        if (LEAVE) return;
        R0 = 23;
        scene_sound();
        if (LEAVE) return;
        AR6 = head;
        struct object *it = OBJECT(AR6);
        it->velocity.x = it->velocity.x * -0.2_f;
        it->velocity.z = it->velocity.z * -0.2_f;
        it->velocity.y = it->velocity.y * 0.4_f;
        AR0 = AR6;
        spin_times(-0.9_f);
        process_sleep(40, IN_PIECES, 3);
        return;
    }
    default:
        object_free(AR0 = AR6);
        ends();
        return;
    }
    R0 = PIECE;
    find_kind();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        ends();
        return;
    }
    OBJECT(AR0)->kind = R0 = PIECE_FALLS;
    piece_falls();
    process_sleep(1, IN_PIECES, 1);
}
PORT(0043de90) { in_pieces(); }
static void hits_fan(void) {
    if (!step_now()) {
        AR1 = REF(0x00528A48u);
        F1 = 0.2_f;
        F2 = 0.007_f;
        thrown_to();
        R1 = (uint32_t)fixed_whole(F1);
        AR2 = R1;
        process_sleep(AR2, 0x0043DCE0u, 1);
        return;
    }
    process_start_as_this(0x00472910u);
    if (LEAVE) return;
    shake(R4 = 4);
    struct object *he = OBJECT(AR6);
    struct process *self = SELF;
    he->velocity = he->spin = vector{0.0_f, 0.0_f, 0.0_f};
    he->fall = 0.0_f;
    he->position = the_fan;
    process_kill_id(146);
    self->number[15] = self->number[16] = self->number[17] = F0 = 0.0_f;
    AR3 = REF(0x004E34C0u);
    in_pieces();
}
PORT(0043dce0) { hits_fan(); }
PORT(0043e550) {                           /* splashes from the fan, and the pieces go */
    uint32_t step = step_now();
    if (step > 2) {
        R0 = HEAD_OFF;
        objects_free_kind();
        if (!LEAVE) ends();
        return;
    }
    if (step == 2) {
        R0 = PIECE;
        objects_free_kind();
        if (LEAVE) return;
        R0 = PIECE_FALLS;
        objects_free_kind();
        if (!LEAVE) process_sleep(200, 0x0043E550u, 3);
        return;
    }
    if (!step) {
        AR5 = 30;
    } else if ((int32_t)--AR5 < 0) {
        process_sleep(40, 0x0043E550u, 2);
        return;
    } else {
    }
    not_busy();
    if (FLAGS & ZERO) fan_spatters();
    process_sleep(1, 0x0043E550u, 1);
}
PORT(0043e690) {                           /* they fall, and drip */
    (void)step_now();
    AR0 = 0;
    for (;;) {
        R0 = PIECE_FALLS;
        next_in_world();
        if (FLAGS & ZERO) break;
        OBJECT(AR0)->velocity.y = F0 = OBJECT(AR0)->velocity.y + 0.01_f;
        drips_now_and_then();
        if (LEAVE) return;
    }
    AR0 = 0;
    R0 = HEAD_OFF;
    next_in_world();
    if (!(FLAGS & ZERO)) {
        F0 = OBJECT(AR0)->velocity.y;
        OBJECT(AR0)->velocity.y = F0 = OBJECT(AR0)->fall + F0;
        drips_now_and_then();
        if (LEAVE) return;
        AR2 = AR0 + offsetof(struct object, position) / 4;
    }
    process_sleep(1, 0x0043E690u, 1);
}
PORT(0043e7b0) {                           /* those below the ground go */
    (void)step_now();
    AR0 = 0;
    for (;;) {
        R0 = PIECE_FALLS;
        next_in_world();
        if (FLAGS & ZERO) break;
        F0 = OBJECT(AR0)->position.y;
        if (1.0_f > F0) {
            continue;
        }
        object_free(AR0);
        AR0 = 0;
    }
    process_sleep(1, 0x0043E7B0u, 1);
}

/* The camera, and the sound of the fan. */
static void fan_turns(void) {
    ref ar1 = AR1, ar6 = AR6;
    AR6 = fan_itself;
    motion_with(R0 = 1);
    MOTION(AR1)->spin.z = F0 = 0.342_f;
    AR6 = ar6;
    AR1 = ar1;
}
PORT(0043e950) { fan_turns(); }
static void looks_from_fan(void) {
    ref ar0 = AR0;
    F0 = within_turn(towards_fan - half_turn);
    AR0 = fan_arrow;
    OBJECT(AR0)->angles.y = F0;
    fan_turns();
    AR0 = ar0;
}
PORT(0043ed60) { looks_from_fan(); }
static void arrow_for_fan(void) {
    AR1 = REF(0x004EA8F8u);
    object_from_model();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        fan_arrow = AR5;
        return;
    }
    OBJECT(AR0)->kind = R0 = 120;
    object_show_world(AR0);
    if (LEAVE) return;
    struct object *arrow = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR5);
    arrow->position = he->position;
    arrow->angles = vector{0.0_f, he->angles.y, 0.0_f};
    fan_arrow = AR0;
    R1 = he->flags & MIRRORED;
    arrow->flags = R0 = (arrow->flags & ~(uint32_t)MIRRORED) | R1;
}
PORT(0043ec70) { arrow_for_fan(); }
#define CIRCLES_THEM 0x0043EDD0u
static void beside_them(void) {               /* close to the winner, from a little to the side */
    const struct object *he = VIEW(struct object, AR5);
    fixed side = within_turn((half_turn + -he->angles.y) + 0.65_f);
    F2 = side;
    port_call(0x0041F230u);
    if (LEAVE) return;
    fixed across = F0;
    F2 = within_turn((half_turn + -he->angles.y) + 0.65_f);
    port_call(0x0041F1F0u);
    if (LEAVE) return;
    F1 = 1.8_f;
    OBJECT(AR6)->position.z = he->position.z + -F0 * 1.8_f;
    F0 = F1 * across;
    R1 = he->flags;
    TESTED = R1 & MIRRORED;
    if (R1 & MIRRORED) F0 = -F0;
    OBJECT(AR6)->position.x = he->position.x + F0;
    F0 = (half_turn + -he->angles.y) - 0.95_f;
    if (R1 & MIRRORED) F0 = -F0;
    OBJECT(AR6)->angles.y = F0 = within_turn(F0);
}
PORT(0043f110) { beside_them(); }
static void circles_them(void) {
    uint32_t step = step_now();
    if (!step) {
        process_start(0x0043EFD0u, 144);
        F1 = -0.005_f;
        OBJECT(AR5)->velocity.x = F0 = OBJECT(AR5)->position.x * F1;
        OBJECT(AR4)->velocity.x = F0;
        OBJECT(AR5)->velocity.z = F0 = F1 * OBJECT(AR5)->position.z;
        OBJECT(AR4)->velocity.z = F0;
        AR4 = 24;
        OBJECT(AR6)->angles.z = 0.0_f;
        OBJECT(AR6)->position.y = -2.1_f;
        OBJECT(AR6)->angles.x = F0 = -0.28_f;
        step = 1;
    } else if (step == 1) {
        if ((int32_t)--AR4 < 0) {
            AR4 = 76;
            step = 2;
        }
    } else {
        if ((int32_t)--AR4 < 0) {
            AR4 = SELF->local[FIRST];
            AR5 = SELF->local[SECOND];
            OBJECT(AR5)->velocity.x = OBJECT(AR4)->velocity.x = F0 = 0.0_f;
            OBJECT(AR5)->velocity.z = OBJECT(AR4)->velocity.z = 0.0_f;
            process_return();
            return;
        }
        step = 2;
    }
    beside_them();
    if (!LEAVE) process_sleep(1, CIRCLES_THEM, step);
}
PORT(0043edd0) { circles_them(); }
static void curve_to_fan(void) {
    if (step_now()) {
        two_again();
        process_return();
        return;
    }
    look_at = AR5;
    AR4 = fan_arrow;
    AR5 = REF(0x004E35A0u);
    R4 = 0;
    F7 = 0.0215_f;
    process_call(curve_looking, 0x0043F390u, 1);
}
PORT(0043f390) { curve_to_fan(); }
static void curve_with_him(void) {
    if (step_now()) {
        two_again();
        process_return();
        return;
    }
    look_at = AR5;
    AR4 = fan_arrow;
    AR5 = REF(0x004E35F8u);
    R4 = 0;
    F7 = 0.03_f;
    F6 = 3.15_f;
    process_call(curve_from_point, 0x0043F2B0u, 1);
}
PORT(0043f2b0) { curve_with_him(); }
#define FAN_CAMERA 0x0043E9F0u
PORT(0043e9f0) {
    switch (step_now()) {
    case 0:
        keep_two();
        process_sleep(61, FAN_CAMERA, 1);
        return;
    case 1:
        arrow_for_fan();
        if (!LEAVE) process_call(curve_to_fan, FAN_CAMERA, 2);
        return;
    case 2:
        AR6 = the_camera;
        looks_from_fan();
        process_call(circles_them, FAN_CAMERA, 3);
        return;
    case 3: process_call(curve_with_him, FAN_CAMERA, 4); return;
    default: ends();
    }
}
PORT(0043ebd0) {                             /* it turns after him as he flies */
    if (!step_now()) {
        SELF->local[FIRST] = AR4;
        F6 = 0.1_f;
        SELF->local[SECOND] = AR5;
        AR6 = the_camera;
    } else {
        F6 = F6 + 0.03_f;
    }
    AR1 = AR4;
    turns_towards();
    if (!LEAVE) process_sleep(1, 0x0043EBD0u, 1);
}
PORT(0043efd0) {
    uint32_t step = step_now();
    R0 = step ? 3 : 4;
    scene_sound();
    if (LEAVE) return;
    if (!step) process_sleep(157, 0x0043EFD0u, 1);
    else if (step < 3) process_sleep(60, 0x0043EFD0u, step + 1);
    else process_sleep(95, 0x0043EFD0u, 4);
}

/* ---- the spikes ------------------------------------------------------------------------------------------------------------ */

/* The uppercut throws him down on them: three rows of seven, one behind the other. */
#define FALLS_ON_SPIKES 0x00467EC0u
PORT(00467ec0) {                           /* the winner's state */
    uint32_t step = step_now();
    if (!step) {
        fatality_counts();
        drop_weapon();
        if (LEAVE) return;
        finishing_move = R0 = 32;
        finish_music();
        if (LEAVE) return;
        if (game_phase == 2) film_over = 1;
        process_start(0x004681F0u, 0);
        process_sleep(30, FALLS_ON_SPIKES, 1);
        return;
    }
    if (step == 1) {
        process_call(go_down, FALLS_ON_SPIKES, 2);
        return;
    }
    all_unseen(drawn_fe08);
    do_script(0x004E9938u);
}
#define ON_SPIKES 0x00468010u
PORT(00468010) {                            /* he twitches three times */
    switch (step_now()) {
    case 0:
        R4 = 3;
        break;
    case 1:
        R5 = 8;
        process_call(play_until, ON_SPIKES, 2);
        return;
    case 2:
        if (--R4) {
            break;
        }
        process_call(play_from_here, ON_SPIKES, 3);
        return;
    case 3:
        sway();
        process_sleep(30, ON_SPIKES, 4);
        return;
    default:
        R2 = 61;
        play_numbered();
        wait_forever();
        return;
    }
    R5 = 6;
    process_call(play_back_until, ON_SPIKES, 1);
}
static void one_spike(void) {                 /* AR5 */
    AR1 = REF(0x0050F2E4u);
    object_from_model();
    if (LEAVE) return;
    OBJECT(AR0)->light = R0 = effect_light;
    AR5 = AR0;
    list_append(world_objects, AR0);
    OBJECT(AR5)->position.y = -6.0_f;
    OBJECT(AR5)->kind = R0 = 16;
    OBJECT(AR5)->angles.y = F2 = -SELF->number[5];
}
PORT(004685c0) { one_spike(); }
static void row_of_spikes(void) {             /* its middle is (R6, R7), and (R4, R5) is the way from one to the next */
    fixed x = F6, z = F7;
    one_spike();
    if (LEAVE) return;
    OBJECT(AR5)->position.x = F6;
    OBJECT(AR5)->position.z = F7;
    for (int side = 0; side < 2; side++) {
        F6 = x;
        F7 = z;
        for (R3 = 3;;) {
            one_spike();
            if (LEAVE) return;
            F6 = side ? F6 - F4 : F4 + F6;
            F7 = side ? F7 - F5 : F5 + F7;
            OBJECT(AR5)->position.x = F6;
            OBJECT(AR5)->position.z = F7;
            if (!--R3) break;
        }
    }
}
PORT(00468430) { row_of_spikes(); }
static void next_row(void) {
    struct process *self = SELF;
    F6 = self->number[0] + self->number[2];
    F7 = self->number[1] + self->number[3];
    self->number[2] = F6;
    self->number[3] = F7;
    row_of_spikes();
}
PORT(004683d0) { next_row(); }
PORT(004681f0) {
    AR4 = AR6;
    F7 = 1.0_f;
    R0 = VIEW(struct object, AR4)->flags;
    TESTED = R0 & MIRRORED;
    if (R0 & MIRRORED) F7 = -1.0_f;
    R5 = 40;
    view_numbered();
    struct process *self = SELF;
    F2 = self->goal_angles.y;
    sine_and_cosine();
    F2 = 6.0_f;
    F6 = F0 * F2;
    F7 = F1 * F2;
    F0 = F0 * 1.1_f;
    F1 = F1 * 1.1_f;
    F5 = F0;
    F4 = -F1;
    F6 = self->goal.x + F6;
    F7 = self->goal.z + F7;
    self->number[0] = F0 = F5 * 1.3_f;
    self->number[1] = F1 = F1 * 1.3_f;
    self->number[2] = F6;
    self->number[3] = F7;
    row_of_spikes();
    if (LEAVE) return;
    next_row();
    if (LEAVE) return;
    next_row();
    if (!LEAVE) do_script(0x004E9958u);
}
