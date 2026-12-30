/* Which of Mortal Kombat Gold's meshes stand for the PC version's (gold.h). Its arenas are in gold_arenas.cpp.
 *
 * The pairs were found by comparing the two games' lists of parts: the same bone, at the same place, with a mesh of the same size.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifdef OMK4_APART
#include "gold.h"
#include "drawing.h"
#include "extras.h"
#include "memory.h"
#include "roster.h"
#include "start.h"
#include <math.h>

/* ---- pairs ----------------------------------------------------------------------------------------------------------- */

enum file : uint8_t {
    WEAPONS, SHARED, SHARED_2, SHARED_3, SPIKES_AND_MASKS, SKULLS, FIRST_ARENA, FIRST_TWIN = FIRST_ARENA + 26,
    SAME_NAME = 254, NOTHING = 255
};
static const char *const own_names[] = {
    "WEAPON_G", "SHARED_G", "SHARE2_G", "SHARE3_G", "MK4FONT1", "MK4FONT3",
    /* the arenas: Gold's, and with a star the prototype's (omk4_proto.h) */
    "LAIR_GEO", "WELL_GEO", "ELDER_GE", "TOMB_GEO", "WIND_GEO", "SNAKE_GE", "SHAOLIN_", "FOREST_G", "PRISON_G", "ICE_PIT_", "CHURCH_G", "NREALM_G",
    "CAVE_GEO", "NIGHTS_G",
    "*LAIR_GEO", "*WELL_GEO", "*ELDER_GE", "*TOMB_GEO", "*WIND_GEO", "*SNAKE_GE", "*SHAOLIN_", "*FOREST_G", "*PRISON_G", "*ICE_PIT_", "*SKULL_GE",
    "*HELL_GEO"};
static_assert(sizeof own_names / sizeof *own_names == FIRST_TWIN);

/* The PC version's meshes `first` to `last` are Gold's from `to` on. ALL_ONE: they are all this one. */
struct run { uint8_t first, last, file, to; };
enum : uint8_t { ALL_ONE = 0x80 };
/* What no run has is the PC version's own. If there are no runs at all, the numbers are the same. */
static const struct run cage[] = {{0, 2, SAME_NAME, 0}, {3, 17, SAME_NAME, 4}, {18, 29, SAME_NAME, 20}};
static const struct run cage_glasses[] = {{2, 2, SAME_NAME, 3}, {17, 17, SAME_NAME, 19}};
static const struct run kang[] = {{0, 9, SAME_NAME, 0}, {10, 25, SAME_NAME, 11}, {26, 31, SAME_NAME, 28}};
static const struct run kang_shirt[] = {{1, 1, SAME_NAME, 10}, {17, 17, SAME_NAME, 27}};
static const struct run kang_bare[] = {{0, 25, SAME_NAME, 0}, {26, 31, SAME_NAME, 27}};
static const struct run kai_a[] = {{0, 9, SAME_NAME, 0}, {10, 10, NOTHING, 0}, {11, 26, SAME_NAME, 10}, {27, 27, NOTHING, 0}, {28, 33, SAME_NAME, 27}};
static const struct run kai_e[] = {{0, 2, SAME_NAME, 0}, {3, 3, NOTHING, 0}, {4, 9, SAME_NAME, 3}, {10, 10, NOTHING, 0}, {11, 16, SAME_NAME, 9},
                                   {17, 19, SAME_NAME, 16}, {20, 20, NOTHING, 0}, {21, 26, SAME_NAME, 20}, {27, 27, NOTHING, 0}, {28, 33, SAME_NAME, 27}};
