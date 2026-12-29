/* The board of portraits has room for fifteen. With Mortal Kombat Gold's fighters (roster.h) it gets a wing on each side, with a column of
 * four: Kitana, Mileena, Baraka and Smoke on the left, and Kung Lao, Cyrax, Sektor and Cyber Sub-Zero on the right.
 *
 * Everything on the wings but the portraits is the PC version's. The tiles are more parts of its board, so that a frame goes to them and a
 * costume turns them as it does the others. The portraits are those that Gold's ladder has, because its board does not have Sektor's, and
 * for Smoke and Cyber Sub-Zero our own (omk4_gold_ours.h).
 *
 * With these fighters a tile also shows which costume it will be, if that is one of Smoke's or Cyber Sub-Zero's, or the one that comes after
 * everybody's others: Meat.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "choosing.h"
#ifdef OMK4_APART
#include "drawing.h"
#include "roster.h"

enum { ROWS = RIGHT_WING - LEFT_WING, ON_BOTH = WINGS_END - LEFT_WING, FIRST_TILE = 35, FIRST_PORTRAIT = FIRST_TILE + ON_BOTH, FIRST_COVER = FIRST_PORTRAIT + ON_BOTH,
       TILES = CHARACTERS + ON_BOTH, STONE = 760, WATCHES = 762 };
enum : uint32_t { TILE = 0x0050A058, BACK = 0x0050A074, ITS_STONE = 0x0050A3A0, WATCH = 0x0005D000 };
static const struct { uint8_t character; uint16_t name; } theirs[ON_BOTH] = {
    {KITANA, 7120}, {MILEENA, 7140}, {BARAKA, 7100}, {SMOKE, SAYS_SMOKE}, {KUNG_LAO, 7130}, {CYRAX, 7110}, {SEKTOR, 7150}, {CYBER_SUB_ZERO, SAYS_CYBER}};

bool is_on_wing(uint32_t place) { return roster_on && place - LEFT_WING < ON_BOTH; }
uint32_t places_on_wings(void) { return roster_on ? ON_BOTH : 0; }
uint32_t wing_character(uint32_t place) { return theirs[place - LEFT_WING].character; }
uint32_t wing_name(uint32_t place) { return theirs[place - LEFT_WING].name; }
uint32_t golds_name(uint32_t character) {
    if (character == HUMAN_SMOKE) character = SMOKE;
    for (const auto &one : theirs) if (one.character == character) return one.name;
    return 0;
}
uint32_t wing_tile(uint32_t place) { return FIRST_TILE + place - LEFT_WING; }

/* There are three rows on the board, and four here. So each leads to the nearest one. */
uint32_t board_beside(uint32_t place) {
    static constexpr uint8_t row[ROWS] = {0, 1, 1, 2};
    const uint32_t i = place - LEFT_WING;
    return 5 * row[i % ROWS] + (i < ROWS ? 1 : 5);
}
uint32_t wing_beside(uint32_t place) {
    static constexpr uint8_t row[] = {0, 1, 3, 3};                                       /* the last one is that of the boxes */
    const uint32_t left = LEFT_WING + row[(place - 1) / 5];
    return place % 5 == 1 ? left : left + ROWS;
}

/* The board is as wide as the 1998 picture. Another one stands on each side of it, the other way round, so that the stone goes on. On the
 * right that looks best if a column is hidden. The first column to be seen has the tiles, which are a little smaller than the others, or
 * four would not fit on the stone. So they are not in its holes either, and it stands so far behind them that they can turn. A very wide
 * screen shows two more columns, and there the tiles are turned over. The camera is so far away that all eight can be seen. */
static constexpr fixed ACROSS[2] = {-7.418_f, 6.009_f}, BEHIND = 0.65_f, COLUMNS[2][3] = {{-4.485_f, -5.697_f, -6.909_f}, {4.52_f, 5.732_f, 6.944_f}},
                       TILE_SIZE = 0.86_f, NEAREST = 10.0_f, EDGE = 5.2_f;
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
static void sized(ref part, fixed size) {
    ref motion = part_add_motion(part);
    if (!motion) return;
    PART(part)->angles.z = fixed{1};               /* so that it has a turn of its own, which can be stretched */
    MOTION(motion)->flags |= SIZED;
    MOTION(motion)->size = size;
}
/* A portrait on the ladder is small, and to one side of its middle. Here it has to lie between the tile's front, which is at 0.047, and the
 * frame, at 0.066. It is drawn 0.016 nearer than it is (gold.cpp). */
