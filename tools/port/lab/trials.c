/* Calls the game makes seldom, or not at all in a recorded fight, are made here.
 *
 * Trials: routines are called on what is there in a fight: a fighter and his process, objects, parts, animations and small
 * numbers. A routine with code that no comparison has reached yet gets more of them, with other values in the variables
 * and fields it uses (analyse.py has found out which), and what leads to new code is kept and built upon.
 *
 * Moves: one of the two begins a move or takes a blow, and the game's logic runs on from there for a while.
 *
 * After each the memory is put back, so the fight is the same as without them.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "check.h"

#include <stdlib.h>
#include <string.h>

/* An address of the game's, counted in bytes; a pointer in its memory counts words. */
#define AR(n)      (0x53FFC4u + 4u * (n))          /* the arcade's registers: AR7 the process, AR6 mostly its object */
#define R(n)       (0x53FFECu + 4u * (n))
#define FIGHTERS   0x5360D8u
#define PROCESSES  0x535FB8u                       /* theirs, in the same order */
#define RUN_LIST   0x528ABCu                       /* the address of the first process that runs. In it, at E4, is the next one's */
#define LEAVES     0x53FDECu                       /* set when a process gives up the CPU */
#define LISTS      0x53FE04u                       /* the first object of each of seven lists */
#define WEAPONS    0x541180u                       /* a list of what each is; its first word is the kind of the object */
#define NEAR_BY    0x533D70u                       /* the first in the list of weapons that lie about */
enum { WEAPON_COUNT = 38 };
#define SCENES_GET_READY 0x41FCF0u                 /* what a fatality begins with: it puts addresses into the scenes' tables */
#define TAKES_WEAPON     0x4930D0u                 /* a fighter takes out his weapon */

static uint32_t word(uint32_t pointer) {           /* 0 if it is no pointer */
    uint32_t a = pointer << 2;
    return pointer && ((a >= 0x4D0000 && a < DATA_END) || (a >= HEAP_START && a < HEAP_END)) ? WORD(a) : 0;
}
static int is_code(uint32_t v) { return v >= TEXT_START && v < TEXT_END; }
static int points_into_data(uint32_t v) { return v << 2 >= DATA_START && v << 2 < DATA_END; }

/* ---- what is known of each routine ------------------------------------------------------------------------------- */

struct poke { uint32_t address, value; };
struct start { int count; struct poke poke[64]; };             /* the changes a trial begins with */
struct fact {
    struct routine *routine;
    int blocks, variables, fields, numbers, compared, cases, starts;       /* cases: of its switch, which goes by the process's step */
    uint32_t *block, *length;                      /* stretches of code without a jump, and how many instructions they have */
    uint32_t *variable, *field, *number;           /* a field: the register above, the distance from it in bytes below */
    uint32_t *what, *with;                         /* what it compares with which number: a variable, or how far a field is from the start */
    struct start *start;                           /* trials that led to new code */
};
static struct fact *facts;
static int fact_count;

/* The first byte of each stretch is a breakpoint until a comparison has run through it. */
static uint8_t *seen, *planted, *first_byte;       /* for each address of the program's code */
struct addresses { int count; uint32_t at[65536]; };
static struct addresses fresh, replant;

static void add(struct addresses *list, uint32_t a) { if (list->count < 65536) list->at[list->count++] = a; }
static void plant(uint32_t a) {
    if (planted[a - TEXT_START]) return;
    first_byte[a - TEXT_START] = *(const uint8_t *)(uintptr_t)(a + MIRROR);
    change_mirror(a, 0xCC);
    planted[a - TEXT_START] = 1;
}
int trap_hit(uint32_t eip) {
    uint32_t a = eip - 1 - MIRROR;
    if (!is_code(a) || !planted || !planted[a - TEXT_START]) return 0;
    change_mirror(a, first_byte[a - TEXT_START]);
    planted[a - TEXT_START] = 0;
    add(comparing_now() ? &fresh : &replant, a);   /* outside of a comparison it does not count, and comes back */
    return 1;
}
int fresh_after(int counted) {
    int n = fresh.count;
    for (int i = 0; i < n; i++) {
        if (counted) seen[fresh.at[i] - TEXT_START] = 1;
        else plant(fresh.at[i]);
    }
    fresh.count = 0;
    return counted ? n : 0;
}

