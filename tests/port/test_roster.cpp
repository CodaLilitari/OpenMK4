/* Tests of what OpenMK4 adds to the game's fighters (src/port/roster.h), as far as it needs no disc: whose blood it is, and how far the
 * plates on a cyborg's chest are open.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "core/omk4_gold_ours.h"
#include "port/extras.h"
#include "port/game.h"
#include "port/gold.h"
#include "port/roster.h"

#include <stdio.h>

static int checks, failures;
#define CHECK(what) (checks++, (what) || (failures++, printf("%s:%d: %s\n", __FILE__, __LINE__, #what)))

enum : uint32_t { POOL = 0x00700000, OBJECTS = 200, WORDS = sizeof(struct object) / 4, OF_THE_GAMES = 0x001F78EF /* flags */, FIGHT = 4, VERSUS = 5, FINISHING = 11 };
static ref number(uint32_t which) { return REF(POOL) + which * WORDS; }

static void meet(uint32_t one, uint32_t other) {
    character_1 = one;
    character_2 = other;
    for (uint32_t i = 0; i < OBJECTS; i++) OBJECT(number(i))->flags = OF_THE_GAMES;
    notes_given();
}
static uint32_t flags_of(ref of) { return VIEW(struct object, of)->flags; }

/* Everybody against everybody. A note goes from a fighter to what flies off him, and on to what comes off that. */
static void test_whose_blood(void) {
    the_objects = REF(POOL);
    fighter_1 = number(3);
    fighter_2 = number(77);
    roster_there = roster_on = true;
    auto cyborg = [](uint32_t who) { return who == CYRAX || who == SEKTOR || who == SMOKE || who == CYBER_SUB_ZERO; };
    const ref drop = number(100), of_the_drop = number(199), after_all = number(OBJECTS), before_all = REF(POOL) - WORDS;
    static const uint32_t phases[] = {FIGHT, FINISHING};
    for (uint32_t phase : phases) {
        game_phase = phase;
        for (uint32_t one = 0; one < ALL_CHARACTERS; one++) {
            for (uint32_t other = 0; other < ALL_CHARACTERS; other++) {
                meet(one, other);
                for (uint32_t side = 0; side < 2; side++) {
                    const ref he = side ? fighter_2 : fighter_1;
                    const uint32_t note = !cyborg(one) && !cyborg(other) ? 0u : cyborg(side ? other : one) ? +HAS_OIL : +HAS_BLOOD;
                    CHECK(note_of(he) == note && flags_of(he) == (OF_THE_GAMES | note));
                    OBJECT(drop)->flags = OBJECT(of_the_drop)->flags = 0x4000;
                    bleeds(drop, he);
                    bleeds(of_the_drop, drop);
                    CHECK(flags_of(drop) == (0x4000 | note) && flags_of(of_the_drop) == (0x4000 | note));
                }
            }
        }
    }
    meet(SCORPION, CYRAX);
    const uint32_t place = offsetof(struct object, position) / 4;
    CHECK(note_of(fighter_2 + place) == HAS_OIL && !note_of(fighter_2 + place + 1) && !note_of(fighter_2 + 1));         /* his place will do, */
    CHECK(!note_of(number(5)) && !note_of(after_all) && !note_of(before_all) && !note_of(0));      /* but nobody else has one */
    meat_2 = 1;                                    /* whoever wears Meat is made of it */
    meet(SCORPION, CYRAX);
    CHECK(!note_of(fighter_1) && !note_of(fighter_2));
    meet(SEKTOR, CYRAX);
    CHECK(note_of(fighter_1) == HAS_OIL && note_of(fighter_2) == HAS_BLOOD);
    meat_2 = 0;
    game_phase = VERSUS;
    meet(SEKTOR, CYRAX);
    CHECK(flags_of(fighter_1) == OF_THE_GAMES && flags_of(fighter_2) == OF_THE_GAMES);
    game_phase = FIGHT;
    roster_on = false;
    meet(SEKTOR, CYRAX);
    CHECK(flags_of(fighter_1) == OF_THE_GAMES && flags_of(fighter_2) == OF_THE_GAMES);
    roster_on = true;
}

