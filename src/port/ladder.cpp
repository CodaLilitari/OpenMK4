/* The arcade game's ladder: five towers of opponents, of which the player chooses one and then climbs it. Each storey is a
 * block with four faces, and the player can turn the tower, so that he meets others.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

enum {                                             /* processes */
    LADDER = 0x00461C90u, LOOKS_AT_ALL = 0x00462460u, TIME_RUNS_OUT = 0x00462650u, LAMP_BLINKS = 0x004626E0u, JOINS = 0x00462970u,
    HAS_CHOSEN = 0x00462AB0u, TELLS_LATER = 0x00462DE0u, MAY_GO_ON_SOON = 0x00462E50u, TURNS_TOWER = 0x00462EB0u,
    CAMERA_CLIMBS = 0x00463080u, FACE_CLIMBS = 0x00463210u, HAS_WON_ALL = 0x00464270u, FOLLOWS = 0x00464650u,
    KEYS_REPEAT = 0x00427770u, NEXT_MATCH = 0x004200D0u, TITLE = 0x004200B0u,
};
enum { TURNING = 571, LAMP = 596, TIMER = 599, REPEATS = 610, GAME = 0x1000 };   /* ids of processes */
enum { STAGE = 592, HIS_FACE = 621, TOWERS_NAME = 623 };       /* kinds of objects */
enum { ALL_TOWERS = 5, ON_THE_LADDER = 9 };        /* the latter is a game_phase */

#define tower_turns GLOBAL(ref, 0x0053FF34u)       /* a word for each: how many quarter turns it stands from its beginning */
#define their_towers GLOBAL(ref, 0x0053FF38u)      /* the first of them; behind the last is one with the kind 0 */
#define hands_off   GLOBAL(uint32_t, 0x00535EF4u)  /* no button counts now */
#define may_skip    GLOBAL(uint32_t, 0x005386B4u)
#define skips       GLOBAL(uint32_t, 0x005382D0u)
#define ladder_over GLOBAL(uint32_t, 0x00535EA8u)
#define behind_him  GLOBAL(uint32_t, 0x00533C90u)  /* who is on the other side of the opponent's block: his partner */
#define STOREY      0.412_f

struct tower {
    uint32_t kind;                                 /* its highest block has it, and each has the next one's object in its state */
    fixed x, z;
    ref opponents;                                 /* a word for each storey with four characters, up to a 0 */
};
#define TOWER(r) VIEW(struct tower, r)
#define FACES REF(0x00540988u)                     /* a mesh for each character */

#ifdef OMK4_APART
static ref the_towers(void) { return roster_on ? golds_ref(GOLDS_TOWERS) : their_towers; }                    /* Gold's stand at the same places */
#define towers the_towers()
#else
#define towers their_towers
#endif

static void says(uint32_t sound) { play_sound(GLOBAL(int16_t, sound)); }

/* ---- the towers -------------------------------------------------------------------------------------------------------- */

static ref tower_now(void) { return towers + (R0 = 4 * tower_chosen); }
static uint32_t storeys(void) {
    const uint32_t *opponents = VIEW(uint32_t, TOWER(tower_now())->opponents);
    for (R0 = 0; opponents[R0];) R0++;
    return R0;
}
PORT(00463ec0) { storeys(); }
static void storey_place(void) {                   /* where storey R0 of the tower is: F1, F2 and F3 */
    uint32_t wanted = R0, number = storeys();
    if (number > wanted) number = wanted;
    const struct tower *it = TOWER(tower_now());
    F1 = it->x;
    F2 = -STOREY;
    for (R0 = number ? number : 1; --R0;) F2 = F2 - STOREY;
    F3 = it->z;
}
PORT(00463fa0) { storey_place(); }

/* Who waits there: R0 is the character on the side that one sees. */
static void opponent_there(void) {
    uint32_t faces = VIEW(uint32_t, TOWER(tower_now())->opponents)[rung - 1], turned = *VIEW(uint32_t, tower_turns + tower_chosen);
    behind_him = GLOBAL(uint32_t, 0x00533CDCu) = faces >> 8 * ((turned + 2) & 3) & 0xFF;
    R0 = faces >> (8 * turned & 31) & 0xFF;
}
PORT(00464080) { opponent_there(); }