static uint32_t *read_numbers(FILE *f, int count) {
    uint32_t *list = malloc(4u * (size_t)(count + 1));
    for (int i = 0; i < count; i++) if (fscanf(f, "%x", &list[i]) != 1) fail("routines.txt is damaged");
    return list;
}
void trials_read(FILE *f) {
    unsigned address;
    struct fact x = {0};
    seen = calloc(1, TEXT_END - TEXT_START);
    planted = calloc(1, TEXT_END - TEXT_START);
    first_byte = calloc(1, TEXT_END - TEXT_START);
    facts = calloc((size_t)routine_count, sizeof *facts);
    while (fscanf(f, "%x %d %d %d %d %d %d", &address, &x.blocks, &x.variables, &x.fields, &x.numbers, &x.compared, &x.cases) == 7) {
        x.block = read_numbers(f, x.blocks);
        x.length = read_numbers(f, x.blocks);
        x.variable = read_numbers(f, x.variables);
        x.field = read_numbers(f, x.fields);
        x.number = read_numbers(f, x.numbers);
        x.what = read_numbers(f, x.compared);
        x.with = read_numbers(f, x.compared);
        x.routine = routine_at(address);
        if (!x.routine) continue;
        facts[fact_count++] = x;
        for (int i = 0; i < x.blocks; i++) plant(x.block[i]);
    }
}
static int unseen_block(const struct fact *x) {
    for (int b = 0; b < x->blocks; b++) if (!seen[x->block[b] - TEXT_START]) return 1;
    return 0;
}

void trials_report(const char *path) {
    uint32_t all = 0, ran = 0;
    int untouched = 0;
    FILE *f = path ? fopen(path, "w") : NULL;
    for (int i = 0; i < fact_count; i++) {
        const struct fact *x = &facts[i];
        uint32_t left = 0, whole = 0;
        for (int b = 0; b < x->blocks; b++) {
            whole += x->length[b];
            if (!seen[x->block[b] - TEXT_START]) left += x->length[b];
        }
        all += whole;
        ran += whole - left;
        untouched += left == whole;
        if (f && left) {
            fprintf(f, "%06x\t%u\t%u\t", x->routine->address, left, whole);
            for (int b = 0; b < x->blocks; b++) if (!seen[x->block[b] - TEXT_START]) fprintf(f, " %x", x->block[b]);
            fprintf(f, "\n");
        }
    }
    if (f) fclose(f);
    printf("%u of %u instructions of the originals ran in a comparison (%.1f%%); %d routines not at all\n", ran, all, all ? 100.0 * ran / all : 0, untouched);
}

/* ---- things to call a routine with --------------------------------------------------------------------------------------- */

static struct start now;
static void poke(uint32_t address, uint32_t value) {
    /* Now and then a call with nonsense writes over what is noted here, too. */
    if (!((address >= DATA_START && address < DATA_END) || (address >= HEAP_START && address < HEAP_END))) return;
    if (now.count < 64) now.poke[now.count++] = (struct poke){address, value};
    WORD(address) = value;
}
enum { SPARE = 512 };
static uint32_t spare_words;                       /* a pointer to that many words that nothing else uses, with numbers in them */

static uint32_t some_object(void) {
    static uint32_t objects[2800];
    uint32_t n = 0;
    for (uint32_t list = LISTS; list < LISTS + 7 * 4; list += 4)
        for (uint32_t o = word(WORD(list)), k = 0; o && k < 400; o = word(o), k++) objects[n++] = o;
    return n ? objects[dice() % n] : 0;
}
static uint32_t some_pointer(void) {
    uint32_t object = some_object(), side = dice() & 4u, part = word(object + 6), found = 0;
    while (part && dice() & 1u && word(part + 4)) part = word(part + 4);
    switch (dice() & 7u) {
    case 0: found = word(object + 9); break;       /* its animation */
    case 1: found = word(object + 14); break;      /* its model */
    case 2: found = WORD(FIGHTERS + side); break;
    case 3: found = WORD(PROCESSES + side); break;
    case 4: found = dice() & 1u ? word(object + 7) : spare_words + 64 * (dice() & 7u); break;          /* its table of parts, on the heap */
    case 5: case 6: found = part; break;
    }
    return found ? found : object;
}
static uint32_t some_weapon(void) { return WORD(WEAPONS + 4 * (dice() % WEAPON_COUNT)); }
static uint32_t some_burst(void) {                 /* the descriptions of the game's bursts of particles */
    static const uint32_t bursts[] = {0x4D3C20, 0x4D3C38, 0x4D3D80, 0x4D40B8, 0x4D41D8, 0x4D42A8, 0x4D4478, 0x4D4590, 0x4D4908, 0x4D4C50,
                                      0x4D4C58, 0x4D69D0, 0x4EA220, 0x4EA270, 0x4EA2C0, 0x4EA310, 0x4EA360, 0x4EA3B0, 0x540058, 0x540068};
    return bursts[dice() % (sizeof bursts / sizeof *bursts)] >> 2;
}
static uint32_t some_test(void) {                  /* one of the game's own: is he in the air, does he hold block down */
    static const uint32_t tests[] = {0x48EB90, 0x48ECE0, 0x48EF80, 0x48F340};
    return tests[dice() % (sizeof tests / sizeof *tests)];
}
static uint32_t a_number(void) {                   /* with a fraction, or not */
    switch (dice() % 5u) {
    case 0: return dice() % 20u;
    case 1: return (dice() % 20u) << 16;
    case 2: return (uint32_t)((int32_t)dice() >> 12);
    case 3: return (uint32_t)((int32_t)dice() >> 16);
    default: return 0;
    }
}

