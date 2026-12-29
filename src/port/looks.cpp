/* What a fighter looks like: the models and costumes of the characters, one who turns into another, and the cold that rises
 * from Sub-Zero.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "roster.h"

/* ---- models and costumes ------------------------------------------------------------------------------------- */

/* What there is to know about how a character looks (looks_of), eight words for each. */
struct looks {
    uint32_t first, unknown;
    uint32_t dresses;                              /* a routine that gives him his costume */
    ref models[2];                                 /* one for each costume, */
    ref frozen[2];                                 /* and as ice */
    fixed brightness;
};
static_assert(sizeof(struct looks) == 32, "looks are eight words");
#define LOOKS VIEW(struct looks, AR0)
#define MODELS_OF   (&GLOBAL(ref, 0x0053FE54u))    /* the looks of the four */

/* The textures come in several colours. */
static uint32_t colours_of(uint32_t character, uint32_t costume) {
    if (from_gold(character) || is_ours(character)) return 0;
    return (uint32_t)GLOBAL(int8_t, 0x004D3718u + 4 * character + costume);
}
static uint32_t colours_for(uint32_t place) {      /* 0 and 1 are the fighters, 2 and 3 their partners */
    switch (place) {
    case 0: return colours_of(character_1, costume_1);
    case 1: return colours_of(character_2, costume_2);
    case 2: return colours_of(alternate_1, costume_1);
    case 3: return colours_of(alternate_2, costume_2);
    default: return 0;
    }
}
/* The first of a character's two models is the first player's and his partner's, so that the two can wear different colours. */
static unsigned model_for([[maybe_unused]] uint32_t character, [[maybe_unused]] uint32_t place, unsigned second) {
#ifdef OMK4_APART
    if (from_gold(character)) return costume_now(place);
    if (is_ours(character)) return place & 1;
#endif
    return second;
}
static void textures_read(unsigned model) {        /* of AR0, for place R1 */
    AR0 = REF(VIEW(uint32_t, LOOKS->models[model])[1]);
    port_call_with(0x004BC810u, colours_for(R1));
}
/* What is to be another in the second player's number, so that these two don't look the same. Only Smoke has four costumes (ours.cpp). */
static uint32_t too_alike(uint32_t one, uint32_t other) {
    const uint32_t different = costume_1 ^ costume_2;
    if (one != other) return 0;
    if (is_ours(one) && one == SMOKE) return different ? 0 : 2;
    return different & 1 ? 0 : 1;
}
static uint32_t too_alike(void) {
    uint32_t bits = too_alike(character_1, character_2);
    if (in_pairs == 1) bits |= too_alike(alternate_1, alternate_2) | too_alike(character_1, alternate_2) | too_alike(alternate_1, character_2);
    return bits & 1 ? 1 : bits;
}

void costumes_differ(void) { if (costume_1 < 4 && costume_2 < 4) costume_2 ^= too_alike(); }

/* Character R0 is read for place R1. If both play the same one, the second player gets another costume. */
void body_read(void) {
    if (!body_loads) return;
    look_1 = look_3 = 0;      /* the models of the first and his partner, */
    look_2 = look_4 = 1;      /* and of the second and his */
    costumes_differ();
    ref ar0 = AR0;
#ifdef OMK4_APART
    if (is_ours(R0)) ours_dressed(R0, R1);
#endif
    looks_of();
    if (R1 < 4) MODELS_OF[R1] = AR0;
    textures_read(model_for(R0, R1, R1 & 1));
    AR0 = ar0;
}
PORT(0048bce0) { body_read(); }
void textures_read(void) {                         /* only his textures, for costume R2 */
    uint32_t place = R1;
    ref ar0 = AR0;
    looks_of();
    textures_read(model_for(R0, R1, R2 != 0));
    AR0 = ar0;
    R1 = place;
}
PORT(0048bfe0) { textures_read(); }

