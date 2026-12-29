/* The six fighters that only Gold has: their data (roster.h).
 *
 * Gold's program has the same kinds of tables, scripts and lists as MK4.EXE, for the same routines. So what the six need is copied from
 * it as it is, word by word, with three changes: numbers with a fraction are the PC version's fixed ones, addresses lead to where things
 * are here, and a routine that both games have is the PC version's. This begins at a few tables that go by the character, and at what
 * their routines name, and follows every address from there.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifdef OMK4_APART
#include "roster.h"
#include "scenes.h"
#include "extras.h"
#include "gold.h"
#include "memory.h"
#ifdef OMK4_ROSTER_SAYS                            /* tells what is missing, for whoever adds to the tables */
#include <stdio.h>
static bool is_ported(uint32_t routine) {
    for (const replacement *r = replacement::first; r; r = r->next) if (r->address == routine) return true;
    return false;
}
#endif

bool roster_there, roster_on;
const uint8_t more_fighters[MORE_FIGHTERS] = {KITANA, BARAKA, MILEENA, CYRAX, KUNG_LAO, SEKTOR, SMOKE, CYBER_SUB_ZERO, HUMAN_SMOKE};

/* ---- Gold's program ---------------------------------------------------------------------------------------------------------- */

static const uint8_t *program;                     /* 1ST_READ.BIN */
static size_t program_bytes;
enum : uint32_t { PROGRAM_BASE = 0x8C010000 };
static uint32_t word(uint32_t address) {
    uint32_t at = address - PROGRAM_BASE, value = 0;
    if (at < program_bytes && program_bytes - at >= 4) memcpy(&value, program + at, 4);
    return value;
}
static void put(uint32_t address, uint32_t value) {
    if (address - GOLDS_FROM < GOLDS_TO - GOLDS_FROM) GLOBAL(uint32_t, golds(address)) = value;
}
/* The arcade's pointers count in words. Some of Gold's still do, and here all of them. */
static uint32_t address_in(uint32_t pointer) { return 0x8C000000u | (pointer >> 24 ? pointer & 0xFFFFFF : pointer << 2 & 0xFFFFFF); }

/* As the PC version's numbers were made: what is too small for them is cut off. */
static uint32_t fixed_from(uint32_t bits) {
    float value;
    memcpy(&value, &bits, 4);
    return (uint32_t)(int32_t)((double)value * 65536);
}

/* ---- routines that both games have ----------------------------------------------------------------------------------------------- */

/* Gold's address without the highest byte, and where the PC version has the same. */
#include "roster_tables.h"
static uint32_t routine(uint32_t in_gold) {
    if (!in_gold) return 0;
    const uint32_t at = in_gold & 0xFFFFFF;
    size_t low = 0, high = sizeof both / sizeof *both;
    while (low < high) {
        size_t half = (low + high) / 2;
        if (both[half][0] < at) low = half + 1;
        else high = half;
    }
    if (low < sizeof both / sizeof *both && both[low][0] == at) return both[low][1];
#ifdef OMK4_ROSTER_SAYS
    if (!is_ported(at)) printf("routine %06X\n", at);
#endif
    return at;
}

/* ---- one kind of thing after the other -------------------------------------------------------------------------------------------- */

static uint8_t seen[(GOLDS_TO - GOLDS_FROM) / 32];
#ifdef OMK4_ROSTER_SAYS
static uint32_t root;
#endif
static bool seen_before(uint32_t address) {        /* somebody else has led here */
    uint32_t at = (address - GOLDS_FROM) / 4;
    if (address - GOLDS_FROM >= GOLDS_TO - GOLDS_FROM) {
#ifdef OMK4_ROSTER_SAYS
        printf("out of reach %08X, from %08X\n", address, root);
#endif
        return true;
    }
    if (seen[at / 8] >> (at & 7) & 1) return true;
    seen[at / 8] |= (uint8_t)(1 << (at & 7));
    return false;
}
static uint32_t convert(char kind, uint32_t value);
/* A record: a letter for each of its words (convert). */
static void record(uint32_t address, const char *kinds) {
#ifdef OMK4_ROSTER_SAYS
    root = address;
#endif
    for (; *kinds; kinds++, address += 4) put(address, convert(*kinds, word(address)));
}

