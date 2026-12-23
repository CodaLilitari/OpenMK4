/* How objects move: animations, the poses in them, and what parts do by themselves.
 *
 * An animation is a row of frames of equal size. A frame begins with the pose, three numbers that say where the object
 * stands in it, and goes on with a packed set of angles for each numbered part. An object keeps the frame it shows.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

#define ANIMATION(r) VIEW(struct animation, r)

/* Where a frame lies. Some animations are packed: their frames are unpacked into one of twelve places, which goes by
 * the object it is for, AR6, and `only_pose` may spare some of the work. */
static ref frame_shown(ref animation, int32_t frame, int only_pose) {
    return ((ref (*)(ref, int32_t, int32_t))0x00401000)(animation, frame, only_pose);
}
enum { OTHER_FRAME = -1, OWN_FRAME = -2, POSE_ONLY = -3 };     /* these stand for AR6 when a frame is not for showing */
static ref frame_at(ref animation, int32_t frame, int32_t what) {
    uint32_t ar6 = AR6;
    AR6 = (uint32_t)what;
    ref at = frame_shown(animation, frame, what == POSE_ONLY);
    AR6 = ar6;
    return at;
}

/* ---- packed angles ----------------------------------------------------------------------------- */

#define radians_per_1024th GLOBAL(fixed, 0x004D3108u)
#define radians_per_2048th GLOBAL(fixed, 0x004D310Cu)

/* Three angles from one word: 11, 11 and 10 bits. The last two are left in R1 and R0. */
static void angles_unpack(struct vector *out, uint32_t packed) {
    out->x = radians_per_2048th * fixed_of((packed & 2047));
    out->y = F1 = radians_per_2048th * fixed_of((packed >> 11 & 2047));
    out->z = F0 = radians_per_1024th * fixed_of((packed >> 22));
}

/* The parts of an animated model keep theirs in 4,096ths of a turn instead. */
struct turns { int32_t x, y, z; };
enum { WHOLE_TURN = 4096 };
static void turns_unpack(ref to, uint32_t packed) {
    struct turns *out = EDIT(struct turns, to);
    out->x = (int32_t)(packed & 2047) << 1;
    out->y = (int32_t)(R1 = (packed >> 11 & 2047) << 1);
    out->z = (int32_t)(R0 = packed >> 22 << 2);
}
PORT(00407c00) { turns_unpack(AR2, R0); }
PORT(00407c60) { angles_unpack(VECTOR(AR2), R0); }
static void part_turn(ref part, uint32_t packed) {
    AR2 = part + offsetof(struct part, angles) / 4;
    if (PART(part)->flags & ANIMATED) turns_unpack(AR2, packed);
    else angles_unpack(VECTOR(AR2), packed);
}

/* Turns a part and all below it, by the angles that follow one another from AR1 on. */
static void part_unpack_angles(void) {
    ref part = AR0;
    part_turn(part, *VIEW(uint32_t, AR1++));
    R0 = 0x00407620u;
    R1 = PART(part)->children.last;
    if (R1) list_visit(part, R0, part_unpack_angles);
    set_flag(CARRY, 0);
}

/* The same with a position before each set of angles. */
void part_unpack_places(void) {
    ref part = AR0;
    PART(part)->position = *VIEW(struct vector, AR1);
    AR1 += 3;
    part_turn(part, *VIEW(uint32_t, AR1++));
    R0 = 0x004076B0u;
    R1 = PART(part)->children.last;
    if (R1) list_visit(part, R0, part_unpack_places);
    set_flag(CARRY, 0);
}

/* Turns the parts in the table at AR0 that the animation has angles for, at most AR2 of them, by those from AR1 on. */
static void parts_unpack_angles(void) {
    int32_t left = (int32_t)AR2 - 1;
    R2 = *VIEW(uint32_t, AR0++);
    ref end = R2 = AR0 + R2;
    while ((int32_t)end > (int32_t)AR0) {
        ref part = R0 = *VIEW(ref, AR0++);
        if ((int32_t)part >= 0) {
            AR2 = part;
            if (!part) {
                continue;
            }
            R0 = PART(part)->flags;
            AR2 = part + offsetof(struct part, angles) / 4;
            if (!(R0 & ANIMATED)) {
                continue;
            }
            turns_unpack(AR2, *VIEW(uint32_t, AR1));
        }
        AR1++;                                     /* a part put away keeps its place in the frame */
        if ((int32_t)end <= (int32_t)AR0 || --left < 0) break;
    }
}