/* A block from the model at this address, over the one that is AR6. */
static int block(uint32_t model) {
    AR1 = REF(model);
    object_from_model();
    return !LEAVE && !(FLAGS & ZERO);
}
static void block_stands(ref below) {              /* AR2 is the tower, F4 the height */
    struct object *it = OBJECT(AR0);
    F0 = TOWER(AR2)->x;
    F1 = TOWER(AR2)->z;
    it->position = vector{F0, F4, F1};
    it->light = the_camera;
    it->state = below;
    object_show_world(AR0);
    AR6 = AR0;
}
static void parts_turn(uint32_t angles) {          /* those of the object AR0, by a list of which this word has the address */
    AR1 = REF(GLOBAL(uint32_t, angles));
    AR0 = OBJECT(AR0)->parts;
    part_unpack_angles();
}
static void tower_build(void) {                    /* AR2 */
    enum { FOOT = 0x0050AABC, STOREY_BLOCK = 0x0050AA30, DRAWS_FACE = 0x004BA320 };
    AR3 = TOWER(AR2)->opponents;
    F4 = 0.0_f;
    if (!block(FOOT)) return;
    block_stands(R0 = 0);
    if (LEAVE) return;
    F4 = F4 - STOREY;
    while ((R2 = *VIEW(uint32_t, AR3++))) {
        if (!block(STOREY_BLOCK)) return;
        object_number_parts(AR0);
        object_add_motions(AR0);
        ref it = AR0, tower = AR2;
        parts_turn(0x0050E85Cu);
        if (LEAVE) return;
        AR1 = REF(0x0050841Cu);
        object_set_scripts();
        if (LEAVE) return;
        AR2 = tower;
        AR0 = it;
        block_stands(AR6);
        if (LEAVE) return;
        R1 = 255;
        AR4 = FACES;
        for (R0 = 1; R0 <= 4; R0++) {              /* a character on each side */
            IR0 = R2 & R1;
            if (IR0 > KITANA && !from_gold(IR0)) return;
            R3 = VIEW(uint32_t, AR4)[IR0];
            if (from_gold(IR0)) R3 = *VIEW(uint32_t, by_character(0x00540988u, IR0));
            AR0 = part_with(AR6, R0);
            PART(AR0)->mesh = R3;
            struct motion *motion = MOTION(PART(AR0)->motion);
            motion->draw = DRAWS_FACE;
            motion->shade = R0;                    /* which side it is */
            R2 = (uint32_t)((int32_t)R2 >> 8);
        }
        F4 = F4 - STOREY;
    }
    OBJECT(AR6)->kind = R0 = TOWER(AR2)->kind;
}
PORT(00463860) { tower_build(); }
static void stage_build(void) {                    /* what they stand on */
    ref ar0 = AR0, ar1 = AR1, ar6 = AR6;
    if (block(0x0050A8FCu)) {
        object_number_parts(AR0);
        ref it = AR0, ar2 = AR2;
        parts_turn(0x0050E850u);
        if (LEAVE) return;
        AR2 = ar2;
        AR0 = it;
        OBJECT(AR0)->kind = R0 = STAGE;
        OBJECT(AR0)->position.y = 0.4_f;
        list_prepend(drawn_fe08, AR0);
        AR5 = AR0;
    }
    if (LEAVE) return;
    AR6 = ar6;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00463c70) { stage_build(); }

static int tower_find(void) {                      /* AR0 is its highest block */
    AR0 = tower_now();
    R0 = TOWER(AR0)->kind;
    find_kind();
    return !LEAVE && !(FLAGS & ZERO);
}
static int one_below(void) {                       /* AR0. 0, with zero set, if it was the lowest */
    AR0 = OBJECT(AR0)->state;
    set_flag(ZERO, !AR0);
    return AR0 != 0;
}
static void tower_lit(int by_lamp) {               /* by the lamp in front of it, or by the camera as the others are */
    ref ar0 = AR0, ar1 = AR1;
    if (tower_find()) {
        storeys();
        storey_place();
        F2 = F2 * 0.5_f;
        AR1 = by_lamp ? effect_light : the_camera;
        if (by_lamp) {
            F3 = F3 - 3.5_f;
            OBJECT(AR1)->position = vector{F1, F2, F3};
        }
        do OBJECT(AR0)->light = AR1;
        while (one_below());
    }
    if (LEAVE) return;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00463420) { tower_lit(1); }