/* What everybody has in common is among the PC version's data, in the same order. */
enum : uint32_t { SHARED_FROM = 0x8C5336A0, SHARED_TO = 0x8C534600, SHARED_HERE = 0x004FDDC0 };
static uint32_t animation_at(uint32_t address) {
    if (address - SHARED_FROM < SHARED_TO - SHARED_FROM) return address - SHARED_FROM + SHARED_HERE;
    if (seen_before(address)) return golds(address);
    const uint32_t frames = address_in(word(address)), count = word(address + 4), words = word(address + 8) >> 16;
    put(address, golds(frames));
    put(address + 4, count);
    put(address + 8, word(address + 8));
    if (count > 1000 || words < 3 || words > 100) return golds(address);
    for (uint32_t i = 0; i < count * words; i++) {
        uint32_t at = frames + 4 * i;
        put(at, i % words < 3 ? fixed_from(word(at)) : word(at));                        /* where he is, and then the angles of each part */
    }
    return golds(address);
}

/* A model: a tree of parts, the first one before those that hang on it. Each has eight words, one more than on the PC. */
enum { NOTHING_BELOW = 8, LAST_ONE = 16, PIECE_BYTES = 32 };
static uint32_t model_at(uint32_t address) {          /* a record: which of Gold's files it is, and that it is there */
    if (!seen_before(address)) {
        put(address, gold_file_named((const char *)program + (word(word(address)) - PROGRAM_BASE)));
        put(address + 4, 1);
    }
    return golds(address);
}
static uint32_t piece_at(uint32_t address) {
    if (seen_before(address)) return golds(address);
    put(address, word(address));
    put(address + 4, word(address + 4) ? model_at(word(address + 4)) : 0);
    put(address + 8, 0);
    for (uint32_t i = 12; i < 24; i += 4) put(address + i, fixed_from(word(address + i)));
    put(address + 24, word(address + 24));
    put(address + 28, 0);
    return golds(address);
}
static uint32_t tree_at(uint32_t address, int depth) {                  /* where the next one is */
    enum { DEEPEST = 24 };
    const uint32_t head = word(address);
    piece_at(address);
    address += PIECE_BYTES;
    if (head & NOTHING_BELOW || depth == DEEPEST) return address;
    for (;;) {
        const uint32_t child = word(address);
        address = tree_at(address, depth + 1);
        if (child & LAST_ONE || !child) return address;
    }
}

/* A part's script: a piece whose mesh it shows, with the frames for it in the seven bits above. If the highest one is set, a word with
 * a routine follows, which is often the last one. */
static uint32_t part_script_at(uint32_t address) {
    enum : uint32_t { GOES_THERE = 0x80000000 };   /* it shows nothing, and does not come back */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (uint32_t step; (step = word(address)) != 0; address += 4) {
        put(address, (step & 0xFF000000) | (step & 0xFFFFFF ? piece_at(0x8C000000 | (step & 0xFFFFFF)) : 0));
        if (!(step >> 31)) continue;
        address += 4;
        put(address, (word(address) & 0xFF000000) | routine(word(address) & 0xFFFFFF));
        if (step == GOES_THERE) return golds(first);
    }
    put(address, 0);
    return golds(first);
}
static uint32_t part_scripts_at(uint32_t address) {   /* for some parts, whose numbers are in the highest byte */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (uint32_t entry; (entry = word(address)) != 0; address += 4)
        put(address, (entry & 0xFF000000) | part_script_at(0x8C000000 | (entry & 0xFFFFFF)));
    put(address, 0);
    return golds(first);
}

/* What follows each of the commands of a fighter's script (moves.cpp). After an x comes nothing any more, c is a script for each
 * character, and m an animation if the command says so. */
