/* The arenas of the Dreamcast games (gold.h).
 *
 * There are two of them. Mortal Kombat Gold has fourteen arenas: the ten of 1998, and four more. A prototype of Mortal Kombat 4 from a year
 * before (omk4_proto.h) has the ten of 1998 with finer pictures, The Skull, and the stages for endings of lost.cpp. Both came from the same
 * code as the PC version, and list in the same way what an arena is made of: part after part, where it hangs, which mesh it shows, and
 * for a flame or a screen which ones one after the other. These lists are read from the player's own copy.
 *
 * Addresses 0x8C31.... are of Gold's 1ST_READ.BIN (US V1.006), and 0x8CE..... of the prototype's MK4S4FL.elf.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifdef OMK4_APART
#include "extras.h"
#include "gold.h"
#include <math.h>

/* ---- the lists -------------------------------------------------------------------------------------------------------------- */

/* A piece of a program, as it lies in the Dreamcast's memory. Gold's parts have a word more. The numbers of the prototype's scripts were added
 * to addresses that begin with 0x8C. */
struct book { const uint8_t *bytes; size_t count; uint32_t begins, part_bytes, number_0; };
static struct book golds_book = {nullptr, 0, 0x8C010000, 32, 0}, protos_book = {nullptr, 0, 0x8CE5C000, 28, 0x8C};
static const struct book *book = &golds_book;      /* the one that is read */

void gold_arenas_program(const uint8_t *program, size_t bytes) { golds_book.bytes = program, golds_book.count = bytes; }
void gold_arenas_prototype(const uint8_t *lists, size_t bytes) { protos_book.bytes = lists, protos_book.count = bytes; }

static uint32_t word(uint32_t address) {
    uint32_t at = address - book->begins, value = 0;
    if (at < book->count && book->count - at >= 4) memcpy(&value, book->bytes + at, 4);
    return value;
}
static float real(uint32_t address) {
    uint32_t bits = word(address);
    float value;
    memcpy(&value, &bits, 4);
    return value;
}
/* The arcade's board counted in words, and so does Gold where it has room for 24 bits only. */
static uint32_t of_words(uint32_t words) { return 0x8C000000u | (words << 2 & 0xFFFFFFu); }
static uint32_t in_24_bits(uint32_t step) { return 0x8C000000u | (step & 0xFFFFFFu); }
static uint32_t number_of(uint32_t step) { return step ? (step >> 24) - book->number_0 : 0; }

/* ---- the arenas ------------------------------------------------------------------------------------------------------------- */

/* Gold has a record of 16 words for each, as the PC version does (arenas.cpp). */
enum : uint32_t { RECORDS = 0x8C31B828, RADII = 0x8C3161AC };
enum { RECORD_BYTES = 64, ITS_LIST = 12, ITS_ANGLES = 16, ITS_SCRIPTS = 20, LIGHTS = 28 };
enum : uint32_t { IN_BOTH = 10, NONE = 0xFFFFFFFFu };                                    /* how many of Gold's arenas the PC version has, too */
static uint32_t place_in_gold(uint32_t arena) {
    return arena < IN_BOTH ? arena : arena >= CHURCH && arena < ARENA_NUMBERS ? arena - CHURCH + IN_BOTH : (uint32_t)NONE;
}
static const char *const golds_files[] = {"LAIR_GEO", "WELL_GEO", "ELDER_GE", "TOMB_GEO", "WIND_GEO", "SNAKE_GE", "SHAOLIN_", "FOREST_G",
                                          "PRISON_G", "ICE_PIT_", "CHURCH_G", "NREALM_G", "CAVE_GEO", "NIGHTS_G"};
static_assert(sizeof golds_files / sizeof *golds_files == IN_BOTH + (uint32_t)(ARENA_NUMBERS - CHURCH));

/* The prototype's table is only filled in when it runs, so here it is. Two arenas are put together from two of its lists, as in the PC version:
 * The Skull has no floor, and gets the Well's. The cliff stands in Wind World, whose own floor, walls and towers are left out. Hell is ours
 * (omk4_lost.h), and has no list. */