/* ---- going through an animation ------------------------------------------------------------------ */

/* The frame that many on from the one shown: R0. Carry is set when that goes past the end, or the beginning. */
static void frame_after(ref object, ref shown, int32_t step) {
    const struct animation *animation = ANIMATION(OBJECT(object)->animation);
    if (step >= 0) {
        int32_t frame = OBJECT(object)->frame + step;
        int past = frame >= animation->count;
        R0 = past ? 0 : (uint32_t)frame;
        set_flag(CARRY, past);
    } else {
        int32_t frame = OBJECT(shown)->frame + step;
        R0 = (uint32_t)(frame < 0 ? animation->count - 1 : frame);
        set_flag(CARRY, frame < 0);
    }
}

void object_step(int32_t step) {
    frame_after(AR6, AR0, step);
    OBJECT(AR6)->frame = (int32_t)R0;
}

/* Moves an object by a vector in its own frame. */
static void object_displace(ref object, ref by) {
    struct object *o = OBJECT(object);
    struct rotation facing;
    rotation_from_angles_or_none(&facing, &o->angles);
    R0 = o->flags;
    if (o->flags & MIRRORED) {
        for (int i = 0; i < 3; i++) facing.m[i] = -facing.m[i];
    }
    rotate_and_add(&o->position, &facing, VIEW(struct vector, by), &o->position);
}

/* What the pose moved the object by becomes its position, and the pose is gone. */
void object_settle(ref object) {
    ref pose = R0 = OBJECT(object)->pose;
    if (!pose) return;
    object_displace(object, pose);
    R0 = OBJECT(object)->pose = 0;
}

/* Gives an object an animation and a frame to go on with. It stays where it stands, whatever the two poses are. */
#define NO_POSE REF(0x00540048u)
void object_animate(ref object, ref animation, int32_t frame) {
    struct object *o = OBJECT(object);
    o->animation = animation;
    o->frame = frame;
    ref pose = frame_at(animation, frame, POSE_ONLY), old = o->pose ? o->pose : NO_POSE, moved = scratch_a;
    vector_subtract(VECTOR(moved), VIEW(struct vector, old), VIEW(struct vector, pose));
    object_displace(object, moved);
    o->pose = pose;
}

/* Shows object AR6 between two poses: that of its own animation, and by a share of R0 the one of frame R1 in the
 * animation AR4. The place is AR3 in its own pose if that is not 0. The place in between is kept in the process. */
static void object_blend_from(void) {
    fixed share = F0;
    struct object *o = OBJECT(AR6);
    const struct animation *other = ANIMATION(AR4), *own = ANIMATION(o->animation);
    int32_t left = other->words - 4, own_left = own->words - 4;
    ref there = frame_at(AR4, (int32_t)R1, OTHER_FRAME), here = frame_at(o->animation, o->frame, OWN_FRAME);
    if (left > own_left) left = own_left;

    ref place = AR7 + 20;
    fixed *between = &VECTOR(place)->x;
    const fixed *from = VIEW(fixed, AR3 ? AR3 : here), *to = VIEW(fixed, there);
    o->pose = place;
    F1 = 1.0_f - share;
    for (int i = 0; i < 3; i++) {
        F2 = F1 * from[i];
        between[i] = F3 = F2 + share * to[i];
    }

    here += POSE_WORDS;
    there += POSE_WORDS;
    ref at = o->numbered;
    uint32_t count = *VIEW(uint32_t, at++);
    ref end = at + count;
    while ((int32_t)end > (int32_t)at) {
        ref part = *VIEW(ref, at++);
        if ((int32_t)part >= 0) {
            if (!part) {
                continue;
            }
            R2 = PART(part)->flags;
            if (!(R2 & ANIMATED)) {
                continue;
            }
            turns_unpack(scratch_b, *VIEW(uint32_t, there));
            turns_unpack(scratch_a, *VIEW(uint32_t, here));
            const int32_t *own_turn = &EDIT(struct turns, scratch_a)->x, *other_turn = &EDIT(struct turns, scratch_b)->x;
            int32_t *turn = &EDIT(struct turns, part + offsetof(struct part, angles) / 4)->x;
            for (int i = 0; i < 3; i++) {
                R2 = (uint32_t)own_turn[i];
                int32_t d = other_turn[i] - own_turn[i];
                R1 = (uint32_t)(d < 0 ? WHOLE_TURN : -WHOLE_TURN);
                if ((d < 0 ? -d : d) > WHOLE_TURN / 2) d += (int32_t)R1;
                turn[i] = (int32_t)(R3 = R2 + (uint32_t)(share * fixed{d}).bits);
            }
        }
        here++;
        there++;
        if ((int32_t)end <= (int32_t)at || --left < 0) break;
    }
    F0 = share;
}