static const char *const operands[] = {
    "", "A", "A", "", "", "", "", "", "A", "A", "", "", "A", "", "A", "A",               /* 00 */
    "", "A", "", "", "", "", "", "A", "", "", "Ax", "nx", "", "", "", "n",               /* 10 */
    "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "S",                     /* 20 */
    "x", nullptr, "Rx", "Sx", "", "R", "RS", "", "R", "", "", "", "cx", "S", "x", "x",   /* 30 */
    "nR", "", "S", "RS", "S", "S", "m", "m", "m", "m", "", "", "", "", "", "",           /* 40 */
    "S", "", "", "", "", "RS", "", "", "fff", "ffff", "f", "", "f", "ff", "", "f",       /* 50 */
    "", "", "", "f", "", "fff", "", "", "m", "", "", "", "f", "f", "", "S",              /* 60 */
    "f", "A", "", "", "", "", "", ""};                                                   /* 70 */
enum { BEGINS_REACTION = 0x1E, REACTS = 0x41, REACTS_IF_NEAR = 0x70 };                  /* their number is that of a reaction */
static uint32_t script_at(uint32_t address) {
    if (seen_before(address)) return golds(address);
#ifdef OMK4_ROSTER_SAYS
    root = address;
#endif
    const uint32_t first = address;
    for (;;) {
        const uint32_t step = word(address), command = step >> 24;
        const char *kinds = command < sizeof operands / sizeof *operands ? operands[command] : nullptr;
        if (!kinds) {
#ifdef OMK4_ROSTER_SAYS
            printf("script %08X: command %02X at %08X\n", first, command, address);
#endif
            return golds(first);
        }
        const bool reacts = command == BEGINS_REACTION || command == REACTS || command == REACTS_IF_NEAR;
        put(address, reacts ? (step & 0xFFFFFF00) | reaction(step & 0xFF) : step);
        address += 4;
        for (; *kinds; kinds++) {
            if (*kinds == 'x') return golds(first);
            if (*kinds == 'c') {                   /* the last of this list are within one of its scripts, as commands 00: so they come once more */
                for (int twice = 0; twice < 2; twice++) for (uint32_t i = 0; i < GOLDS_CHARACTERS; i++) put(address + 4 * i, convert('S', word(address + 4 * i)));
                address += 4 * GOLDS_CHARACTERS;
                continue;
            }
            if (*kinds == 'm' && (step >> 8 & 0xFF) != 2) continue;
            put(address, convert(*kinds == 'm' ? 'A' : *kinds, word(address)));
            address += 4;
        }
    }
}

/* A move is a number and the bit of its list. Gold's lists are longer. */
static uint32_t move(uint32_t value) {
    const uint32_t list = value >> 16, number = value & 0xFF;
    const bool only_golds = (list & 1 && number >= 80) || (list & 2 && number >= 27) || (list & 4 && number >= 34);
    return only_golds ? value | GOLDS_LISTS : value;
}
/* What a character's button may begin: the buttons before it, a word that nobody uses, and the move. */
static uint32_t rows_at(uint32_t address) {
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (; word(address); address += 12) {
        put(address, word(address));
        put(address + 4, word(address + 4));
        put(address + 8, move(word(address + 8)));
    }
    put(address, 0);
    return golds(first);
}
static uint32_t blow_at(uint32_t address) {
    if (seen_before(address)) return golds(address);
    record(address, "ffff");
    const uint32_t what = word(address + 16);
    put(address + 16, reaction(what & 0xFF) | reaction(what >> 8 & 0xFF) << 8 | reaction(what >> 16 & 0xFF) << 16 | (what & 0xFF000000));
    put(address + 20, fixed_from(word(address + 20)));
    return golds(address);
}
/* Gold counts its weapons from 208 on, and the PC version from 96. */
static uint32_t weapon_at(uint32_t address) {
    if (seen_before(address)) return golds(address);
    record(address, "wTAQAAAf");
    return golds(address);
}
static uint32_t routines_at(uint32_t address) {       /* up to a 0 */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (; word(address); address += 4) put(address, routine(word(address)));
    put(address, 0);
    return golds(first);
}
static uint32_t falls_at(uint32_t address) {          /* how a weapon comes down */
    enum : uint32_t { THE_END = 0xBF800000, A_ROUTINE = 0xC0000000 };                    /* -1 and -2 */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    put(address, fixed_from(word(address)));
    for (address += 4; word(address) != THE_END;) {
        const bool calls = word(address) == A_ROUTINE;
        record(address, calls ? "fR" : "fff");
        address += calls ? 8 : 12;
    }
    put(address, fixed_from(THE_END));
    return golds(first);
}

