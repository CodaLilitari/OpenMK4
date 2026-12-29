/* The port with a memory of its own, for OpenMK4's engine.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifdef OMK4_APART
#include "engine.h"
#include "drawing.h"
#include "extras.h"
#include "gold.h"
#include "memory.h"
#include "outside.h"
#include "roster.h"
#include "settings.h"
#include "start.h"
#include "turns.h"
#include <initializer_list>
#include <math.h>
#include <stdlib.h>

/* ---- memory ------------------------------------------------------------------------------------------------------------- */

alignas(4096) uint8_t the_memory[MEMORY_BYTES];

/* Behind the game's data are a few words of ours, so that they are kept and put back with the rest. Then there is room for what the
 * original takes from Windows. */
enum : uint32_t { DATA_END = 0x00F9F000, OURS = 0x00FA0000, ROOM = 0x00FA7000 };
enum { SOUND_FILES = 2200 };
struct ours {
    uint32_t room_taken, voices, enter, waits;
    uint8_t loud[SOUND_FILES];                     /* 1 more than its loudness for each sound that is loaded, or 0 */
};
static_assert(OURS + sizeof(struct ours) <= MODEL_COLOURS && MODEL_COLOURS + (uint32_t)MODEL_NUMBERS <= MORE_TAKEN && MORE_PARTICLES + 800 * sizeof(struct particle) <= ROOM);
#define ours GLOBAL(struct ours, OURS)

uint32_t outside_memory(uint32_t bytes) {
    uint32_t at = ROOM + ours.room_taken;
    ours.room_taken += (bytes + 15) & ~15u;
    if (ROOM + ours.room_taken > MORE_PAGES) outside_fails(0);
    return at;
}

static uint32_t word_in(const uint8_t *file, size_t bytes, size_t at) {
    uint32_t word = 0;
    if (at + 4 <= bytes) memcpy(&word, file + at, 4);
    return word;
}
bool omk4_port_load(const uint8_t *exe, size_t bytes, const char **why) {
    /* The 1998 CD has SHA-256 45791cdf120f825d422b51be96ce856395808dca43c5f983aed33541fa9140f5. This is not as strict. */
    enum : uint32_t { BASE = 0x00400000, SECTIONS = 6, OPTIONAL = 20 };
    *why = "This is not a program for Windows.";
    size_t head = word_in(exe, bytes, 0x3C);
    if (word_in(exe, bytes, 0) << 16 != 0x5A4D0000u || word_in(exe, bytes, head) != 0x4550) return false;
    uint64_t sum = 0xCBF29CE484222325u;
    for (size_t i = 0; i < bytes; i++) sum = (sum ^ exe[i]) * 0x100000001B3u;
    *why = "This is not the MK4.EXE of the 1998 CD. OpenMK4 needs that one.";
    if (sum != 0xC7680224BADA5B30u) return false;
    memset(the_memory, 0, sizeof the_memory);
    roster_forget();
    uint32_t sections = word_in(exe, bytes, head + SECTIONS) & 0xFFFF;
    size_t section = head + 24 + (word_in(exe, bytes, head + OPTIONAL) & 0xFFFF);
    for (; sections; sections--, section += 40) {
        uint32_t at = BASE + word_in(exe, bytes, section + 12), count = word_in(exe, bytes, section + 16), from = word_in(exe, bytes, section + 20);
        bool is_code = word_in(exe, bytes, section + 36) & 0x20;
        if (!is_code && at < DATA_END && from + count <= bytes) memcpy(PLACE(at), exe + from, count);
    }
    return true;
}
uint32_t omk4_port_word(uint32_t address) { return GLOBAL(uint32_t, address); }
void omk4_port_set_word(uint32_t address, uint32_t value) { GLOBAL(uint32_t, address) = value; }

/* ---- calls by address ------------------------------------------------------------------------------------------------------ */