/* Only pictures of blood become oil, not flesh and bones, and not what somebody else has lost. */
static void test_oil(void) {
    enum : uint32_t { SHARED = 0x0050908C, SHARED_2 = 0x0050F290, SCORPIONS = 0x00500D90 };
    static const uint16_t blood[][2] = {{0, 12}, {145, 161}}, blood_2[][2] = {{36, 40}, {74, 99}, {124, 152}};
    auto among = [](uint32_t mesh, const uint16_t (*list)[2], int count) {
        for (int i = 0; i < count; i++) if (mesh >= list[i][0] && mesh <= list[i][1]) return true;
        return false;
    };
    meet(SCORPION, CYRAX);
    round_winner = 0;
    for (uint32_t mesh = 0; mesh < 256; mesh++) {
        CHECK(shows_oil(HAS_OIL, SHARED, mesh) == among(mesh, blood, 2) && shows_oil(HAS_OIL, SHARED_2, mesh) == among(mesh, blood_2, 3));
        CHECK(!shows_oil(HAS_OIL, SCORPIONS, mesh) && !shows_oil(HAS_BLOOD, SHARED, mesh) && !shows_oil(0, SHARED, mesh));
    }
    round_winner = 1;                              /* what has no note is the loser's */
    CHECK(shows_oil(0, SHARED, 0) && !shows_oil(HAS_BLOOD, SHARED, 0) && shows_oil(HAS_OIL, SHARED, 0));
    round_winner = 2;
    CHECK(!shows_oil(0, SHARED, 0) && !shows_oil(HAS_BLOOD, SHARED, 0) && shows_oil(HAS_OIL, SHARED, 0));
    meet(CYRAX, SCORPION);
    CHECK(shows_oil(0, SHARED, 0));
    extras.red_blood = 1;
    CHECK(!shows_oil(0, SHARED, 0) && !shows_oil(HAS_OIL, SHARED, 0));
    extras.red_blood = 0;
    roster_on = false;
    CHECK(!shows_oil(0, SHARED, 0) && !shows_oil(HAS_OIL, SHARED, 0));
    roster_on = true;
    round_winner = 0;
}

static void test_plates(void) {
    enum : uint32_t { TO_BRACE = 0x8C558E1C, BRACED = 0x8C558E28, LAST = OMK4_OURS_PLATES + OMK4_OURS_PLATES_STEPS - 1 };
    struct object *he = OBJECT(number(5));
    auto at = [he](ref animation, int32_t frame) {
        he->animation = animation;
        he->frame = frame;
        return plates_of(number(5));
    };
    uint32_t before = 0;
    CHECK(!at(golds_ref(TO_BRACE), 0) && at(golds_ref(TO_BRACE), 3) >= OMK4_OURS_PLATES && at(golds_ref(TO_BRACE), 19) == LAST);
    for (int32_t frame = 0; frame < 20; frame++) {
        const uint32_t now = at(golds_ref(TO_BRACE), frame);
        CHECK(now >= before && now <= LAST && (frame < 12 || now == LAST));
        before = now;
    }
    for (int32_t frame = 0; frame < 13; frame++) {
        const uint32_t now = at(golds_ref(BRACED), frame);
        CHECK(now <= before && (!now || now >= OMK4_OURS_PLATES) && (frame > 2 || now == LAST));
        before = now;
    }
    CHECK(!before && !at(golds_ref(TO_BRACE) - 3, 12) && !at(golds_ref(BRACED) + 3, 12));

    static const char *const bodies[] = {"CY_GEO", "CY_A_GEO", "SE_GEO", "SE_A_GEO", "SE_GEO:CHARCOAL", "SE_A_GEO:BLUE"};
    static const char *const others[] = {"SZ_GEO:GRAY", "CY_FAT_G", "CY_M_GEO", "VS_SE_GE:BLUE", "KI_GEO", "OURS_FOR"};
    for (const char *name : bodies) CHECK(gold_has_plates(gold_file_named(name)));
    for (const char *name : others) CHECK(!gold_has_plates(gold_file_named(name)));
    CHECK(!gold_has_plates(gold_file_named("NOBODY")) && !gold_has_plates(65535));
}

int main(void) {
    test_whose_blood();
    test_oil();
    test_plates();
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