/* The same from how he stands now. */
void object_blend(void) {
    uint32_t ar3 = AR3;
    AR3 = 0;
    object_blend_from();
    AR3 = ar3;
}

/* ---- a frame at a time ------------------------------------------------------------------------------ */

/* The pose of the frame that AR6 shows. */
void pose(void) {
    const struct object *o = VIEW(struct object, AR6);
    R0 = o->animation;
    if (!R0) return;
    ref ar0 = AR0, ar1 = AR1, ar2 = AR2;
    const struct animation *a = ANIMATION(o->animation);
    R0 = (uint32_t)o->frame;
    AR1 = frame_shown(o->animation, o->frame, 0);
    OBJECT(AR6)->pose = AR1;
    AR1 += POSE_WORDS;
    AR2 = (uint32_t)(a->words - POSE_WORDS);
    AR0 = o->numbered;
    if (AR0) parts_unpack_angles();
    AR1 = o->animation;
    R0 = *VIEW(uint32_t, AR1 + 2);
    TESTED = a->flags & MOVES_OBJECT;
    if (TESTED) object_settle(AR6);
    AR2 = ar2;
    AR1 = ar1;
    AR0 = ar0;
}
PORT(00407920) { pose(); }

/* The same, with zero set if the frame is past the end. Then it becomes the one just after the last. */
void frame_show(void) {
    struct object *o = OBJECT(AR6);
    R0 = (uint32_t)o->frame;
    AR0 = o->animation;
    if (!o->animation) return;
    int32_t count = ANIMATION(AR0)->count;
    if (o->frame >= count) {
        o->frame = count;
    } else {
        pose();
        if (LEAVE) return;
    }
    R0 = (uint32_t)o->frame;
    AR0 = o->animation;
    set_flag(ZERO, ANIMATION(AR0)->count == o->frame);
}

/* AR6 is to show frame R1. Carry says whether that was the end of the way. */
static void frame_set(int ended) {
    OBJECT(AR6)->frame = (int32_t)R1;
    set_flag(CARRY, ended);
}
static void frame_set_last(void) {
    R1 = (uint32_t)ANIMATION(AR0)->count - 1;
    frame_set(1);
}
/* The next one, unless this is the last already. */
static void frame_forward(void) {
    R1 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R1 >= ANIMATION(AR0)->count) frame_set_last();
    else frame_set(0);
}

/* Shows the frame and goes on: one forward, two forward, or one back. */
void frame_play(void) {
    frame_show();
    if (!LEAVE) frame_forward();
}
void frame_play_fast(void) {
    frame_show();
    if (LEAVE) return;
    int32_t count = ANIMATION(AR0)->count;
    R1 = (uint32_t)OBJECT(AR6)->frame + 1;
    if ((int32_t)R1 < count) R1++;
    if ((int32_t)R1 >= count) frame_set_last();
    else frame_set(0);
}
void frame_play_back(void) {
    frame_show();
    if (LEAVE) return;
    R1 = (uint32_t)OBJECT(AR6)->frame - 1;
    if ((int32_t)R1 >= 0) {
        frame_set(0);
    } else {
        R1 = 0;
        frame_set(1);
    }
}