/* A new body, AR6, from the model of character R0 in costume R2 for player R1, or that of Meat. The light on him is as strong
 * as it suits the character. Zero is set if there is no room. */
#define MEAT REF(0x0053FD68u)
static void body_from_model(void) {
    ref ar0 = AR0, ar1 = AR1;
    uint32_t character = R0;
    looks_of();
    ref looks = AR0;
    R0 = *VIEW(uint32_t, MEAT + R1);
    if (R0) AR1 = REF(0x0050F434u);
    else R0 = R2, AR1 = LOOKS->models[model_for(character, R1, R2 != 0)];
    port_call(0x0048C470u);
    if (LEAVE) return;
    if (!(FLAGS & ZERO)) {
        fixed brightness = VIEW(struct looks, looks)->brightness;
        R0 = character;
        if (character == character_1) OBJECT(light_1)->brightness = brightness;
        if (character == character_2) OBJECT(light_2)->brightness = F0 = brightness;
    }
    AR1 = ar1;
    AR0 = ar0;
}
PORT(0048cc90) { body_from_model(); }

/* The body AR0 is character R0's and gets the costume R2. */
static void dress(void) {
    ref body = AR0;
    looks_of();
    AR1 = AR0;
    AR0 = body;
    R0 = VIEW(struct looks, AR1)->dresses;
    port_call(R0);
}
PORT(0048cdf0) { dress(); }

/* A costume is a list of scripts for the parts, which show other meshes then. */
static void wears(ref costume) { AR1 = costume; object_set_scripts(); }
static void wears_either(ref first, ref second) { wears(R2 ? second : first); }
static void wears_only(ref costume) { wears(costume); }
PORT(0048d130) {                            /* Raiden */
    wears_either(REF(0x00513FD4u), REF(0x00513FDCu));
    burns();
}
PORT(0048d100) { wears_either(REF(0x00513F0Cu), REF(0x00513FC8u)); }           /* Scorpion */
PORT(0048d170) { wears_either(REF(0x0051416Cu), REF(0x0051448Cu)); }           /* Sonya */
PORT(0048d1a0) { wears_only(REF(0x00514624u)); }                               /* Liu Kang */
PORT(0048d200) { wears_either(REF(0x005147D4u), REF(0x00514AF4u)); }           /* Fujin */
PORT(0048d230) { wears_only(REF(0x00504B6Cu)); }                               /* Shinnok */
PORT(0048d250) { wears_either(REF(0x00514C8Cu), REF(0x00514C94u)); }           /* Reiko */
PORT(0048d280) { wears_only(REF(0x00504B84u)); }                               /* Quan Chi */
PORT(0048d300) { wears_either(REF(0x0051A254u), REF(0x0051A25Cu)); }           /* Tanya */
PORT(0048d2a0) { wears_either(REF(0x0051A1E0u), REF(0x0051A23Cu)); }           /* Reptile */
PORT(0048d2d0) { wears_either(REF(0x0051A244u), REF(0x0051A24Cu)); }           /* Kai */
PORT(0048d330) { wears_either(REF(0x0051A268u), REF(0x0051A270u)); }           /* Jarek */
PORT(0048d360) { wears_either(REF(0x0051A17Cu), REF(0x0051A184u)); }           /* Jax */
PORT(0048d390) { wears_either(REF(0x0051A278u), REF(0x0051A280u)); }           /* Cage */
PORT(0048d3e0) { wears_only(REF(0x00514C9Cu)); }                               /* Goro */
PORT(0048d3c0) { wears_only(REF(0x0051A264u)); }                               /* Kitana */
PORT(0048d400) { wears_only(REF(0x0051A288u)); }                               /* Mileena */

/* The model of AR6 is in place R0. The first two places are the two players' own, so this also says whose it is. */
static void is_in_place(void) {
    struct object *body = OBJECT(AR6);
    R0 = R0 << 12 & 0x3000;
    body->state = (body->state & ~0x3000u) | R0;
}
PORT(0048bad0) { is_in_place(); }

