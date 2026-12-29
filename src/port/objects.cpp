/* Objects: whatever has a place in the world, from a fighter to a drop of blood.
 *
 * An object is a tree of parts, the pieces of its model. Parts that have to be found again carry a number, and the
 * object keeps a table of them. A part can have a motion, which moves it, turns it and changes its mesh by a script.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "roster.h"

/* ---- motions ----------------------------------------------------------------------------------- */

static ref motion_create(void) {
    uint32_t ar0 = AR0;
    ref motion = store_take(motion_store);
    AR0 = ar0;
    if (motion) {
        *MOTION(motion) = {};
        MOTION(motion)->shade = AR7;
        R0 = 0;
    }
    AR1 = motion;
    set_flag(ZERO, !motion);
    return motion;
}

static void motion_free(ref motion) {
    set_flag(ZERO, !motion);
    if (motion) store_put(motion_store, motion);
}

/* Gives a motion a script to start on the next frame. */
void motion_set_script(ref motion, ref script) {
    MOTION(motion)->script = script;
    MOTION(motion)->next = 0;
    MOTION(motion)->wait = 0;
    R0 = 0;
}

/* ---- parts ------------------------------------------------------------------------------------- */

ref part_create(void) {
    ref part = store_take(part_store);
    if (part) {
        *PART(part) = {};
        list_of_all(part, part, PART_SIBLINGS, sizeof(struct part) / 4, 0);
    }
    AR0 = part;
    set_flag(ZERO, !part);
    return part;
}

/* What the PC's renderer keeps for part AR0 is given back. */
static void part_drop_memory(uint32_t kind) { port_call_with(0x004BC650u, kind); }

/* Frees a part and all that hang from it, and takes them out of the object's table. */
void part_free(ref part, ref object) {
    set_flag(ZERO, !part);
    if (!part) return;
    struct part *p = PART(part);
    R1 = p->number;
    if ((int32_t)p->number > 0 && object && OBJECT(object)->numbered)
        *EDIT(ref, OBJECT(object)->numbered + p->number) = 0;
    if (p->siblings.list) {
        list_remove(part, PART_SIBLINGS);
    } else if (p->siblings.next) {
        OBJECT(object)->parts = 0;
    }
    while (p->children.last) {
        part_free(p->children.last, object);
    }
    if (p->particles) part_free_particles(part);
    ref motion = p->motion;
    set_flag(ZERO, !motion);
    if (motion) {
        p->motion = 0;
        motion_free(motion);
#ifdef OMK4_APART
        spark_gone(part);
#endif
    }
    AR0 = part;
    store_put(part_store, part);
    part_drop_memory(2);
    set_flag(CARRY, 0);
}

/* The object a part belongs to. */
ref part_object(ref part) {
    while (VIEW(struct part, part)->siblings.list) {
        part = VIEW(struct part, part)->siblings.list;
    }
    R0 = VIEW(struct part, part)->siblings.next;
    return R0;
}

/* Writes a part and those below it into the object's table, or out of it. */
static void part_forget(ref part, ref object) {
    const struct part *p = VIEW(struct part, part);
    R0 = p->number;
    if ((int32_t)p->number <= 0) return;
    R1 = p->flags;
    *EDIT(uint32_t, OBJECT(object)->numbered + p->number) = finishing_move && p->flags & 0x100 ? 0xFFFFFFFFu : 0;
    for (ref child = R0 = p->children.last; child; child = R0) {
        part_forget(child, object);
        R0 = VIEW(struct part, child)->siblings.previous;
    }
}

/* Takes a part and those below it off its object without freeing them. */
void part_detach(ref part, ref object) {
    set_flag(ZERO, !part);
    if (!part) return;
    const struct part *p = VIEW(struct part, part);
    R0 = p->number;
    if ((int32_t)p->number > 0 && (R0 = object) && (R0 = OBJECT(object)->numbered)) part_forget(part, object);
    R0 = p->siblings.list;
    if (p->siblings.list) {
        list_remove(part, PART_SIBLINGS);
    } else if ((R0 = p->siblings.next)) {
        R0 = OBJECT(object)->parts = 0;
    }
}

void part_set_mesh(ref part, ref mesh) {
    PART(part)->mesh = mesh;
}