struct stage {
    uint32_t arena;
    const char *file;
    uint32_t list, angles, scripts;
    uint32_t first, last, left_out;                /* only these of its meshes are shown, and of the first 32 not those with a bit here */
    bool ground;                                   /* it lies below everybody, and is never in the way */
};
enum : uint32_t { WINDS_PLATFORM = 0x000FE030 };
static const struct stage protos_stages[] = {
    {LAIR, "*LAIR_GEO", 0x8CE5FBB0, 0x8CE697E4, 0x8CE5D1D0, 0, NONE, 0, false},
    {WELL, "*WELL_GEO", 0x8CE627FC, 0x8CE69820, 0x8CE5E604, 0, 51, 0, false},                    /* 52 is a wall without a picture */
    {WELL, "*WELL_GEO", 0x8CE627FC, 0x8CE69820, 0x8CE5E604, 53, NONE, 0, false},
    {ELDER_GODS, "*ELDER_GE", 0x8CE60684, 0x8CE697F0, 0x8CE5D6E4, 0, NONE, 0, false},
    {TOMB, "*TOMB_GEO", 0x8CE64530, 0x8CE69838, 0x8CE5ED10, 0, NONE, 0, false},
    {WIND, "*WIND_GEO", 0x8CE65560, 0x8CE69850, 0x8CE5EFFC, 0, NONE, 0, false},
    {SNAKE, "*SNAKE_GE", 0x8CE661A0, 0x8CE69880, 0x8CE5F648, 0, NONE, 0, false},
    {SHAOLIN, "*SHAOLIN_", 0x8CE66F30, 0x8CE6988C, 0x8CE5F89C, 0, NONE, 0, false},
    {FOREST, "*FOREST_G", 0x8CE60F28, 0x8CE697FC, 0x8CE5DD04, 0, NONE, 0, false},
    {PRISON, "*PRISON_G", 0x8CE67B1C, 0x8CE69898, 0x8CE5FB04, 0, NONE, 0, false},
    {ICE_PIT, "*ICE_PIT_", 0x8CE7DBB0, 0x8CE7E8FC, 0x8CE7D860, 0, NONE, 0, false},
    {THE_SKULL, "*SKULL_GE", 0x8CE7DCAC, 0x8CE7E914, 0x8CE7DA6C, 0, NONE, 0, false},
    {THE_SKULL, "*WELL_GEO", 0x8CE627FC, 0x8CE69820, 0, 72, 78, 0, true},
    {THE_CLIFF, "*WIND_GEO", 0x8CE65560, 0x8CE69850, 0x8CE5EFFC, 0, 31, WINDS_PLATFORM, false},
    {THE_CLIFF, "*FOREST_G", 0x8CE62540, 0x8CE69814, 0, 0, NONE, 0, true},
    {HELL, "*HELL_GEO", 0, 0, 0, 0, 2, 0, true}};

static uint32_t arena = ARENA_NUMBERS;             /* the PC version has put up this one, */
static uint32_t ticks;                             /* so many frames ago */
void gold_arena_begins(uint32_t number) {
    arena = number;
    ticks = 0;
}
void gold_arenas_tick(void) { ticks++; }

static uint32_t file_of(const char *name) { return gold_file_named(name); }
/* Only the Ice Pit is better in Gold. */
static bool is_the_prototypes(void) {
    if (!extras.prototype || !protos_book.bytes || (arena == ICE_PIT && extras.gold && golds_book.bytes)) return false;
    bool any = false;
    for (const struct stage &s : protos_stages) {
        if (s.arena != arena) continue;
        if (!gold_has_file(file_of(s.file))) return false;
        any = true;
    }
    return any;
}
static bool is_golds(void) {
    const uint32_t place = place_in_gold(arena);
    return golds_book.bytes && place != NONE && (extras.gold || place >= IN_BOTH) && gold_has_file(file_of(golds_files[place]));
}
bool gold_has_arena(void) { return is_the_prototypes() || is_golds(); }
bool gold_arena_light(uint32_t number, float light[8]) {
    const uint32_t place = place_in_gold(number);
    book = &golds_book;
    if (!book->bytes || place == NONE) return false;
    for (uint32_t i = 0; i < 8; i++) light[i] = real(RECORDS + RECORD_BYTES * place + LIGHTS + 4 * i);
    return true;
}

/* ---- going through a list ------------------------------------------------------------------------------------------------------ */