/* Goes to a frame and shows it. */
void frame_go(uint32_t frame) {
    OBJECT(AR6)->frame = (int32_t)frame;
    frame_show();
}

void frame_go_next(void) { R0 = (uint32_t)OBJECT(AR6)->frame + 1; frame_go(R0); }

/* Shows a frame and takes the one before. */
void frame_run_back(void) {
    pose();
    if (!LEAVE) R0 = (uint32_t)--OBJECT(AR6)->frame;
}

/* Shows a frame and takes the next, with zero set when that is past the end. */
void frame_run(void) {
    pose();
    if (LEAVE) return;
    struct object *o = OBJECT(AR6);
    R0 = (uint32_t)++o->frame;
    AR5 = o->animation;
    set_flag(ZERO, ANIMATION(AR5)->count == o->frame);
}

/* The same with animation AR5. */
void frame_run_new(void) { OBJECT(AR6)->animation = AR5; frame_run(); }

/* The next picture, with carry set if there is none. */
void frame_next(void) { AR0 = OBJECT(AR6)->animation; frame_forward(); }

/* The fighter and his opponent together. */
void both_play(void (*play)(void)) {
    play();
    if (LEAVE) return;
    uint32_t ar5 = AR5, ar6 = AR6;
    AR6 = SELF->opponent;
    play();
    if (LEAVE) return;
    R1 = (uint32_t)OBJECT(AR6)->frame;
    AR1 = OBJECT(AR6)->animation;
    AR6 = ar6;
    AR5 = ar5;
    R0 = (uint32_t)OBJECT(AR6)->frame;
    AR0 = OBJECT(AR6)->animation;
}

/* An animation from its first frame on. */
static void animation_begin(ref animation) {
    OBJECT(AR6)->animation = animation;
    OBJECT(AR6)->frame = 0;
    R0 = 0;
}

/* ---- what parts do by themselves ------------------------------------------------------------------ */

/* One frame of a part's motion. A step of its script is a word: the mesh to show, how many frames until the next step,
 * and in the top bit whether a routine is to be called, whose address follows. */
void motion_step(ref part, ref motion) {
    struct part *p = PART(part);
    struct motion *m = MOTION(motion);
    AR3 = part;
    AR4 = motion;
    R0 = m->flags;
    if (m->flags & (MOVES | TURNS)) {
        AR2 = part + offsetof(struct part, position) / 4;
        if (m->flags & MOVES) vector_add(&p->position, &m->velocity, &p->position);
        if (m->flags & TURNS) {
            AR2 = part + offsetof(struct part, angles) / 4;
            angles_add(&p->angles, &m->spin, &p->angles);
        }
        AR0 = part;
        AR1 = motion;
    }

    R3 = m->script;
    if (!m->script) return;
    int waits = m->wait > 0;
    R1 = (uint32_t)--m->wait;
    R0 = m->next;
    if (waits) return;
    if (!m->next) R0 = R3;
    AR2 = R0;
    R2 = *VIEW(uint32_t, AR2);
    if (!R2) {                                     /* the end: from the beginning again */
        AR2 = R3;
        R2 = *VIEW(uint32_t, AR2);
    }
    m->next = ++AR2;
    uint32_t step = R2;
    R2 = step & 0xFFFFFF;
    if (R2) {
        R0 = R2 >> 2;
        part_set_mesh(part, R0);
    }
    set_flag(CARRY, (int32_t)step < 0);
    m->wait = (int32_t)(step << 1 >> 25) - 1;
    R1 = (uint32_t)m->wait;
    if ((int32_t)step >= 0) return;

    uint32_t then = *VIEW(uint32_t, AR2);
    m->next = ++AR2;
    R0 = (uint32_t)((int32_t)then >> 24);
    R1 = then & 0xFFFFFF;
    port_call_with(R1, R0);
}