/* How a part and those below it are drawn is the low four bits of the top byte of their flags. */
static void part_set_draw_mode(ref part, uint32_t mode) {
    R1 = (PART(part)->flags & 0xF0FFFFFFu) | mode;
    PART(part)->flags = R1;
}

/* A whole object at once: its first part is drawn one way and all below it another. */
enum { FIRST_PART_MODE = 0x09000000, OTHER_PART_MODE = 0x0A000000 };
static void part_draw_solid(void) {
    ref part = AR0;
    part_set_draw_mode(part, OTHER_PART_MODE);
    R0 = 0x00405960u;
    R1 = PART(part)->children.last;
    if (R1) list_visit(part, R0, part_draw_solid);
}
void object_draw_solid(void) {
    ref object = AR0, part = R0 = OBJECT(object)->parts;
    if (part) {
        part_set_draw_mode(part, FIRST_PART_MODE);
        R0 = 0x00405960u;
        R1 = PART(part)->children.last;
        if (R1) list_visit(part, R0, part_draw_solid);
    }
    AR0 = object;
}

/* Clears a flag of a part and all below it. */
static void part_clear_80(void) {
    ref part = AR0;
    PART(part)->flags &= ~0x80u;
    R0 = 0x00405A00u;
    R1 = PART(part)->children.last;
    if (R1) list_visit(part, R0, part_clear_80);
}
void object_clear_80(void) {
    ref object = AR0;
    R0 = OBJECT(object)->parts;
    if (R0) {
        AR0 = R0;
        part_clear_80();
    }
    AR0 = object;
}

/* Puts a part beside another one, below the same part. */
void part_add_beside(ref part, ref beside) {
    ref above = R0 = PART(beside)->siblings.list;
    list_prepend(above ? above : beside, part);
}

/* A part for one mesh. The mesh begins with a number and flags. */
ref part_from_mesh(ref mesh) {
    ref part = part_create();
    if (part) {
        uint32_t head = *VIEW(uint32_t, mesh);
        PART(part)->mesh = mesh;
        PART(part)->number = (uint32_t)((int32_t)head >> 20);
        PART(part)->flags = R0 = (head & 0xFFFFF) | 0x8000000;
        set_flag(ZERO, 0);
    }
    return part;
}

/* The parts of a whole model, which lists its pieces depth first in AR1. */
struct piece { uint32_t head, unknown4[2]; struct vector position; uint32_t unknown18; };
enum { NOTHING_BELOW = 8, LAST_ONE = 16 };
#ifdef OMK4_APART
static uint32_t piece_words(ref piece) { return is_golds(ADDRESS(piece)) ? 8 : 7; }      /* Gold's have one more */
#else
static uint32_t piece_words(ref) { return sizeof(struct piece) / 4; }
#endif
ref parts_from_model(void) {
    ref part = part_create();
    if (part) {
        const struct piece *piece = VIEW(struct piece, AR1);
        struct part *p = PART(part);
        p->mesh = AR1;
        p->position = piece->position;
        p->number = (uint32_t)((int32_t)piece->head >> 20);
        p->flags = R0 = (piece->head & 0xFFFFF) | 0x8000000;
        AR1 += piece_words(AR1);
        while (!(p->flags & NOTHING_BELOW)) {
            ref child = parts_from_model();
            if (!child) {
                part_free(part, part_object(part));
                part = 0;
                break;
            }
            list_prepend(part, child);
            R0 = VIEW(struct part, child)->flags;
            if (R0 & LAST_ONE) break;
        }
    }
    AR0 = part;
    set_flag(ZERO, !part);
    return part;
}

/* Shows another model with the parts an object already has: its pieces from AR1 on, by their numbers. */
void object_change_meshes(void) {
    uint32_t head = R1 = *VIEW(uint32_t, AR1);
    R0 = (uint32_t)((int32_t)head >> 20);
    if (head && object_find_part(AR6, R0)) {
        R0 = AR1;
        part_set_mesh(AR0, AR1);
    }
    AR1 += piece_words(AR1);
    if (head & NOTHING_BELOW) return;
    for (;;) {
        object_change_meshes();
        if (R1 & LAST_ONE) break;
    }
    R1 = head;
}

/* The highest number among a part and those below it, or `highest` if that is more. */
static uint32_t highest_number(ref part, uint32_t highest) {
    const struct part *p = VIEW(struct part, part);
    if ((int32_t)p->number > (int32_t)highest) highest = p->number;
    if (p->children.last) {
        for (ref child = p->children.last; child; child = VIEW(struct part, child)->siblings.previous) {
            highest = highest_number(child, highest);
        }
    }
    return highest;
}