PORT(00463590) { tower_lit(0); }
static void tower_turned(void) {                   /* as it was left */
    AR0 = tower_turns + tower_chosen;
    R1 = *VIEW(uint32_t, AR0);
    if (!R1) return;
    AR2 = tower_now();
    R0 = TOWER(AR2)->kind;
    find_kind();
    if (LEAVE || FLAGS & ZERO) return;
    for (F0 = 0.0_f; R1; R1--) F0 = F0 - 1.5708_f;
    angle_wrap_r0(F0);
    do OBJECT(AR0)->angles.y = F0;
    while (one_below());
}
PORT(00462550) { tower_turned(); }
static void name_show(void) {
    struct name { ref text; fixed x, y; };
    object_free_kind(TOWERS_NAME);
    R0 = 3 * tower_chosen;
    AR0 = REF(0x004E8670u) + R0;
    const struct name *name = VIEW(struct name, AR0);
    AR1 = name->text;
    F3 = name->x;
    F4 = name->y;
    AR0 += 3;
    R0 = TOWERS_NAME;
    R1 = 4;
    text_make_centred();
    if (!LEAVE && !(FLAGS & ZERO)) OBJECT(AR0)->position.z = F0 = 1.25_f;
}
PORT(00463e10) { name_show(); }

/* ---- who fights ------------------------------------------------------------------------------------------------------------ */

static void fighter_read(uint32_t place, uint32_t character) {             /* 0 or 1 */
    R0 = character;
    AR4 = place ? REF(0x00538150u) : REF(0x00533C7Cu);
    R1 = place;
    body_read();
}
static void player_read(void) {                    /* the player himself */
    if (first_human) fighter_read(0, character_1);
    else fighter_read(1, character_2);
}
PORT(00463800) { player_read(); }
/* Three opponents always bring the same partner, and Goro doesn't fight himself. */
static void opponent_against(uint32_t player) {
    if (player == GORO && R0 == GORO) R0 = SHINNOK;
    if (R0 == SHINNOK) behind_him = QUAN_CHI;
    if (R0 == GORO) behind_him = CAGE;
    if (R0 == QUAN_CHI) behind_him = REPTILE;
}
static void opponent_read(void) {
    opponent_there();
    if (first_human) {
        costume_2 = 0;
        opponent_against(character_1);
        character_2 = R0;
        alternate_2 = behind_him;
        fighter_read(1, R0);
        if (!LEAVE) second_human = R0 = 0;
    } else {
        costume_1 = 0;
        opponent_against(character_2);
        character_1 = R0;
        alternate_1 = behind_him;
        fighter_read(0, R0);
    }
}
PORT(004636c0) { opponent_read(); }

static void on_the_ladder(void) {                  /* carry */
    R0 = game_phase;
    set_flag(CARRY, game_phase == ON_THE_LADDER);
}
PORT(00464310) { on_the_ladder(); }
static void has_beaten_all(void) {                 /* carry */
    R1 = rung;
    storeys();
    set_flag(CARRY, R1 > R0);
}
PORT(00464230) { has_beaten_all(); }
static void has_won_all(void) {                    /* for process_call: R4 is the winner's character */
    uint32_t step = step_now();
    if (!step) {
        scene_clear();
        if (!LEAVE) process_sleep(250, HAS_WON_ALL, 1);
        return;
    }
    if (step == 1) {
        find_winner();
        if (LEAVE) return;
        R4 = AR2 == fighter_1 ? character_1 : character_2;
    }
    process_return();
}
PORT(00464270) { has_won_all(); }

/* ---- the camera and his face ------------------------------------------------------------------------------------------------- */

