/* Tests of the port that need no game: python3 -B tools/port test
 *
 * The port works at MK4.EXE's own addresses, so this puts empty memory there. What the game would have brought along, such as
 * its tables of sines, is made here. Whether each routine does what the original does is for tools/port check to say.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "../../src/port/extras.h"
#include "../../src/port/game.h"
#include "../../src/port/install.h"
#include "../../src/port/memory.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>

static int checks, failures;
#define CHECK(what) (checks++, (what) || (failures++, printf("%s:%d: %s\n", __FILE__, __LINE__, #what)))

enum : uint32_t { CODE = 0x00401000u, CODE_END = 0x004D0000u, DATA = 0x004D3000u, DATA_END = 0x00F9F000u, FREE = 0x00700000u };

static void map(uint32_t from, uint32_t to) {
    void *at = (void *)(uintptr_t)from;
    if (mmap(at, to - from, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != at) {
        printf("no room at 0x%08X\n", (unsigned)from);
        exit(2);
    }
}
static void empty(void) { memset((void *)(uintptr_t)DATA, 0, DATA_END - DATA); }
static int near(fixed a, double b, double by) { return fabs(a.bits / 65536.0 - b) < by; }

static void test_numbers(void) {
    CHECK((0.2_f).bits == 13107);                                  /* cut off, not rounded */
    CHECK(fixed_of(-3).bits == -3 * 65536);
    CHECK((1.5_f * -2.0_f).bits == -3 * 65536);
    CHECK((fixed{-1} * fixed{1}).bits == -1);                      /* products are shifted down, so they round down */
    CHECK(fixed_whole(-0.5_f) == -1);
    CHECK((fixed{0x7FFFFFFF} + fixed{1}).bits == INT32_MIN);       /* and sums go round, as in the original */
    CHECK(times_constant(1.0_f, 0x1999).bits == 0x1999);
    CHECK(times_constant(10.0_f, 0x1999).bits != (10.0_f * fixed{0x1999}).bits);           /* wrong from a certain size on */
}

static void test_lists(void) {
    enum { WORDS = 8, LINK = 2 };
    const ref list = REF(FREE), first = list + 16;
    empty();
    list_of_all(list, first, LINK, WORDS, 5);
    const struct list *l = VIEW(struct list, list);
    CHECK(l->count == 5 && l->last == first && l->first == first + 4 * WORDS);
    int n = 0;
    for (ref o = l->first; o; o = VIEW(struct link, o + LINK)->next, n++) CHECK(o == first + (uint32_t)(4 - n) * WORDS);
    CHECK(n == 5);

    list_remove(first + 2 * WORDS, LINK);
    CHECK(l->count == 4 && VIEW(struct link, first + 3 * WORDS + LINK)->next == first + WORDS);
    list_append(list, first + 2 * WORDS);
    CHECK(l->last == first + 2 * WORDS && l->count == 5);
    list_remove(first + 4 * WORDS, LINK);
    list_prepend(list, first + 4 * WORDS);
    CHECK(l->first == first + 4 * WORDS && VIEW(struct link, l->first + LINK)->previous == 0);

    static int seen;                                               /* from the last on, until one says stop */
    seen = 0;
    FLAGS = 0;
    ref stopped = list_visit(list, 0, [] { set_flag(CARRY, ++seen == 3); });
    CHECK(seen == 3 && stopped == AR0 && stopped != 0);
    seen = 10;
    CHECK(list_visit(list, 0, [] { set_flag(CARRY, ++seen == 3); }) == 0 && seen == 15 && FLAGS & ZERO);

    const ref store = REF(FREE + 0x1000);
    store_of_all(store, store + 16, 0, WORDS, 3);
    CHECK(store_take(store) == store + 16 && store_take(store) == store + 16 + WORDS);
    store_put(store, store + 16);
    CHECK(store_take(store) == store + 16 && store_take(store) == store + 16 + 2 * WORDS);
    CHECK(store_take(store) == 0 && FLAGS & ZERO);
}

static void test_heap(void) {
    empty();
    GLOBAL(ref, 0x0053FDF0u) = REF(FREE);
    GLOBAL(ref, 0x0053FDF4u) = REF(FREE + 0x4000);
    GLOBAL(ref, 0x0053FDF8u) = REF(FREE + 0x4040);
    heap_init();
    ref a = heap_take(100), b = heap_take(3), c = heap_take(500);
    CHECK(a && b > a + 100 && c >= b + 4);
    heap_give(b);
    heap_give(a);
    heap_give(c);
    CHECK(heap_take(2000) == a);                                   /* all joined again */
    CHECK(heap_take(2000) == 0 && FLAGS & ZERO);
}