static const struct run saibot_e[] = {{0, 8, SAME_NAME, 0}, {9, 9, NOTHING, 0}, {10, 31, SAME_NAME, 9}};
static const struct run braid[] = {{0, 30, SAME_NAME, 0}, {31, 41, SAME_NAME, ALL_ONE | 30}, {42, 53, SAME_NAME, 31}};          /* Sonya's and Fujin's */
static const struct run shinnok[] = {{0, 8, SAME_NAME, 0}, {9, 23, SAME_NAME, 10}, {24, 29, SAME_NAME, 26}};
static const struct run shinnok_collar[] = {{1, 1, SAME_NAME, 9}, {16, 16, SAME_NAME, 25}};
static const struct run zero_a[] = {{0, 12, SAME_NAME, 0}, {13, 13, NOTHING, 0}, {14, 16, SAME_NAME, 13}, {17, 17, NOTHING, 0}, {18, 30, SAME_NAME, 16},
                                    {31, 31, NOTHING, 0}, {32, 34, SAME_NAME, 29}, {35, 35, NOTHING, 0}, {36, 40, SAME_NAME, 32}};
static const struct run shared[] = {
    {0, 16, SHARED_3, 15},                                                               /* blood, organs */
    {17, 20, WEAPONS, 87},                                                               /* Scorpion's spear and its rope */
    {21, 41, SHARED, 0},                                                                 /* Raiden's light when he goes elsewhere */
    {42, 57, SHARED, 21}, {58, 72, SHARED_3, 0},                                         /* fireballs, the ice clone */
    {73, 82, SHARED, 37},                                                                /* a splinter of ice, more fireballs */
    {84, 95, SHARED, 48},                                                                /* the wind that lifts somebody */
    {96, 112, WEAPONS, 17}, {113, 123, WEAPONS, ALL_ONE | 34}, {124, 126, WEAPONS, 35}, {127, 128, WEAPONS, 41}};
static const struct run shared_2[] = {
    {0, 0, SPIKES_AND_MASKS, 0}, {1, 2, WEAPONS, 15}, {3, 3, WEAPONS, 46},               /* spikes, two weapons, a staff */
    {4, 7, SKULLS, 0}, {8, 10, SPIKES_AND_MASKS, 1}, {11, 26, SHARED_3, 34},             /* two skulls with their jaws, three masks, one without his skin */
    {27, 27, WEAPONS, 91}, {28, 29, SHARED_2, 0},                                        /* what Cage leaves behind him. In his other colour it is only here */
    {32, 33, SHARED_3, 32}, {34, 34, WEAPONS, 43}, {41, 56, SHARED_2, 2}};
static const struct run necks[] = {{0, 13, WEAPONS, 0}};                                  /* whose heads are off */
static const struct run eaten[] = {{0, 0, SHARED_3, 37}};                                 /* a head without its skin */