static void write_numbers(ref part, ref table) {
    const struct part *p = VIEW(struct part, part);
    if ((int32_t)p->number > 0) *EDIT(ref, table + p->number) = part;
    if (p->children.last) {
        for (ref child = p->children.last; child; child = VIEW(struct part, child)->siblings.previous) {
            write_numbers(child, table);
        }
    }
}

/* Looks through the tree for the part with a number. */
static int part_find(ref part, uint32_t number, ref *found) {
    const struct part *p = VIEW(struct part, part);
    if (p->number == number) {
        *found = part;
        return 1;
    }
    if (p->children.last) {
        for (ref child = p->children.last; child; child = VIEW(struct part, child)->siblings.previous) {
            if (part_find(child, number, found)) return 1;
        }
    }
    return 0;
}

/* The same for an object, with what the original leaves behind: AR0 and carry, and R0 from its walk. */
ref object_find_part(ref object, uint32_t number) {
    ref root = VIEW(struct object, object)->parts, found = 0;
    int is_there = part_find(root, number, &found);
    if (!is_there) R0 = 0;                         /* no part left to look at */
    else if (found != root) R0 = 0x00408B90u;      /* its own routine */
    AR0 = found;
    set_flag(CARRY, is_there);
    set_flag(ZERO, !found);
    return found;
}

/* Writes a part and those below it into the table at AR1. */
void part_enter(void) {
    ref part = AR0;
    R0 = PART(part)->number;
    if ((int32_t)R0 > 0) *EDIT(ref, AR1 + R0) = part;
    R0 = 0x00408580u;
    R1 = PART(part)->children.last;
    if (R1) list_visit(part, R0, part_enter);
    set_flag(CARRY, 0);
}

/* The highest number in R1, the way the original looks for it. */
static void part_highest(void) {
    ref part = AR0;
    if ((int32_t)R1 < (int32_t)PART(part)->number) R1 = PART(part)->number;
    R0 = PART(part)->children.last;
    if (R0) {
        R0 = 0x004084B0u;
        list_visit(part, R0, part_highest);
    }
    set_flag(CARRY, 0);
}

/* The part of the object with a number, from its table. */
ref part_with(ref object, uint32_t number) {
    ref table = OBJECT(object)->numbered;
    ref part = table ? *VIEW(ref, table + number) : 0;
    set_flag(ZERO, !part);
    return part;
}

/* That part's motion as well: AR0 and AR1. Zero is set if either is missing. */
void part_and_motion_with(uint32_t number) {
    AR0 = part_with(AR6, number);
    if ((int32_t)AR0 <= 0) return;
    AR1 = VIEW(struct part, AR0)->motion;
    set_flag(ZERO, !AR1);
}

/* The motion of the part with that number: AR1, with zero set if there is none. */
void motion_with(uint32_t number) {
    ref at = OBJECT(AR6)->numbered;
    int none = (int32_t)at <= 0;
    if (!none) {
        at = *VIEW(ref, at + number);
        if ((int32_t)at > 0) at = VIEW(struct part, at)->motion;
        none = !at;
    }
    AR1 = at;
    set_flag(ZERO, none);
}

/* ---- objects ----------------------------------------------------------------------------------- */

ref object_create(void) {
    ref object = store_take(object_store);
    if (object) {
        struct object *o = OBJECT(object);
        *o = {};
        o->owner = AR7;
        o->ground = o->fall = o->depth = 1.0_f;
        R0 = 0;
    }
    AR0 = object;
    set_flag(ZERO, !object);
    return object;
}

void object_stop(ref object) {
    R0 = VIEW(struct object, object)->moving.list;
    if (R0) list_remove(object, offsetof(struct object, moving) / 4);
}

void object_hide(ref object) {
    R0 = VIEW(struct object, object)->shown.list;
    if (!R0) return;
    list_remove(object, offsetof(struct object, shown) / 4);
}

void object_free(ref object) {
    set_flag(ZERO, !object);
    if (object) {
        object_stop(object);
        object_hide(object);
        struct object *o = OBJECT(object);
        if (o->numbered) heap_give(o->numbered);
        R0 = o->numbered = 0;
        set_flag(ZERO, !o->parts);
        if (o->parts) part_free(o->parts, object);
        AR0 = object;
        store_put(object_store, object);
    }
    set_flag(CARRY, 0);
}