/* One frame for all the parts of object AR0 that have a motion. */
static void object_step_motions(void) {
    const struct object *o = VIEW(struct object, AR0);
    if (o->numbered) {
        AR6 = o->numbered;
        if (!(o->flags & HELD)) {
            for (int32_t left = (int32_t)*VIEW(uint32_t, AR6++); left > 0; left--) {
                ref part = *VIEW(ref, AR6++);
                if ((int32_t)part > 0) {
                    AR0 = part;
                    AR1 = VIEW(struct part, part)->motion;
                    if (AR1) motion_step(part, AR1);
                    if (LEAVE) return;
                }
            }
        }
    }
    set_flag(CARRY, 0);
}

/* Gives parts of object AR0 the scripts in a list: a number and the address of a script in each word, then 0. */
void object_set_scripts(void) {
    ref object = AR0, list = AR1, kept = AR6;
    AR6 = object;
    for (ref at = list; (R0 = *VIEW(uint32_t, at++));) {
        R1 = R0 >> 24;
        ref script = (R0 & 0xFFFFFF) >> 2;
        R0 = R1;
        ref part = object_find_part(object, R1);
        if (!part) {
            continue;
        }
        R0 = VIEW(struct part, part)->motion;
        if (!R0) {
            continue;
        }
        motion_set_script(R0, script);
    }
    AR0 = object;
    AR1 = list;
    AR6 = kept;
}

/* ---- where they stand in the game ------------------------------------------------------------------ */

PORT(00407620) { part_unpack_angles(); }
PORT(004076b0) { part_unpack_places(); }
PORT(00407ae0) { parts_unpack_angles(); }

PORT(004077b0) { frame_after(AR6, AR0, (int32_t)R0); }
PORT(004078f0) { object_step((int32_t)R0); }
PORT(004078e0) { object_step(1); }

/* One frame of an object's animation, for the walk over those that move by themselves. */
PORT(00407a70) {
    uint32_t ar6 = AR6;
    AR6 = AR0;
    pose();
    if (LEAVE) return;
    object_step(1);
    AR6 = ar6;
    set_flag(CARRY, 0);
}

PORT(00429990) { frame_show(); }
PORT(004296e0) { frame_set(0); }
PORT(00429720) { frame_set(1); }
PORT(00429700) { frame_set_last(); }
PORT(004297c0) { frame_forward(); }
PORT(00429780) { frame_next(); }
PORT(004297a0) { frame_play(); }
PORT(00429850) { frame_play_fast(); }
PORT(00429740) { frame_play_back(); }
PORT(00429950) { frame_go(R0); }
PORT(00429830) { frame_go_next(); }
PORT(00429970) { frame_go(R5); }
PORT(004285d0) { frame_run(); }
PORT(004285b0) { frame_run_new(); }
PORT(00428640) { frame_run_back(); }
/* One that waits to be played. */
void animation_waits(ref animation) {
    AR0 = AR6;
    object_stop(AR0);
    AR0 = animation;
    animation_begin(AR0);
}
PORT(00428750) {
    AR3 = REF(c->argument[0]);
    animation_waits(*VIEW(ref, AR3++));
}

/* One that goes on by itself. */
void animation_run(void) {
    animation_begin(AR1);
    object_start(AR6);
}
PORT(00491070) { animation_run(); }
void animation_runs(ref animation) { AR1 = animation; animation_run(); }
/* The same, where the animation stands in the program's data. */
void animation_runs_at(uint32_t where) {
    AR3 = REF(where);
    AR1 = *VIEW(ref, AR3++);
    animation_run();
}
PORT(00491040) { animation_runs_at(c->argument[0]); }

PORT(0045be30) { both_play(frame_play); }
PORT(0045bf00) { both_play(frame_play_back); }

PORT(00408350) { object_displace(AR6, AR0); }
PORT(004082d0) { object_settle(AR6); }
PORT(00408190) { object_animate(AR6, AR1, (int32_t)R0); }
PORT(00407d50) { object_blend_from(); }
PORT(00407d00) { object_blend(); }

PORT(00408e70) { motion_step(AR0, AR1); }
PORT(00408de0) { object_step_motions(); }
PORT(004090e0) { object_set_scripts(); }
PORT(00408dc0) { R0 = MOTION(AR1)->flags |= 0x400; }
