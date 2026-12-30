/* Arenas beyond the ten of 1998.
 *
 * The Skull (extras.cpp) is in the game's files, and so are two stages that were made for endings: a cliff, and hell. The PC version shows
 * films instead, and nobody has ever seen them there. Their models are still listed in MK4.EXE, and here they become arenas: the cliff
 * stands in Wind World's mountains, and hell, which is only a strip of wall and ground, is put round the fighters (omk4_lost.h).
 *
 * Mortal Kombat Gold has four more. Of those the game only knows how large they are and where the light comes from. What is seen of them is
 * the disc's (gold.cpp).
 *
 * An arena is a record of 16 words (arenas.cpp) and a list of parts. Ours are put together below the game's own memory, from what it has.
 * Wherever the game has a list with something for each arena, they are treated as The Skull, which is the last one there.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "extras.h"
#include "gold.h"
#include "lost.h"
#include "memory.h"

bool arena_is_open(int32_t arena) {
    if (arena < THE_SKULL) return arena >= 0;
#ifdef OMK4_APART
    if (arena >= CHURCH) return arena < ARENA_NUMBERS && extras.gold_arenas && gold_is_there();
    return extras.lost_arenas;
#else
    return arena == THE_SKULL && extras.lost_arenas;
#endif
}
int32_t arena_beside(int32_t arena, int32_t by) {
    do arena = (arena + by + ARENA_NUMBERS) % ARENA_NUMBERS;
    while (!arena_is_open(arena));
    return arena;
}

#ifdef OMK4_APART
enum : uint32_t { LOST_PLACE = 0x00158000, ITS_MODEL = LOST_PLACE + 0x200, ITS_NAME = LOST_PLACE + 0x220, ITS_WORDS = LOST_PLACE + 0x230, ITS_LIST = LOST_PLACE + 0x240 };
enum { MODEL_1, MODEL_2, BEGINS, MODEL, ANGLES, SCRIPTS, PLAIN, LIGHTS, LAMP = 11, BRIGHTNESS = 14, FOLLOWS, WORDS };              /* of a record */

/* A part of a list: which of the model's meshes hangs where. */
struct listed { uint32_t head, model, ball; struct vector place; uint32_t mesh; };
static_assert(sizeof(struct listed) == 28);
enum : uint32_t { NOT_DRAWN = 4, NOTHING_BELOW = 8, LAST_ONE = 16, ANYWHERE = 0x80, STANDS = 0x800, NUMBER_1 = 0x100000 };              /* without a numbered part it is no arena */

/* The models that MK4.EXE has for them, and its list of Wind World: a sky of six pieces, nine mountains, and then the platform. */
enum : uint32_t { CLIFFS_MODEL = 0x00501204, WINDS_MODEL = 0x00501234, WINDS_LIST = 0x00502D44 };
enum { SKY_AND_MOUNTAINS = 17 };
enum : uint32_t { ENDINGS_NUMBER = 0x00550007 };   /* hell takes the place of the model that it is made of: 0x55, in the arenas' group */

static ref cliffs_list(uint32_t at) {
    struct listed *part = &GLOBAL(struct listed, at);
    memcpy(part, &GLOBAL(struct listed, WINDS_LIST), SKY_AND_MOUNTAINS * sizeof *part);
    part[SKY_AND_MOUNTAINS] = {STANDS | NOTHING_BELOW | LAST_ONE, CLIFFS_MODEL, 0, {0.0_f, 0.0_f, 0.0_f}, 0};
    return REF(at);
}
static ref hells_list(uint32_t at) {
    enum { MESHES = 3 };
    struct listed *part = &GLOBAL(struct listed, at);
    part[0] = {STANDS | ANYWHERE | LAST_ONE | NOT_DRAWN, ITS_MODEL, 0, {0.0_f, 0.0_f, 0.0_f}, 0};
    for (uint32_t i = 0; i < MESHES; i++) part[1 + i] = {STANDS | NOTHING_BELOW | !i * NUMBER_1 | (i == MESHES - 1) * LAST_ONE, ITS_MODEL, 0, {0.0_f, 0.0_f, 0.0_f}, i};
    return REF(at);
}
static ref empty_list(uint32_t at) {
    GLOBAL(struct listed, at) = {STANDS | ANYWHERE | LAST_ONE | NOTHING_BELOW | NOT_DRAWN | NUMBER_1, CLIFFS_MODEL, 0, {0.0_f, 0.0_f, 0.0_f}, 0};
    return REF(at);
}
/* The record of an arena that has none in the game. */
ref lost_arena(uint32_t arena) {
    const uint32_t at = LOST_PLACE + 4 * WORDS * (arena - THE_SKULL - 1), models[] = {arena == HELL ? (uint32_t)ITS_MODEL : (uint32_t)CLIFFS_MODEL,
                                                                                    arena == HELL ? (uint32_t)ITS_MODEL : arena == THE_CLIFF ? (uint32_t)WINDS_MODEL : (uint32_t)CLIFFS_MODEL};
    uint32_t *words = &GLOBAL(uint32_t, at);
    memcpy(words, &GLOBAL(uint32_t, ARENA_RECORDS + 4 * WORDS * (arena == THE_CLIFF ? WIND : WELL)), 4 * WORDS);
    for (int i = 0; i < 2; i++) words[MODEL_1 + i] = REF(models[i]);
    words[BEGINS] = words[ANGLES] = words[SCRIPTS] = words[PLAIN] = 0;
    if (arena == THE_CLIFF) {
        words[MODEL] = cliffs_list(ITS_LIST);
        words[BRIGHTNESS] = 0.5_f .bits;
    } else if (arena == HELL) {
        static const char name[16] = "hell_geo.geo";   /* nobody has such a file. Whoever gives the game its files makes this one */
        const uint32_t entry = ITS_MODEL + sizeof(struct model_record);
        memcpy(&GLOBAL(char, ITS_NAME), name, sizeof name);
        GLOBAL(struct file_entry, entry) = {ITS_NAME, ENDINGS_NUMBER & 0xFFFF, ENDINGS_NUMBER >> 16, 1};
        GLOBAL(struct model_record, ITS_MODEL).files = entry;
        words[MODEL] = hells_list(ITS_LIST);
    } else {
        words[MODEL] = empty_list(ITS_LIST);
        float light[8];                            /* four numbers, the lamp, and how bright it is */
        if (gold_arena_light(arena, light)) for (int i = 0; i < 8; i++) words[LIGHTS + i] = (uint32_t)(int32_t)(light[i] * 65536);
    }
    return REF(at);
}
static_assert(ITS_MODEL + sizeof(struct model_record) + sizeof(struct file_entry) <= ITS_NAME && ITS_NAME + 16 <= ITS_WORDS && ITS_WORDS + 12 <= ITS_LIST);
static_assert(LOST_PLACE + 4 * WORDS * (ARENA_NUMBERS - THE_SKULL - 1) <= ITS_MODEL);

fixed arena_room(uint32_t arena) { return arena == THE_CLIFF ? 6.0_f : 7.0_f; }

uint32_t lost_arena_name(uint32_t arena) {
    static const char names[][12] = {"Cliff", "Hell", "Church", "Netherealm", "Soul", "Ladder"};
    static_assert(sizeof names / sizeof *names == ARENA_NUMBERS - THE_CLIFF);
    memcpy(&GLOBAL(char, ITS_WORDS), names[arena - THE_CLIFF], sizeof *names);
    return ITS_WORDS;
}
#endif