static void weapon_at_his_feet(uint32_t fighter) {
    uint32_t object = some_object();
    if (!object || object == WORD(FIGHTERS) || object == WORD(FIGHTERS + 4)) return;
    poke((object + 12) << 2, 96u + dice() % 16u);              /* its kind */
    for (uint32_t w = 27; w < 30; w++) poke((object + w) << 2, 0);         /* it lies still */
    for (uint32_t w = 21; w < 24; w += 2) poke((object + w) << 2, word(fighter + w) + dice() % 0xE000u);
    poke(NEAR_BY, object);
}
/* One of them in the air, or the two close to each other, which is what many moves begin with. */
static void other_places(uint32_t fighter, uint32_t opponent) {
    if (dice() % 4u == 0) poke((fighter + 22) << 2, (uint32_t)((int32_t)dice() >> 14));    /* up to 2.0 up or down */
    if (dice() % 4u == 0) poke((opponent + 22) << 2, (uint32_t)((int32_t)dice() >> 14));
    if (dice() % 4u) return;
    for (uint32_t w = 21; w < 24; w += 2) poke((opponent + w) << 2, word(fighter + w) + (uint32_t)((int32_t)dice() >> 14));
}
/* A little script to go on in: what the first command may ask for, and then one that waits. */
enum { WAITS_FROM = SPARE - 12 };                  /* where in the spare words the latter is; trials_now has put it there */
static void in_a_script(uint32_t process) {
    uint32_t script = spare_words + WAITS_FROM;
    for (uint32_t i = 1 + dice() % 2u; i; i--) {
        uint32_t what = 0;
        switch (dice() % 5u) {
        case 0: what = script; break;              /* somewhere to go on */
        case 1: what = some_test(); break;         /* something to call */
        case 2: what = word(some_object() + 9); break;                     /* an animation */
        case 3: what = dice() % 24u; break;
        case 4: what = some_pointer(); break;
        }
        poke((script - i) << 2, what);
    }
    poke(process + 0x48, script - 2);
}
/* As in a scene at the end of a fight: its processes know both fighters, and keep them and other things in their own words. */
static void in_a_scene(uint32_t process) {
    uint32_t side = dice() & 4u, one = WORD(FIGHTERS + side), other = WORD(FIGHTERS + 4 - side);
    poke(AR(4), one);
    poke(AR(5), other);
    if (dice() & 3u) poke(AR(6), dice() & 1u ? one : other);
    for (uint32_t d = 0x4C; d < 0x78; d += 4) {
        uint32_t what = some_object();
        if (dice() & 1u) what = d == 0x64 ? one : d == 0x68 ? other : dice() & 1u ? one : other;
        if (dice() % 4u) poke(process + d, what);
    }
}
/* Variables that some routines go by, and how many values each can have. */
struct choice { uint32_t address, count; };
#define CHOICES(list) make_choices(list, sizeof (list) / sizeof *(list))
static void make_choices(const struct choice *list, unsigned count) {
    for (unsigned i = 0; i < count; i++) if (dice() & 1u) poke(list[i].address, dice() % list[i].count);
}

/* While the characters are being chosen there are no fighters yet, but a board with portraits, frames that go from place to
 * place, and some variables for each player. */