static void looks_straight(void) {                 /* the goal's angles are those of AR6, but not to the side */
    const struct vector *angles = &OBJECT(AR6)->angles;
    F0 = angles->z;
    SELF->goal_angles = vector{angles->x, 0.0_f, F0};
}
/* For process_call: at first it sees all five. */
static void looks_at_all(void) {
    if (step_now()) {
        process_return();
        return;
    }
    SELF->frames = 140;
    SELF->goal = vector{0.0_f, -2.0_f, -10.2_f};
    AR6 = the_camera;
    looks_straight();
    process_call(camera_flies, LOOKS_AT_ALL, 1);
}
PORT(00462460) { looks_at_all(); }
/* Then it goes to storey R4 in R5 frames, as his face does. */
static void camera_climbs(void) {
    if (step_now()) {
        process_return();
        return;
    }
    struct process *self = SELF;
    self->frames = AR5;
    R0 = AR4;
    storey_place();
    self->goal.x = F1;
    divide_of(F0 = STOREY, F1 = 2.0_f);
    F2 = F2 - F0;
    self->goal.y = F2;
    R0 = 0;
    storey_place();
    F3 = F3 - 2.0_f;
    self->goal.z = F3;
    AR6 = the_camera;
    looks_straight();
    process_call(camera_flies, CAMERA_CLIMBS, 1);
}
PORT(00463080) { camera_climbs(); }
static struct vector beside_the_storey(void) {
    F1 = F1 - 0.24_f;
    F3 = F3 - 0.02_f;
    return {F1, F2, F3};
}
PORT(00463210) {
    if (!step_now()) {
        SELF->frames = AR5;
        object_find_kind(HIS_FACE);
        if (!(FLAGS & ZERO)) {
            AR6 = AR0;
            R0 = AR4;
            storey_place();
            SELF->goal = beside_the_storey();
            looks_straight();
            process_call(camera_flies, FACE_CLIMBS, 1);
            return;
        }
    }
    process_end();
}
static void both_climb(void) {
    process_start(FACE_CLIMBS, 0);
    camera_climbs();
}
PORT(00463060) { both_climb(); }
static void face_show(void) {                      /* AR0, or zero is set */
    R0 = first_human == 1 ? character_1 : character_2;
    AR0 = by_character(0x00540988u, R0);
    AR1 = *VIEW(uint32_t, AR0);
#ifdef OMK4_APART
    if (is_ours(R0) || is_meats_turn(first_human != 1)) AR1 = ours_portrait(R0, first_human != 1);
#endif
    object_from_mesh();
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        OBJECT(AR0)->kind = R0 = HIS_FACE;
        object_show_world(AR0);
        if (LEAVE) return;
    }
    set_flag(ZERO, !AR0);
}
PORT(00463380) { face_show(); }

/* ---- the choice --------------------------------------------------------------------------------------------------------------- */

PORT(004626e0) {                                   /* the lamp blinks at the tower that is chosen now */
    int off = step_now() == 1;
    tower_lit(!off);
    if (!LEAVE) process_sleep(4, LAMP_BLINKS, off ? 2 : 1);
}
PORT(00462650) {                                   /* after fifteen seconds the choice is made */
    int begins = !step_now();
    if (begins) AR4 = 15;
    if (begins || !--AR5) {
        if (!begins && !--AR4) {
            process_start(HAS_CHOSEN, 0);
            process_end();
            return;
        }
        AR5 = 6;
    }
    process_sleep(10, TIME_RUNS_OUT, 1);
}
static void next_tower(uint32_t by) {
    R0 = hands_off;
    if (!hands_off) {
        R5 = tower_chosen + by;
        if (R5 < ALL_TOWERS || (by != 1 && (int32_t)R5 >= 0)) {
            tower_lit(0);
            if (LEAVE) return;
            tower_chosen = R5;
            name_show();
            if (LEAVE) return;
            tower_lit(1);
            if (LEAVE) return;
            says(0x004E0858u);
        }
    }
    process_end();
}
PORT(004627b0) { next_tower(0xFFFFFFFFu); }
PORT(00462860) { next_tower(1); }
static void if_playing(uint32_t human, uint32_t by) {
    R0 = human;
    if (human) next_tower(by);
    else process_end();
}
PORT(00462770) { if_playing(first_human, 0xFFFFFFFFu); }
PORT(00462790) { if_playing(second_human, 0xFFFFFFFFu); }
PORT(00462820) { if_playing(first_human, 1); }
PORT(00462840) { if_playing(second_human, 1); }