enum : uint32_t { CODE = 0x00401000, CODE_BYTES = 0xCF000 };
static uint16_t entry[CODE_BYTES];                 /* 0, or 1 more than the place in `body` */
static uint16_t golds_entry[(GOLDS_CODE_END - GOLDS_CODE) / 4];                          /* the same for routines that only Gold has (roster.h) */
static void (*body[8192])(call *c);
static uint16_t *entry_of(uint32_t routine) {
    if (routine - CODE < CODE_BYTES) return &entry[routine - CODE];
    return routine - GOLDS_CODE < GOLDS_CODE_END - GOLDS_CODE && !(routine & 3) ? &golds_entry[(routine - GOLDS_CODE) / 4] : nullptr;
}
static void entries_find(void) {
    uint16_t count = 0;
    for (const replacement *r = replacement::first; r; r = r->next) {
        body[count++] = r->body;
        *entry_of(r->address) = count;
    }
}
static Omk4PortHost host;
bool host_has_gold(uint32_t file) { return host.gold && host.gold(host.user, file); }
int host_gold_mesh(uint32_t file, uint32_t mesh) { return host.gold_mesh ? host.gold_mesh(host.user, file, mesh) : -1; }
[[noreturn]] static void fail_with(const char *why) {
    host.fails(host.user, why);
    abort();
}
static void run(uint32_t routine, call *c) {
    const uint16_t *its = entry_of(routine);
    if (!its || !*its) {
        static char why[80] = "The game wants to call a routine that is not there: ";
        size_t end = strlen(why);
        for (int digit = 28; digit >= 0; digit -= 4) why[end++] = "0123456789ABCDEF"[routine >> digit & 15];
        fail_with(why);
    }
    body[*its - 1](c);
}
void port_call(uint32_t routine) {
    call c = {};
    run(routine, &c);
}
void port_call_with(uint32_t routine, uint32_t argument) {
    call c = {0, {argument}};
    run(routine, &c);
}

/* ---- what the port asks for --------------------------------------------------------------------------------------------------- */

int32_t outside_file_size(const char *name) {
    size_t bytes = 0;
    free(host.file(host.user, name, &bytes));
    return (int32_t)bytes;
}
void outside_file_read(const char *name, void *to, int32_t bytes) {
    size_t there = 0;
    uint8_t *file = host.file(host.user, name, &there);
    if (file) memcpy(to, file, (size_t)bytes < there ? (size_t)bytes : there);
    free(file);
}

/* ---- sounds. The PC version has its own numbers for their files, and the music is on the CD ---------------------------------------- */