static const struct twin {
    const char *name;                              /* on the PC, and for SAME_NAME on the disc, too */
    const struct run *runs; uint8_t count;
    const struct run *more; uint8_t more_count;    /* what is there besides */
} twins[] = {
#define RUNS(list) list, sizeof(list) / sizeof(*(list))
#define ALL_THE_SAME nullptr, 0
#define NO_MORE nullptr, 0
    {"SC_GEO", ALL_THE_SAME, NO_MORE}, {"SC_A_GEO", ALL_THE_SAME, NO_MORE}, {"SC_G_GEO", ALL_THE_SAME, NO_MORE},
    {"SZ_GEO", ALL_THE_SAME, NO_MORE}, {"SZ_A_GEO", RUNS(zero_a), NO_MORE}, {"SZ_G_GEO", ALL_THE_SAME, NO_MORE},
    {"RA_GEO", ALL_THE_SAME, NO_MORE}, {"RA_A_GEO", ALL_THE_SAME, NO_MORE}, {"RA_G_GEO", ALL_THE_SAME, NO_MORE},
    {"LK_GEO", RUNS(kang), RUNS(kang_shirt)}, {"LK_A_GEO", RUNS(kang_bare), NO_MORE}, {"LK_G_GEO", RUNS(kang_bare), NO_MORE},
    {"JC_GEO", RUNS(cage), RUNS(cage_glasses)}, {"JC_A_GEO", RUNS(cage), RUNS(cage_glasses)}, {"JC_E_GEO", RUNS(cage), RUNS(cage_glasses)},
    {"SB_GEO", RUNS(braid), NO_MORE}, {"SB_A_GEO", RUNS(braid), NO_MORE}, {"SB_E_GEO", RUNS(braid), NO_MORE},
    {"WG_GEO", RUNS(braid), NO_MORE}, {"WG_A_GEO", RUNS(braid), NO_MORE},
    {"TA_GEO", ALL_THE_SAME, NO_MORE}, {"TA_A_GEO", ALL_THE_SAME, NO_MORE}, {"TA_E_GEO", ALL_THE_SAME, NO_MORE},
    {"ME_GEO", ALL_THE_SAME, NO_MORE}, {"ME_A_GEO", RUNS(kai_a), NO_MORE}, {"ME_E_GEO", RUNS(kai_e), NO_MORE},
    {"JX_GEO", ALL_THE_SAME, NO_MORE}, {"JX_A_GEO", ALL_THE_SAME, NO_MORE}, {"JX_G_GEO", ALL_THE_SAME, NO_MORE},
    {"RE_GEO", ALL_THE_SAME, NO_MORE}, {"RE_A_GEO", ALL_THE_SAME, NO_MORE}, {"RE_G_GEO", ALL_THE_SAME, NO_MORE},
    {"QC_GEO", ALL_THE_SAME, NO_MORE}, {"QC_A_GEO", ALL_THE_SAME, NO_MORE},
    {"SH_GEO", RUNS(shinnok), RUNS(shinnok_collar)}, {"SH_A_GEO", RUNS(shinnok), RUNS(shinnok_collar)},
    {"NS_GEO", ALL_THE_SAME, NO_MORE}, {"NS_A_GEO", ALL_THE_SAME, NO_MORE},
    {"NNS_GEO", ALL_THE_SAME, NO_MORE}, {"NNS_A_GE", ALL_THE_SAME, NO_MORE}, {"NNS_E_GE", RUNS(saibot_e), NO_MORE},
    {"JA_GEO", ALL_THE_SAME, NO_MORE}, {"JA_A_GEO", ALL_THE_SAME, NO_MORE},
    {"GO_GEO", ALL_THE_SAME, NO_MORE},
    /* what finishing moves need: a heart, bones, a scorpion, a dragon */
    {"JA_FAT_G", ALL_THE_SAME, NO_MORE}, {"NF_FAT_G", ALL_THE_SAME, NO_MORE}, {"SC_FAT2_", ALL_THE_SAME, NO_MORE}, {"LK_FAT_G", ALL_THE_SAME, NO_MORE},
    {"SHARED_G", RUNS(shared), NO_MORE}, {"SHARE2_G", RUNS(shared_2), NO_MORE}, {"COM_FAT_", RUNS(necks), NO_MORE}, {"RP_FAT_G", RUNS(eaten), NO_MORE},
#undef RUNS
#undef ALL_THE_SAME
#undef NO_MORE
};
/* The six who are only in Gold (roster.h). */
static constexpr const char *roster_names[] = {
    "KI_GEO", "KI_A_GEO", "BA_GEO", "BA_A_GEO", "MI_GEO", "MI_A_GEO", "CY_GEO", "CY_A_GEO", "KL_GEO", "KL_A_GEO", "SE_GEO", "SE_A_GEO",
    "CY_FAT_G", "MI_FAT_G", "SE_FAT_G",
    /* names, portraits for the ladder and for choosing, and what is between them before a match */
    "MK4FONTN", "LADDER_G", "SELECT_G", "VS_KI_GE", "VS_BA_GE", "VS_MI_GE", "VS_CY_GE", "VS_KL_GE", "VS_SE_GE",
    /* faces for the theatre, and pages with the moves of five of them */
    "THEATRE_", "KI_M_GEO", "BA_M_GEO", "MI_M_GEO", "CY_M_GEO", "KL_M_GEO",
    /* and what is on no disc (ours.cpp, omk4_gold_ours.h): bodies and pictures in other colours, portraits, and names */
    "SE_GEO:CHARCOAL", "SE_GEO:PURPLE", "SE_GEO:SILVER", "SE_GEO:VIOLET", "SE_GEO:BLUE", "SE_A_GEO:BLUE", "SZ_GEO:GRAY", "SZ_G_GEO:GRAY",
    "VS_CY_GE:CHARCOAL", "VS_CY_GE:PURPLE", "VS_CY_GE:SILVER", "VS_CY_GE:VIOLET", "VS_SE_GE:BLUE", "VS_SE_GE:ICE", "VS_SZ_GE:GRAY", "VS_SZ_GE:GRAYER",
    "OURS_FOR", "OURS_BOM", "OURS_NAM", "OURS_MEA", "OURS_LAD"};