static void lies_on_tile(ref portrait, fixed in_front) {
    static constexpr fixed LARGER = 6.64_f, BESIDE = 0.128_f, ABOVE = 0.2175_f, BEFORE = 0.301_f;
    if (!portrait) return;
    PART(portrait)->position = vector{-(LARGER * BESIDE), LARGER * ABOVE, LARGER * BEFORE - in_front};
    sized(portrait, LARGER);
}
/* More parts for the board AR0, before they are counted. */
void wings_add(void) {
    if (!roster_on) return;
    static constexpr fixed rows[ROWS] = {-1.819_f, -0.606_f, 0.606_f, 1.819_f};
    const ref board = AR0, stone = OBJECT(board)->parts;
    for (uint32_t i = 0; i < ON_BOTH; i++) {
        ref tile = tile_part(TILE, stone, FIRST_TILE + i);
        if (!tile) break;
        PART(tile)->position = vector{COLUMNS[i / ROWS][0], rows[i % ROWS], 0.0_f};
        sized(tile, TILE_SIZE);
        tile_part(BACK, tile, 0);
        lies_on_tile(tile_part(ADDRESS(*VIEW(ref, by_character(0x00540988u, theirs[i].character))), tile, FIRST_PORTRAIT + i), 0.041_f);
    }
    for (uint32_t i = 0; i < 2 * ON_BOTH; i++) {
        ref back = tile_part(BACK, stone, 0);
        if (!back) break;
        PART(back)->position = vector{COLUMNS[i / ON_BOTH][1 + i / ROWS % 2], rows[i % ROWS], 0.0_f};
        sized(back, TILE_SIZE);
        PART(back)->angles.y = HALF_TURN;
    }
    AR0 = board;
}
/* And when they have numbers. Over each portrait lies another one, which is not seen until somebody turns up what is on it. */
void wings_ready(void) {
    if (!roster_on) return;
    const ref board = AR0;
    for (uint32_t i = 0; i < TILES; i++) {
        ref tile = part_with(board, i < CHARACTERS ? 1 + i : FIRST_TILE + i - CHARACTERS);
        ref cover = tile ? tile_part(ADDRESS(ours_face(MEATS_FACE, WHOLE)), tile, FIRST_COVER + i) : 0;
        if (!cover) break;
        lies_on_tile(cover, 0.044_f);
        PART(cover)->flags |= UNSEEN;
    }
    object_number_parts(board);
    const fixed distance = board_distance(), larger = divide_of(distance + BEHIND, distance);            /* to look as large as from there */
    for (fixed across : ACROSS) {
        AR1 = REF(ITS_STONE);
        object_from_mesh();
        if (LEAVE) return;
        if (FLAGS & ZERO) break;
        struct object *it = OBJECT(AR0);
        it->position = vector{larger * across, 0.0_f, BEHIND};
        it->kind = STONE;
        sized(it->parts, larger);
        object_show_world(AR0);
        if (LEAVE) return;
        it->flags |= MIRRORED | 0x10000;           /* and lit like the board (choosing.cpp) */
        it->light = effect_light;
    }
    process_start(WATCH, WATCHES);
    AR0 = board;
}
/* The frame AR1 round one of these tiles is smaller, too. */
void frame_fits(uint32_t place) { if (is_on_wing(place)) sized(OBJECT(AR1)->parts, TILE_SIZE); }

/* ---- costumes ------------------------------------------------------------------------------------------------------------------------- */