/* AR0 stays what it was. */
void object_free_quietly(ref object) {
    uint32_t ar0 = AR0;
    object_free(object);
    AR0 = ar0;
}

/* Makes the object's table of numbered parts. Zero is set if it has none. */
int object_number_parts(ref object) {
    struct object *o = OBJECT(object);
    if (o->numbered) heap_give(o->numbered);
    R1 = highest_number(o->parts, 0);
    set_flag(CARRY, 0);
    if (R1) {
        ref table = o->numbered = heap_take(R1 + 1);
        if (table) {
            memset(EDIT(uint32_t, table), 0, (R1 + 1) * 4);
            *EDIT(uint32_t, table) = R1;
            write_numbers(o->parts, table);
            R1 = 0;
            set_flag(CARRY, 0);
        }
    }
    AR0 = object;
    R0 = o->numbered;
    set_flag(ZERO, !o->numbered);
    return o->numbered != 0;
}

/* Gives a part a motion if it has none: AR1. */
ref part_add_motion(ref part) {
    R0 = VIEW(struct part, part)->motion;
    if (R0) {
        set_flag(ZERO, 0);
        return R0;
    }
    return PART(part)->motion = motion_create();
}

/* Gives every numbered part a motion. Zero is set if they run out. */
int object_add_motions(ref object) {
    ref at = VIEW(struct object, object)->numbered;
    uint32_t kept = AR1;
    int ok = 1;
    R1 = *VIEW(uint32_t, at);
    do {
        ref part = *VIEW(ref, ++at);
        R0 = part;
        if ((int32_t)part > 0 && !part_add_motion(part)) ok = 0;
        if (!ok) break;
    } while ((int32_t)--R1 > 0);
    if (ok) {
        R0 = 1;
        set_flag(ZERO, 0);
    }
    AR0 = object;
    AR1 = kept;
    return ok;
}

/* ---- where they stand in the game: motions and parts ----------------------------------------------------- */

PORT(00405450) { motion_create(); }
PORT(004055b0) { motion_free(AR0); }
PORT(00409260) { motion_set_script(AR1, R0); }

PORT(00405630) { part_create(); }
PORT(00405880) { part_set_draw_mode(AR0, R0); }
PORT(00405a40) { AR6 = part_object(AR0); }
PORT(00405e70) { part_free(AR0, AR6); }
PORT(00405b80) { part_forget(AR0, AR6); }
PORT(00405ca0) { part_detach(AR0, AR6); }
PORT(00405b30) { part_detach(AR0, part_object(AR0)); }
PORT(00405e20) { part_free(AR0, part_object(AR0)); }
PORT(00406ce0) { part_set_mesh(AR0, R0); }
PORT(00406c10) { part_from_mesh(AR1); }
PORT(00406dd0) { parts_from_model(); }
PORT(00408860) { part_add_motion(AR0); }
PORT(00408cb0) { AR0 = part_with(AR6, R0); }
PORT(00408d30) { part_and_motion_with(R0); }
PORT(00408d20) { R0 = 1; part_and_motion_with(1); }
PORT(00408ad0) { object_find_part(AR6, R0); }
PORT(00408c10) { motion_with(R0); }
PORT(004058c0) { object_draw_solid(); }
PORT(00405960) { part_draw_solid(); }
PORT(004059a0) { object_clear_80(); }
PORT(00405a00) { part_clear_80(); }
PORT(00405ac0) { list_prepend(AR1, AR0); }
PORT(00405ad0) { part_add_beside(AR0, AR1); }
PORT(00406d00) { object_change_meshes(); }
PORT(004084b0) { part_highest(); }
PORT(00408580) { part_enter(); }

/* A part, with those below it, for the object AR6: on the list AR1 and in the object's table. */
void part_attach(void) {
    uint32_t ar1 = AR1;
    list_prepend(AR1, AR0);
    AR1 = OBJECT(AR6)->numbered;
    if (AR1) part_enter();
    AR1 = ar1;
}
PORT(00408510) { part_attach(); }

/* ---- and objects ---------------------------------------------------------------------------------- */