enum { PHASE = 0x528A44, CHOOSING = 3, BOARD_FROM = 0x49DE90, BOARD_TO = 0x4A1AA0 };
static int is_of_the_board(uint32_t routine) { return routine >= BOARD_FROM && routine < BOARD_TO; }
int someone_chooses(void) { return WORD(PHASE) == CHOOSING && !WORD(FIGHTERS) && WORD(RUN_LIST); }
static void at_the_board(void) {
    static const struct choice variables[] = {     /* mostly one for each player */
        {0x535F08, 19}, {0x535E10, 19}, {0x53FD08, 2}, {0x535E28, 2}, {0x53FD54, 2}, {0x538268, 2}, {0x53813C, 2}, {0x5382D4, 2},
        {0x538388, 3}, {0x535E08, 3}, {0x53FE44, 5}, {0x53FE48, 5}, {0x538694, 16}, {0x536028, 16}, {0x53FF84, 2}, {0x536064, 12},
        {0x536010, 2}, {0x538340, 2}, {0x5416A4, 2}, {0x5416A8, 2}, {0x5416AC, 2}, {0x5416B0, 2}};
    CHOICES(variables);
    for (uint32_t a = 0x4D30A4; a < 0x4D30B4; a += 4) if (dice() & 1u) poke(a, dice());        /* the buttons */
    if (dice() & 1u) poke(PHASE, CHOOSING);
    if (dice() & 1u) poke((WORD(AR(7)) << 2) + 0x0C, (uint32_t[]){21, 22, 559, 560, 568, 569, 573, 574, 578, 579, 594, 595}[dice() % 12u]);
}
static void without_fighters(uint32_t steps) {
    uint32_t process = WORD(RUN_LIST);
    while (dice() & 3u && WORD(process + 0xE4)) process = WORD(process + 0xE4);
    poke(AR(7), process >> 2);
    for (uint32_t r = 0; r < 7; r++) poke(AR(r), dice() % 3u ? some_object() : dice() % 3u);
    for (uint32_t r = 0; r < 8; r++) poke(R(r), dice() % 3u ? dice() % 20u : a_number());
    poke(process + 0x84, steps ? dice() % steps : dice() & 1u ? 0 : dice() % 5u);
}
/* After a match the loser falls down a shaft: its walls are on a list, and he and the ground are found by their kinds. */
enum { AFTER_FROM = 0x42D230, AFTER_TO = 0x42F830, WALLS = 0x53FF3C };
static void a_kind(uint32_t kind) {                /* some object is of this one */
    uint32_t object = some_object();
    if (object) poke((object + 12) << 2, kind);
}
static void after_a_match(void) {
    static const struct choice variables[] = {
        {0x535F14, 3}, {0x538298, 3}, {0x538388, 2}, {0x535E08, 2}, {0x541514, 3}, {0x5414E4, 3}, {0x528A3C, 3}, {0x53FD58, 2},
        {0x535F0C, 2}, {0x53841C, 2}, {0x533D60, 2}, {0x535EC8, 18}, {0x536060, 18}, {0x541694, 2}, {0x5414E8, 2}, {0x541510, 3},
        {0x5414EC, 2}, {0x538340, 9}, {0x5417B4, 2}, {0x541690, 2}, {0x5414DC, 2}, {0x538360, 5}, {0x538680, 5}, {PHASE, 13}};
    static const uint32_t kinds[] = {568, 569, 570, 571, 572, 616};
    uint32_t walls = WORD(WALLS), count = dice() % 4u, he = WORD(AR(6)), animation = word(he + 9);
    CHOICES(variables);
    if (dice() & 1u) {                             /* mostly nothing but a match against the computer */
        poke(0x5417B4, 0);
        poke(0x541690, 0);
        poke(0x5414DC, 0);
    }
    for (uint32_t i = 0; i < count; i++) poke((walls + i) << 2, some_object());
    poke((walls + count) << 2, 0);
    for (unsigned i = 0; i < sizeof kinds / sizeof *kinds; i++) if (dice() & 1u) a_kind(kinds[i]);
    if (dice() & 1u) poke(AR(4), dice() & 1u ? some_object() : 1);
    if (dice() & 1u) poke(AR(5), 1 + (dice() & 1u));
    if (dice() & 1u) poke(AR(0), walls ? word(walls) : 0);
    if (dice() & 1u && animation) poke((he + 10) << 2, word(animation + 1) - 1);            /* his last picture */
}
/* The ladder: a tower's highest block is found by its kind, and each block has the next one's object. */
enum { LADDER_FROM = 0x461C90, LADDER_TO = 0x4647F0, TOWERS = 0x53FF38, TOWER = 0x53FF30, TURNED = 0x53FF34, FACE = 621 };
static void on_a_ladder(void) {
    static const struct choice variables[] = {
        {0x53FF30, 5}, {0x538340, 8}, {0x535EF4, 2}, {0x5386B4, 2}, {0x5382D0, 2}, {0x535EA8, 2}, {0x538388, 2}, {0x535E08, 2},
        {0x5414EC, 2}, {0x541510, 3}, {0x538360, 5}, {0x538680, 5}, {0x535EC8, 18}, {0x536060, 18}};
    CHOICES(variables);
    if (dice() & 3u) poke(PHASE, 9);
    uint32_t block = 0, tower = WORD(TOWER) % 5u;
    for (uint32_t i = dice() % 4u; i; i--) {
        uint32_t object = some_object();
        if (!object || object == block) break;
        poke((object + 16) << 2, block);
        block = object;
    }
    if (block) poke((block + 12) << 2, WORD((WORD(TOWERS) + 4 * tower) << 2));
    if (dice() & 1u) a_kind(FACE);
    if (dice() & 1u) poke((WORD(TURNED) + tower) << 2, dice() & 3u);
    if (dice() & 1u) poke(AR(4), 1 + dice() % 3u);
    if (dice() & 1u) poke(AR(5), dice() & 1u ? block : 1);
}
static void give_registers(uint32_t steps) {
    uint32_t side = dice() & 4u, object = WORD(FIGHTERS + side), process = WORD(PROCESSES + side), other = word(process + 15);
    if (someone_chooses()) without_fighters(steps);
    if (!process || !object) return;
    poke(AR(7), process);
    poke(AR(6), dice() % 5u ? object : some_object());
    for (uint32_t r = 0; r < 6; r++) poke(AR(r), dice() % 8u ? some_pointer() : dice() % 8u);
    for (uint32_t r = 0; r < 8; r++) poke(R(r), dice() % 3u ? dice() % 16u : a_number());
    if (dice() % 12u == 0) poke(AR(dice() & 1u), some_test());
    if (dice() % 12u == 0) poke(R(4), some_weapon());
    process <<= 2;
    poke(process + 0x84, steps ? dice() % steps : dice() & 1u ? 0 : dice() % 5u);          /* its step */
    if (dice() % 6u == 0) poke(process + 0x30, some_weapon());             /* in his hand */
    if (dice() % 6u == 0 && other) poke((other << 2) + 0x30, some_weapon());               /* in the other's */
    if (dice() % 6u == 0) weapon_at_his_feet(object);
    other_places(object, WORD(FIGHTERS + 4 - side));
    if (dice() % 12u == 0) poke(AR(5), some_burst());
    if (dice() % 12u == 0) poke(AR(1), word(some_burst()) & 0xFFFFFF);
    if (dice() % 3u == 0) in_a_script(process);
    if (dice() % 3u == 0) in_a_scene(process);
    if (dice() & 1u) {                             /* and somewhere to go back to */
        poke(process + 0x88, 0x4314E0);
        poke(process + 0x04, (process + 0x8C) >> 2);
    }
}

