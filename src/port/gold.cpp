/* Which of Mortal Kombat Gold's meshes stand for the PC version's, and how its arenas are put together (gold.h).
 *
 * The pairs were found by comparing the two games' lists of parts: the same bone, at the same place, with a mesh of the same size. The
 * arenas are read from Gold's program, which has the same kind of lists as MK4.EXE. All addresses 0x8C...... are of 1ST_READ.BIN of the
 * US version 1.006.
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
    WEAPONS, SHARED, SHARED_2, SHARED_3, LAIR, WELL, ELDER, TOMB, WIND, SNAKE, SHAOLIN, FOREST, PRISON, ICE_PIT, FIRST_TWIN,
    SAME_NAME = 254, NOTHING = 255
};
static const char *const own_names[FIRST_TWIN] = {
    "WEAPON_G", "SHARED_G", "SHARE2_G", "SHARE3_G", "LAIR_GEO", "WELL_GEO", "ELDER_GE", "TOMB_GEO", "WIND_GEO", "SNAKE_GE", "SHAOLIN_", "FOREST_G",
    "PRISON_G", "ICE_PIT_"};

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
    {42, 57, SHARED, 21}, {58, 72, SHARED_3, 0},                                         /* fireballs, the ice clone */
    {73, 82, SHARED, 37},                                                                /* a splinter of ice, more fireballs */
    {96, 112, WEAPONS, 17}, {113, 123, WEAPONS, ALL_ONE | 34}, {124, 126, WEAPONS, 35}, {127, 128, WEAPONS, 41}};
static const struct run shared_2[] = {
    {1, 2, WEAPONS, 15}, {3, 3, WEAPONS, 46}, {11, 26, SHARED_3, 34},                    /* two weapons, a staff, one without his skin */
    {27, 27, WEAPONS, 91}, {32, 33, SHARED_3, 32}, {34, 34, WEAPONS, 43}, {41, 56, SHARED_2, 2}};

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
    {"SHARED_G", RUNS(shared), NO_MORE}, {"SHARE2_G", RUNS(shared_2), NO_MORE},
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

static const uint8_t *program;                     /* 1ST_READ.BIN, or null */
static size_t program_bytes;
static int8_t there[FILES];                        /* 1: the engine has it. -1: it does not. 0: nobody has asked yet */
static uint8_t known[MODEL_NUMBERS][4];            /* 1 more than the twin of each of a record's files, NO_TWIN, or 0: nobody has looked yet */
enum { NO_TWIN = 255 };
static bool is_there(uint32_t file) {
    if (!there[file]) there[file] = host_has_gold(file) ? 1 : -1;
    return there[file] > 0;
}
void omk4_port_gold(const uint8_t *bytes, size_t count) {
    program = bytes;
    program_bytes = bytes ? count : 0;
    memset(there, 0, sizeof there);
    roster_program(program, program_bytes);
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
    if (!extras.gold || !program || !record) return 0;
    const struct twin *t = twin_of(record);
    if (!t || !is_there((uint32_t)(FIRST_TWIN + (t - twins)))) return 0;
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
    if (!extras.gold || !program) return;
    const struct twin *t = twin_of(record);
    if (!t) return;
    is_there((uint32_t)(FIRST_TWIN + (t - twins)));
    if (t->runs == shared) for (uint32_t file = WEAPONS; file <= SHARED_3; file++) is_there(file);
}

/* ---- pieces -------------------------------------------------------------------------------------------------------------- */

enum { MOST_PIECES = 600 };
static Omk4PortPiece pieces[MOST_PIECES];
static int32_t piece_count;
static uint32_t ticks;                             /* since the arena is there */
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
    if (!paused) ticks++;
}

/* ---- arenas ------------------------------------------------------------------------------------------------------------------ */