#define last_voice GLOBAL(int32_t, 0x005386F0u)
static uint32_t file_of(int32_t number) { return (uint32_t)(number > 100 ? number / 5 : number + 2000); }
static uint32_t track_of(int32_t number) {         /* 0 for a sound */
    enum { MUSIC = 0x004F5CC8, TRACKS = 16, FIRST_TRACK = 2 };
    if (number < 100) for (uint32_t i = 0; i < TRACKS; i++) if (GLOBAL(int32_t, MUSIC + 4 * i) == number) return i + FIRST_TRACK;
    return 0;
}
static void file_ends(uint32_t file) { if (file < SOUND_FILES) host.sound_ends(host.user, file); }
static void music_ends(void) {                     /* and what stands in for it */
    enum { LIKE_MUSIC = 5500, LIKE_MUSIC_TOO = 5520, NOT_THIS = 60 };
    host.music(host.user, 0, 0);
    for (int32_t number = 0; number < 100; number++) if (number != NOT_THIS) file_ends(file_of(number));
    for (int32_t number = LIKE_MUSIC; number <= LIKE_MUSIC_TOO; number += 5) file_ends(file_of(number));
}
void outside_sounds_end(void) {
    GLOBAL(uint32_t, 0x0053FF28u) = GLOBAL(uint32_t, 0x0053FF24u) = 0;
    host.sounds_end(host.user);
}
void outside_sound(int32_t asked) {
    enum { NOTHING_MORE = -1, ONLY_MUSIC_ENDS = -2 };
    int32_t number = (int16_t)asked;
    if (number == NOTHING_MORE || number == 0) {
        static const uint32_t long_ones[] = {312, 819, 1004, 1008, 1015, 1056};
        outside_sounds_end();
        for (uint32_t file : long_ones) file_ends(file);
        music_ends();
        return;
    }
    if (number == ONLY_MUSIC_ENDS || number < 100 || (number >= 5500 && number <= 5520)) music_ends();
    if (number == ONLY_MUSIC_ENDS) return;
    if (uint32_t track = track_of(number)) {
        enum { SECONDS = 0x004F5D00 };
        host.music(host.user, track, GLOBAL(uint32_t, SECONDS + 4 * track));
        return;
    }
    uint32_t file = file_of(number);
    last_voice = -1;
    if (file >= SOUND_FILES || !ours.loud[file]) return;                                 /* it does not belong to what is loaded */
    last_voice = (int32_t)++ours.voices;
    host.sound(host.user, file, powf((ours.loud[file] - 1) / 100.0f, 0.825f), ours.voices);         /* as DirectSound is told to: 1,650 for each tenth */
}
void outside_sound_ends(uint32_t asked) {
    int32_t number = (int16_t)asked;
    if (track_of(number)) host.music(host.user, 0, 0);
    else file_ends(file_of(number));
}
void outside_voice_ends(uint32_t voice) { host.voice_ends(host.user, voice); }

static void sound_is_there(int32_t number, int32_t level) {
    uint32_t file = file_of(number);
    int32_t loud = cut_to_whole(level * 0.7874015748031495);
    if (!track_of(number) && file < SOUND_FILES) ours.loud[file] = (uint8_t)(1 + (loud < 0 || loud > 100 ? 100 : loud));
}
/* A bank of Gold's, from that number on (roster.h). */
static void golds_sounds(uint32_t bank, uint32_t from) {
    struct golds_sound s;
    if (host.gold_bank) host.gold_bank(host.user, bank);
    for (uint32_t i = 0; golds_sound_in(bank, i, &s); i++) if (s.number >= from) sound_is_there((int32_t)s.number, (int32_t)s.loud);
}
/* One of ours has the names, and the sounds of those from whom he has his moves (ours.cpp). */
static void ours_speech(void) {
    enum { LOUD = 120 };
    if (host.gold_bank) host.gold_bank(host.user, OURS_SPEECH);
    for (uint32_t number : {SAYS_SMOKE, SMOKE_WINS, SAYS_CYBER, CYBER_WINS}) sound_is_there((int32_t)number, LOUD);
}
static void ours_sounds(uint32_t character) {
    ours_speech();
    if (character == HUMAN_SMOKE) return;
    for (uint32_t other : {SEKTOR, CYRAX}) golds_sounds(other + GOLDS_FIRST_CHARACTER, 0);
}
static void bank_is_there(uint32_t bank) {
    enum { BANKS = 0x004F5D48, BANK_COUNT = 47, IN_A_BANK = 170 };
    struct sound { int16_t number, loud; };
    if (bank >= BANK_COUNT) return;
    const struct sound *s = &GLOBAL(struct sound, BANKS + sizeof(struct sound) * IN_A_BANK * bank);
    for (int i = 0; i < IN_A_BANK && s[i].number != -1; i++) sound_is_there(s[i].number, s[i].loud);
}
/* What is needed now: a bank has a number and a loudness for each of its sounds. The others can no longer be heard. */
void outside_banks(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    enum { FOR_SIGNING_UP = 6, FOR_CHOOSING = 30 };                                     /* with everybody's name */
    memset(ours.loud, 0, sizeof ours.loud);
    for (uint32_t bank : {a, b, c, d}) {
        if ((bank == FOR_CHOOSING || bank == FOR_SIGNING_UP) && roster_on) {
            golds_sounds(GOLDS_MENU_SOUNDS, GOLDS_FIRST_SOUND);
            ours_speech();
        }
        if (bank != 0xFFFFFFFF && bank >= OURS_BANKS) {
            const uint32_t character = bank - OURS_BANKS;
            ours_sounds(character);
            if (smokes(character)) bank_is_there(REPTILE);                               /* he vanishes */
            bank = original_of(character);
        }
        if (bank != 0xFFFFFFFF && bank >= GOLDS_BANKS) golds_sounds(bank - GOLDS_BANKS + GOLDS_FIRST_CHARACTER, 0);
        bank_is_there(bank);
    }
}