/* A word that holds a routine's address keeps it, or gets another that this routine knows. */
static uint32_t another_value(const struct fact *x, uint32_t old) {
    uint32_t known = x->numbers ? x->number[dice() % (uint32_t)x->numbers] : 1u + dice() % 12u;
    if (is_code(old)) return is_code(known) ? known : old;
    switch (dice() % 9u) {
    case 0: return 0;
    case 1: return old + 1;
    case 2: return old - 1;
    case 3: return dice() % 24u;
    case 4: return a_number();
    case 5: return old ^ 1u << dice() % 17u;
    case 6: return 0u - old;
    default: return !x->numbers || is_code(known) || dice() & 1u ? known : known + dice() % 3u - 1u;
    }
}
/* Links and pointers that hold the game's lists together are left alone. (Words that the game never changes, such as the
 * pointers to its lists and tables, are not among the variables that analyse.py has written down.) */
static int may_change_variable(uint32_t a) { return a - FIGHTERS >= 8 && a - PROCESSES >= 8 && a != RUN_LIST; }
static int may_change_field(uint32_t structure, uint32_t d) {
    if (structure - spare_words < SPARE) return 1;
    if (!points_into_data(structure)) return 0;
    if (structure == WORD(PROCESSES) || structure == WORD(PROCESSES + 4))                  /* 0x48 is its place in its script: */
        return d >= 0x10 && !(d >= 0x24 && d < 0x30) && d != 0x48 && d < 0x88;             /* elsewhere there are no commands */
    return d >= 0x24 && d != 0x38;                 /* most likely an object */
}
/* The process, its object, those of the other one, or whatever a register points to. */
static uint32_t some_structure(uint32_t r) {
    if (dice() & 1u) return WORD(AR(r));
    return WORD((dice() & 1u ? FIGHTERS : PROCESSES) + (dice() & 4u));
}
static void change_variable(const struct fact *x, uint32_t a) {
    uint32_t old = WORD(a);
    if (!may_change_variable(a)) return;
    if (a >= AR(0) && a < AR(6)) poke(a, some_pointer());
    else poke(a, points_into_data(old) && dice() % 4u ? some_pointer() : another_value(x, old));
}
static void change_field(const struct fact *x, uint32_t structure, uint32_t d) {
    if (!may_change_field(structure, d)) return;
    uint32_t old = WORD((structure << 2) + d);
    poke((structure << 2) + d, points_into_data(old) && old > 0x10000 && dice() % 4u ? some_pointer() : another_value(x, old));
}
/* Exactly what the routine asks for, or one more or less. */
static void what_it_asks_for(uint32_t what, uint32_t number) {
    if (dice() % 4u == 0) number += dice() % 3u - 1u;
    if (what >= 0x200) {
        if (may_change_variable(what)) poke(what, number);
    } else {
        uint32_t structure = some_structure(dice() % 8u);
        if (may_change_field(structure, what)) poke((structure << 2) + what, number);
    }
}
static void other_values(const struct fact *x) {
    for (uint32_t n = 1 + dice() % 4u; n; n--) {
        uint32_t which = dice() % (uint32_t)(x->variables + x->fields + 1);
        if (x->compared && dice() & 1u) {
            which = dice() % (uint32_t)x->compared;
            what_it_asks_for(x->what[which], x->with[which]);
        } else if (which < (uint32_t)x->variables) {
            change_variable(x, x->variable[which]);
        } else if (which < (uint32_t)(x->variables + x->fields)) {
            uint32_t f = x->field[which - (uint32_t)x->variables];
            change_field(x, some_structure(f >> 16), f & 0xFFFF);
        } else {
            poke(R(dice() % 8u), a_number());
        }
    }
}