static uint32_t knives_at(uint32_t address) {      /* finish_parts.cpp: up to a 0, and between them a number below 0 is a wait */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (uint32_t part; (part = word(address)) != 0;) {
        const bool waits = part >> 31;
        record(address, waits ? "n" : "nnffffff");
        address += waits ? 4 : 32;
    }
    put(address, 0);
    return golds(first);
}

static uint32_t text_at(uint32_t address) {        /* it ends with a byte that is 0 */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (;; address += 4) {
        const uint32_t four = word(address);
        put(address, four);
        if (!(four & 0xFF) || !(four & 0xFF00) || !(four & 0xFF0000) || !(four >> 24)) return golds(first);
    }
}
static uint32_t numbers_at(uint32_t address) {     /* up to a 0 */
    if (seen_before(address)) return golds(address);
    const uint32_t first = address;
    for (; word(address); address += 4) put(address, word(address));
    put(address, 0);
    return golds(first);
}
static uint32_t number_at(uint32_t address) {
    if (!seen_before(address)) record(address, "n");
    return golds(address);
}

static uint32_t convert(char kind, uint32_t value) {
    switch (kind) {
    case 'n': return value;
    case 'f': return fixed_from(value);
    case 'R': return routine(value);
    case 'M': return move(value);
    case 'w': return value - 208 + 96;
    default: break;
    }
    if (!value || value == 0xFFFFFFFF) return value;
    const uint32_t address = address_in(value);
    uint32_t here = 0;
    switch (kind) {                                /* addresses: */
    case 'A': here = animation_at(address); break;
    case 'S': here = script_at(address); break;
    case 'T': here = golds(address); tree_at(address, 0); break;
    case 'P': here = piece_at(address); break;
    case 'E': here = part_script_at(address); break;
    case 'C': here = part_scripts_at(address); break;
    case 'L': here = rows_at(address); break;
    case 'B': here = blow_at(address); break;
    case 'W': here = weapon_at(address); break;
    case 'Q': here = routines_at(address); break;
    case 'F': here = falls_at(address); break;
    case 'K': here = knives_at(address); break;
    case 'G': here = model_at(address); break;
    case 't': here = text_at(address); break;
    case 'N': here = number_at(address); break;
    case 'O': here = numbers_at(address); break;
    default: break;
    }
    return here >> 2;
}

/* ---- where it begins --------------------------------------------------------------------------------------------------------------------- */