#define turns_up(side) GLOBAL(uint32_t, OURS_TURNS + 4 * (side))        /* 1 while the tile is turned round, so that he sees the next one then */
static uint32_t character_there(uint32_t place) {
    struct portrait { uint32_t character; ref name; uint32_t unknown[3]; };
    return is_on_wing(place) ? wing_character(place) : VIEW(struct portrait, GLOBAL(ref, 0x0053FF44u))[place - 1].character;
}
/* What tells the costumes apart: in the PC version some of the four are the same. */
static uint32_t look_of(uint32_t character, uint32_t costume) {
    if (character == SMOKE) return costume;
    return character >= KITANA ? costume & 1 : GLOBAL(uint8_t, 0x004D3718u + 4 * character + costume);
}
/* The one after this, without those that he has had. After the last one comes Meat, but not in pairs, where nobody can be Meat. */
static uint32_t costume_after(uint32_t character, uint32_t costume) {
    if (costume >= MEAT_COSTUME) return 0;
    uint32_t now = 0;
    while (look_of(character, now) != look_of(character, costume)) now++;
    while (++now < MEAT_COSTUME) {
        uint32_t same = 0;
        while (look_of(character, same) != look_of(character, now)) same++;
        if (same == now) return now;
    }
    return in_pairs ? 0u : (uint32_t)MEAT_COSTUME;
}
static uint32_t costume_now_at(uint32_t side) { return wants_meat(side) ? (uint32_t)MEAT_COSTUME : side ? costume_2 : costume_1; }
void costume_shows(uint32_t side, bool other) { if (roster_on) turns_up(side) = other; }
bool costume_turns(uint32_t side, uint32_t place) {
    if (!roster_on) return false;
    const uint32_t next = costume_after(character_there(place), costume_now_at(side));
    wants_meat(side) = next == MEAT_COSTUME;
    (side ? costume_2 : costume_1) = next % MEAT_COSTUME;
    turns_up(side) = 0;
    return true;
}
/* Whoever goes on to somebody else wants to see him first. */
void meat_stays_here(uint32_t side) { if (roster_on) wants_meat(side) = 0; }

/* The costume that a player sees at this place now, or NOBODY's. */
enum : uint32_t { NOBODYS = 99 };
static uint32_t seen_by(uint32_t side, uint32_t place) {
    if ((side ? place_2 : place_1) != place || !(side ? second_human : first_human)) return NOBODYS;
    const uint32_t costume = costume_now_at(side), character = character_there(place);
    if (turns_up(side)) return costume_after(character, costume);
    return costume;
}
static uint32_t face_on(uint32_t character, uint32_t costume, uint32_t side) {           /* of our own */
    if (costume == MEAT_COSTUME) return MEATS_FACE;
    const bool chosen = (side ? second_human : first_human) == PLAYS;
    if (character == SMOKE && chosen && (side ? character_2 : character_1) == HUMAN_SMOKE) character = HUMAN_SMOKE;
    return ours_face_of(character, costume);
}
static void tile_shows(ref board, uint32_t i) {
    const uint32_t place = i < CHARACTERS ? 1 + i : LEFT_WING + i - CHARACTERS, character = character_there(place);
    const uint32_t first = seen_by(0, place), second = seen_by(1, place);
    ref cover = part_with(board, FIRST_COVER + i), shows = 0;
    if (!cover) return;
    if (is_ours(character)) {
        const uint32_t his = first == NOBODYS ? (uint32_t)NOBODYS : face_on(character, first, 0), other = second == NOBODYS ? his : face_on(character, second, 1);
        PART(part_with(board, wing_tile(place) + ON_BOTH))->mesh = ours_face(his != NOBODYS ? his : other != NOBODYS ? other : ours_face_of(character, 0), WHOLE);
        if (his != NOBODYS && his != other) shows = ours_face(other, RIGHT_HALF);
    } else if (first == MEAT_COSTUME || second == MEAT_COSTUME) {
        const bool all = first == second || first == NOBODYS || second == NOBODYS;
        shows = ours_face(MEATS_FACE, all ? WHOLE : first == MEAT_COSTUME ? LEFT_HALF : RIGHT_HALF);
    }
    if (shows) PART(cover)->mesh = shows;
    PART(cover)->flags = shows ? PART(cover)->flags & ~(uint32_t)UNSEEN : PART(cover)->flags | UNSEEN;
}
/* The window may get another shape. */
PORT(0005d000) {
    struct object *camera = OBJECT(the_camera);
    object_find_kind(BOARD);
    if (FLAGS & ZERO) {
        process_end();
        return;
    }
    const ref board = AR0;
    for (uint32_t i = 0; i < TILES; i++) tile_shows(board, i);
    if (camera->velocity.z == 0.0_f && camera->position.z > -30.0_f) camera->position.z = -distance_now();
    process_sleep(1, WATCH, 1);
}
#endif