/* The process of a menu has a line that is lit, and the texts of all: objects, which can be given back. */
static const uint32_t menus[] = {0x4F1830, 0x4F1250, 0x4F1B38, 0x4F1C10, 0x4F1930, 0x4F1E28};       /* of those whose lines are settings */
/* Matches of teams and tournaments: who takes part, how far each side is, and which match it is. */
static void with_entrants(void) {
    static const struct choice variables[] = {
        {0x4F1AE4, 6}, {0x4F1AE8, 6}, {0x4F1AEC, 2}, {0x4F1AF0, 2}, {0x541374, 3}, {0x54151C, 5}, {0x541348, 5}, {0x5413C0, 3},
        {0x541344, 3}, {0x541340, 3}, {0x533D64, 24}, {0x5417B0, 2}, {0x541780, 2}, {0x535F14, 3}, {0x538388, 2}, {0x535E08, 2},
        {0x4F1928, 2}, {0x4F1404, 2}, {0x541510, 3}, {0x541350, 2}, {0x541688, 2}, {0x535EC8, 18}, {0x536060, 18},
        {0x5417BC, 16}, {0x5417B8, 16}, {0x538418, 16}, {0x5413C4, 5}};
    CHOICES(variables);
    if (dice() & 1u) poke(0x541338, 4u << (dice() & 1u));                  /* four or eight in a tournament */
    if (dice() & 1u) poke(0x5417AC, dice() % (WORD(0x541338) == 8 ? 7u : 3u));             /* so many matches */
    if (dice() & 1u) poke(0x54134C, some_object());
    for (uint32_t i = 0; i < 15; i++) {
        uint32_t entrant = 0x541520 + 24 * i;
        if (dice() & 1u) poke(entrant, dice() % 15u | dice() % 9u << 8 | dice() % 2u << 16 | dice() % 2u << 24);
        if (dice() & 1u) poke(entrant + 4, dice() % 5u);
        if (!(dice() & 3u)) for (uint32_t d = 8; d < 24; d += 4) poke(entrant + d, some_object());
    }
    for (uint32_t a = 0x4D30A4; a < 0x4D30C4; a += 4) if (!(dice() & 3u)) poke(a, dice() & dice());                /* the buttons */
    if (dice() & 1u) poke(R(5), (uint32_t[]){0, 8, 9, 58, 59, 284, 298, 299}[dice() & 7u]);
    if (dice() & 1u) poke(0x54137C, 1799 + (dice() & 1u));
    if (!(dice() & 3u)) poke(AR(4), 0);
    if (!(dice() & 3u)) poke(AR(5), 0);
    if (dice() & 1u) poke(AR(6), some_object());
}
static void in_a_menu(void) {
    uint32_t process = WORD(AR(7)) << 2;
    poke(process + 0x30, dice() % 8u);
    for (uint32_t d = 0x34; d < 0x84; d += 4) poke(process + d, some_object());
    poke(0x541770, some_object());                 /* the cursor */
}
enum { WITH_ENTRANTS = 0x4A50B0 };                 /* from here on */
enum { DRAWING_FROM = 0x4B2000, DRAWING_TO = 0x4C20C0, PROJECTS_ONE = 0x4B2230 };
static int is_of_a_menu(uint32_t routine) { return routine >= 0x4A2790 && routine < 0x4AA000; }

/* What some can't do without. On top of what is in use, those that build something would only make nonsense. */
static void what_it_needs(uint32_t routine) {
    if (routine == 0x406DD0 || routine == 0x407330) {                                      /* a model */
        uint32_t model = word(some_object() + 14);
        poke(AR(1), model ? model : word(WORD(FIGHTERS) + 14));
    } else if (routine == 0x4090E0 || (routine >= 0x48D100 && routine <= 0x48D330)) {     /* and the costumes, which go on in it */
        poke(AR(0), some_object());                /* an object, and nothing else */
    } else if (routine == 0x48BCE0 || routine == 0x48BFE0 || routine == 0x4231E0 || routine == 0x423260) {
        poke(R(1), dice() % 4u);                   /* one of the four in a match */
    } else if (routine == 0x429B60) {              /* one of the ten arenas */
        poke(AR(5), (0x4E0948 + 64 * (dice() % 10u)) >> 2);
    } else if (is_of_a_menu(routine) && dice() & 3u) {
        in_a_menu();
        if (routine >= WITH_ENTRANTS && dice() & 7u) with_entrants();
    } else if (is_of_the_board(routine) && dice() & 7u) {
        at_the_board();
    } else if (routine >= AFTER_FROM && routine < AFTER_TO && dice() & 7u) {
        after_a_match();
    } else if (routine >= LADDER_FROM && routine < LADDER_TO && routine != 0x463860 && dice() & 7u) {
        on_a_ladder();
    } else if (routine == 0x409740 || routine == 0x4AB310) {                               /* room for a list of objects in a row: */
        poke(AR(3), spare_words);                  /* the list, */
        poke(AR(0), spare_words + 16);             /* the first object, */
        poke(AR(1), dice() % 8u);                  /* where in it the links are, */
        poke(AR(2), 11 + dice() % 8u);             /* how far it is to the next, */
        poke(AR(4), dice() % 6u);                  /* and how many there are */
    } else if (routine == 0x4AA920 || routine == 0x4AA950) {
        poke(R(0), dice() % 20u);                  /* a face */
    } else if (routine >= 0x469A50 && routine <= 0x469B30) {
        poke(0x540A34, dice() % 18u);              /* a character */
    } else if (routine >= DRAWING_FROM && routine < DRAWING_TO) {
        poke(0xF83A08, dice() % 3001u);            /* so many triangles are on the list */
    } else if (routine == 0x425DA0) {
        poke(AR(0), word(WORD(FIGHTERS + (dice() & 4u)) + 7));                             /* a block of the heap to give back */
    } else if (routine == 0x45C6B0) {              /* the buttons held in the last two frames and now, and what they start */
        for (uint32_t i = 0; i < 3; i++) poke((spare_words + i) << 2, dice());
        poke(AR(0), spare_words);
        poke(AR(1), spare_words + 1);
        poke(AR(6), spare_words + 2);
        poke(AR(2), 0x4E72C8 >> 2);
        poke(AR(3), 0x4E7300 >> 2);
    }
}