constexpr uint32_t words(uint32_t pointer) { return 0x8C000000u | (pointer << 2 & 0xFFFFFFu); }
/* The PC version's tables, Gold's, from which row on they are Gold's, up to which, and what is in a row. */
static const struct table { uint32_t pc, gold; uint8_t first, end; const char *row; } tables[] = {
    {0x004EE2D0, 0x8C32CB78, KITANA, BELOKK, "nnRTTTTf"},                                /* how he looks (looks.cpp) */
    {0x00540FC8, 0x8C32E12C, KITANA, BELOKK, "A"},                                       /* he stands, */
    {0x00540F48, words(0xCB81B), KITANA, BELOKK, "A"}, {0x00540F88, words(0xCB81B) + 96, KITANA, BELOKK, "A"},               /* walks */
    {0x004E9BF8, words(0xC9D4C), KITANA, BELOKK, "A"}, {0x004E9C38, words(0xC9D64), KITANA, BELOKK, "R"},                     /* punches from nearby */
    {0x004E0FA0, 0x8C31C88C, KITANA, BELOKK, "R"},                                       /* and throws (throws.cpp) */
    /* The buttons: the stick up, high punch, low punch, block, high kick, low kick and run. The PC version has the lists twice. */
    {0x00540448, 0x8C322490, KITANA, BELOKK, "L"}, {0x005406D0, 0x8C322490, KITANA, BELOKK, "L"},
    {0x00540490, 0x8C3225C0, KITANA, BELOKK, "L"}, {0x00540718, 0x8C3225C0, KITANA, BELOKK, "L"},
    {0x005404D8, 0x8C322734, KITANA, BELOKK, "L"}, {0x00540760, 0x8C322734, KITANA, BELOKK, "L"},
    {0x00540520, 0x8C3227C8, KITANA, BELOKK, "L"}, {0x005407A8, 0x8C3227C8, KITANA, BELOKK, "L"},
    {0x00540568, 0x8C32285C, KITANA, BELOKK, "L"}, {0x005407F0, 0x8C32285C, KITANA, BELOKK, "L"},
    {0x005405B0, 0x8C3228F0, KITANA, BELOKK, "L"}, {0x00540838, 0x8C3228F0, KITANA, BELOKK, "L"},
    {0x00540688, 0x8C322A64, KITANA, BELOKK, "L"}, {0x00540880, 0x8C322A64, KITANA, BELOKK, "L"},
    {0x005405F8, 0x8C3229D0, KITANA, BELOKK, "L"}, {0x00540640, 0x8C3229D0, KITANA, BELOKK, "L"},                             /* low kick comes up, */
    {0, 0x8C3226A0, KITANA, BELOKK, "L"},                                                /* and high punch */
    /* the moves the computer chooses from */
    {0x004E2850, 0x8C31DE00, KITANA, BELOKK, "M"}, {0x004E2990, 0x8C31DFE0, KITANA, BELOKK, "M"}, {0x004E2950, 0x8C31DF80, KITANA, BELOKK, "M"},
    {0x004E2810, 0x8C31DD78, KITANA, BELOKK, "M"}, {0x004E27D0, 0x8C31DD18, KITANA, BELOKK, "M"}, {0x004E2890, 0x8C31DE60, KITANA, BELOKK, "M"},
    {0x004E28D0, 0x8C31DEC0, KITANA, BELOKK, "M"}, {0x004E2910, 0x8C31DF20, KITANA, BELOKK, "M"},
    /* the scripts that go on with one for each character */
    {0x004E1788, 0x8C31C990, KITANA, BELOKK, "S"}, {0x004E8C8C, 0x8C3263BC, KITANA, BELOKK, "S"}, {0x004E8D7C, 0x8C326500, KITANA, BELOKK, "S"},
    {0x004E8EE4, 0x8C326798, KITANA, BELOKK, "S"}, {0x004E900C, 0x8C32688C, KITANA, BELOKK, "S"}, {0x004E91E4, 0x8C326B40, KITANA, BELOKK, "S"},
    {0x004E93C8, 0x8C326D4C, KITANA, BELOKK, "S"}, {0x004E94F0, 0x8C326EA0, KITANA, BELOKK, "S"}, {0x004E9784, 0x8C3270A8, KITANA, BELOKK, "S"},
    {0x004E97EC, 0x8C327154, KITANA, BELOKK, "S"}, {0x004E9A2C, 0x8C3272EC, KITANA, BELOKK, "S"},
    /* weapons, by the character and by their kind */
    {0x00541180, words(0xCBC81), KITANA, BELOKK, "W"}, {0x005411D0, words(0xCBC81), KITANA, BELOKK, "W"}, {0x00541220, words(0xCBC81), KITANA, BELOKK, "W"},
    {0x004EFA20, words(0xCB917), 16, 23, "n"}, {0x00541140, words(0xCBC68), 16, 23, "F"}, {0x004EFB28, words(0xCB95E), 16, 23, "R"},
    {0x004EFBA0, words(0xCBB12), 16, 23, "R"}, {0x004EFBE8, words(0xCBB29), 16, 23, "R"},
    {0x004E7EA8, words(0xC8F0F), 54, 61, "R"},                                           /* what has to be so for a move (start_buttons.cpp) */
    /* blows */
    {0x00540D38, words(0xCB6FC), 36, 42, "B"}, {0x00540DC8, words(0xCB726), 23, 30, "B"},
    /* the end: necks and finishing moves (fatalities.cpp), and from how far the computer does them (answers.cpp) */
    {0x005402F8, words(0xC7AC1), KITANA, BELOKK, "T"}, {0x004E2E78, 0x8C31E3EC, KITANA, BELOKK, "R"},
    {0, 0x8C31E44C, KITANA, BELOKK, "R"},
    {0, 0x8C3160AC, 0, 50, "n"},                                                         /* and how long each goes on (rounds.cpp) */
    {0x004E2DF8, words(0xC781F), KITANA, BELOKK, "f"}, {0x004E2E38, words(0xC7838), KITANA, BELOKK, "f"},
    {0x004E2600, 0x8C31DB30, 26, 42, "R"},                                               /* how the computer answers what flies at it */
    {0x00540988, 0x8C324908, KITANA, BELOKK, "P"},                                       /* portraits: on the ladder, and on the board (wings.cpp) */
    {0, GOLDS_PORTRAITS, KITANA, BELOKK, "G"}, {0x004EF300, 0x8C32E194, KITANA, BELOKK, "PPff"},                               /* before a match of two */
    {0, GOLDS_FACES, 0, 5, "PP"}, {0, GOLDS_FACES, 21, 22, "PP"},                        /* the theatre */
    {0, GOLDS_PAGES, KITANA, BELOKK, "GP"},                                              /* the lists of their moves */
    {0, GOLDS_TOWERS, 0, 6, "nffO"},                                                     /* and the ladder's five towers */
    /* names: under the bars (bars.cpp), and as the winner's (messages.cpp) */
    {0x00540AA0, 0x8C3285FC, KITANA, BELOKK, "P"}, {0x004E0F08, 0x8C31C0AC, KITANA, BELOKK, "tN"},
};
/* What the PC version does not have in the lists of moves (moves.cpp) and of what happens to the opponent (blows.cpp). */
static const struct { uint32_t gold; uint8_t first, end; } more_routines[] = {
    {GOLDS_MOVES_1, 80, 89}, {GOLDS_MOVES_2, 27, 41}, {GOLDS_MOVES_4, 34, 44}, {GOLDS_REACTIONS, FIRST_NEW_REACTION, 207}};
