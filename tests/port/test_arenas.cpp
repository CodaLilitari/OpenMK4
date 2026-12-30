/* Tests of the arenas beyond the ten of 1998 (src/port/lost.cpp), as far as they need neither the game nor a disc: which of them are open, and
 * what the game is told about one that it has no record of.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "port/extras.h"
#include "port/game.h"
#include "port/gold.h"
#include "port/lost.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int checks, failures;
#define CHECK(what) (checks++, (what) || (failures++, printf("%s:%d: %s\n", __FILE__, __LINE__, #what)))

enum : uint32_t { WINDS_LIST = 0x00502D44, LAST_ONE = 16, NOTHING_BELOW = 8, PART_WORDS = 7, RECORD_WORDS = 16, MODEL = 3, LIGHTS = 7 };
static std::vector<uint8_t> disc;                  /* as much of Gold's program as has its records of arenas. In the third word of the light is a 2.5 */
enum : uint32_t { GOLDS_RECORDS = 0x0030B828, GOLDS_CHURCH = GOLDS_RECORDS + 64 * 10, ITS_LIGHT = GOLDS_CHURCH + 28 };

/* From the first one to the last one and back to the first, over all that are open. And the same way back. */
static void test_open(void) {
    for (int choice = 0; choice < 8; choice++) {
        const bool lost = choice & 1, golds = choice & 2, has_disc = choice & 4;
        extras.lost_arenas = lost;
        extras.gold_arenas = golds;
        omk4_port_gold(has_disc ? disc.data() : nullptr, has_disc ? disc.size() : 0);
        std::vector<int32_t> open;
        for (int32_t arena = -2; arena < ARENA_NUMBERS + 2; arena++) {
            const bool is = (arena >= 0 && arena <= ICE_PIT) || (arena >= THE_SKULL && arena <= HELL && lost) || (arena >= CHURCH && arena <= THE_LADDER && golds && has_disc);
            CHECK(arena_is_open(arena) == is);
            if (is) open.push_back(arena);
        }
        const size_t count = open.size();
        for (size_t i = 0; i < count; i++) {
            CHECK(arena_beside(open[i], 1) == open[(i + 1) % count]);
            CHECK(arena_beside(open[(i + 1) % count], -1) == open[i]);
        }
        CHECK(arena_is_open(arena_beside(THE_LADDER, 1)) && arena_is_open(arena_beside(THE_LADDER, -1)));       /* one that has been closed since */
    }
    for (uint32_t arena = 0; arena < ARENA_NUMBERS + 4u; arena++) CHECK(arena_listed(arena) == (arena > THE_SKULL && arena < ARENA_NUMBERS ? (uint32_t)THE_SKULL : arena));
}

/* Goes over a list as the game does, and counts. -1: it does not end. */
static int parts_of(uint32_t &at, int &numbered, int depth = 0) {
    enum { MOST = 64 };
    int count = 0;
    for (;;) {
        const uint32_t *part = &GLOBAL(uint32_t, at);
        if (depth > 8 || ++count > MOST) return -1;
        numbered += part[0] >> 20 != 0;
        CHECK(part[1] != 0);                       /* there is no part without a model */
        at += 4 * PART_WORDS;
        if (!(part[0] & NOTHING_BELOW)) {
            const int below = parts_of(at, numbered, depth + 1);
            if (below < 0) return -1;
            count += below;
        }
        if (part[0] & LAST_ONE) return count;
    }
}
static void test_records(void) {
    omk4_port_gold(disc.data(), disc.size());
    for (uint32_t arena = 0; arena < 11; arena++) for (uint32_t i = 0; i < RECORD_WORDS; i++) GLOBAL(uint32_t, ARENA_RECORDS + 4 * (RECORD_WORDS * arena + i)) = 1000 * arena + i;
    /* Wind World's list as far as it is wanted: a root, and then what hangs from it, of which one has a number. */
    for (uint32_t i = 0; i < 17; i++) {
        uint32_t *part = &GLOBAL(uint32_t, WINDS_LIST + 4 * PART_WORDS * i);
        part[0] = i ? (i == 1 ? 1u << 20 : 0u) | NOTHING_BELOW : LAST_ONE;
        part[1] = 0x00501234;
    }
    static const int count[] = {18, 4, 1, 1, 1, 1};
    char names[ARENA_NUMBERS][12];
    for (uint32_t arena = THE_CLIFF; arena < ARENA_NUMBERS; arena++) {
        const uint32_t *record = VIEW(uint32_t, lost_arena(arena));
        int numbered = 0;
        uint32_t list = 4 * record[MODEL];
        CHECK(record[0] && record[1] && list);
        CHECK(parts_of(list, numbered) == count[arena - THE_CLIFF] && numbered >= 1);         /* without a numbered part the game would drop it */
        const uint32_t from = arena == THE_CLIFF ? WIND : WELL;
        for (uint32_t i = LIGHTS; i < RECORD_WORDS; i++) {
            const bool changed = arena >= CHURCH ? i < LIGHTS + 8 : arena == THE_CLIFF && i == 14;
            CHECK(changed || record[i] == 1000 * from + i);
        }
        if (arena >= CHURCH) CHECK(record[LIGHTS + 2] == (arena == CHURCH ? 0x28000u : 0u));
        const fixed room = arena_room(arena);
        CHECK(room >= 5.0_f && room <= 9.5_f);
        snprintf(names[arena], sizeof names[arena], "%s", &GLOBAL(char, lost_arena_name(arena)));
        CHECK(strlen(names[arena]) >= 4 && strlen(names[arena]) < 11);
        for (uint32_t other = THE_CLIFF; other < arena; other++) CHECK(strcmp(names[arena], names[other]) != 0);
    }
    float light[8];
    CHECK(gold_arena_light(CHURCH, light) && light[2] == 2.5f && !gold_arena_light(HELL, light));
    omk4_port_gold(nullptr, 0);
    CHECK(!gold_arena_light(CHURCH, light));
}

int main(void) {
    const float light = 2.5f;
    disc.resize(GOLDS_RECORDS + 64 * 14);
    memcpy(&disc[ITS_LIGHT + 8], &light, sizeof light);
    test_open();
    test_records();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