/* The arcade's board counted in words, and so does Gold where it has room for 24 bits only. */
enum : uint32_t { BASE = 0x8C010000, ARENAS = 0x8C31B828, RADII = 0x8C3161AC };
static uint32_t word(uint32_t address) {
    uint32_t at = address - BASE, value = 0;
    if (at < program_bytes && program_bytes - at >= 4) memcpy(&value, program + at, 4);
    return value;
}
static float real(uint32_t address) {
    uint32_t bits = word(address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}
static uint32_t of_words(uint32_t words) { return 0x8C000000u | (words << 2 & 0xFFFFFFu); }
static uint32_t in_24_bits(uint32_t step) { return 0x8C000000u | (step & 0xFFFFFFu); }

/* An arena's record has 16 words, as in arenas.cpp. A piece has 8, one more than on the PC, and the number of its mesh is the seventh. */
enum { ARENA_BYTES = 64, ITS_MODEL = 12, ITS_ANGLES = 16, ITS_SCRIPTS = 20, PIECE_BYTES = 32, PIECE_BALL = 8, PIECE_PLACE = 12, PIECE_MESH = 24 };
enum { NOTHING_BELOW = 8, LAST_ONE = 16, NOT_DRAWN = 4, ANYWHERE = 0x80, TURNS_ALONE = 0x1000 };       /* a piece's flags */
struct arena_walk {
    uint32_t piece, angles, scripts;               /* the next ones */
    uint16_t file;
    float light, larger, sky, wheel;               /* the last two: how far part 1 has turned, about y and about z */
    int depth;
};

/* About z first, then x, then y. */
static void turn_from(float *m, float x, float y, float z) {
    float sx = sinf(-x), cx = cosf(-x), sy = sinf(-y), cy = cosf(-y), sz = sinf(-z), cz = cosf(-z);
    const float all[9] = {cy * cz + sy * sx * sz, sy * sx * cz - cy * sz, sy * cx, cx * sz, cx * cz, -sx, sx * cy * sz - sy * cz, sy * sz + sx * cy * cz, cy * cx};
    memcpy(m, all, sizeof all);
}
static void turn_product(const float *a, const float *b, float *out) {
    float all[9];
    for (int row = 0; row < 3; row++)
        for (int column = 0; column < 3; column++) all[3 * row + column] = a[3 * row] * b[column] + a[3 * row + 1] * b[3 + column] + a[3 * row + 2] * b[6 + column];
    memcpy(out, all, sizeof all);
}
/* The mesh a part shows now. A script has a word for each step: the piece to take the mesh from, and in the seven bits above that how
 * many frames it lasts. A 0 is the end, and then it begins again. */
static uint32_t mesh_now(uint32_t scripts, uint32_t number, uint32_t mesh) {
    enum { MOST_STEPS = 64 };
    uint32_t entry, script = 0, all = 0;
    for (int i = 0; i < MOST_STEPS && (entry = word(scripts)) != 0; i++, scripts += 4) if (entry >> 24 == number) script = in_24_bits(entry);
    if (!script) return mesh;
    uint32_t step;
    for (uint32_t i = 0; i < MOST_STEPS && (step = word(script + 4 * i)) != 0; i++) all += step >> 24 & 127;
    if (!all) return mesh;
    uint32_t now = ticks % all;
    for (uint32_t i = 0; i < MOST_STEPS && (step = word(script + 4 * i)) != 0; i++) {
        if (step & 0xFFFFFF) mesh = word(in_24_bits(step) + PIECE_MESH);
        if (now < (step >> 24 & 127)) break;
        now -= step >> 24 & 127;
    }
    return mesh;
}
/* On the Dreamcast walls can be seen from both sides, and the camera gets behind them. So in a fight Gold leaves out a part if the middle
 * of the ball round it is nearer than six units. That can make a hole, and some walls still get in the way. Here walls are seen from the
 * front only, as in the PC version, and what is too near is a backdrop. Goro's lair is dark all around, so nothing is missing there. What
 * is near would only show sides that nobody was meant to see. */
static bool too_near(const struct gold_place *here, uint32_t ball) {
    const float *away = here->turn + 6;
    float z = here->place[2];
    if (!ball) return z < 1;
    z += away[0] * real(ball) + away[1] * real(ball + 4) + away[2] * real(ball + 8);
    return z < 6;
}
/* A part and those below it. False: it was the last one below the same part. */
static bool part_add(struct arena_walk *w, const struct gold_place *above) {
    constexpr float WHOLE = 6.2831853f;
    enum { DEEPEST = 12 };
    const uint32_t piece = w->piece, head = word(piece), packed = w->angles ? word(w->angles) : 0, number = head >> 20;
    w->piece += PIECE_BYTES;
    if (w->angles) w->angles += 4;
    float x = (float)(packed & 2047) * WHOLE / 2048, y = (float)(packed >> 11 & 2047) * WHOLE / 2048, z = (float)(packed >> 22) * WHOLE / 1024;
    if (number == 1) {
        y += w->sky;
        z += w->wheel;
    }
    struct gold_place here;
    float own[9];
    turn_from(own, x, y, z);
    turn_product(above->turn, own, here.turn);
    for (int row = 0; row < 3; row++) {
        const float *m = above->turn + 3 * row;
        here.place[row] = m[0] * real(piece + PIECE_PLACE) + m[1] * real(piece + PIECE_PLACE + 4) + m[2] * real(piece + PIECE_PLACE + 8) + above->place[row];
    }
    if (!(head & NOT_DRAWN)) {
        uint32_t mesh = word(piece + PIECE_MESH);
        if (number && number < 255) mesh = mesh_now(w->scripts, number, mesh);
        const bool near = !(head & ANYWHERE) && too_near(&here, word(piece + PIECE_BALL));
        Omk4PortPiece *p = near && w->file == LAIR ? nullptr : gold_piece({w->file, (uint16_t)mesh});
        if (p) {
            for (int i = 0; i < 9; i++) p->turn[i] = 256 * (head & TURNS_ALONE ? own[i] * w->larger : here.turn[i]);
            for (int i = 0; i < 3; i++) p->place[i] = 256 * here.place[i];
            p->light = w->light;
            p->how = near ? OMK4_PORT_FRONTS | OMK4_PORT_BACKDROP : OMK4_PORT_FRONTS;
        }
    }
    if (!(head & NOTHING_BELOW)) {
        w->depth++;
        while (w->depth < DEEPEST && part_add(w, &here)) {}
        w->depth--;
    }
    return !(head & LAST_ONE) && head;
}
/* In both games' order. */
static const uint8_t arena_files[] = {LAIR, WELL, ELDER, TOMB, WIND, SNAKE, SHAOLIN, FOREST, PRISON, ICE_PIT};
static uint32_t arena = sizeof arena_files;
void gold_arena_begins(uint32_t number) {
    arena = number;
    ticks = 0;
}
bool gold_has_arena(void) { return extras.gold && program && arena < sizeof arena_files && is_there(arena_files[arena]); }
void gold_arena(const struct gold_place *from, float light, float wheel) {
    enum { TOMB_ARENA = 3, WIND_ARENA = 4, PRISON_ARENA = 8, ICE_ARENA = 9 };
    const uint32_t record = ARENAS + ARENA_BYTES * arena, angles = of_words(word(record + ITS_ANGLES));
    /* The fighters get as far as seven units from the middle of Gold's Ice Pit, and ten in the PC version's. All others are alike. */
    const float its_radius = real(RADII + 4 * arena), larger = its_radius > 0 ? (float)GLOBAL(fixed, 0x004DDD48u + 4 * arena).bits / 65536 / its_radius : 1;
    struct arena_walk w = {of_words(word(record + ITS_MODEL)), word(angles), of_words(word(record + ITS_SCRIPTS)), arena_files[arena], light, larger, 0, 0, 0};
    if (!word(record + ITS_ANGLES)) w.angles = 0;
    if (arena == TOMB_ARENA || arena == WIND_ARENA || arena == ICE_ARENA) w.sky = -0.00035f * (float)ticks;
    if (arena == PRISON_ARENA) w.wheel = wheel;
    struct gold_place root = *from;
    for (float &x : root.turn) x *= larger;
    part_add(&w, &root);
}
#endif