PORT(004060c0) { object_create(); }
PORT(00406790) { object_free(AR0); }
PORT(00406740) { object_free_quietly(AR6); }
PORT(00405dd0) { uint32_t ar0 = AR0; object_free(part_object(ar0)); AR0 = ar0; }
PORT(00406980) { if (R1 == VIEW(struct object, AR0)->kind) object_free(AR0); set_flag(CARRY, 0); }
PORT(004066d0) { object_hide(AR0); }
PORT(004066f0) { object_leave_list(AR0); }
PORT(00406bb0) { object_stop(AR0); }
PORT(00406ba0) { AR0 = AR6; object_stop(AR0); }
PORT(00408600) { object_number_parts(AR0); }
PORT(004088b0) { object_add_motions(AR0); }
PORT(00404ed0) { OBJECT(AR0)->angles = vector{F0 = 0.0_f, 0.0_f, 0.0_f}; }
PORT(004089c0) { if (object_number_parts(AR0)) object_add_motions(AR0); }

/* The lists objects are drawn from. */
PORT(004062a0) { list_append(world_objects, AR0); }
PORT(00406390) { list_prepend(drawn_fe08, AR0); }
PORT(004063e0) { list_prepend(drawn_fe1c, AR0); }
PORT(004065b0) { list_append(drawn_fe0c, AR0); }
PORT(00406600) { list_prepend(drawn_fe0c, AR0); }
PORT(00406b50) { list_append(moving_objects, AR0); }
PORT(00406250) { object_show_last(AR6); }
/* It moves by itself from now on. */
void object_start(ref object) {
    R0 = VIEW(struct object, object)->moving.list;
    if (R0) return;
    AR0 = object;
    list_append(moving_objects, object);
}
PORT(00406b20) { object_start(AR6); }

/* Flat pictures: drawn at depth 1, with flags that say so. */
void show_flat(ref list, ref object, uint32_t flags) {
    OBJECT(object)->flags |= flags;
    OBJECT(object)->position.z = 1.0_f;
    list_prepend(list, object);
}
PORT(00406430) { show_flat(drawn_fe10, AR0, 0xA2); }
PORT(004064b0) { show_flat(drawn_fe14, AR0, 0xA2); }
PORT(00406530) { show_flat(drawn_fe18, AR0, 0xC2); }

/* Finding one by its kind. */
PORT(00406af0) { set_flag(CARRY, R1 == VIEW(struct object, AR0)->kind); }

/* The first on any of the lists: AR0, or 0 with zero set. */
#define lists_to_search REF(0x00540020u)
#define is_of_kind      GLOBAL(uint32_t, 0x004D313Cu)     /* routines to call for each object */
#define free_if_of_kind GLOBAL(uint32_t, 0x004D3134u)
void find_kind(void) {
    uint32_t r1 = R1;
    for (ref at = lists_to_search;;) {
        AR0 = *VIEW(ref, at++);
        set_flag(ZERO, !AR0);
        if (!AR0) break;
        AR0 = *VIEW(ref, AR0);
        R1 = R0;
        R0 = is_of_kind;
        list_each(AR0, R0);
        if (LEAVE) return;
        R0 = R1;
        set_flag(ZERO, !AR0);
        if (AR0) break;
    }
    R1 = r1;
    set_flag(ZERO, !AR0);
}
PORT(004069b0) { find_kind(); }

ref object_find_kind(uint32_t kind) {
    uint32_t r0 = R0;
    R0 = kind;
    find_kind();
    if (LEAVE) return 0;
    R0 = r0;
    set_flag(ZERO, !AR0);
    return AR0;
}
PORT(00404a00) { object_find_kind(c->argument[0]); }

/* Frees it, or takes it off its list. */
static void with_kind(void (*what)(ref object)) {
    uint32_t r0 = R0, ar0 = AR0;
    find_kind();
    if (LEAVE) return;
    if (AR0) what(AR0);
    AR0 = ar0;
    R0 = r0;
}
void object_free_of_kind(void) { with_kind(object_free); }
PORT(00427f80) { object_free_of_kind(); }
void object_hide_of_kind(void) { with_kind(object_hide); }
PORT(00427ed0) { object_hide_of_kind(); }
void object_free_kind(uint32_t kind) {
    uint32_t r0 = R0;
    R0 = kind;
    with_kind(object_free);
    if (!LEAVE) R0 = r0;
}
PORT(004049d0) { object_free_kind(c->argument[0]); }