/* And what their routines name, with a letter for each word. A small d in front: the thing itself is there. */
/* (in roster_tables.h: named) */
static void everything(void) {
    memset(seen, 0, sizeof seen);
    memset(&GLOBAL(uint8_t, GOLDS_PLACE), 0, GOLDS_TO - GOLDS_FROM);
    for (int twice = 0; twice < 2; twice++) {      /* some of the lists with scripts end within a script (script_at) */
        for (const auto &t : tables) {
            const uint32_t bytes = 4 * (uint32_t)strlen(t.row);
            for (uint32_t row = t.first; row < t.end; row++) record(t.gold + bytes * row, t.row);
        }
    }
    for (const auto &list : more_routines) for (uint32_t i = list.first; i < list.end; i++) record(list.gold + 4 * i, "R");
    for (const auto &n : named) {
        if (*n.what == 'd') convert(n.what[1], n.gold);
        else record(n.gold, n.what);
    }
    static const char names[MORE_FIGHTERS][LONGEST_NAME] = {"KITANA", "BARAKA", "MILEENA", "CYRAX", "KUNG LAO", "SEKTOR", "SMOKE", "CYBER SUB-ZERO", "HUMAN SMOKE"};
    memcpy(&GLOBAL(char, GOLDS_NAMES), names, sizeof names);
    scenes_get_ready();                            /* the PC version puts these addresses in when one of its own fighters begins a fatality */
}
/* For those that are made of these data (ours.cpp). */
uint32_t gold_tree(uint32_t address) { return tree_at(address, 0) - address; }

/* ---- for the others ------------------------------------------------------------------------------------------------------------------------ */