enum { TWINS = sizeof twins / sizeof *twins, FIRST_OF_ROSTER = FIRST_TWIN + TWINS, FILES = FIRST_OF_ROSTER + sizeof roster_names / sizeof *roster_names };

/* On the ladder a portrait lies on stone. The PC version puts it there by the order in which it draws. On the Dreamcast it is a little nearer,
 * but not enough for corners that are as coarse as the PC version's. */
enum { PORTRAITS = 16 };
static_assert(roster_names[PORTRAITS][0] == 'L' && roster_names[PORTRAITS][7] == 'G');
float gold_nearer(uint32_t file) { return file == (uint32_t)FIRST_OF_ROSTER + PORTRAITS || file == (uint32_t)FILES - 1 ? 4 : 0; }

const char *omk4_port_gold_file(uint32_t file) {
    return file < FIRST_TWIN ? own_names[file] : file < FIRST_OF_ROSTER ? twins[file - FIRST_TWIN].name : file < FILES ? roster_names[file - FIRST_OF_ROSTER] : nullptr;
}
static bool same_name(const char *a, const char *b) {                                    /* up to where b ends, and there a may have a point */
    size_t n = 0;
    while (b[n] && (a[n] & ~('a' - 'A')) == (b[n] & ~('a' - 'A'))) n++;
    return !b[n] && (!a[n] || a[n] == '.');
}
uint32_t gold_file_named(const char *name) {
    uint32_t file = 0;
    while (file < FILES && !same_name(name, omk4_port_gold_file(file))) file++;
    return file;
}

bool gold_has_plates(uint32_t file) {
    static constexpr const char *bodies[] = {"CY_GEO", "CY_A_GEO", "SE_GEO", "SE_A_GEO"};
    const char *name = file < FILES ? omk4_port_gold_file(file) : "";
    for (const char *body : bodies) {
        const size_t length = strlen(body);
        if (!strncmp(name, body, length) && (!name[length] || name[length] == ':')) return true;
    }
    return false;
}

static bool there_is_a_disc;
static int8_t there[FILES];                        /* 1: the engine has it. -1: it does not. 0: nobody has asked yet */
static uint8_t known[MODEL_NUMBERS][4];            /* 1 more than the twin of each of a record's files, NO_TWIN, or 0: nobody has looked yet */
enum { NO_TWIN = 255 };
static bool is_there(uint32_t file) {
    if (!there[file]) there[file] = host_has_gold(file) ? 1 : -1;
    return there[file] > 0;
}
bool gold_has_file(uint32_t file) { return file < FILES && is_there(file); }
bool gold_is_there(void) { return there_is_a_disc; }
void omk4_port_gold(const uint8_t *bytes, size_t count) {
    there_is_a_disc = bytes != nullptr;
    memset(there, 0, sizeof there);
    gold_arenas_program(bytes, bytes ? count : 0);
    roster_program(bytes, bytes ? count : 0);
}
void omk4_port_prototype(const uint8_t *lists, size_t bytes) {
    memset(there, 0, sizeof there);
    gold_arenas_prototype(lists, lists ? bytes : 0);
}

