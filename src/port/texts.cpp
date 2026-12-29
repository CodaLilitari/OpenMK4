/* Text: what is written over a fight and in the menus. A text is a flat object with a single part, and that is drawn once
 * for each letter: its particles are the letters.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "game.h"

struct letter { ref next; fixed x, y; ref mesh; uint32_t unused[3]; };
static_assert(sizeof(struct letter) == sizeof(struct particle), "a letter is a particle");
struct letter_mesh { uint32_t unknown[3]; fixed width; };

#define THE_FONTS   REF(0x0053FF58u)               /* the lists of their letters */
#define LETTER_GAPS REF(0x004D3338u)               /* what is left free between two in each */
#define as_wide_as_they_are GLOBAL(int8_t, 0x004F1E24u)        /* 0: all take the same room */
enum { FLAT_TEXT = 0x20000 };

/* The mesh AR1 for the letter R0 of the font AR2. A font begins with ranges of letters, the first and the last of each, up
 * to a 0. The meshes follow after one more word. */
static uint32_t font_word(uint32_t i) { return *VIEW(uint32_t, AR2 + i); }
static void letter_of_font(void) {
    int32_t letter = (int32_t)R0;
    uint32_t i = 0, before = 0, first;
    while ((first = font_word(i)) && !(letter >= (int32_t)first && letter <= (int32_t)font_word(i + 1))) {
        before += font_word(i + 1) - first + 1;
        i += 2;
    }
    if (first) {
        before += R0 - first;
        for (i += 2; font_word(i); i++) {}
    } else {
        before = 0;
    }
    R3 = 0;
    AR1 = font_word(before + i + 2);
}
PORT(00457820) { letter_of_font(); }

static uint32_t length_of(const uint8_t *text) {
    uint32_t n = 0;
    while (text[n]) n++;
    return n;
}
PORT(004578d0) { c->result = length_of((const uint8_t *)(uintptr_t)c->argument[0]); }

/* The text AR1 as an object of the kind R0, in the font R1 and with its left end at F3 and F4: AR0, or zero is set. F1 is how
 * long it has become. */
void text_make(void) {
    ref ar2 = AR2;
    uint32_t kind = R0, font = R1;
    const uint8_t *text = VIEW(uint8_t, AR1);
    fixed gap = VIEW(fixed, LETTER_GAPS)[font];
    ref object = object_create();
    if (object) {
        struct object *it = OBJECT(object);
        it->kind = kind;
        it->position.x = F3;
        it->position.y = F4;
        it->flags |= FLAT_TEXT;
        show_flat(drawn_fe14, AR0, 0xA2);
        part_create();
        PART(AR0)->mesh = 0;
        it->parts = AR0;
        PART(AR0)->siblings.next = object;
        R0 = length_of(text);
        part_add_particles(AR0, R0);
        F1 = 0.0_f;
        for (;; text++) {
            struct letter *here = EDIT(struct letter, AR0);
            here->x = F1;
            here->y = 0.0_f;
            R0 = *text;
            AR2 = VIEW(uint32_t, THE_FONTS)[font];
            letter_of_font();
            here->mesh = AR1;
            fixed width = VIEW(struct letter_mesh, AR1)->width;
            if (as_wide_as_they_are) {
                F1 = F1 + (width + gap);
            } else {
                F1 = F1 + (0.03_f + gap);
                here->x = here->x - halved(width);
            }
            AR0 = here->next;
            if (!AR0) break;
        }
        AR0 = object;
    }
    AR2 = ar2;
}
PORT(004578f0) { text_make(); }

/* The same with its right end there. */
void text_make_up_to(void) {
    uint32_t font = R1;
    text_make();
    if (!(FLAGS & ZERO)) {
        struct object *it = OBJECT(AR0);
        F0 = it->position.x;
        it->position.x = F0 - F1 * 512.0_f;
    }
    R1 = font;
}
PORT(00457b30) { text_make_up_to(); }

/* The same with its middle there. */
void text_make_centred(void) {
    uint32_t font = R1;
    text_make();
    if (!(FLAGS & ZERO)) OBJECT(AR0)->position.x += halved(number_in((0u - R1) << 9));
    R1 = font;
}
PORT(00457ac0) { text_make_centred(); }

/* The number R0 as a text, AR0: with two digits at least if R6 is 2. */
#define NUMBER_TEXT 0x00538140u
static void number_as_text(void) {
    AR0 = REF(NUMBER_TEXT);
    ((int (*)(uint32_t, uint32_t, ...))0x004C4210)(NUMBER_TEXT, R6 == 2 ? 0x004D36C8u : 0x004D36D0u, R0);       /* sprintf, %02d or %d */
}
PORT(00426540) { number_as_text(); }

/* The number R0 as an object of the kind R2 in the font R1, at F3 and F4: AR0, or zero is set. */
static void number_make(void (*make)(void)) {
    uint32_t digits = R6;
    ref ar1 = AR1;
    number_as_text();
    if (LEAVE) return;
    AR1 = AR0;
    R0 = R2;
    make();
    if (LEAVE) return;
    AR1 = ar1;
    R6 = digits;
    set_flag(ZERO, !AR0);
}
void number_from_left(void) { number_make(text_make); }
PORT(00426300) { number_from_left(); }
void number_centred(void) { number_make(text_make_centred); }
PORT(004263c0) { number_centred(); }
void number_up_to(void) { number_make(text_make_up_to); }
PORT(00426480) { number_up_to(); }

/* Text for the arcade program has a letter in each word. AR1 is where it goes, with a letter in each byte. */
void letters_packed(void) {
    const uint32_t *from = VIEW(uint32_t, AR0);
    for (uint32_t i = 0;; i++) {
        EDIT(uint8_t, AR1)[i] = (uint8_t)from[i];
        if (!from[i]) break;
    }
}
PORT(00426590) { letters_packed(); }