/* ---- films ---------------------------------------------------------------------------------------------------------------------- */

/* The same film on Gold's disc: 30 pictures a second and not 15, and sound from two sides. That goes for the characters' stories and their
 * ends. The game's beginning stays what it is, for Gold's is about another game. */
static const char *film_on_disc(uint32_t film) {
    enum { FIRST_STORY = 3, FIRST_END = 19, BEHIND_ENDS = 34, FIRST_END_THERE = 26 };
    if (film >= GOLDS_FILMS) return golds_film(film - GOLDS_FILMS);
    if (!extras.gold || film < FIRST_STORY || film >= BEHIND_ENDS) return nullptr;
    return golds_film(film < FIRST_END ? film : film - FIRST_END + FIRST_END_THERE);
}
int outside_film(uint32_t film, uint32_t may_end) {
    enum { FILMS = 0x004F5850, FILM_COUNT = 39, SOMEBODY_ENDED_IT = 10, THERE_IS_NONE = -1 };
    struct reel { uint32_t name, first, last, next; };                                    /* `next` goes on where this one ends */
    bool ended = false;
    host.music(host.user, 0, 0);
    host.sounds_end(host.user);
    if (const char *name = host.gold_film ? film_on_disc(film) : nullptr) {
        const int played = host.gold_film(host.user, name, may_end);
        if (played != THERE_IS_NONE) ended = played, film = FILM_COUNT;
    }
    for (int parts = 0; film < FILM_COUNT && !ended && parts < FILM_COUNT; parts++) {
        const struct reel &f = GLOBAL(struct reel, FILMS + 16 * film);
        ended = host.film(host.user, &GLOBAL(char, f.name), f.first, f.last, may_end);
        film = f.next;
    }
    omk4_port_wait_for_release();
    return ended ? SOMEBODY_ENDED_IT : 0;
}

/* ---- the rest --------------------------------------------------------------------------------------------------------------------- */

int outside_key(uint32_t key) {
    enum { ENTER = 13 };
    return key == ENTER && ours.enter;
}
#define is_paused GLOBAL(uint32_t, 0x00AB2214u)
void outside_menu(uint32_t which) {
    if (which != PAUSED) return;
    is_paused = 1;
    host.pause(host.user);
}
void outside_ends(void) { host.leave(host.user); }
void outside_fails(uint32_t text) { fail_with(text ? &GLOBAL(char, text) : "The game has no more room."); }

/* As much of sprintf as the game's texts need: %d, %02d and %s. */
void outside_words(char *to, uint32_t format, uint32_t a, uint32_t b) {
    uint32_t argument = a;
    for (const char *from = &GLOBAL(char, format); *from; from++) {
        if (*from != '%') {
            *to++ = *from;
            continue;
        }
        from++;
        char fill = ' ';
        int width = 0;
        if (*from == '0') fill = '0';
        for (; *from >= '0' && *from <= '9'; from++) width = 10 * width + *from - '0';
        if (*from == 's') {
            for (const char *text = &GLOBAL(char, argument); *text;) *to++ = *text++;
        } else if (*from == 'c') {
            *to++ = (char)argument;
        } else if (*from == 'd') {
            char digits[12];
            int count = 0;
            uint32_t value = (int32_t)argument < 0 ? 0 - argument : argument;
            do digits[count++] = (char)('0' + value % 10); while (value /= 10);
            if ((int32_t)argument < 0) digits[count++] = '-';
            for (int i = count; i < width; i++) *to++ = fill;
            while (count) *to++ = digits[--count];
        } else {
            *to++ = *from;                         /* %% */
            continue;
        }
        argument = b;
    }
    *to = 0;
}

