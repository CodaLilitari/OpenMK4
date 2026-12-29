/* Which sounds the game plays when. Playing them is the work of 004bd7c0.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"
#include "outside.h"
#include "roster.h"

void play_sound(int32_t number) { outside_sound(number); }

/* The lists have a sound in each half-word; 0 is none. */
static int32_t sound_at(uint32_t address) { return GLOBAL(const uint16_t, address); }
static void play_if_any(uint32_t address) { if (sound_at(address)) play_sound(sound_at(address)); }

/* The one that the word at R0 names. */
void play_at(void) {
    if ((int32_t)is_silent < 0 || (int32_t)R0 < 0) return;
    AR0 = R0;
    R0 = *VIEW(uint32_t, AR0);
    play_sound((int32_t)R0);
}
PORT(0048a010) { play_at(); }

void play_from_list(int list, uint32_t which) {
    static const struct { uint32_t first, count; } lists[] = {         /* SOUNDS_1 to SOUNDS_4 */
        {0x004ED998u, 51}, {0x004EDA00u, 113}, {0x004EDAE0u, 20}, {0x004EDD18u, 66}};
    R0 = which;
#ifdef OMK4_APART
    if (roster_there && list == SOUNDS_2 && which >= lists[list].count - 1) {
        if (golds_sound_2(which)) play_sound((int32_t)golds_sound_2(which));
        return;
    }
#endif
    if (which < lists[list].count) play_if_any(lists[list].first + 2 * which);
}
PORT(00489f50) { play_from_list(SOUNDS_1, R0); }
PORT(00489fe0) { play_from_list(SOUNDS_2, R0); }
PORT(0048a150) { play_from_list(SOUNDS_3, R0); }
PORT(0048a120) { play_from_list(SOUNDS_4, R0); }

void play_numbered(void) { play_sound((uint16_t)R2); }
PORT(00489f40) { play_numbered(); }

/* One of several, by chance: a list of whole words that begins with how many there are. */
void play_one_of(uint32_t list) {
    AR3 = REF(list) + 1;
    AR3 += random_below(*VIEW(uint32_t, REF(list)));
    R0 = R1 = *VIEW(uint32_t, AR3);
    R2 = (uint16_t)R0;
    play_sound((int32_t)R2);
}
PORT(00489ed0) { play_one_of(c->argument[0]); }
PORT(0048a240) { play_one_of(0x004ED980); }
PORT(0048a260) { play_one_of(0x004ED948); }
PORT(0048a270) { play_one_of(0x004ED810); }
PORT(0048a300) { play_one_of(0x004ED910); }
PORT(0048a310) { play_one_of(0x004ED900); }
PORT(0048a320) { play_one_of(0x004ED878); }
PORT(0048a330) { play_one_of(0x004ED8C8); }
PORT(0048a340) { play_one_of(0x004ED858); }
PORT(0048a350) { play_one_of(0x004ED868); }
PORT(0048a360) { play_one_of(0x004ED920); }
PORT(0048a390) { play_one_of(0x004ED8B0); }
PORT(0048a3a0) { play_one_of(0x004ED888); }
void play_random_step(void) { play_one_of(0x004ED898); }
PORT(0048a2f0) { play_random_step(); }
void air_sound(void) { play_one_of(0x004ED838); }
PORT(0048a3b0) { air_sound(); }
PORT(0048a370) { play_one_of(0x004ED8E0); }
PORT(0048a380) { play_one_of(0x004ED8F0); }

/* The voice of the fighter AR7, for occasion R0. Each occasion has a table by the kind of voice: a sound for each, or,
 * if it begins with 0, a list of several to choose from. */
void play_voice(void) {
    uint32_t character = SELF->character;
#ifdef OMK4_APART
    if (is_ours(character)) character = character == HUMAN_SMOKE ? (uint32_t)SCORPION : (uint32_t)SEKTOR;
    if (from_gold(character)) {
        uint32_t number = golds_voice(character, R0);
        if (number) play_sound((int32_t)number);
        return;
    }
#endif
    R1 = (uint32_t)(int32_t)GLOBAL(const int8_t, 0x004EDD00 + (character == KITANA ? REPTILE : character));
    AR0 = *VIEW(ref, REF(0x00540BC0) + R0);
    R0 = *VIEW(uint32_t, AR0);
    if (R0) return play_if_any(ADDRESS(AR0) + 2 * R1);
    AR0 = *VIEW(ref, AR0 + 1 + R1);
    if (!AR0) return;
    R0 = random_below((uint32_t)(int32_t)*VIEW(int16_t, AR0));
    play_if_any(ADDRESS(AR0) + 2 + 2 * R0);
}
PORT(0048a040) { play_voice(); }

/* A sound for the character of the fighter AR7, from list R0. In list 1 it is how he falls. */
void play_by_character(void) {
    AR0 = *VIEW(ref, REF(0x00540C60) + R0);
    if (from_gold(SELF->character)) return;        /* Gold has none for them */
    R1 = moves_like(SELF->character);
    play_if_any(ADDRESS(AR0) + 2 * R1);
}
PORT(0048a280) { play_by_character(); }

/* ---- two sounds that go on for as long as they are wanted -------------------------------------------------- */

#define wanted       GLOBAL(uint32_t, 0x00538730u)     /* a bit for each */
#define first_voice  GLOBAL(uint32_t, 0x0053FF24u)     /* the number for each while it plays, or 0 */
#define second_voice GLOBAL(uint32_t, 0x0053FF28u)
#define last_voice   GLOBAL(uint32_t, 0x005386F0u)     /* that of the sound started last */

static void want(uint32_t which) { R0 = which; wanted |= which; R1 = wanted; }
PORT(0048a180) { want(R0); }
void wanted_begin(void) {
    if (!first_voice && wanted & 1) {
        R2 = 505;
        play_numbered();
        first_voice = last_voice;
    }
    if (!second_voice && wanted & 2) {
        R2 = 510;
        play_numbered();
        second_voice = last_voice;
    }
}
PORT(0048a1b0) { wanted_begin(); }
void motor_on(void) {
    if (wanted & 1) return;
    want(1);
    wanted_begin();
}
PORT(0048a1a0) { first_voice = 0; }
static void stop(uint32_t *voice) {
    if (*voice) outside_voice_ends(*voice);
    *voice = 0;
}
static void second_off(void) { R1 = wanted &= ~2u; stop(&second_voice); }
void motor_off(void) { R1 = wanted &= ~1u; stop(&first_voice); }
PORT(0048a210) { second_off(); }
PORT(004988f0) { motor_off(); }
void sounds_let_go(void) {
    wanted = 0;
    motor_off();
    second_off();
}
PORT(0048a250) { play_one_of(0x004ED828u); }                                /* somebody burns */