/* AR6 is a new body for player R1: that of character R0 in costume R2. Zero is set if there is no room for it. */
void body_make(void) {
    uint32_t character = R0, player = R1, costume = R2;
    body_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    R0 = player;
    is_in_place();
    AR0 = AR6;
    R0 = character;
    R2 = costume;
    dress();
}
PORT(0048cc30) { body_make(); }

/* A body from the model AR1 that stands in the arena. */
PORT(0048c470) {
    object_from_model_numbered();
    if (LEAVE || FLAGS & ZERO) return;
    height_from_part();
    struct object *body = OBJECT(AR6);
    body->ground = body->position.y;
    body->angles.y = F0 = 4.71428_f;
    object_draw_solid();
    object_clear_80();
    object_show_world(AR0);
    if (!LEAVE) set_flag(ZERO, 0);
}

/* ---- one who turns into another ----------------------------------------------------------------------------------- */

static void process_of(void) { AR0 = AR6 == fighter_1 ? fighter_1_process : fighter_2_process; }
PORT(004ac0b0) { process_of(); }

/* May he do it now? Not in the air, not in the middle of something, and not after the round. */
static void may_turn(void) {
    R0 = round_winner;
#ifdef OMK4_APART
    enum { TO_PIECES = 134 };                      /* MK4.EXE takes the new body to pieces then, looks for what has flown off, and stops */
    if (has_process(TO_PIECES)) R0 = 1;
    if (R0) {
        set_flag(ZERO, !(R0 = 0));
        return;
    }
#endif
    if (!round_winner) {
        he_in_air();
        if (!(FLAGS & CARRY)) TESTED = OBJECT(AR6)->state & 1;
        R0 = !(FLAGS & CARRY) && !TESTED;
    } else {
        R0 = 0;
    }
}
PORT(0048c500) { may_turn(); }

/* The parts of two objects change places. */
static void swap_parts(struct object *a, ref ar_a, struct object *b, ref ar_b) {
    AR0 = b->parts;
    AR1 = a->parts;
    a->parts = AR0;
    PART(AR0)->siblings.next = ar_a;
    b->parts = AR1;
    PART(AR1)->siblings.next = ar_b;
    R0 = a->numbered;
    a->numbered = R1 = b->numbered;
    b->numbered = R0;
}

/* The fighter AR6 turns into character R4, AR4 frames from now. His new body is made while he still has the old one, and
 * then it lends him its parts. For process_call. */
