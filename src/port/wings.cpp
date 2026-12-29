/* The board of portraits has room for fifteen. With Mortal Kombat Gold's fighters (roster.h) it gets a wing on each side, with a column of
 * three: Kitana, Mileena and Baraka on the left, and Kung Lao, Cyrax and Sektor on the right.
 *
 * Everything on the wings but the portraits is the PC version's. The tiles are more parts of its board, so that a frame goes to them and a
 * costume turns them as it does the others. The portraits are those that Gold's ladder has, because its board does not have Sektor's.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "choosing.h"
#ifdef OMK4_APART
#include "drawing.h"
#include "roster.h"

enum { ROWS = RIGHT_WING - LEFT_WING, ON_BOTH = WINGS_END - LEFT_WING, FIRST_TILE = 35, FIRST_PORTRAIT = FIRST_TILE + ON_BOTH, STONE = 760, WATCHES = 762 };
enum : uint32_t { TILE = 0x0050A058, BACK = 0x0050A074, ITS_STONE = 0x0050A3A0, WATCH = 0x0005D000 };
static const struct { uint8_t character; uint16_t name; } theirs[ON_BOTH] = {
    {KITANA, 7120}, {MILEENA, 7140}, {BARAKA, 7100}, {KUNG_LAO, 7130}, {CYRAX, 7110}, {SEKTOR, 7150}};

bool is_on_wing(uint32_t place) { return roster_on && place - LEFT_WING < ON_BOTH; }
uint32_t places_on_wings(void) { return roster_on ? ON_BOTH : 0; }
uint32_t wing_character(uint32_t place) { return theirs[place - LEFT_WING].character; }
uint32_t wing_name(uint32_t place) { return theirs[place - LEFT_WING].name; }
uint32_t golds_name(uint32_t character) {
    for (const auto &one : theirs) if (one.character == character) return one.name;
    return 0;
}
uint32_t wing_tile(uint32_t place) { return FIRST_TILE + place - LEFT_WING; }

/* The board is as wide as the 1998 picture. Another one stands on each side of it, the other way round and a little behind it, so that the
 * stone goes on. On the right that looks best if a column is hidden. The first column to be seen has the tiles. A very wide screen shows two
 * more, and there the tiles are turned over. The camera is so far away that all six can be seen. */
static constexpr fixed ACROSS[2] = {-7.418_f, 6.009_f}, BEHIND = 0.02_f, COLUMNS[2][3] = {{-4.583_f, -5.992_f, -7.402_f}, {4.618_f, 6.025_f, 7.435_f}},
                       NEAREST = 10.0_f, EDGE = 5.4_f;
static fixed distance_now(void) {
    enum { POINTS = 82, HALF = 320 };              /* in a unit, ten units away */
    const fixed needed = {(int32_t)((int64_t)EDGE.bits * 10 * POINTS / (HALF + screen_wider))};
    return needed < NEAREST ? NEAREST : needed;
}
fixed board_distance(void) { return roster_on ? distance_now() : NEAREST; }

static ref tile_part(uint32_t from, ref on, uint32_t number) {
    ref part = part_from_mesh(REF(from));
    if (!part) return 0;
    PART(part)->number = number;
    list_prepend(on, part);
    return part;
}
/* More parts for the board AR0, before they are counted. */
void wings_add(void) {
    if (!roster_on) return;
    static constexpr fixed rows[ROWS] = {-1.41_f, 0.005_f, 1.41_f};
    const ref board = AR0, stone = OBJECT(board)->parts;
    for (uint32_t i = 0; i < ON_BOTH; i++) {
        ref tile = tile_part(TILE, stone, FIRST_TILE + i);
        if (!tile) break;
        PART(tile)->position = vector{COLUMNS[i / ROWS][0], rows[i % ROWS], 0.0_f};
        tile_part(BACK, tile, 0);
        tile_part(ADDRESS(*VIEW(ref, by_character(0x00540988u, theirs[i].character))), tile, FIRST_PORTRAIT + i);
    }
    for (uint32_t i = 0; i < 2 * ON_BOTH; i++) {
        ref back = tile_part(BACK, stone, 0);
        if (!back) break;
        PART(back)->position = vector{COLUMNS[i / ON_BOTH][1 + i / ROWS % 2], rows[i % ROWS], 0.0_f};
        PART(back)->angles.y = HALF_TURN;
    }
    AR0 = board;
}
/* And when they have motions: on the ladder a portrait is small, and to one side of its middle. Here it has to lie between the tile's front,
 * which is at 0.047, and the frame, at 0.066. It is drawn 0.016 nearer than it is (gold.cpp). */
void wings_ready(void) {
    if (!roster_on) return;
    static constexpr fixed LARGER = 6.64_f, BESIDE = 0.128_f, ABOVE = 0.2175_f, BEFORE = 0.301_f, IN_FRONT = 0.041_f;
    const ref board = AR0;
    for (uint32_t i = 0; i < ON_BOTH; i++) {
        ref portrait = part_with(board, FIRST_PORTRAIT + i);
        if (!portrait) continue;
        PART(portrait)->position = vector{-(LARGER * BESIDE), LARGER * ABOVE, LARGER * BEFORE - IN_FRONT};
        PART(portrait)->angles.z = fixed{1};       /* so that it has a turn of its own, which can be stretched */
        MOTION(PART(portrait)->motion)->flags |= SIZED;
        MOTION(PART(portrait)->motion)->size = LARGER;
    }
    for (fixed across : ACROSS) {
        AR1 = REF(ITS_STONE);
        object_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        struct object *it = OBJECT(AR0);
        it->position = vector{across, 0.0_f, BEHIND};
        it->kind = STONE;
        object_show_world(AR0);
        if (LEAVE) return;
        it->flags |= MIRRORED | 0x10000;           /* and lit like the board (choosing.cpp) */
        it->light = effect_light;
    }
    process_start(WATCH, WATCHES);
    AR0 = board;
}
/* The window may get another shape. */
PORT(0005d000) {
    struct object *camera = OBJECT(the_camera);
    object_find_kind(BOARD);
    if (FLAGS & ZERO) {
        process_end();
        return;
    }
    if (camera->velocity.z == 0.0_f && camera->position.z > -30.0_f) camera->position.z = -distance_now();
    process_sleep(1, WATCH, 1);
}
#endif