/* ---- trials --------------------------------------------------------------------------------------------------------------- */

static struct fact *choose(void) {                 /* mostly one that has not been seen as a whole */
    static int first, last = -1;                   /* those that a board is good for: they stand next to each other */
    int from = 0, count = fact_count;
    if (last < 0) {
        while (first < fact_count && !is_of_the_board(facts[first].routine->address)) first++;
        for (last = first; last < fact_count && is_of_the_board(facts[last].routine->address);) last++;
    }
    if (someone_chooses()) {
        if (first == last) return NULL;
        from = first;
        count = last - first;
    }
    struct fact *x = &facts[from + (int)(dice() % (uint32_t)count)];
    for (int again = 0; again < 40 && x->routine->compared >= 30 && !unseen_block(x); again++) x = &facts[from + (int)(dice() % (uint32_t)count)];
    return x;
}
static void one_trial(struct fact *x) {
    uint32_t arguments[8];
    now.count = 0;
    WORD(LEAVES) = 0;
    int on = x->starts && dice() % 3u;             /* on from one that has led to something new */
    if (on) {
        const struct start *s = &x->start[dice() % (uint32_t)x->starts];
        for (int i = 0; i < s->count; i++) poke(s->poke[i].address, s->poke[i].value);
    } else {
        give_registers((uint32_t)x->cases);
    }
    if (on || dice() & 1u) other_values(x);
    what_it_needs(x->routine->address);
    for (int i = 0; i < 8; i++) arguments[i] = dice() % 3u ? (dice() & 1u ? some_pointer() : 0x4E9000u + (dice() % 0x4000u & ~3u)) : a_number();
    if (x->routine->address == 0x4A3230 || x->routine->address == 0x4A3290) arguments[0] = menus[dice() % (sizeof menus / sizeof *menus)];
    if (x->routine->address == PROJECTS_ONE) arguments[0] = dice() % 3u;                    /* of three corners */
    if (check_one_with(x->routine, arguments) >= 0 && last_fresh && x->starts < 64) {
        x->start = realloc(x->start, sizeof *x->start * (size_t)(x->starts + 1));
        x->start[x->starts++] = now;
    }
}
static void original(uint32_t routine) { ((void (*)(void))(uintptr_t)(routine + MIRROR))(); }
static void one_takes_weapon(uint32_t side) {
    WORD(AR(6)) = WORD(FIGHTERS + side);
    WORD(AR(7)) = WORD(PROCESSES + side);
    original(TAKES_WEAPON);
}
static uint32_t waiting_command(void) {            /* the word for the script command that waits for good */
    enum { COMMANDS = 0x4E6970, WAITS = 0x45B580 };
    static uint32_t number;
    while (WORD(COMMANDS + 4 * number) != WAITS) number++;
    return number << 24;
}
void trials_now(int rounds) {
    static int ready;
    int fight = WORD(FIGHTERS) && WORD(PROCESSES);
    if (!fact_count || !(fight || someone_chooses())) return;
    while (replant.count) plant(replant.at[--replant.count]);
    if (!spare_words) spare_words = (uint32_t)(uintptr_t)heap_take(4 * SPARE) >> 2;
    if (fight && !ready) {
        ready = 1;
        original(SCENES_GET_READY);                /* or there is nothing in their scripts */
        for (uint32_t side = 0; side < 8; side += 4) if (dice() & 1u) one_takes_weapon(side);
    }
    for (uint32_t i = 0; i < SPARE; i++) WORD((spare_words + i) << 2) = i < WAITS_FROM ? a_number() : waiting_command();
    while (rounds--) {
        struct fact *x = choose();
        for (int again = 0; x && again < 6; again++) {
            world_keep();
            one_trial(x);
            world_back();
        }
    }
}

/* ---- moves -------------------------------------------------------------------------------------------------------------------- */

