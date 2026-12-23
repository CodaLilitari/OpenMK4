/* What becomes of the last opponent of the ladder when he is beaten: he goes up in lightning, his head bursts, and what was
 * in him flies off into the sky.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "effects.h"
#include "scenes.h"

enum { HEAD = 2 };

/* ---- the camera ------------------------------------------------------------------------------------------------ */

PORT(00417200) {                             /* close to him, and then away */
    uint32_t step = step_now();
    if (step != 1) {
        process_sleep(10, 0x00417200u, step ? 3 : 1);
        return;
    }
    struct process *self = SELF;
    AR6 = the_camera;
    AR0 = AR7 + offsetof(struct process, goal) / 4;
    AR2 = AR4 + offsetof(struct object, position) / 4;
    AR1 = AR6 + offsetof(struct object, position) / 4;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    self->goal.y = F0 = 0.0_f;
    vector_normalize();
    AR1 = AR0;
    F0 = 1.6_f;
    vector_scale();
    self->goal.y = F0 = 0.0_f;
    AR1 = AR0;
    AR2 = AR4 + offsetof(struct object, position) / 4;
    vector_add(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    self->goal.y = F0 = self->goal.y + -1.4_f;
    AR2 = AR0;
    AR1 = AR4 + offsetof(struct object, position) / 4;
    AR0 = AR7 + offsetof(struct process, goal_angles) / 4;
    angles_towards();
    self->goal_angles.z = 0.0_f;
    self->goal.y = F0 = self->goal.y + -0.9_f;
    self->frames = R0 = 100;
    process_start(0x00417470u, 0);
    EDIT(struct process, AR0)->ar4 = AR7;
    EDIT(struct process, AR0)->ar6 = AR4;
    process_call(camera_flies, 0x00417200u, 2);
}
PORT(00417470) {                             /* he rises, and turns to it */
    if (step_now()) {
        process_end();
        return;
    }
    struct process *self = SELF;
    const struct object *he = VIEW(struct object, AR6);
    self->goal = he->position;
    self->goal_angles.x = 0.0_f;
    self->goal_angles.z = -0.35_f;
    F0 = VIEW(struct process, AR4)->goal_angles.y;
    if (!((R1 = he->flags) & MIRRORED)) F0 = -F0;
    F0 = F0 - quarter_turn;
    self->goal_angles.y = angle_wrap_r0(F0);
    self->frames = R0 = 80;
    process_call(camera_flies, 0x00417470u, 1);
}

/* ---- the end ----------------------------------------------------------------------------------------------------- */

#define head_is_gone   GLOBAL(uint32_t, 0x00535E7Cu)
#define it_is_out      GLOBAL(uint32_t, 0x00538380u)
#define rings_apart    GLOBAL(uint32_t, 0x0053821Cu)

PORT(004175d0) {                            /* it gets dark, and then nothing is left */
    uint32_t step = step_now();
    if (step > 2) {
        object_free(AR0 = SELF->local[0]);
        process_end();
        return;
    }
    if (!step) {
        process_sleep(37, 0x004175D0u, 1);
        return;
    }
    if (step == 1) {
        AR0 = AR6;
        object_leave_list(AR0);
        AR1 = REF(0x004D37F8u);
        object_from_mesh();
        if (LEAVE) return;
        if (!(FLAGS & ZERO)) {
            SELF->local[0] = AR0;
            struct object *screen = OBJECT(AR0);
            screen->kind = 168;
            screen->flags |= 2;
            screen->position.z = F0 = 16.0_f;
            object_show_world(AR0);
            if (LEAVE) return;
        }
        show_in_world();
        if (LEAVE) return;
        AR4 = 29;
        AR5 = REF(0x004D4DA0u);
    } else if ((int32_t)--AR4 >= 0) {
    } else {
        R0 = 0;
        GLOBAL(uint32_t, 0x0053867Cu) = R0;
        all_unseen(drawn_fe08);
        all_unseen(world_objects);
        all_unseen(drawn_fe10);
        all_unseen(drawn_fe18);
        all_unseen(drawn_fe0c);
        OBJECT(AR6)->flags &= ~(uint32_t)HIDDEN;
        GLOBAL(uint32_t, 0x005360A4u) = R0 = 1;
        process_sleep(1, 0x004175D0u, 3);
        return;
    }
    screen_set(*VIEW(uint32_t, AR5++));
    process_sleep(2, 0x004175D0u, 2);
}
/* The object AR0, if there is one, comes towards the camera. */
static void comes_closer(void) {
    set_flag(ZERO, !AR0);
    if (!AR0) return;
    AR3 = AR0;
    OBJECT(AR3)->position.y = OBJECT(AR3)->position.y + -0.7_f;
    AR0 = scratch_a;
    AR1 = the_camera + offsetof(struct object, position) / 4;
    AR2 = AR3 + offsetof(struct object, position) / 4;
    vector_subtract(VECTOR(AR0), VECTOR(AR1), VECTOR(AR2));
    AR1 = AR0;
    AR0 = AR3 + offsetof(struct object, velocity) / 4;
    F0 = 0.02_f;
    vector_scale();
}
PORT(00417840) { comes_closer(); }
PORT(00417900) {                             /* once it is time, his head shows another mesh */
    if (step_now()) {
        R0 = head_is_gone;
        if (R0) {
            AR0 = part_with(AR6, R0 = HEAD);
            if (!(FLAGS & ZERO)) {
                R0 = REF(0x0050B398u);
                part_set_mesh(AR0, R0);
            }
            process_end();
            return;
        }
    }
    process_sleep(1, 0x00417900u, 1);
}
/* Bursts at his head. */
static void bursts_there(void) {              /* the script AR3 */
    motions_start_over();
    parts_find_places();
    if (LEAVE) return;
    part_and_motion_with(R0 = HEAD);
    R4 = 193;
    process_start(BURSTS, 192);
    if (FLAGS & CARRY) return;
    struct process *p = EDIT(struct process, AR0);
    p->ar5 = AR3;
    p->place = MOTION(AR1)->place;
    process_place_still(AR0);
}
static void head_bursts(ref script) { AR3 = script; bursts_there(); }
PORT(00417e20) { head_bursts(REF(0x00540070u)); }
PORT(00417e40) { bursts_there(); }
static void swells(fixed by) {                     /* for the drawing of a part */
    if (!paused_by) MOTION(AR1)->size = F0 = MOTION(AR1)->size + by;
}
PORT(00417f70) { swells(0.0015_f); }
PORT(00417fb0) { swells(0.002_f); }
PORT(00417ff0) { swells(0.0025_f); }
PORT(00418030) { swells(0.015_f); }
/* Something swells in his head, faster and faster, and bursts it. */
PORT(00417990) {
    uint32_t step = step_now();
    switch (step) {
    case 0:
        AR0 = part_with(AR6, R0 = HEAD);
        if (!(FLAGS & ZERO)) {
            AR2 = AR0;
            SELF->local[0] = R0 = 0;
            AR1 = REF(0x0050546Cu);
            parts_from_model();
            if (!(FLAGS & ZERO)) part_add_motion(AR0);
        }
        if (FLAGS & ZERO) {
            process_sleep(104, 0x00417990u, 4);
            return;
        }
        SELF->local[0] = AR0;
        MOTION(AR1)->flags |= SIZED;
        MOTION(AR1)->size = 0.01_f;
        AR4 = AR1;
        AR1 = AR2;
        list_prepend(AR1, AR0);
        MOTION(AR4)->draw = R0 = 0x00417F70u;
        process_sleep(52, 0x00417990u, 1);
        return;
    case 1:
        MOTION(AR4)->draw = R0 = 0x00417FB0u;
        process_sleep(26, 0x00417990u, 2);
        return;
    case 2:
        MOTION(AR4)->draw = R0 = 0x00417FF0u;
        process_sleep(26, 0x00417990u, 3);
        return;
    case 3:
        MOTION(AR4)->draw = R0 = 0x00418030u;
        step = 4;
        /* fall through */
    case 4:
        play_from_list(SOUNDS_2, R0 = 108);
        if (LEAVE) return;
        process_start(0x00417900u, 0);
        green_flash();
        if (LEAVE) return;
        comes_closer();
        break;
    case 5:
    case 6:
    case 7:
        large_flash();
        break;
    case 8:
        green_flash();
        if (LEAVE) return;
        comes_closer();
        break;
    case 9: head_bursts(REF(0x00540070u)); break;
    case 10:
        AR0 = SELF->local[0];
        set_flag(ZERO, !AR0);
        if (AR0) {
            part_free(AR0, part_object(AR0));
        }
        AR5 = 25;
        head_bursts(REF(0x00540070u));
        if (!LEAVE) process_sleep(1, 0x00417990u, 11);
        return;
    default:
        if ((int32_t)--AR5 < 0) {
            process_end();
            return;
        }
        head_bursts(REF(0x00540070u));
        if (!LEAVE) process_sleep(1, 0x00417990u, 11);
        return;
    }
    if (!LEAVE) process_sleep(2, 0x00417990u, step + 1);
}
PORT(00417ef0) {                              /* two pictures that others are made of */
    part_and_motion_with(R0 = 1);
    PART(AR0)->flags |= ALONE;
    MOTION(AR1)->flags |= SIZED | TURNS;
    MOTION(AR1)->size = 0.2_f;
    MOTION(AR1)->draw = 0x0049D1F0u;
    OBJECT(AR6)->velocity.y = F0 = 0.13_f;
    process_end();
}
PORT(00418070) {
    part_and_motion_with(R0 = 1);
    PART(AR0)->flags |= ALONE | EACH;
    MOTION(AR1)->flags |= SIZED | TURNS;
    MOTION(AR1)->draw = 0x0049D1F0u;
    MOTION(AR1)->size = random_float(0.5_f) + 0.35_f;
    MOTION(AR1)->spin.y = random_around(1.0_f);
    MOTION(AR1)->spin.z = random_around(1.0_f);
    OBJECT(AR6)->velocity.y = F0 = 0.07_f;
    process_end();
}

static void stops_113(void) { process_kill_id(113); }
PORT(0048cc10) { stops_113(); }
/* How it goes: the screen flickers, and then all of that begins. */
static void one_blend_on(void) { port_go_on(0x00428F60u); }
PORT(00418170) {
    uint32_t step = step_now();
    struct object *white;
    switch (step) {
    case 0:
        models_go(1);
        models_go(2);
        fighters_read();
        if (LEAVE) return;
        process_kill_all_of(35);
        finish_timer = R0 = 1;
        bars_away();
        stops_113();
        places_for_two();
        place_find();
        place_keep();
        R1 = R0;
        AR4 = REF(0x00535E7Cu);
        AR0 = REF(0x005091B8u);
        model_read_and_tell();
        if (LEAVE) return;
        place_find();
        R1 = R0;
        AR4 = REF(0x00538380u);
        AR0 = REF(0x0050F29Cu);
        model_read_and_tell();
        if (LEAVE) return;
        AR1 = REF(0x0050B8F4u);
        object_from_model();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        AR4 = AR0;
        white = OBJECT(AR4);
        white->kind = 629;
        white->position.x = -200.0_f;
        white->position.y = F0 = -128.0_f;
        show_flat(drawn_fe10, AR0, 0xA2);
        AR5 = 3;
        /* fall through */
    case 2:
        if (step == 2) {
            if ((int32_t)--AR5 < 0) {
                object_free(AR0 = AR4);
                break;
            }
        }
        play_from_list(SOUNDS_2, R0 = 105);
        if (LEAVE) return;
        OBJECT(AR4)->flags &= ~(uint32_t)HIDDEN;
        process_sleep(3, 0x00418170u, 1);
        return;
    case 1:
        OBJECT(AR4)->flags = R0 = OBJECT(AR4)->flags | HIDDEN;
        process_sleep(5, 0x00418170u, 2);
        return;
    case 3:
        play_from_list(SOUNDS_2, R0 = 106);
        if (LEAVE) return;
        AR0 = GLOBAL(ref, 0x0053FD78u);
        AR1 = 0x00417200u;
        process_restart();
        EDIT(struct process, AR0)->ar4 = AR6;
        process_start(0x004175D0u, 0);
        process_start(0x00417990u, 0);
        OBJECT(AR6)->animation = REF(0x004FF620u);
        OBJECT(AR6)->frame = (int32_t)(R0 = 0);
        R5 = 26;
        process_call(one_blend_on, 0x00418170u, 4);
        return;
    default:
        do_script(0x004D5298u);
        return;
    }
    play_from_list(SOUNDS_2, R0 = 107);
    if (!LEAVE) process_sleep(1, 0x00418170u, 3);
}

/* ---- what was in him ------------------------------------------------------------------------------------------------ */

PORT(00418be0) {                              /* a halo that grows, more and more slowly */
    if (!paused_by) MOTION(AR1)->size = F0 = MOTION(AR1)->size + (1.0_f - MOTION(AR1)->size) * 0.1_f;
    part_shade(AR1);
}
static void halo(void) {
    struct pointers kept = POINTERS;
    AR4 = AR6;
    if (object_from_script(REF(0x004D55A0u))) {
        part_and_motion_with(R0 = 1);
        MOTION(AR1)->flags |= SIZED;
        MOTION(AR1)->size = 0.2_f;
        MOTION(AR1)->shade = 255;
        MOTION(AR1)->draw = 0x00418BE0u;
        object_go_to(AR6, AR4);
        OBJECT(AR6)->position.y = F0 = OBJECT(AR6)->position.y + -1.75_f;
        show_picture();
    }
    if (LEAVE) return;
    POINTERS = kept;
}
PORT(00418af0) { halo(); }
/* He rises into the sky, slowly turning, and faster and faster. */
static void fades_away(void) { port_go_on(0x00425FF0u); }
PORT(004185d0) {
    uint32_t step = step_now();
    struct object *he = OBJECT(AR6);
    switch (step) {
    case 0:
        he->angles.z = F0 = 4.8_f;
        AR0 = GLOBAL(ref, 0x0053FD78u);
        AR1 = 0x00418990u;
        process_restart();
        EDIT(struct process, AR0)->ar4 = AR6;
        process_sleep(40, 0x004185D0u, 1);
        return;
    case 1:
        play_from_list(SOUNDS_2, R0 = 106);
        if (LEAVE) return;
        halo();
        if (LEAVE) return;
        play_from_list(SOUNDS_2, R0 = 105);
        if (!LEAVE) process_sleep(40, 0x004185D0u, 2);
        return;
    case 3:
        if ((int32_t)--AR5 < 0) {
            play_from_list(SOUNDS_2, R0 = 106);
            if (LEAVE) return;
            AR4 = the_camera;
            break;
        }
        /* fall through */
    case 2:
        if (step == 2) {
            process_start(0x00418C40u, 0);
            EDIT(struct process, AR0)->ar4 = AR6;
            AR5 = 60;
        }
        he->spin.y = 0.002_f + he->spin.y;
        he->velocity.y = he->velocity.y + 0.003_f;
        F0 = he->angles.z + 0.03_f;
        if (F0 > 6.28_f) F0 = 6.28_f;
        he->angles.z = F0;
        process_sleep(1, 0x004185D0u, 3);
        return;
    case 4:
        F0 = OBJECT(AR4)->position.y;
        if (21.0_f > F0) {
            break;
        }
        OBJECT(AR4)->position.y = 21.0_f;
        OBJECT(AR4)->velocity.y = 0.0_f;
        play_from_list(SOUNDS_2, R0 = 109);
        if (LEAVE) return;
        play_from_list(SOUNDS_2, R0 = 105);
        if (!LEAVE) process_sleep(30, 0x004185D0u, 5);
        return;
    case 5:
        R1 = 3;
        process_call(fades_away, 0x004185D0u, 6);
        return;
    case 6:
        R0 = 169;
        objects_free_kind();
        if (!LEAVE) process_sleep(6, 0x004185D0u, 7);
        return;
    default:
        if ((int32_t)--AR4 < 0) {
            process_end();
            return;
        }
        process_sleep(6, 0x004185D0u, 7);
        return;
    }
    OBJECT(AR4)->velocity.y = F0 = 0.004_f + OBJECT(AR4)->velocity.y;       /* the camera follows him */
    process_sleep(1, 0x004185D0u, 4);
}
PORT(00418990) {                             /* the camera looks up at him from below */
    uint32_t step = step_now();
    struct process *self = SELF;
    if (!step) {
        AR0 = self->stack;
        *EDIT(ref, AR0) = AR4;
        self->stack = ++AR0;
        self->goal.y = OBJECT(AR6)->position.y;
        self->goal.x = OBJECT(AR4)->position.x;
        self->goal.z = OBJECT(AR4)->position.z;
        self->goal_angles.x = 4.712_f;
        self->goal_angles.y = 0.0_f;
        self->goal_angles.z = 0.0_f;
        F0 = 0.0_f;
        self->frames = R0 = 50;
        process_call(camera_flies, 0x00418990u, 1);
        return;
    }
    if (step == 1) {
        AR0 = self->stack - 1;
        AR4 = *VIEW(ref, AR0);
        self->stack = AR0;
    }
    process_sleep(120, 0x00418990u, 2);
}
/* Up there is a ring of light, and others come down towards it. */
static void ring_above(void) {
    if (!object_from_script(REF(0x004D55E0u))) return;
    struct object *ring = OBJECT(AR6);
    ring->kind = 169;
    ring->light = effect_light;
    ring->velocity.y = -0.33333_f;
    ring->spin.z = -0.3_f;
    part_and_motion_with(R0 = 1);
    MOTION(AR1)->draw = R0 = 0x00418ED0u;
    object_go_to(AR6, AR4);
    ring->position.y = F4;
    show_in_world();
}
PORT(00418e00) { ring_above(); }
PORT(00418ed0) {                               /* one that has passed the camera begins from above again */
    ref ar2 = AR2, ar6 = AR6;
    AR6 = part_object(AR0);
    AR2 = the_camera;
    F0 = OBJECT(AR6)->position.y + 9.99_f;
    if (!(F0 > OBJECT(AR2)->position.y)) OBJECT(AR6)->position.y = F0 = 59.89_f + F0;
    AR6 = ar6;
    AR2 = ar2;
}
PORT(00418c40) {
    uint32_t step = step_now();
    if (step > 1) {
        R0 = *VIEW(uint32_t, AR4);
        if (!R0) {
            process_end();
            return;
        }
    } else {
        if (step) {
            R0 = it_is_out;
            if (!R0) {
                process_sleep(1, 0x00418C40u, 1);
                return;
            }
        }
        if (!step) {
            GLOBAL(uint8_t, 0x004D3714u) = 0;
            port_call(0x004B8290u);
            port_call_with(0x004BC9C0u, 7);        /* models 7 and 8 are no longer needed (guess) */
            port_call_with(0x004BC9C0u, 8);
            process_sleep(1, 0x00418C40u, 1);
            return;
        }
        if (object_from_script(REF(0x004D5610u))) {
            object_go_to(AR6, AR4);
            OBJECT(AR6)->position.y = 25.0_f;
            OBJECT(AR6)->spin.z = F0 = -0.1_f;
            show_in_world();
        }
        if (LEAVE) return;
        AR3 = 6;
        F4 = 60.0_f;
        for (;;) {
            ring_above();
            if (LEAVE) return;
            F4 = F4 - 9.99_f;
            if ((int32_t)--AR3 < 0) break;
        }
        AR4 = REF(0x004D54D8u);
    }
    rings_apart = R0 = *VIEW(uint32_t, AR4++);     /* a list of numbers, each with how long */
    AR2 = *VIEW(uint32_t, AR4++);
    process_sleep(AR2, 0x00418C40u, 2);
}

/* A part hangs from his hand (guess: it is for the pictures before the fight). */
PORT(00418f80) {
    enum { HAND = 10 };
    AR1 = REF(0x00505098u);
    parts_from_model();
    if (LEAVE || FLAGS & ZERO) return;
    ref part = AR0;
    PART(part)->angles = vector{5.9_f, -1.5707963_f, 0.3_f};
    PART(part)->position.x = -0.082_f;
    AR1 = part_with(AR6, R0 = HAND);
    AR0 = part;
    part_attach();
}