/* Somebody else joins, and the two play against each other. AR0 is how many matches he has won in a row. */
static void joins(void) {
    if (step_now()) {
        scene_clear();
        if (LEAVE) return;
        SELF->id = R0 = GAME;
        port_go_on(NEXT_MATCH);
        return;
    }
    *EDIT(uint32_t, AR0) = 0;
    hands_off = 1;
    first_human = second_human = R0 = 2;
    play_this(4);
    if (LEAVE) return;
    process_kill_others();
    R1 = 12;
    process_call(screen_gets_dark, JOINS, 1);
}
PORT(00462970) { joins(); }
static void turns_it(void) {
    R0 = hands_off;
    if (!hands_off) process_start_once(TURNS_TOWER, TURNING);
    process_end();
}
PORT(00462a80) { turns_it(); }
static void presses_button(uint32_t human, uint32_t streak) {
    on_the_ladder();
    if (!(FLAGS & CARRY)) {
        process_end();
        return;
    }
    R0 = human;
    AR0 = REF(streak);
    if (human) turns_it();
    else joins();
}
PORT(004628d0) { presses_button(first_human, 0x00538360u); }
PORT(00462920) { presses_button(second_human, 0x00538680u); }

/* The tower turns to its next side. */
static void blocks_spin(fixed speed) {             /* AR6 is the highest */
    for (; AR6; AR6 = OBJECT(AR6)->state) OBJECT(AR6)->spin.y = F0 = speed;
}
PORT(00462eb0) {
    if (step_now()) {
        AR6 = AR5;
        blocks_spin(0.0_f);
        process_end();
        return;
    }
    on_the_ladder();
    if (FLAGS & CARRY) {
        says(0x004E0884u);
        int there = tower_find();
        if (LEAVE) return;
        if (there) {
            AR6 = AR5 = AR0;
            blocks_spin(0.02618_f);
            AR0 = tower_turns + tower_chosen;
            R0 = *VIEW(uint32_t, AR0) - 1;
            if ((int32_t)R0 < 0) R0 = 3;
            *EDIT(uint32_t, AR0) = R0;
            process_sleep(60, TURNS_TOWER, 1);
            return;
        }
    }
    process_end();
}

PORT(00462e50) {
    if (!step_now()) {
        process_sleep(10, MAY_GO_ON_SOON, 1);
        return;
    }
    may_skip = R0 = 1;
    process_end();
}
PORT(00462de0) {
    if (!step_now()) {
        process_sleep(60, TELLS_LATER, 1);
        return;
    }
    on_the_ladder();
    if (FLAGS & CARRY) says(0x004E07D8u);
    process_end();
}
/* It is his: the opponent is read, the camera goes up to the first storey, and his face appears there and blinks. The same
 * button once more goes straight on to the match. */
static void ladder_is_over(void) {
    ladder_over = R0 = 1;
    process_end();
}
static void has_chosen(void) {
    on_the_ladder();
    if (!(FLAGS & CARRY)) {
        process_end();
        return;
    }
    if (hands_off) {
        R0 = may_skip;
        if (may_skip) skips = may_skip;
        process_end();
        return;
    }
    hands_off = R0 = 1;
    process_kill_all_of(LAMP);
    tower_lit(0);
    if (LEAVE) return;
    says(0x004E0874u);
    object_free_kind(TOWERS_NAME);
    opponent_read();
    if (LEAVE) return;
    process_start(MAY_GO_ON_SOON, 0);
    AR4 = storeys();
    AR5 = 140;
    process_call(camera_climbs, HAS_CHOSEN, 1);
}
static void face_goes(void) {
    object_hide(AR0);
    if (!LEAVE) process_sleep(1, HAS_CHOSEN, 2);
}
PORT(00462ab0) {
    switch (step_now()) {
    case 0:
        has_chosen();
        return;
    case 1:
        face_show();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        says(0x004E086Cu);
        storeys();
        storey_place();
        OBJECT(AR0)->position = beside_the_storey();
        AR4 = 9;
        AR6 = AR0;
        face_goes();
        return;
    case 2:
        show_in_world();
        if (!LEAVE) process_sleep(1, HAS_CHOSEN, 3);
        return;
    case 3:
        AR0 = AR6;
        if (--AR4) {
            face_goes();
            return;
        }
        process_start(TELLS_LATER, 0);
        AR5 = 180;
        process_call(both_climb, HAS_CHOSEN, 4);
        return;
    }
    ladder_is_over();
}