/* ---- the game ------------------------------------------------------------------------------------------------------------------- */

void omk4_port_start(const Omk4PortHost *asked) {
    static const Omk4PortSettings as_in_1998 = OMK4_PORT_SETTINGS_1998;
    host = *asked;
    if (!body[0]) entries_find();
    omk4_port_set(&as_in_1998);
    program_starts();
}

void omk4_port_set(const Omk4PortSettings *s) {
    what_is_kept.set.level = s->level;
    what_is_kept.set.rounds = s->rounds;
    what_is_kept.set.continues = s->continues;
    what_is_kept.set.versus = s->versus_screen;
    what_is_kept.set.blood = s->blood;
    what_is_kept.set.lamps = s->lamps;
    what_is_kept.set.easy_fatalities = s->easy_fatalities;
}
static_assert(offsetof(struct kept, between) == OMK4_PORT_KEPT_BYTES_1998);
static_assert((int)OMK4_PORT_KEPT_BYTES_1998 + (int)GOLDS_FIGHTERS == (int)OMK4_PORT_KEPT_BYTES);
void omk4_port_keep(uint8_t to[OMK4_PORT_KEPT_BYTES]) {
    settings_note();
    memcpy(to, &what_is_kept, OMK4_PORT_KEPT_BYTES_1998);
    golds_films_keep(to + OMK4_PORT_KEPT_BYTES_1998);
}
bool omk4_port_recall(const uint8_t *from, size_t bytes) {
    if (bytes != OMK4_PORT_KEPT_BYTES && bytes != OMK4_PORT_KEPT_BYTES_1998) return false;
    memcpy(&what_is_kept, from, OMK4_PORT_KEPT_BYTES_1998);
    if (bytes == OMK4_PORT_KEPT_BYTES) golds_films_recall(from + OMK4_PORT_KEPT_BYTES_1998);
    return true;
}

/* The arcade's switches: a bit that is 0 for each that is pressed. */
#define switches_moves  GLOBAL(uint32_t, 0x004D30A4u)
#define switches_low    GLOBAL(uint32_t, 0x004D30A8u)
#define switches_unused GLOBAL(uint32_t, 0x004D30ACu)
#define switches_start  GLOBAL(uint32_t, 0x004D30B0u)
static void switches_set(const uint16_t held[2]) {
    static const uint16_t start[2] = {0x4, 0x20}, key_9[2] = {0x1000, 0x1}, key_10[2] = {0x800, 0x2};
    uint32_t moves = 0, low = 0, begin = 0;
    for (int player = 0; player < 2; player++) {
        uint32_t h = held[player];
        if (h & OMK4_PORT_UP) h &= ~(uint32_t)OMK4_PORT_DOWN;
        if (h & OMK4_PORT_LEFT) h &= ~(uint32_t)OMK4_PORT_RIGHT;
        moves |= (h & 0x7F) << 8 * player;
        low |= (h >> 8 & 7) << 4 * player;
        if (h & OMK4_PORT_START) begin |= start[player];
        if (h & OMK4_PORT_KEY_9) begin |= key_9[player];
        if (h & OMK4_PORT_KEY_10) begin |= key_10[player];
    }
    if (ours.waits) {
        if (!(moves | low | begin | ours.enter)) ours.waits = 0;
        moves = low = begin = 0;
    }
    GLOBAL(uint32_t, 0x005412E8u) = switches_unused = 0xFFFFFFFFu;
    GLOBAL(uint32_t, 0x005414FCu) = switches_start = ~begin;
    GLOBAL(uint32_t, 0x005412ECu) = switches_moves = ~moves;
    GLOBAL(uint32_t, 0x005412F0u) = switches_low = ~low;
}
void omk4_port_wait_for_release(void) { ours.waits = 1; }
void omk4_port_frame(const uint16_t held[2], bool enter, bool drawn) {
    ours.enter = enter;
    switches_set(held);
    gold_frame(drawn, is_paused);
    notes_given();
    program_goes_on(drawn);
}
void omk4_port_wants_pause(void) { GLOBAL(uint32_t, 0x0054179Cu) = 1; }
bool omk4_port_is_paused(void) { return is_paused; }
bool omk4_port_roster(void) { return roster_on; }
void omk4_port_go_on(Omk4PortGoOn with) {
    is_paused = 0;
    if (with == OMK4_PORT_MOVES_LIST) GLOBAL(uint32_t, 0x00541798u) = 1;
    if (with == OMK4_PORT_MATCH_AGAIN) GLOBAL(uint32_t, 0x00541794u) = 1;
    if (with == OMK4_PORT_QUIT_MATCH) GLOBAL(uint32_t, 0x00541790u) = 1;
    ours.waits = 1;
}