enum { TURNS_INTO = 0x0048C560u };
static void turns_into(void) {
    struct process *self = SELF;
    switch (step_now()) {
    case 0: {
        process_of();
        self->local[0] = AR0;
        self->local[1] = AR6;
        which_player();
        self->local[3] = self->local[4] = R1 = R0;
        uint32_t frames = AR4;
        R0 = R4;
        AR4 = REF(0x00535EC0u);
        body_loads = 1;
        body_read();
        if (LEAVE) return;
        body_loads = 0;
        R0 = frames;
        if ((int32_t)R0 > 0) {
            process_sleep(R0, TURNS_INTO, 1);
            return;
        }
    }
    [[fallthrough]];
    case 1: {
        stiffens();
        int first = AR6 == fighter_1;
        AR5 = first ? REF(0x00535EC8u) : REF(0x00536060u);     /* character_1 or character_2 */
        AR4 = first ? REF(0x00538490u) : REF(0x00528A7Cu);     /* his costume */
    }
    }
    may_turn();
    if (!(FLAGS & ZERO)) {
        self->local[2] = *VIEW(uint32_t, AR5);
        *EDIT(uint32_t, AR5) = R0 = R4;
        R2 = *VIEW(uint32_t, AR4);
        R1 = self->local[3];
#ifdef OMK4_APART
        textures_read();                           /* again, if he has had to leave for somebody else (memory.cpp) */
        R0 = R4;
#endif
        body_from_model();
        if (LEAVE) return;
        if (FLAGS & ZERO) *EDIT(uint32_t, AR5) = R0 = self->local[2];
    }
    if (FLAGS & ZERO) {
        process_sleep(1, TURNS_INTO, 2);
        return;
    }
    R0 = self->local[4];
    is_in_place();
    AR0 = self->local[0];
    EDIT(struct process, AR0)->character = R0 = *VIEW(uint32_t, AR5);
    AR5 = self->local[1];
    struct object *his = OBJECT(AR5), *other = OBJECT(AR6);
    swap_parts(his, AR5, other, AR6);
    F0 = other->position.y;
    his->position.y = his->ground = F0;
    AR0 = *VIEW(uint32_t, other->numbered + 1);
    set_flag(ZERO, !AR0);
    if ((int32_t)AR0 > 0) part_detach(AR0, AR6);
    object_free_quietly(AR6);
    AR6 = AR5;
    set_flag(ZERO, !AR0);
    if ((int32_t)AR0 > 0) {
        ref part = AR0;
        R0 = 10;
        AR1 = part_with(AR6, 10);
        AR0 = part;
        list_prepend(AR1, AR0);
        AR1 = VIEW(struct object, AR6)->numbered;
        part_enter();
    }
    OBJECT(AR6)->flags &= ~(uint32_t)HELD;
    pose();
    if (LEAVE) return;
    AR0 = AR6;
    R0 = R4;
    R2 = *VIEW(uint32_t, AR4);
    dress();
    if (LEAVE) return;
    port_call(0x00478110u);                     /* the names under the bars */
    if (!LEAVE) process_return();
}
PORT(0048c560) { turns_into(); }

/* Now and then one of the two turns into somebody else, by chance. */
enum { CHANGELINGS = 0x0048CA90u, WHO = 15 };
static void somebody_turns(unsigned second) {
    random_below(R0 = WHO);
    R4 = R0;
    AR6 = second ? fighter_2 : fighter_1;
    AR4 = 300;
    process_call(turns_into, CHANGELINGS, 1 + second);
}
PORT(0048ca90) {
    uint32_t step = step_now();
    unsigned second = step == 1;
    if (!step) {
        random_chance(R0 = 500);
        second = FLAGS & CARRY;
    }
    if (finishing_move) process_end();
    else somebody_turns(second);
}

/* ---- the cold that rises from Sub-Zero ------------------------------------------------------------------------------- */

#define COLD_PARTS REF(0x004E0670u)                /* the parts it comes from, one after the other, up to a 0 */
enum { COLD_RISES = 0x00426D90u, COLD_WISP_DRAW = 0x00427220u };

/* A wisp where the point AR5 is, a bit nearer to the camera. It goes the way he goes. */
static void cold_wisp(void) {
    ref ar4 = AR4, ar6 = AR6;
#ifdef OMK4_APART
    if (smokes(who_is(AR6)) && OBJECT(AR6)->flags & HIDDEN) return;                      /* it would betray him */
#endif
    AR4 = AR6;
    if (object_from_script(REF(0x004E0700u))) {
        struct object *wisp = OBJECT(AR6);
        const struct object *he = VIEW(struct object, AR4);
        wisp->kind = 600;
        wisp->velocity = vector{he->velocity.x, he->velocity.y * 0.5_f, he->velocity.z};
        AR1 = PART(wisp->parts)->motion;
        struct motion *m = MOTION(AR1);
        m->shade = 255;
        m->with = 25;                              /* the pictures until it fades */
        m->draw = COLD_WISP_DRAW;
#ifdef OMK4_APART
        if (smokes(who_is(AR4))) wisp_of_smoke();
#endif
        const struct vector *from = VIEW(struct vector, AR5);
        wisp->position = vector{from->x, from->y - 0.15_f, from->z};
        AR6 = the_camera;
        F4 = OBJECT(AR6)->position.x;
        F5 = OBJECT(AR6)->position.z;
        AR6 = AR0;
        towards_place();
        F4 = F4 * 0.3_f;
        F5 = F5 * 0.3_f;
        wisp->position.x = from->x + F4;
        wisp->position.z = F0 = F5 + from->z;
        list_prepend(drawn_fe0c, AR0);
    }
    if (LEAVE) return;
    AR6 = ar6;
    AR4 = ar4;
}
PORT(00426f90) { cold_wisp(); }
PORT(00427220) {
    part_shade(AR1);
    if (paused_by) return;
    struct object *wisp = OBJECT(part_object(AR0));
    wisp->velocity.x = wisp->velocity.x * 0.9_f;
    wisp->velocity.y = (wisp->velocity.y + -0.001_f) * 0.9_f;
    wisp->velocity.z = F0 = wisp->velocity.z * 0.9_f;
    struct motion *m = MOTION(AR1);
    m->with = R0 = m->with - 1;
    if ((int32_t)R0 > 0) return;
    F0 = 0.85_f;
    never_busy();
    m->shade = R1 = m->shade - 7;
    if ((int32_t)R1 > 48) return;
    ref part = AR0;
    object_free(part_object(part));
    AR0 = part;
}