/* Frees all on the world's list. */
void objects_free_kind(void) {
    uint32_t r1 = R1;
    R1 = R0;
    R0 = free_if_of_kind;
    list_each(world_objects, R0);
    if (LEAVE) return;
    R1 = r1;
}
PORT(00406910) { objects_free_kind(); }

/* ---- from a model -------------------------------------------------------------------------------- */

/* An object that is on no list yet, with all the parts of a model, or with one for a mesh (AR1). 0, with zero set, if there
 * is no room. */
static ref object_of(ref (*parts)(void)) {
    ref ar2 = AR2;
    object_create();
    if (!(FLAGS & ZERO)) {
        ref object = AR2 = AR0;
        OBJECT(object)->model = AR1;
        parts();
        if (FLAGS & ZERO) {
            AR0 = object;
            object_free(AR0);
            AR0 = 0;
        } else {
            OBJECT(object)->parts = AR0;
            PART(AR0)->siblings.next = object;
            AR0 = object;
        }
    }
    AR2 = ar2;
    set_flag(ZERO, !AR0);
    return AR0;
}
static ref part_of_mesh(void) { return part_from_mesh(AR1); }
ref object_from_model(void) { return object_of(parts_from_model); }
PORT(00407030) { object_from_model(); }
ref object_from_mesh(void) { return object_of(part_of_mesh); }
PORT(00407400) { object_from_mesh(); }

/* An object that failed on the way is freed again. */
static void object_drop(void) {
    object_free(AR0);
    AR0 = AR6 = 0;
}

/* With numbers and motions: AR0 and AR6, or 0 with zero set. */
ref object_from_model_numbered(void) {
    uint32_t ar1 = AR1;
    object_from_model();
    if (LEAVE) return 0;
    AR6 = AR0;
    if (AR0 && !(object_number_parts(AR0) && object_add_motions(AR0))) object_drop();
    AR1 = ar1;
    set_flag(ZERO, !AR0);
    return AR0;
}
PORT(00407330) { object_from_model_numbered(); }

/* One mesh as part 1, whose motion starts with the script R0. */
static void object_with_script(void) {
    uint32_t ar1 = AR1, ar2 = AR2;
    AR2 = R0;
    object_from_mesh();
    AR6 = AR0;
    if (AR6) {
        AR1 = OBJECT(AR6)->parts;
        PART(AR1)->number = R0 = 1;
        int whole = object_number_parts(AR0) && object_add_motions(AR0);
        if (whole) {
            R0 = 1;
            part_and_motion_with(1);
            whole = !(FLAGS & ZERO);
        }
        if (whole) {
            PART(AR0)->flags |= 0x600;
            motion_set_script(AR1, AR2);
            AR0 = AR6;
        } else {
            object_drop();
        }
    }
    AR2 = ar2;
    AR1 = ar1;
    set_flag(ZERO, !AR0);
}
PORT(004071a0) { object_with_script(); }

/* The mesh is the first of the script. AR0 and AR6 have the object; 0, with zero set, if it failed. */
int object_from_script(ref script) {
    ref ar1 = AR1;
    R0 = script;
    AR1 = *VIEW(uint32_t, script) >> 2 & 0x3FFFFF;
    object_with_script();
    AR1 = ar1;
    return AR0 != 0;
}
PORT(00407140) { object_from_script(R0); }

/* ---- every frame --------------------------------------------------------------------------------- */

/* Moves and turns an object by its own speed. */
PORT(00407560) {
    struct object *o = OBJECT(AR0);
    o->position = vector{o->position.x + o->velocity.x, o->position.y + o->velocity.y, o->position.z + o->velocity.z};
    F0 = angle_wrap(o->angles.x + o->spin.x);
    o->angles.x = F0;
    F0 = angle_wrap(o->angles.y + o->spin.y);
    o->angles.y = F0;
    F0 = angle_wrap(o->angles.z + o->spin.z);
    o->angles.z = F0;
    set_flag(CARRY, 0);
}