#define DO_MOVE 0x45F640u                          /* begins the move that r4 names: a bit for its list, and its number */
#define CHARACTER_1  0x535EC8u
#define CHARACTER_2  0x536060u
#define ROUND_WINNER 0x535F14u
#define ROUNDS_TO_WIN 0x4F1608u
#define ROUNDS_1     0x538660u
#define ROUNDS_2     0x535E24u
#define HEALTH_1     0x53865Cu
#define HEALTH_2     0x535EACu
enum { FATALITIES = 64, FATALITY_COUNT = 4, CHARACTERS = 18, LONGER = 16 };                 /* where the former are on the first list */
static struct { uint32_t routine, move, as; } moves[512];                                   /* as: a character's number, and 1 more */
static uint32_t move_count, next_move, moves_made;
const char *changes_path;

static void collect_moves(void) {
    static const struct { uint32_t list, bit, most; } lists[] = {
        {0x4E9EE0, 1, 89}, {0x4F0810, 2, 64}, {0x4EB8F8, 4, 64}, {0x4E9FF0, 8, 8}, {0x4E2C78, 32, 16},
        {0x4ED4D0, 0, 216}};                       /* the last one has the ways to take a blow */
    for (unsigned i = 0; i < sizeof lists / sizeof *lists; i++)
        for (uint32_t n = 0; n < lists[i].most; n++) {
            uint32_t routine = WORD(lists[i].list + 4 * n), bit = lists[i].bit;
            if (!is_code(routine)) break;
            moves[move_count].routine = bit ? DO_MOVE : routine;
            moves[move_count++].move = bit ? bit << 16 | n : 0;
        }
    for (uint32_t n = 0; n < CHARACTERS * FATALITY_COUNT; n++) {                            /* the finishing moves of each character */
        moves[move_count].routine = DO_MOVE;
        moves[move_count].move = 1u << 16 | (FATALITIES + n % FATALITY_COUNT);
        moves[move_count++].as = 1 + n / FATALITY_COUNT;
    }
}
/* It has to be the last round, and the other one has nothing left, or the scene is over before a finishing move is. */
static void becomes_winner(uint32_t side, uint32_t character) {
    WORD(side ? ROUNDS_2 : ROUNDS_1) = WORD(ROUNDS_TO_WIN) - 1;
    WORD(side ? HEALTH_1 : HEALTH_2) = 0;
    WORD(side ? CHARACTER_2 : CHARACTER_1) = WORD((WORD(PROCESSES + 4 * side) << 2) + 0x34) = character;
    WORD(ROUND_WINNER) = side + 1;
}
static void begin(uint32_t side, uint32_t routine, uint32_t move) {
    uint32_t process = WORD(PROCESSES + 4 * side) << 2, fighter = WORD(FIGHTERS + 4 * side) << 2, other = WORD(FIGHTERS + 4 - 4 * side) << 2;
    if (dice() & 3u) {                             /* mostly near enough to hit */
        WORD(other + 0x54) = WORD(fighter + 0x54) + 0x4CCC + dice() % 0x1A000;
        WORD(other + 0x5C) = WORD(fighter + 0x5C);
    }
    if (next_move % 5 == 0) WORD(process + 0x30) = some_weapon();
    WORD(process + 0x14) = move;
    WORD(process + 0x08) = WORD(process + 0xD8) = routine;
    WORD(process + 0x84) = 0;                      /* from its first step, */
    WORD(process + 0x10) = 1;                      /* at the next frame, */
    *(volatile uint16_t *)(uintptr_t)(process + 0xDC) = 1;
    WORD(process + 0x04) = (process + 0x88) >> 2;  /* and with nothing to go back to */
}
void moves_now(int rounds, int frames) {
    if (!WORD(FIGHTERS) || !WORD(PROCESSES)) return;
    if (!move_count) {
        collect_moves();
        next_move = dice() % move_count;           /* another one first with every seed */
    }
    while (replant.count) plant(replant.at[--replant.count]);
    while (rounds--) {
        uint32_t which = next_move % move_count, side = (next_move / move_count + next_move) & 1u;
        next_move++;
        moves_made++;
        world_keep();
        if (moves[which].as) becomes_winner(side, moves[which].as - 1);
        begin(side, moves[which].routine, moves[which].move);
        int wanted = (int)moves_made == one_move;
        watching = wanted && watched;
        other_move = one_move && !wanted;
        depth = 0;                                 /* the last one may have ended in the middle of something */
        original_counts(1);
        run_frames(moves[which].as ? LONGER * frames : frames);
        original_counts(0);
        fresh_after(1);
        watching = 0;
        other_move = one_move != 0;
        if (wanted && changes_path) {
            FILE *f = fopen(changes_path, "w");
            if (!f) fail("cannot write %s", changes_path);
            world_changes(f);
            fclose(f);
        }
        if (sums) {
            fprintf(sums, "%u\t%u\t%06x\t%x", WORD(0x7AD810), side + 1, moves[which].routine, moves[which].as << 24 | moves[which].move);
            fprintf(sums, "\t%016llx\n", (unsigned long long)world_changes(NULL));
        }
        world_back();
    }
}