PORT(00426d90) {
    uint32_t step = step_now();
    if (step == 1) {
        motions_start_over();
        parts_find_places();
        for (;;) {
            R0 = *VIEW(uint32_t, AR4);
            AR4++;
            if (R0) break;
            AR4 = COLD_PARTS;
        }
        motion_with(R0);
        AR1 += 15;                                 /* its place */
        AR5 = AR1;
        cold_wisp();
        if (!LEAVE) process_sleep(16, COLD_RISES, 2);
        return;
    }
    if (step == 2) F0 = 0.85_f;
    if (step == 2 || step == 3) {
        never_busy();                              /* or it would wait a little longer */
    }
    process_call(until_he_fights, COLD_RISES, 1);
}
void cold_rises(void) {
    ref ar4 = AR4;
    AR4 = COLD_PARTS;
    process_start(COLD_RISES, 572);
    AR4 = ar4;
}
PORT(00426d20) { cold_rises(); }
PORT(0048d1c0) {
    wears_either(REF(0x00514634u), REF(0x00514640u));
    cold_rises();
}

/* ---- his portrait before a match of two --------------------------------------------------------------------------------- */

/* Character R0's, mirrored if R1 is set, on the side F2: a model, a mesh in front of it, and the place. */
PORT(00491f00) {
    const uint32_t character = R0;
    R0 = 4 * R0;
    AR2 = by_character(0x004EF300u, character) - character + R0;
#ifdef OMK4_APART
    if (is_ours(character) || is_meats_turn(!R1)) AR2 = ours_picture(character, !R1);
#endif
    AR1 = *VIEW(ref, AR2++);
    object_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    show_flat(drawn_fe10, AR0, 0xA2);
    if (LEAVE) return;
    AR6 = AR0;
    R0 = R1;
    if (R0) R0 = OBJECT(AR6)->flags |= MIRRORED;
    AR3 = OBJECT(AR0)->parts;
    AR1 = *VIEW(ref, AR2++);
    if (!part_from_mesh(AR1)) return;
    struct part *in_front = PART(AR0);
    in_front->number = 2;
    in_front->position = vector{-9.0_f, 13.0_f, F0 = 0.1_f};
    AR1 = AR3;
    list_prepend(AR1, AR0);
    struct object *portrait = OBJECT(AR6);
    portrait->position.x = F2 * *VIEW(fixed, AR2);
    portrait->position.y = F0 = *VIEW(fixed, AR2 + 1);
    AR2 += 2;
    AR0 = AR6;
    if (!object_number_parts(AR0) || !object_add_motions(AR0)) return;
    motion_with(R0 = 2);
    MOTION(AR1)->shade = 64;
    MOTION(AR1)->draw = R0 = 0x004B94C0u;
    AR1 = AR6;
}
