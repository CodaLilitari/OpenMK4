/* Lists of the game's objects.
 *
 * An object can be on several lists at once. Each list has its own link somewhere in the object, and says in its head
 * how many words from the object's start that is.
 *
 * The routines leave R0 as the original's do where something may read it afterwards.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

/* ---- lists that can be walked both ways -------------------------------------------------------- */

/* Makes a list of every object in an array. The last one in memory is the first on the list. */
void list_of_all(ref at, ref object, uint32_t link, uint32_t words, int32_t count) {
    struct list *list = EDIT(struct list, at);
    *list = {0, 0, link, count};
    set_flag(ZERO, count == 0);
    if (!count) return;

    list->last = object;
    EDIT(struct link, object + link)->next = 0;
    for (int32_t left = count - 1; left > 0; left--) {
        EDIT(struct link, object + link)->previous = object + words;
        EDIT(struct link, object + link)->list = at;
        EDIT(struct link, object + words + link)->next = object;
        object += words;
    }
    EDIT(struct link, object + link)->previous = 0;
    EDIT(struct link, object + link)->list = at;
    list->first = object;
}

/* There is no list 0. MK4.EXE stops when something is put on it, and that can happen: when somebody who is bursting turns into Raiden,
 * whose sparks then look for limbs that have just flown off. The engine leaves the thing on no list. */
#ifdef OMK4_APART
static bool no_list(ref at) { return !at; }
#else
static bool no_list(ref) { return false; }
#endif

void list_append(ref at, ref object) {
    if (no_list(at)) return;
    struct list *list = EDIT(struct list, at);
    R0 = list->last;
    *EDIT(struct link, object + list->link) = link{list->last, at, 0};
    if (list->last) EDIT(struct link, list->last + list->link)->next = object;
    else list->first = object;
    list->last = object;
    list->count++;
}

void list_prepend(ref at, ref object) {
    if (no_list(at)) return;
    struct list *list = EDIT(struct list, at);
    struct link *link = EDIT(struct link, object + list->link);
    link->list = at;
    link->previous = 0;
    R0 = link->next = list->first;
    if (list->first) EDIT(struct link, list->first + list->link)->previous = object;
    else list->last = object;
    list->first = object;
    list->count++;
}

/* Takes an object off the list it is on by that link. */
void list_remove(ref object, uint32_t to_link) {
    struct link *link = EDIT(struct link, object + to_link);
    struct list *list = EDIT(struct list, link->list);
    if (link->next) EDIT(struct link, link->next + to_link)->previous = link->previous;
    else list->last = link->previous;
    if (link->previous) EDIT(struct link, link->previous + to_link)->next = link->next;
    else list->first = link->next;
    list->count--;
    *link = {};
    R0 = 0;
}

/* Calls a routine for each object, from the last to the first, with the object in AR0. A routine that returns with
 * carry set stops the walk. AR0 is the object it stopped at, or 0 with zero set. */
static ref walk(ref at, uint32_t routine, void (*visit)(void)) {
    ref object = VIEW(struct list, at)->last;
    uint32_t link = VIEW(struct list, at)->link;
    while (object) {
        ref before = VIEW(struct link, object + link)->previous;
        AR0 = object;
        R0 = routine;
        if (visit) visit();
        else port_call(routine);
        if (LEAVE) return object;
        if (FLAGS & CARRY) break;
        object = before;
    }
    if (!object) R0 = 0;
    AR0 = object;
    set_flag(ZERO, object == 0);
    return object;
}
ref list_each(ref at, uint32_t routine) { return walk(at, routine, NULL); }

/* The same with a routine that the port has. Its address is what the original leaves in R0. */
ref list_visit(ref at, uint32_t routine, void (*visit)(void)) { return walk(at, routine, visit); }

/* ---- stores of spare objects: used from the front only -------------------------------------------- */

void store_of_all(ref at, ref object, uint32_t link, uint32_t words, int32_t count) {
    struct store *store = EDIT(struct store, at);
    *store = {0, link, count};
    if (!count) return;

    store->first = object;
    for (int32_t left = count - 1; left > 0; left--) {
        *EDIT(struct spare, object + link) = spare{object + words, at};
        object += words;
    }
    *EDIT(struct spare, object + link) = spare{0, at};
}

void store_put(ref at, ref object) {
    struct store *store = EDIT(struct store, at);
    R0 = store->first;
    *EDIT(struct spare, object + store->link) = spare{store->first, at};
    store->first = object;
    store->count++;
}

/* Gives 0, with zero set, if the store is empty. Its count is not lowered. */
ref store_take(ref at) {
    struct store *store = EDIT(struct store, at);
    ref object = store->first;
    set_flag(ZERO, object == 0);
    if (object) {
        struct spare *spare = EDIT(struct spare, object + store->link);
        store->first = spare->next;
        *spare = {};
    }
    AR0 = R0 = object;
    return object;
}

PORT(00409740) { list_of_all(AR3, AR0, AR1, AR2, (int32_t)AR4); }
PORT(00409870)    { list_append(AR1, AR0); }
PORT(00409970)    { list_prepend(AR1, AR0); }
PORT(00409aa0)    { list_remove(AR0, AR1); }
PORT(004ab310) { store_of_all(AR3, AR0, AR1, AR2, (int32_t)AR4); }
PORT(004ab3d0)    { store_put(AR1, AR0); }
PORT(004ab4a0)    { store_take(AR0); }