static void test_processes(void) {
    empty();
    R4 = 77;
    AR6 = 1234;
    process_start(0x00410000u, 5);
    const ref one = AR0;
    process_start(0x00420000u, 6);
    const ref two = AR0;
    CHECK(one && two && VIEW(struct process, one)->next == ADDRESS(two));
    CHECK(VIEW(struct process, two)->r4 == 77 && VIEW(struct process, two)->ar6 == 1234 && VIEW(struct process, two)->routine == 0x00420000u);
    process_find_id(6);
    CHECK(AR0 == two && FLAGS & CARRY);
    process_replace(0x00430000u, 5);                               /* in the place of the first, but later in the order */
    CHECK(AR0 == one && VIEW(struct process, two)->next == ADDRESS(one) && VIEW(struct process, one)->routine == 0x00430000u);

    AR7 = one;                                                     /* the running one: a call that takes several frames */
    LEAVE = 0;
    process_call([] { process_sleep(3, 0x00440000u, 2); }, 0x00430000u, 7);
    CHECK(LEAVE && SELF->routine == 0x00440000u && AR2 == 3 && step_now() == 2 && step_now() == 0);
    CHECK(*VIEW(uint32_t, SELF->stack - 1) == 0x07430000u);

    int made = 2;
    for (process_start(0x00410000u, 9); AR0; process_start(0x00410000u, 9)) made++;
    CHECK(made == 64 && FLAGS & CARRY && FLAGS & ZERO);
    process_kill_all_of(9);
    process_find_id(9);
    CHECK(AR0 == 0 && GLOBAL(int32_t, 0x0053FDE4u) == 2);
    process_kill_others();
    CHECK(GLOBAL(int32_t, 0x0053FDE4u) == 1);
    process_end();
    CHECK(SELF->running == -1 && LEAVE);
}

static void test_chance(void) {
    empty();
    GLOBAL(uint32_t, 0x004D3104u) = 0x12345678u;
    int often = 0;
    for (int i = 0; i < 20000; i++) {
        CHECK(random_below(7) < 7);
        often += random_chance(250);
        fixed around = random_around(0.5_f);
        CHECK(around >= -0.5_f && around <= 0.5_f);
        CHECK(!random_chance(0));
    }
    CHECK(often > 4700 && often < 5300);
}

static void test_vectors(void) {
    const double pi = acos(-1.0);
    empty();
    fixed *sines = &GLOBAL(fixed, FREE), *tangents = sines + 4096, *octants = tangents + 1024;
    for (int i = 0; i < 2560; i++) sines[i] = {(int32_t)lround(sin(i * pi / 1024) * 65536)};
    for (int i = 0; i <= 512; i++) tangents[i] = {(int32_t)lround(atan(i / 512.0) * 65536)};
    const double turns[8][2] = {{-1, 0.5}, {1, 0}, {1, 1.5}, {-1, 2}, {1, 0.5}, {-1, 1}, {-1, 1.5}, {1, 1}};
    for (int i = 0; i < 8; i++) octants[2 * i] = {(int32_t)turns[i][0]}, octants[2 * i + 1] = {(int32_t)lround(turns[i][1] * pi * 65536)};
    GLOBAL(fixed, 0x004D3318u) = {(int32_t)lround(1024 / pi * 65536)};
    GLOBAL(ref, 0x0053FFA8u) = GLOBAL(ref, 0x0053FFACu) = REF(FREE);
    GLOBAL(ref, 0x0053FFB0u) = REF(FREE) + 4096;
    GLOBAL(ref, 0x0053FFB4u) = REF(FREE) + 4096 + 1024;
    GLOBAL(ref, 0x0053FF20u) = REF(FREE) + 6000;

    CHECK(near(angle_wrap(-0.5_f), 2 * pi - 0.5, 0.001) && near(angle_wrap(7.0_f), 7 - 2 * pi, 0.001));
    for (int i = 0; i < 360; i++) {
        double a = i * pi / 180;
        fixed angle = {(int32_t)lround(a * 65536)};
        CHECK(near(sine_of(angle), sin(a), 0.004) && near(cosine_of(angle), cos(a), 0.004));
        double found = direction_of({(int32_t)lround(sin(a) * 3 * 65536)}, {(int32_t)lround(cos(a) * 3 * 65536)}).bits / 65536.0;
        CHECK(fabs(remainder(found - a, 2 * pi)) < 0.004);         /* 0 along the second, a quarter turn along the first */
    }

    const ref out = REF(FREE) + 7000, angles = out + 16, v = angles + 4, to = v + 4;
    for (int i = 0; i < 200; i++) {                                /* turning keeps lengths and right angles */
        fixed *a = &VECTOR(angles)->x;
        for (int k = 0; k < 3; k++) a[k] = {(int32_t)lround(fmod(i * (k + 1.7), 2 * pi) * 65536)};
        rotation_from_angles(out, angles);
        const fixed *m = VIEW(struct rotation, out)->m;
        for (int p = 0; p < 3; p++)
            for (int q = 0; q < 3; q++) CHECK(near(m[3 * p] * m[3 * q] + m[3 * p + 1] * m[3 * q + 1] + m[3 * p + 2] * m[3 * q + 2], p == q, 0.01));
        *VECTOR(v) = {3.0_f, 0.0_f, 4.0_f};
        rotate(to, out, v);
        const struct vector *t = VIEW(struct vector, to);
        CHECK(near(root_of(t->x * t->x + t->y * t->y + t->z * t->z), 5, 0.05));
    }
    CHECK(near(divide_of(1.0_f, 3.0_f), 1 / 3.0, 0.0001) && divide_of(1.0_f, 0.0_f) == 0.0_f && near(inverse_of(4.0_f), 0.25, 0.0001));
}