/* What the frame does to every object, list by list: the walks call a routine whose address is a variable. */
static int for_all(ref list, uint32_t routine) {
    R0 = routine;
    list_each(list, routine);
    return !LEAVE;
}
#define move_object   GLOBAL(uint32_t, 0x004D311Cu)
#define animate_object GLOBAL(uint32_t, 0x004D3124u)
#define step_motions  GLOBAL(uint32_t, 0x004D3138u)
PORT(004051e0) {
    (void)(for_all(drawn_fe18, move_object) && for_all(drawn_fe1c, move_object) && for_all(drawn_fe08, move_object) &&
           for_all(world_objects, move_object) && for_all(drawn_fe0c, move_object) &&
           for_all(drawn_fe10, move_object) && for_all(drawn_fe14, move_object) &&
           for_all(moving_objects, animate_object) &&
           for_all(drawn_fe18, step_motions) && for_all(world_objects, step_motions) &&
           for_all(drawn_fe08, step_motions) && for_all(drawn_fe0c, step_motions) &&
           for_all(drawn_fe10, step_motions) && for_all(drawn_fe14, step_motions));
}

/* ---- setting up ------------------------------------------------------------------------------------ */

static void empty_list(ref list, uint32_t link) {
    AR1 = link;
    AR3 = list;
    AR4 = 0;
    list_of_all(AR3, AR0, AR1, AR2, 0);
}
static void fill_store(ref store, ref first, uint32_t link, uint32_t words, uint32_t count) {
    AR0 = first;
    AR1 = link;
    AR2 = words;
    AR3 = store;
    AR4 = count;
    store_of_all(AR3, AR0, AR1, AR2, (int32_t)AR4);
}

#define picture_flags GLOBAL(uint32_t, 0x00538664u)
void picture_set_layer(uint32_t layer) {
    picture_flags = R0 = (layer & 15) << 20;
}

/* Empties all lists and stores. */
void objects_init(void) {
    be_patient = 0;
    port_call(0x004BC6B0u);                        /* and what the PC keeps for them */
    port_call(0x004BCA00u);
    fill_store(object_store, the_objects, 0, sizeof(struct object) / 4, 200);
    empty_list(world_objects, 0);
    empty_list(drawn_fe08, 0);
    empty_list(drawn_fe0c, 0);
    empty_list(drawn_fe18, 0);
    empty_list(drawn_fe10, 0);
    empty_list(drawn_fe14, 0);
    empty_list(drawn_fe1c, 0);
    empty_list(moving_objects, offsetof(struct object, moving) / 4);
    fill_store(part_store, the_parts, PART_SIBLINGS, sizeof(struct part) / 4, 450);
    fill_store(motion_store, the_motions, 0, sizeof(struct motion) / 4, 200);
    particles_init();
    object_create();
    OBJECT(AR0)->kind = 12;
    GLOBAL(ref, 0x00528A90u) = AR0;
    list_prepend(drawn_fe1c, AR0);
    GLOBAL(uint32_t, 0x005384A0u) = 0;
    GLOBAL(uint32_t, 0x00535E0Cu) = 0;
    GLOBAL(uint32_t, 0x00535EF8u) = 0;
    GLOBAL(uint32_t, 0x0053FD60u) = 0;
    GLOBAL(uint32_t, 0x00533DECu) = 0;
    GLOBAL(uint32_t, 0x004D3140u) = 0x7F000000;
    picture_set_layer(0);
}
PORT(00404f20) { objects_init(); }
PORT(004051b0) {
    GLOBAL(uint32_t, 0x00538108u) = 0;
    GLOBAL(uint32_t, 0x00538418u) = 0;
    GLOBAL(uint32_t, 0x0053871Cu) = 0;
    GLOBAL(uint32_t, 0x00535E88u) = 0;
    GLOBAL(uint32_t, 0x00538300u) = 0;
    GLOBAL(uint32_t, 0x00533C88u) = 1;
    objects_init();
}
PORT(00409280) { picture_set_layer(R0); }

/* ---- small things ---------------------------------------------------------------------------------- */

/* The arcade made less of a mess when it had no time for it. The PC always has: zero is always set. */
void never_busy(void) {
    R0 = 0;
    set_flag(ZERO, 1);
}
PORT(00405430) { never_busy(); }
PORT(00405420) { never_busy(); }
/* It is drawn with the others in the world from now on. */
void object_show_world(ref object) {
    AR0 = object;
    list_prepend(world_objects, object);
}
PORT(00406340) { object_show_world(AR0); }
void show_in_world(void) {
    uint32_t ar0 = AR0;
    object_show_world(AR6);
    AR0 = ar0;
}
PORT(004062f0) { show_in_world(); }