enum { PART_BALL = 8, PART_PLACE = 12, PART_MESH = 24 };
enum { NOTHING_BELOW = 8, LAST_ONE = 16, NOT_DRAWN = 4, ANYWHERE = 0x80, TURNS_ALONE = 0x1000 };       /* a part's flags */
struct walk {
    float light, larger, sky, wheel;               /* the last two: how far part 1 has turned, about y and about z */
    uint32_t part, angles, scripts;                /* the next ones */
    uint32_t file, first, last, left_out;
    bool ground;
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
/* The mesh a part shows now. A script has a word for each step: the part to take the mesh from, and in the seven bits above that how
 * many frames it lasts. A 0 is the end, and then it begins again. */
static uint32_t mesh_now(uint32_t scripts, uint32_t number, uint32_t mesh) {
    enum { MOST_STEPS = 64 };
    uint32_t entry, script = 0, all = 0;
    for (int i = 0; i < MOST_STEPS && (entry = word(scripts)) != 0; i++, scripts += 4) if (number_of(entry) == number) script = in_24_bits(entry);
    if (!script) return mesh;
    uint32_t step;
    for (uint32_t i = 0; i < MOST_STEPS && (step = word(script + 4 * i)) != 0; i++) all += number_of(step) & 127;
    if (!all) return mesh;
    uint32_t now = ticks % all;
    for (uint32_t i = 0; i < MOST_STEPS && (step = word(script + 4 * i)) != 0; i++) {
        if (step & 0xFFFFFF) mesh = word(in_24_bits(step) + PART_MESH);
        if (now < (number_of(step) & 127)) break;
        now -= number_of(step) & 127;
    }
    return mesh;
}
/* The Elder Gods have eight flames. In the prototype they don't burn yet, and four of them are not even there: the pillar around them stands
 * in their place once more. But their pictures are all there, one mesh after the other, and here they burn as they do in Gold. */
static uint32_t flame_now(uint32_t head, uint32_t mesh) {
    enum { MIRRORED_ONCE = 1, PILLAR = 0, UNLIT = 1, FIRST = 2, PICTURES = 9, FRAMES_EACH = 2 };
    if (mesh != UNLIT && mesh != FIRST && !(mesh == PILLAR && (head & 3) == MIRRORED_ONCE)) return mesh;
    return FIRST + ticks / FRAMES_EACH % PICTURES;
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
static void piece_add(const struct walk *w, uint32_t mesh, const struct gold_place *here, const float *turn, float larger, bool near) {
    Omk4PortPiece *p = near && arena == LAIR ? nullptr : gold_piece({(uint16_t)w->file, (uint16_t)mesh});
    if (!p) return;
    for (int i = 0; i < 9; i++) p->turn[i] = 256 * turn[i] * larger;
    for (int i = 0; i < 3; i++) p->place[i] = 256 * here->place[i];
    p->light = w->light;
    p->how = near ? OMK4_PORT_FRONTS | OMK4_PORT_BACKDROP : OMK4_PORT_FRONTS;
}
/* A part and those below it. False: it was the last one below the same part. */
static bool part_add(struct walk *w, const struct gold_place *above) {
    constexpr float WHOLE = 6.2831853f;
    enum { DEEPEST = 12 };
    const uint32_t part = w->part, head = word(part), packed = w->angles ? word(w->angles) : 0, number = head >> 20;
    w->part += book->part_bytes;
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
        here.place[row] = m[0] * real(part + PART_PLACE) + m[1] * real(part + PART_PLACE + 4) + m[2] * real(part + PART_PLACE + 8) + above->place[row];
    }
    if (!(head & NOT_DRAWN)) {
        uint32_t mesh = word(part + PART_MESH);
        if (number && number < 255) mesh = mesh_now(w->scripts, number, mesh);
        else if (arena == ELDER_GODS && book == &protos_book) mesh = flame_now(head, mesh);
        const bool alone = head & TURNS_ALONE;
        if (mesh >= w->first && mesh <= w->last && (mesh >= 32 || !(w->left_out >> mesh & 1)))
            piece_add(w, mesh, &here, alone ? own : here.turn, alone ? w->larger : 1, !(head & ANYWHERE) && !w->ground && too_near(&here, word(part + PART_BALL)));
    }
    if (!(head & NOTHING_BELOW)) {
        w->depth++;
        while (w->depth < DEEPEST && part_add(w, &here)) {}
        w->depth--;
    }
    return !(head & LAST_ONE) && head;
}

static void protos_arena(const struct gold_place *from, struct walk w, const struct stage *stage) {
    w.file = file_of(stage->file);
    w.part = stage->list;
    w.angles = word(stage->angles);
    w.scripts = stage->scripts;
    w.first = stage->first;
    w.last = stage->last;
    w.left_out = stage->left_out;
    w.ground = stage->ground;
    if (stage->list) part_add(&w, from);
    else for (uint32_t mesh = w.first; mesh <= w.last; mesh++) piece_add(&w, mesh, from, from->turn, 1, false);
}
void gold_arena(const struct gold_place *from, float light, float wheel) {
    struct walk w = {light, 1, 0, 0, 0, 0, 0, 0, 0, NONE, 0, false, 0};
    if (arena == TOMB || arena == WIND || arena == ICE_PIT || arena == THE_CLIFF || arena == THE_LADDER) w.sky = -0.00035f * (float)ticks;
    if (arena == SOUL_CHAMBER) w.sky = -0.05f * (float)ticks;
    if (arena == PRISON) w.wheel = wheel;
    if (is_the_prototypes()) {
        book = &protos_book;
        for (const struct stage &s : protos_stages) if (s.arena == arena) protos_arena(from, w, &s);
        return;
    }
    book = &golds_book;
    const uint32_t place = place_in_gold(arena), record = RECORDS + RECORD_BYTES * place;
    /* The fighters get as far as seven units from the middle of Gold's Ice Pit, and ten in the PC version's. All others are alike. */
    const float its_radius = real(RADII + 4 * place);
    if (its_radius > 0 && place < IN_BOTH) w.larger = (float)GLOBAL(fixed, 0x004DDD48u + 4 * place).bits / 65536 / its_radius;
    w.file = file_of(golds_files[place]);
    w.part = of_words(word(record + ITS_LIST));
    w.angles = word(record + ITS_ANGLES) ? word(of_words(word(record + ITS_ANGLES))) : 0;
    w.scripts = of_words(word(record + ITS_SCRIPTS));
    struct gold_place root = *from;
    for (float &x : root.turn) x *= w.larger;
    part_add(&w, &root);
}
#endif