static const struct table *golds_table(uint32_t table) {
    for (const auto &t : tables) if (t.pc == table) return &t;
    return nullptr;
}
/* A row has more than one word in some tables, and who asks counts one for each character here and adds the others himself. */
ref by_character(uint32_t table, uint32_t character) {
    const struct table *t = is_golds(table) ? nullptr : golds_table(table);
    if (is_ours(character)) {
        const uint32_t words = t ? (uint32_t)strlen(t->row) : 1;
        const ref his = ours_row(table, character, words);
        return (his ? his : REF(table) + words * original_of(character)) - (words - 1) * character;
    }
    if (!from_gold(character) || is_golds(table)) return REF(table) + character;
    return t ? golds_ref(t->gold) + character : REF(table);
}
ref in_table(uint32_t table, uint32_t row) {
    if (row == FREEZES && roster_there) return freezing_blow();
    const struct table *t = roster_there ? golds_table(table) : nullptr;
    return t && row >= t->first && row < t->end ? golds_ref(t->gold) + row : REF(table) + row;
}
const char *golds_film(uint32_t which) {
    enum : uint32_t { NAMES = 0x8C21F050, FILMS_THERE = 49, LONGEST = 16 };
    const uint32_t at = which < FILMS_THERE && word(NAMES + 4 * which) ? word(NAMES + 4 * which) - PROGRAM_BASE : ~0u;
    return at < program_bytes && program_bytes - at > LONGEST && memchr(program + at, 0, LONGEST) ? (const char *)program + at : nullptr;
}
/* Sounds are read from the program itself. */
bool golds_sound_in(uint32_t bank, uint32_t which, struct golds_sound *found) {
    enum : uint32_t { LISTS = 0x8C2EB964, BANKS_THERE = 25, MOST = 256, NO_MORE = 0xFFFFFFFF };
    if (bank >= BANKS_THERE || which >= MOST) return false;
    const uint32_t at = word(LISTS + 4 * bank) + 8 * which;
    *found = {word(at), word(at + 4)};
    return found->number && found->number != NO_MORE;
}
/* As play_voice() in sounds.cpp does it. For one occasion these six have a list where the others have a number. Gold took its address for a
 * number, and so they were silent. */
uint32_t golds_voice(uint32_t character, uint32_t occasion) {
    enum : uint32_t { KINDS = 0x8C32BE18, OCCASIONS = 0x8C32BA98, OCCASIONS_THERE = 13, NUMBERS = 0x10000 };
    if (occasion >= OCCASIONS_THERE) return 0;
    const uint32_t kind = word((KINDS + character) & ~3u) >> 8 * ((KINDS + character) & 3) & 0xFF, table = word(OCCASIONS + 4 * occasion);
    const uint32_t his = word(table + 4 * kind + (word(table) ? 0 : 4));
    if (his < NUMBERS) return his;
    const uint32_t list = address_in(his), count = word(list);
    return count ? word(list + 4 + 4 * random_below(count)) : 0;
}
uint32_t golds_sound_2(uint32_t which) {
    enum : uint32_t { LIST = 0x8C32B580, THERE = 122 };
    return which < THERE ? word(LIST + 4 * which) : 0;
}

uint32_t any_fighter(uint32_t among) {
    random_below(R0 = among + (roster_on ? (uint32_t)MORE_FIGHTERS : 0));
    if (R0 >= among) R0 = more_fighters[R0 - among];
    return R0;
}
uint32_t costume_now(uint32_t place) { return (place & 1 ? costume_2 : costume_1) & 1; }

/* There is one version of this program. Once its data have been read, a match can go on without the disc. */
void roster_program(const uint8_t *bytes, size_t count) {
    program = bytes;
    program_bytes = count;
}
void roster_forget(void) { roster_there = roster_on = false; }
/* The main menu asks for this, too (settings.cpp). In between nothing changes: somebody may be fighting, or about to be chosen. */
void roster_take(void) {
    if (extras.roster && program && !roster_there) {
        everything();
        roster_there = true;
        ours_made();
    }
    roster_on = extras.roster && roster_there && program;
    if (roster_there) wants_meat(0) = wants_meat(1) = 0;                                /* there are games without the board */
}
#endif