/* ---- the picture ---------------------------------------------------------------------------------------------------------------- */

static_assert(sizeof(Omk4PortTriangle) == sizeof(struct triangle) && offsetof(Omk4PortTriangle, how) == offsetof(struct triangle, how));
static_assert((int)OMK4_PORT_FLASHED == (int)FLASHED);
static_assert(sizeof(Omk4PortCorner) == sizeof(struct fine));
void omk4_port_widen(int32_t points) { screen_wider = points < 0 ? 0 : points > 640 ? 640 : points; }
Omk4PortPicture omk4_port_picture(void) {
    enum { DEPTHS = 2048 };                        /* depth_order knows no more */
    static uint16_t order[MOST_TRIANGLES];
    uint32_t first[DEPTHS + 1] = {};
    int32_t count = triangle_count;
    for (int32_t i = 0; i < count; i++) first[the_triangles[i].depth % DEPTHS]++;
    for (int depth = DEPTHS - 1; depth >= 0; depth--) first[depth] += first[depth + 1];   /* so many are at least as far away */
    /* Of equal ones the last comes first. That goes for a piece among triangles, too. */
    uint16_t equal[DEPTHS] = {};
    const Omk4PortPiece *piece;
    const int32_t pieces = gold_pieces(&piece);
    for (int32_t i = pieces - 1, last = count; i >= 0; i--) {
        while (last > gold_made_after(i)) equal[the_triangles[--last].depth % DEPTHS]++;
        const int depth = piece[i].depth % DEPTHS;
        const_cast<Omk4PortPiece *>(piece)[i].after = (int32_t)first[depth + 1] + equal[depth];
    }
    for (int32_t i = 0; i < count; i++) order[--first[the_triangles[i].depth % DEPTHS]] = (uint16_t)i;
    const uint32_t flash = GLOBAL(uint32_t, 0x004D3814u), light = GLOBAL(uint32_t, 0x004D37C8u);          /* effects_moves.cpp sets them */
    Omk4PortPicture p = {count, (const Omk4PortTriangle *)the_triangles, (const Omk4PortCorner(*)[3])fine_corners, order, {}, 0,
                         (uint16_t)(flash >> 16), (uint8_t)light, pieces, piece};
    for (uint32_t i = 0; i < OMK4_PORT_PAGES; i++) {
        bool more = i >= 16;
        p.page[i] = &GLOBAL(uint16_t, more ? MORE_PAGES + 0x20000 * (i - 16) : the_pages + 0x20000 * i);
        uint8_t &changed = GLOBAL(uint8_t, more ? MORE_CHANGED + i - 16 : 0x00F6BF28 + i);
        if (changed) p.changed |= 1u << i;
        changed = 0;
    }
    return p;
}
#endif