/* ---- all of it --------------------------------------------------------------------------------------------------------------------- */

static void scene_prepared(void) {
    scene_clear();
    if (LEAVE) return;
    lights_plain();
    may_skip = skips = 0;
    AR0 = the_camera;
    struct object *camera = OBJECT(AR0);
    camera->position = vector{0.0_f, -1.9_f, -4.0_f};
    camera->angles = vector{0.0_f, 0.0_f, 0.0_f};
    R0 = 0;
    scene_is_plain();
    for (int i = 0; i < 2 && !LEAVE; i++) {
        AR0 = REF(0x005090A4u);
        model_read();
    }
}
PORT(00464180) { scene_prepared(); }

/* An endurance match: the next character in the row comes, and both are read. */
static void next_in_row(void) {
    uint32_t &next = active_player == 1 ? character_2 : character_1;
    if ((int32_t)++next >= (int32_t)GORO) next = 0;
    AR4 = REF(0x00533C7Cu);
    bodies_read();
    if (!LEAVE) process_return();
}
static void ladder_waits(void) { process_sleep(1, LADDER, 3); }
static void ladder_ends(void) {
    process_kill_all_of(REPEATS);
    play_this(74);
    if (!LEAVE) process_call(shows_patience, LADDER, 7);
}
static void first_time(void) {
    player_read();
    if (LEAVE) return;
    hands_off = 1;
    AR0 = tower_turns;
    for (int i = 0; i < ALL_TOWERS; i++) *EDIT(uint32_t, AR0++) = 0;       /* none has been turned yet */
    rung = 1;
    ladder_over = 0;
    tower_chosen = R0 = 0;
    process_call(looks_at_all, LADDER, 2);
}
static void one_higher(void) {
    tower_turned();
    if (LEAVE) return;
    has_beaten_all();
    if (FLAGS & CARRY) {
        hands_off = R0 = 1;
        process_call(has_won_all, LADDER, 4);
        return;
    }
    face_show();
    if (LEAVE) return;
    if (FLAGS & ZERO) {
        ladder_ends();
        return;
    }
    player_read();
    if (LEAVE) return;
    AR6 = the_camera;
    R0 = rung - 1;
    storey_place();
    OBJECT(AR0)->position = beside_the_storey();
    divide_of(F0 = STOREY, F1 = 2.0_f);
    F2 = F2 - F0;
    AR2 = tower_now();
    struct object *camera = OBJECT(AR6);
    camera->position = vector{TOWER(AR2)->x, F2, TOWER(AR2)->z - 2.0_f};
    camera->angles = vector{0.0_f, 0.0_f, F0 = 0.0_f};
    opponent_read();
    if (LEAVE) return;
    AR5 = 80;
    AR4 = rung;
    process_call(both_climb, LADDER, 6);
}
static void ladder_begins(void) {
    models_go(2);
    models_go(5);
    if (is_ultimate) {
        process_call(shows_patience, LADDER, 1);
        return;
    }
    banks_read(30, 0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
    game_phase = R0 = ON_THE_LADDER;
    scene_prepared();
    if (LEAVE) return;
    stage_build();
    if (LEAVE) return;
    play_this(73);
    if (LEAVE) return;
    for (AR2 = towers; (R0 = TOWER(AR2)->kind); AR2 += sizeof(struct tower) / 4) {
        tower_build();
        if (LEAVE) return;
    }
    R0 = rung;
    if (rung) one_higher();
    else first_time();
}
static void nobody_plays_on(void) {
    first_human = second_human = R0 = 0;
    scene_clear();
    if (!LEAVE) port_go_on(TITLE);
}
PORT(00461c90) {
    switch (step_now()) {
    case 0:
        ladder_begins();
        return;
    case 1:
        next_in_row();
        return;
    case 2:
        says(0x004E0888u);
        name_show();
        if (LEAVE) return;
        tower_lit(1);
        if (LEAVE) return;
        process_start(LAMP_BLINKS, LAMP);
        hands_off = R0 = 0;
        AR6 = REF(0x004E8518u);                    /* what each button does */
        process_start(KEYS_REPEAT, REPEATS);
        process_start(TIME_RUNS_OUT, TIMER);
        ladder_waits();
        return;
    case 3:
        R0 = ladder_over;
        if (!ladder_over) R0 = skips;
        if (R0) ladder_ends();
        else ladder_waits();
        return;
    case 4:
        if (first_human) R0 = streak_1, R2 = 0;
        R1 = second_human;
        if (second_human) R0 = streak_2, R2 = 1;
        is_among_best();
        if (LEAVE) return;
        if (FLAGS & CARRY) {
            R0 = R2;
            process_call(enters_initials, LADDER, 5);
            return;
        }
        nobody_plays_on();
        return;
    case 5:
        nobody_plays_on();
        return;
    case 6:
        ladder_ends();
        return;
    }
    process_kill_others();
    scene_clear();
    if (!LEAVE) process_return();
}

/* ---- something follows a fighter ------------------------------------------------------------------------------------------------------- */

/* An object goes after somebody, or rather after a place beside him: the first three numbers of the process say where that is, as the
 * camera sees it. */
void goes_after(ref object, ref who, fixed pull, fixed most) {
    AR1 = GLOBAL(ref, 0x0053FF0Cu);
    AR2 = AR7 + offsetof(struct process, number) / 4;
    AR3 = who + offsetof(struct object, position) / 4;
    AR0 = scratch_a;
    rotate_and_add(EDIT(struct vector, AR0), VIEW(struct rotation, AR1), VIEW(struct vector, AR2), VIEW(struct vector, AR3));
    ref velocity = object + offsetof(struct object, velocity) / 4;
    AR1 = AR0;
    AR2 = object + offsetof(struct object, position) / 4;
    vector_subtract(EDIT(struct vector, AR0), VIEW(struct vector, AR1), VIEW(struct vector, AR2));
    F0 = pull;
    vector_scale();
    AR2 = velocity;
    vector_subtract(EDIT(struct vector, AR0), VIEW(struct vector, AR1), VIEW(struct vector, AR2));
    F0 = most;
    vector_limit(EDIT(struct vector, AR0), VIEW(struct vector, AR1), F0);
    AR0 = velocity;
    vector_add(EDIT(struct vector, AR0), VIEW(struct vector, AR1), VIEW(struct vector, AR2));
}
/* Every second frame the object that AR5 points at goes after the fighter AR4 points at. */
static void follows(void) {
    step_now();
    AR1 = GLOBAL(ref, 0x0053FF0Cu);
    AR2 = AR7 + offsetof(struct process, number) / 4;
    AR3 = *VIEW(ref, AR4);
    if (AR3) goes_after(*VIEW(ref, AR5), AR3, 0.8_f, 0.3_f);
    process_sleep(2, FOLLOWS, 1);
}
PORT(00464650) { follows(); }
static void follow_at(fixed x, fixed y, fixed z) {             /* one of the lights. R4 is the player */
    SELF->number[0] = x;
    SELF->number[1] = y;
    SELF->number[2] = F0 = z;
    AR4 = R4 == 1 ? REF(0x005360D8u) : REF(0x005360DCu);       /* fighter_1, fighter_2 */
    AR5 = R4 == 1 ? REF(0x00535EF8u) : REF(0x0053FD60u);       /* light_1, light_2 */
    follows();
}
PORT(00464550) { follow_at(0.5_f, -0.6_f, -0.18_f); }
PORT(004645d0) { follow_at(-0.57_f, 1.17_f, -0.15_f); }
PORT(004647e0) { process_return(); }