/* The first part is drawn in a shade, R0, from now on. */
void object_plain(void) {
    const ref motion = PART(OBJECT(AR0)->parts)->motion;
#ifdef OMK4_APART
    if (!motion) return;                           /* Mileena's sai has none, and on a Dreamcast nothing comes of that */
#endif
    struct motion *m = MOTION(motion);
    m->shade = R0;
    m->draw = R0 = 0x004B94C0u;
}
PORT(00406650) { object_plain(); }
/* The first part of object AR6 is drawn in a size of its own, which its motion says: AR0 and AR1 are the two. */
void object_sized(void) {
    AR0 = OBJECT(AR6)->parts;
    AR1 = PART(AR0)->motion;
    R0 = MOTION(AR1)->flags |= SIZED;
}
PORT(00404e50) { object_sized(); }

/* An object goes where another one is. */
void object_go_to(ref object, ref other) {
    OBJECT(object)->position = VIEW(struct object, other)->position;
    F0 = OBJECT(object)->position.z;
}
PORT(004abfd0) { object_go_to(AR6, AR4); }

/* The other fighter's object: AR0. */
ref opponent_of(ref object) {
    return AR0 = object == fighter_1 ? fighter_2 : fighter_1;
}
PORT(004ac090) { opponent_of(AR6); }

void object_stand_still(ref object) {
    OBJECT(object)->velocity = vector{0, 0, 0};
    R0 = 0;
}
PORT(004abf70) { object_stand_still(AR6); }

void object_stop_turning(ref object) {
    OBJECT(object)->spin = vector{0, 0, 0};
    R0 = 0;
}
PORT(004abfa0) { object_stop_turning(AR6); }
PORT(00404e90) { OBJECT(AR6)->position = *VIEW(struct vector, AR2 + 15); }

/* Clears two flags of every motion the object has. */
void motions_start_over(void) {
    ref at = OBJECT(AR6)->numbered;
    for (int32_t left = (int32_t)*VIEW(uint32_t, at++); left > 0; left--) {
        R0 = *VIEW(ref, at++);
        if ((int32_t)R0 > 0) {
            struct motion *m = MOTION(PART(R0)->motion);
            R0 = m->flags &= ~0x24u;
        }
    }
}

PORT(004089e0) { motions_start_over(); }

/* The height of part 4 goes to the object itself. */
void height_from_part(void) {
    struct part *p = PART(*VIEW(ref, OBJECT(AR6)->numbered + 4));
    OBJECT(AR6)->position.y = p->position.y;
    p->position.y = F0 = 0.0_f;
}
PORT(004092a0) { height_from_part(); }

/* One object, or all on a list, are not drawn any more. */
void object_unseen(void) {
    R0 = OBJECT(AR0)->flags |= HIDDEN;
    set_flag(CARRY, 0);
}
void object_seen(void) {
    OBJECT(AR0)->flags &= ~(uint32_t)HIDDEN;
    set_flag(CARRY, 0);
}
void all_unseen(ref list) {
    list_visit(list, 0x00409320u, object_unseen);
}
PORT(00409320) { object_unseen(); }
PORT(00409350) { object_seen(); }
PORT(00409380) { all_unseen(drawn_fe0c); }
PORT(004093a0) { all_unseen(drawn_fe08); }
PORT(004093c0) { all_unseen(world_objects); }
PORT(004093e0) { all_unseen(drawn_fe10); }
PORT(00409400) { all_unseen(drawn_fe18); }

/* Its last child shows the same mesh. */
PORT(0040a5f0) {
    ref child = R0 = PART(AR0)->children.last;
    if (!child) return;
    R0 = PART(AR0)->mesh;
    part_set_mesh(child, R0);
}

/* A walk that looks for the part with number R1: carry when it is found, in AR1. */
static void part_look_for(void) {
    set_flag(CARRY, 1);
    ref part = AR0;
    if (R1 == PART(part)->number) {
        AR1 = part;
        return;
    }
    R0 = PART(part)->children.last;
    if (R0) {
        R0 = 0x00408B90u;
        list_visit(part, R0, part_look_for);
        set_flag(CARRY, 1);
        if (AR1) return;
    }
    set_flag(CARRY, 0);
}
PORT(00408b90) { part_look_for(); }