static const struct twin *twin_of(uint32_t record) {
    const uint32_t files = GLOBAL(struct model_record, record).files;
    const uint32_t number = GLOBAL(struct file_entry, files).number, which = GLOBAL(uint8_t, MODEL_COLOURS + number);
    if (number >= MODEL_NUMBERS || which >= 4) return nullptr;
    uint8_t &twin = known[number][which];
    if (!twin) {
        const char *name = &GLOBAL(char, GLOBAL(struct file_entry, files + sizeof(struct file_entry) * which).name);
        twin = NO_TWIN;
        for (uint32_t i = 0; i < TWINS; i++) if (same_name(name, twins[i].name)) twin = (uint8_t)(i + 1);
    }
    return twin == NO_TWIN ? nullptr : &twins[twin - 1];
}
/* Its meshes are in others of Gold's files, which need not have one with this name. */
static bool is_spread(const struct twin *t) { return t->runs && t->runs->file != SAME_NAME; }
static int run_look(const struct twin *t, const struct run *runs, uint32_t count, uint32_t number, struct gold_mesh *found) {
    for (uint32_t i = 0; i < count; i++) {
        const struct run &r = runs[i];
        if (number < r.first || number > r.last) continue;
        if (r.file == NOTHING) return GOLD_HIDES;
        found->file = (uint16_t)(r.file == SAME_NAME ? FIRST_TWIN + (t - twins) : r.file);
        found->number = (uint16_t)(r.to & ALL_ONE ? r.to & ~ALL_ONE : r.to + number - r.first);
        return is_there(found->file);
    }
    return 0;
}
int gold_twins(uint32_t record, uint32_t number, struct gold_mesh found[GOLD_AT_ONCE]) {
    if (!extras.gold || !there_is_a_disc || !record) return 0;
    const struct twin *t = twin_of(record);
    if (!t || (!is_spread(t) && !is_there((uint32_t)(FIRST_TWIN + (t - twins))))) return 0;
    if (!t->runs) {
        found[0] = {(uint16_t)(FIRST_TWIN + (t - twins)), (uint16_t)number};
        return 1;
    }
    int one = run_look(t, t->runs, t->count, number, found);
    if (one <= 0) return one;
    return run_look(t, t->more, t->more_count, number, found + 1) > 0 ? 2 : 1;
}
/* A model that the PC version does not have. Its record says which of Gold's files it is. */
int gold_only(uint32_t record, uint32_t number, struct gold_mesh *found) {
    *found = {(uint16_t)GLOBAL(struct model_record, record).files, (uint16_t)number};
    return found->file < FILES && is_there(found->file) ? host_gold_mesh(found->file, number) : -1;
}
/* Reading takes a moment, so it is done when the PC version reads its own model. */
void gold_file_comes(uint32_t record) {
    if (is_golds(record)) {
        const uint32_t file = GLOBAL(struct model_record, record).files;
        if (file < FILES) is_there(file);
        return;
    }
    if (!extras.gold || !there_is_a_disc) return;
    const struct twin *t = twin_of(record);
    if (!t) return;
    if (is_spread(t)) for (uint32_t i = 0; i < t->count; i++) is_there(t->runs[i].file);
    else is_there((uint32_t)(FIRST_TWIN + (t - twins)));
}

/* ---- pieces -------------------------------------------------------------------------------------------------------------- */

enum { MOST_PIECES = 600 };
static Omk4PortPiece pieces[MOST_PIECES];
static int32_t piece_count;
static int32_t made_after[MOST_PIECES];
int32_t gold_made_after(int32_t piece) { return made_after[piece]; }
Omk4PortPiece *gold_piece(struct gold_mesh mesh) {
    if (piece_count >= MOST_PIECES) return nullptr;
    made_after[piece_count] = triangle_count;
    Omk4PortPiece *p = &pieces[piece_count++];
    *p = {};
    p->file = mesh.file;
    p->mesh = mesh.number;
    return p;
}
int32_t gold_pieces(const Omk4PortPiece **first) {
    *first = pieces;
    return piece_count;
}
void gold_frame(bool drawn, bool paused) {
    if (drawn) {
        piece_count = 0;
        no_rope_yet();
    }
    if (!paused) gold_arenas_tick();
}
#endif