/* The jumps in the game's code, and the way from there to the port and back. */
static void test_installing(void) {
    empty();
    memset((void *)(uintptr_t)CODE, 0xCC, CODE_END - CODE);
    port_install(mmap(NULL, port_stubs_size(), PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    int routines = 0;
    for (const replacement *r = replacement::first; r; r = r->next, routines++) {
        CHECK(r->address >= CODE && r->address < CODE_END && r->address % 16 == 0);
        CHECK(GLOBAL(uint8_t, r->address) == 0xE9);
        for (uint32_t i = 5; i < 16; i++) CHECK(GLOBAL(uint8_t, r->address + i) == 0xCC);
    }
    CHECK(routines > 1500 && port_stubs_size() == 16 * (size_t)routines);

    ((void (*)(uint32_t, uint32_t))(uintptr_t)0x0049CB30u)(0x00410000u, 42);               /* starts a process */
    CHECK(AR0 && VIEW(struct process, AR0)->id == 42 && VIEW(struct process, AR0)->routine == 0x00410000u);
    ref made = AR0;
    R0 = 42;
    port_call(0x0049CB80u);                                        /* finds it by its id */
    CHECK(AR0 == made && FLAGS & CARRY);
}

/* What the arcade had and the PC version leaves out, with the switch off and on. After the routines have been installed. */
static void test_arcade(void) {
    const ref part = REF(FREE), spare_ones = REF(0x00535EA4u), he = REF(FREE + 0x1000);
    auto chain = [](ref first) {
        int n = 0;
        for (; first; first = VIEW(struct particle, first)->next) n++;
        return n;
    };
    auto running = [](uint32_t id) {
        int n = 0;
        for (uint32_t p = GLOBAL(uint32_t, 0x00528ABCu); p; p = GLOBAL(struct process, p).next) n += GLOBAL(struct process, p).id == id;
        return n;
    };
    for (uint32_t on = 0; on < 2; on++) {
        empty();
        extras.arcade = on;
        scratch_a = REF(FREE + 0x2000);
        particles_init();
        CHECK(chain(*VIEW(ref, spare_ones)) == (on ? 800 : 400));
        part_add_half(part, 7);
        CHECK(chain(PART(part)->particles) == (on ? 7 : 3) && chain(*VIEW(ref, spare_ones)) == (on ? 793 : 397));
        part_free_particles(part);
        CHECK(chain(*VIEW(ref, spare_ones)) == (on ? 800 : 400));

        R4 = 5;
        arcade_prison();                                           /* steam, and a lantern for each of the two */
        CHECK(running(128) == (on ? 1 : 0) && running(131) == (on ? 2 : 0) && R4 == 5);
        blood_is_on = 1;
        AR6 = he;                                                  /* he bursts */
        arcade_organs();
        CHECK(running(192) == (on ? 2 : 0));
        blood_is_on = 0;
        arcade_organs();
        CHECK(running(192) == (on ? 2 : 0));

        GLOBAL(uint32_t, 0x005414D0u) = 200;                       /* all_light: how bright a part is drawn */
        GLOBAL(uint32_t, 0x00AB2D2Cu) = 256;
        MOTION(he)->shade = 64;
        part_shade(he);
        CHECK(GLOBAL(uint32_t, 0x00AB2D20u) == (on ? 64u : 200u));
    }

    process_kill_all_of(131);                                      /* four seconds, twenty puffs, and an end */
    process_kill_all_of(192);
    AR7 = REF(GLOBAL(uint32_t, 0x00528ABCu));
    LEAVE = 0;
    port_call(SELF->routine);
    CHECK(LEAVE && AR2 == 240 && SELF->step == 1);
    LEAVE = 0;
    port_call(SELF->routine);
    CHECK(LEAVE && AR2 == 15 && AR4 == 20);
    LEAVE = 0;
    round_winner = 1;
    port_call(SELF->routine);
    CHECK(SELF->running == -1);
    extras.arcade = 0;
}

int main(void) {
    map(CODE, CODE_END);
    map(DATA, DATA_END);
    map(0x00FA0000u, 0x00FA7000u);                                 /* where the engine has some more particles */
    test_numbers();
    test_lists();
    test_heap();
    test_processes();
    test_chance();
    test_vectors();
    test_installing();
    test_arcade();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
