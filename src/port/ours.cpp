/* Smoke, Cyber Sub-Zero and human Smoke: three fighters whom no version of the game has (roster.h).
 *
 * They are Coda's, from OpenMKGold (native/mkg_roster.c and the files beside it). Their numbers come after those of Gold's characters. What
 * they need is put together here from Gold's data, in the same format: bodies whose files have other colours (omk4_gold_ours.h), rows for
 * the tables that go by the character, and lists of buttons.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifdef OMK4_APART
#include "roster.h"
#include "core/omk4_gold_ours.h"
#include "effects.h"
#include "extras.h"
#include "gold.h"
#include <math.h>

enum { OURS = ALL_CHARACTERS - SMOKE, MOST_COSTUMES = 4, PIECE_BYTES = 32 };

/* ---- room for their data ------------------------------------------------------------------------------------------------------ */

/* They take the same room every time, and that is less than there is. */
static uint32_t free_from;
static uint32_t room(uint32_t bytes) {
    const uint32_t at = free_from;
    free_from += bytes;
    return at;
}
static uint32_t record_of(const char *file) {      /* as model_at() in roster.cpp has it */
    const uint32_t at = room(8);
    GLOBAL(uint32_t, at) = gold_file_named(file);
    GLOBAL(uint32_t, at + 4) = 1;
    return at;
}

/* ---- bodies --------------------------------------------------------------------------------------------------------------------- */

/* For each costume a model in Gold's program, the same as ice, and the file that it has its meshes from here. Ice has no other colours. */
enum : uint32_t {
    SEKTORS_BODY = 0x8C55D2F8, SEKTORS_ICE = 0x8C55D578, SEKTORS_BODY_2 = 0x8C55D7F8, SEKTORS_ICE_2 = 0x8C55DA78,
    ZEROS_BODY = 0x8C55B6E4, ZEROS_ICE = 0x8C55B944, ZEROS_BODY_3 = 0x8C55C124, ZEROS_ICE_3 = 0x8C55C384, ZEROS_SPINE = 0x8C55BBA4
};
static const struct costume { uint32_t body, ice; const char *file; } costumes[OURS][MOST_COSTUMES] = {
    {{SEKTORS_BODY, SEKTORS_ICE, "SE_GEO:CHARCOAL"}, {SEKTORS_BODY, SEKTORS_ICE, "SE_GEO:PURPLE"},
     {SEKTORS_BODY, SEKTORS_ICE, "SE_GEO:SILVER"}, {SEKTORS_BODY, SEKTORS_ICE, "SE_GEO:VIOLET"}},
    {{SEKTORS_BODY, SEKTORS_ICE, "SE_GEO:BLUE"}, {SEKTORS_BODY_2, SEKTORS_ICE_2, "SE_A_GEO:BLUE"}},
    {{ZEROS_BODY, ZEROS_ICE, "SZ_GEO:GRAY"}, {ZEROS_BODY_3, ZEROS_ICE_3, "SZ_G_GEO:GRAY"}}};
static ref bodies[OURS][MOST_COSTUMES];

/* How each looks, as in the table of the others (looks.cpp). There are two models, but these are for the two players. */
struct looks { uint32_t unknown[2], dresses; ref models[2], frozen[2]; fixed brightness; };
static uint32_t their_looks;
enum : uint32_t { SMOKE_DRESSES = 0x0005D010, ZERO_DRESSES = 0x0005D020 };

static ref body_in(uint32_t tree, const char *file) {
    const uint32_t bytes = gold_tree(tree), here = room(bytes), record = record_of(file);
    memcpy(PLACE(here), PLACE(golds(tree)), bytes);
    for (uint32_t piece = here; piece < here + bytes; piece += PIECE_BYTES) if (GLOBAL(uint32_t, piece + 4)) GLOBAL(uint32_t, piece + 4) = record;
    return REF(here);
}
static void bodies_made(void) {
    their_looks = room(OURS * sizeof(struct looks));
    for (uint32_t i = 0; i < OURS; i++) {
        for (int k = 0; k < MOST_COSTUMES; k++) {
            const struct costume &from = costumes[i][k];
            if (!from.file) continue;
            bodies[i][k] = body_in(from.body, from.file);
            gold_tree(from.ice);
        }
        struct looks &his = GLOBAL(struct looks, their_looks + i * sizeof(struct looks));
        his = {};
        his.dresses = i + SMOKE == CYBER_SUB_ZERO ? ZERO_DRESSES : SMOKE_DRESSES;
        his.brightness = i + SMOKE == HUMAN_SMOKE ? 0.9_f : 0.85_f;
        for (int side = 0; side < 2; side++) his.models[side] = bodies[i][0], his.frozen[side] = golds_ref(costumes[i][0].ice);
    }
    gold_tree(ZEROS_SPINE);
}
ref ours_looks(uint32_t character) { return REF(their_looks + (character - SMOKE) * (uint32_t)sizeof(struct looks)); }
static uint32_t costume_of(uint32_t character, uint32_t side) { return (side ? costume_2 : costume_1) & (character == SMOKE ? 3 : 1); }
void ours_dressed(uint32_t character, uint32_t place) {
    const uint32_t i = character - SMOKE, side = place & 1, costume = costume_of(character, side);
    struct looks *his = EDIT(struct looks, ours_looks(character));
    his->models[side] = bodies[i][costume];
    his->frozen[side] = golds_ref(costumes[i][costume].ice);
    gold_file_comes(VIEW(uint32_t, his->frozen[side])[1]);                              /* or there would be a wait when he freezes */
    if (character == CYBER_SUB_ZERO) gold_file_comes(VIEW(uint32_t, ours_spine())[1]);
}

ref ours_spine(void) { return golds_ref(ZEROS_SPINE); }
/* The cyborg takes his whole head off for Scorpion's fire. */
ref ours_helmet(uint32_t side) {
    constexpr ref HEAD = 3 * PIECE_BYTES / 4;      /* the fourth piece of his body, and what hangs down from it comes after it */
    return bodies[0][costume_of(SMOKE, side)] + HEAD;
}

/* From the one rises vapour, and from the other the cold. */
PORT(0005d010) { cold_rises(); }
PORT(0005d020) { cold_rises(); }

/* ---- pictures and names ------------------------------------------------------------------------------------------------------------ */

/* One mesh of a file, as piece_at() in roster.cpp has it. */
static uint32_t piece_of(uint32_t record, uint32_t mesh, uint32_t head, fixed x = 0.0_f, fixed y = 0.0_f) {
    const uint32_t at = room(PIECE_BYTES);
    const uint32_t words[8] = {head, record, 0, (uint32_t)x.bits, (uint32_t)y.bits, 0, mesh, 0};
    memcpy(PLACE(at), words, sizeof words);
    return at;
}

/* The portraits are one after the other in this order: four of Smoke, two of each of the others, and Meat's. Then come their left halves,
 * and the right ones. */
static uint32_t portraits;
uint32_t ours_face_of(uint32_t character, uint32_t costume) {
    static constexpr uint8_t first[OURS] = {0, 4, 6};
    return first[character - SMOKE] + (costume & (character == SMOKE ? 3 : 1));
}
ref ours_face(uint32_t face, enum part_of_face part) { return REF(portraits + PIECE_BYTES * (OUR_FACES * (uint32_t)part + face)); }
ref ours_portrait(uint32_t character, uint32_t side) {
    return ours_face(is_meats_turn(side) ? (uint32_t)MEATS_FACE : ours_face_of(character, side ? costume_2 : costume_1), WHOLE);
}

/* Before a match of two: a picture and the light on it, and where they stand. These are Cyrax's, Sektor's and Sub-Zero's, and Meat has
 * Sektor's place. */
struct versus { ref picture, light; fixed x, y; };
static uint32_t pictures;
static void pictures_made(void) {
    static const struct { const char *files[MOST_COSTUMES]; fixed x, y, wide, high, light_wide; } from[OURS + 1] = {
        {{"VS_CY_GE:CHARCOAL", "VS_CY_GE:PURPLE", "VS_CY_GE:SILVER", "VS_CY_GE:VIOLET"}, 347.0_f, 30.0_f, 0.45703125_f, 0.390625_f, 0.25_f},
        {{"VS_SE_GE:BLUE", "VS_SE_GE:ICE"}, 347.0_f, 30.0_f, 0.45703125_f, 0.390625_f, 0.25_f},
        {{"VS_SZ_GE:GRAY", "VS_SZ_GE:GRAYER"}, 350.0_f, 27.0_f, 0.458984375_f, 0.365234375_f, 0.24609375_f},
        {{"OURS_MEA"}, 347.0_f, 30.0_f, 0.45703125_f, 0.390625_f, 0.25_f}};
    pictures = room((OURS + 1) * MOST_COSTUMES * sizeof(struct versus));
    for (uint32_t i = 0; i <= OURS; i++) {
        for (uint32_t k = 0; k < MOST_COSTUMES && from[i].files[k]; k++) {
            const uint32_t record = record_of(from[i].files[k]);
            GLOBAL(struct versus, pictures + (MOST_COSTUMES * i + k) * sizeof(struct versus)) = {
                REF(piece_of(record, 0, 0x100898, from[i].wide, from[i].high)), REF(piece_of(record, 1, 0x100898, from[i].light_wide, 0.1953125_f)),
                from[i].x, from[i].y};
        }
    }
}
ref ours_picture(uint32_t character, uint32_t side) {
    const uint32_t which = is_meats_turn(side) ? MOST_COSTUMES * OURS : MOST_COSTUMES * (character - SMOKE) + costume_of(character, side);
    return REF(pictures + which * (uint32_t)sizeof(struct versus));
}

/* Meat, if a player has turned him up. The game itself takes that back in pairs, and where fighters turn into others. */
void meat_comes(void) {
    enum { CHOSEN_SO = 2 };                        /* and not for as long as he wins, like one who has earned it: there it is 1 */
    for (uint32_t side = 0; side < 2; side++) {
        uint32_t &meat = side ? meat_2 : meat_1;
        const bool wanted = is_meats_turn(side) && (side ? second_human : first_human);
        if (wanted ? !meat : meat == CHOSEN_SO) meat = wanted ? CHOSEN_SO : 0;
    }
}

/* ---- rows of their own ------------------------------------------------------------------------------------------------------------ */

enum { ROWS = 24 };
static struct own_rows { uint32_t table, at; } own_rows[ROWS];
static uint32_t rows_there;
static uint32_t rows_for(uint32_t table, uint32_t words) {
    const uint32_t at = room(4 * words * OURS);
    own_rows[rows_there++] = {table, at};
    return at;
}
/* The lists of what the buttons do. The second player's are as many bytes after the first one's. */
enum : uint32_t { LOW_PUNCH = 0x005404D8, BLOCK = 0x00540520, HIGH_KICK = 0x00540568, LOW_KICK = 0x005405B0, SECOND_PLAYERS = 0x288, ROW_BYTES = 12 };
ref ours_row(uint32_t table, uint32_t character, uint32_t words) {
    if (round_winner && (table == BLOCK || table == LOW_KICK || table == BLOCK + SECOND_PLAYERS || table == LOW_KICK + SECOND_PLAYERS)) {
        return 0;                                  /* or Cyrax's and Sektor's moves would come instead of two of the finishing ones */
    }
    for (uint32_t i = 0; i < rows_there; i++) if (own_rows[i].table == table) return REF(own_rows[i].at) + words * (character - SMOKE);
    return 0;
}
static uint32_t text_of(const char *text) {
    const uint32_t bytes = (uint32_t)strlen(text) + 1, at = room((bytes + 3) & ~3u);
    memcpy(PLACE(at), text, bytes);
    return at;
}
static void rows_made(void) {
    static constexpr struct { const char *wins; int32_t said; uint8_t name, wide; } names[OURS] = {
        {"Smoke Wins", SMOKE_WINS, 0, OMK4_OURS_SMOKE_WIDE}, {"Cyber Sub Zero Wins", CYBER_WINS, 1, OMK4_OURS_CYBER_WIDE},
        {"Smoke Wins", SMOKE_WINS, 0, OMK4_OURS_SMOKE_WIDE}};
    const uint32_t faces = rows_for(0x00540988, 1), under_bars = rows_for(0x00540AA0, 1), winners = rows_for(0x004E0F08, 2);
    const uint32_t necks = rows_for(0x005402F8, 1);
    const uint32_t name_file = record_of("OURS_NAM"), face_file = record_of("OURS_LAD");
    portraits = free_from;
    for (uint32_t mesh = 0; mesh < 3 * OUR_FACES; mesh++) piece_of(face_file, mesh, 0x898);
    for (uint32_t i = 0; i < OURS; i++) {
        GLOBAL(ref, faces + 4 * i) = ours_face(ours_face_of(SMOKE + i, 0), WHOLE);
        GLOBAL(ref, under_bars + 4 * i) = REF(piece_of(name_file, names[i].name, 0x100898, fixed{names[i].wide * 128}, 0.015625_f));
        const uint32_t said = room(4);
        GLOBAL(int32_t, said) = names[i].said;
        GLOBAL(ref, winners + 8 * i) = REF(text_of(names[i].wins));
        GLOBAL(ref, winners + 8 * i + 4) = REF(said);
        GLOBAL(ref, necks + 4 * i) = *VIEW(ref, by_character(0x005402F8, i + SMOKE == HUMAN_SMOKE ? (uint32_t)SUB_ZERO : (uint32_t)SEKTOR));
    }
}

/* ---- what the buttons do ------------------------------------------------------------------------------------------------------------- */

/* A list has three words for each move: the stick, a mask, and what he does (roster.cpp). The first in it that fits counts. */
enum : uint32_t { CYRAX_THROWS = 0x8C323950, CYRAX_ROLLS_BOMB = 0x8C32399C, SEKTOR_COMES_UP = 0x8C323A0C };        /* rows of Gold's */
enum : uint32_t { TO_CLONE = 0x08141201, CLONE = 0x00040001 };                           /* what Sub-Zero does, by a button and as the computer's choice */
static void row_add(uint32_t from) { memcpy(PLACE(room(ROW_BYTES)), PLACE(from), ROW_BYTES); }
static uint32_t list_of(uint32_t table, uint32_t character) { return ADDRESS(*VIEW(ref, REF(table) + character)); }
static void lists_made(void) {
    static constexpr uint32_t tables[] = {LOW_PUNCH, BLOCK, HIGH_KICK, LOW_KICK};
    const uint32_t bomb = GLOBAL(uint32_t, golds(CYRAX_ROLLS_BOMB) + 8);
    for (uint32_t table : tables) {
        const uint32_t rows = rows_for(table, 1), others = rows_for(table + SECOND_PLAYERS, 1);
        for (uint32_t i = 0; i < OURS; i++) {
            const uint32_t character = SMOKE + i, here = free_from;
            const bool robot = character != HUMAN_SMOKE;
            if (smokes(character) && (table == BLOCK || table == HIGH_KICK)) row_add(list_of(table, REPTILE));            /* both: he vanishes */
            if (robot && table == LOW_KICK) row_add(golds(SEKTOR_COMES_UP));
            for (uint32_t row = list_of(table, original_of(character)); GLOBAL(uint32_t, row); row += ROW_BYTES) {
                row_add(row);
                uint32_t &does = GLOBAL(uint32_t, free_from - 4);
                if (does == TO_CLONE) does = (bomb & ~0xFF00u) | (TO_CLONE & 0xFF00);                                     /* in as short a time */
            }
            if (robot && table == BLOCK) row_add(golds(CYRAX_THROWS));
            GLOBAL(uint32_t, room(4)) = 0;
            GLOBAL(ref, rows + 4 * i) = GLOBAL(ref, others + 4 * i) = REF(here);
        }
    }
    static constexpr uint32_t choices[] = {0x004E2850, 0x004E2990, 0x004E2950, 0x004E2810, 0x004E27D0, 0x004E2890, 0x004E28D0, 0x004E2910};
    for (uint32_t table : choices) {
        const uint32_t rows = rows_for(table, 1);
        for (uint32_t i = 0; i < OURS; i++) {
            const uint32_t does = GLOBAL(uint32_t, table + 4 * original_of(SMOKE + i));
            GLOBAL(uint32_t, rows + 4 * i) = does == CLONE ? bomb & 0x00FF00FF : does;
        }
    }
}

/* ---- the harpoon ------------------------------------------------------------------------------------------------------------------------ */

/* Smoke throws a spear, but nobody hears that he does. The cyborg stands as Sektor does when he fires a rocket: 20 pictures up to there, and
 * then 13 again and again. They are put into the order that Scorpion's 80 pictures have, so that everything else stays as it is. */
enum : uint32_t { THROWS_SPEAR = 0x004F0430, PULLS_ROPE = 0x004F0490, SPEAR_POSES = 0x004FDE14, TO_BRACE = 0x8C558E1C, BRACED = 0x8C558E28 };
enum { SHOUTS = 0x25, FORK = 0, ROPE, FIRST_COIL };                                      /* a script's command, and the meshes (omk4_gold_ours.h) */
static uint32_t harpoon_poses, harpoon_thrown, rope_pulled, fork;
static uint32_t script_copy(uint32_t from, uint32_t words) {
    const uint32_t at = room(4 * words);
    for (uint32_t i = 0; i < words; i++) {
        uint32_t word = GLOBAL(uint32_t, from + 4 * i);
        if (word == REF(SPEAR_POSES)) word = REF(harpoon_poses);
        if (word >> 24 == SHOUTS) word = 0x0B000000;                                     /* nothing */
        GLOBAL(uint32_t, at + 4 * i) = word;
    }
    return at;
}
static void harpoon_made(void) {
    const struct animation spear = GLOBAL(struct animation, SPEAR_POSES), poses[2] = {GLOBAL(struct animation, golds(TO_BRACE)), GLOBAL(struct animation, golds(BRACED))};
    const uint32_t bytes = 4u * spear.words, frames = room((uint32_t)spear.count * bytes);
    for (int32_t i = 0; i < spear.count; i++) {
        const bool braced = i >= poses[0].count && i < spear.count - poses[0].count;
        const int32_t which = braced ? (i - poses[0].count) % poses[1].count : i < spear.count / 2 ? i : spear.count - 1 - i;
        memcpy(PLACE(frames + (uint32_t)i * bytes), PLACE(poses[braced].frames + (uint32_t)which * bytes), bytes);
    }
    harpoon_poses = room(sizeof(struct animation));
    GLOBAL(struct animation, harpoon_poses) = {frames, spear.count, poses[0].flags, spear.words};
    harpoon_thrown = script_copy(THROWS_SPEAR, 23);
    rope_pulled = script_copy(PULLS_ROPE, 6);
    fork = piece_of(record_of("OURS_FOR"), FORK, 0x100890);
}
uint32_t own_script(uint32_t script) {
    if (!smokes(SELF->character)) return script;
    if (script == THROWS_SPEAR && SELF->character == SMOKE) return harpoon_thrown;
    return script == PULLS_ROPE ? rope_pulled : script;
}

/* It starts nearer to him, because it comes out of his chest. The spear's own rope is still there, because its pieces say how far he has
 * pulled, but it is not seen: there is one rope from the fork to him. */
struct rope rope_now;
void harpoon_begins(void) {
    struct object *it = OBJECT(AR0);
    const struct object *he = VIEW(struct object, AR6);
    ref motion = part_add_motion(it->parts);
    if (!motion) return;
    PART(it->parts)->mesh = REF(fork);
    MOTION(motion)->draw = 0x0005D030;
    MOTION(motion)->with = AR6;
    it->position.x = he->position.x + it->velocity.x;
    it->position.z = he->position.z + it->velocity.z;
}
static void not_seen(ref part) {
    for (; part; part = VIEW(struct part, part)->siblings.next) {
        PART(part)->flags |= UNSEEN;
        not_seen(PART(part)->children.last);
    }
}
PORT(0005d030) {                                   /* before the fork is drawn */
    constexpr float FROM_CHEST = 0.184f, LOOSE_FROM = 0.5f;
    const struct object *it = VIEW(struct object, part_object(AR0)), *he = VIEW(struct object, MOTION(AR1)->with);
    const float x = (float)(it->position.x - he->position.x).bits / 65536, z = (float)(it->position.z - he->position.z).bits / 65536;
    const float away = sqrtf(x * x + z * z), length = away - FROM_CHEST;
    not_seen(PART(AR0)->children.last);
    if (length <= 0) return;
    const bool loose = away > LOOSE_FROM && x * (float)it->velocity.x.bits + z * (float)it->velocity.z.bits > 0;          /* it still flies */
    int32_t coil = (int32_t)(length / OMK4_OURS_COIL_STEP + 0.5f);
    if (coil < 1) coil = 1;
    if (coil > OMK4_OURS_COILS) coil = OMK4_OURS_COILS;
    if (loose) rope_now = {(uint32_t)(FIRST_COIL + coil - 1), length / ((float)coil * OMK4_OURS_COIL_STEP), MOTION(AR1)->with};
    else rope_now = {ROPE, length, MOTION(AR1)->with};
}

/* ---- plates on the chest ---------------------------------------------------------------------------------------------------------------- */

/* When cyborgs fire from the chest they stand as if something opened there, and in Gold nothing does. Coda gave them plates that open
 * (native/mkg_launcher.h). The game knows nothing of it: how far they are open goes by the picture of his movement. He stays at the last
 * one of the first movement for as long as something comes out. */
uint32_t plates_of(ref object) {
    const struct object *he = VIEW(struct object, object);
    const float t = (float)he->frame;
    float open = 0;
    if (he->animation == golds_ref(TO_BRACE)) open = t / 12;
    else if (he->animation == golds_ref(BRACED)) open = (12 - t) / 10;
    else if (he->animation == REF(harpoon_poses)) open = t < 20 ? (t - 6) / 12 : (75 - t) / 14;
    open = open < 0 ? 0 : open > 1 ? 1 : open;
    const uint32_t step = (uint32_t)(open * open * (3 - 2 * open) * (float)OMK4_OURS_PLATES_STEPS + 0.5f);
    return step ? OMK4_OURS_PLATES + step - 1 : 0;
}

/* The rope is a piece that goes with the fork, and it goes straight back from there, but he does not look quite that way. So its end is put
 * into the barrel. Either of the two may be drawn first. */
static struct { Omk4PortPiece *rope; const Omk4PortPiece *plates; } harpoons[2];
void no_rope_yet(void) { harpoons[0] = harpoons[1] = {}; }
void rope_meets_barrel(Omk4PortPiece *piece, ref object) {
    const bool is_rope = rope_now.mesh;
    if (!is_rope && !(gold_has_plates(piece->file) && piece->mesh >= OMK4_OURS_PLATES)) return;
    auto &his = harpoons[(is_rope ? rope_now.whose : object) == fighter_2];
    if (is_rope) his.rope = piece;
    else his.plates = piece;
    if (!his.rope || !his.plates) return;
    const float open = (float)(his.plates->mesh - OMK4_OURS_PLATES + 1) / (float)OMK4_OURS_PLATES_STEPS;
    const float end[3] = {OMK4_OURS_BARREL(open)}, length = his.rope->mesh == ROPE ? 1 : (float)(his.rope->mesh - FIRST_COIL + 1) * OMK4_OURS_COIL_STEP;
    for (int row = 0; row < 3; row++) {
        const float *turn = &his.plates->turn[3 * row];
        const float there = his.plates->place[row] + turn[0] * end[0] + turn[1] * end[1] + turn[2] * end[2];
        his.rope->turn[3 * row + 2] = (his.rope->place[row] - there) / length;
    }
}

/* ---- oil ------------------------------------------------------------------------------------------------------------------------------------- */

/* Coda's idea, too (native/mkg_cyber_effects.h). There it is blood on which hardly any light falls. Here the renderer makes it black. */
static bool has_oil(uint32_t side) {
    const uint32_t he = side ? character_2 : character_1;
    return (he == CYRAX || he == SEKTOR || (is_ours(he) && he != HUMAN_SMOKE)) && !(side ? meat_2 : meat_1);
}
/* In every frame the two get their notes, and from them it goes on to what flies off. They keep it when a partner takes their place. */
void notes_given(void) {
    if (!roster_on || (game_phase != 4 && game_phase != 11) || !(has_oil(0) || has_oil(1))) return;
    for (uint32_t side = 0; side < 2; side++) {
        const ref he = side ? fighter_2 : fighter_1;
        if (he) OBJECT(he)->flags = (OBJECT(he)->flags & ~(uint32_t)NOTES) | (has_oil(side) ? HAS_OIL : HAS_BLOOD);
    }
}
uint32_t note_of(ref who) {
    enum : uint32_t { OBJECTS = 200, WORDS = sizeof(struct object) / 4, ITS_PLACE = offsetof(struct object, position) / 4 };
    const uint32_t word = (who - the_objects) % WORDS;
    if (!roster_on || (who - the_objects) / WORDS >= OBJECTS || (word && word != ITS_PLACE)) return 0;
    return VIEW(struct object, who - word)->flags & NOTES;
}
static bool within(uint32_t number, uint32_t first, uint32_t last) { return number - first <= last - first; }
bool shows_oil(uint32_t flags, uint32_t model, uint32_t mesh) {
    enum : uint32_t { SHARED = 0x0050908C, SHARED_2 = 0x0050F290 };                       /* of the two files for all fights only blood, not flesh or bones */
    if (!roster_on || extras.red_blood || flags & HAS_BLOOD) return false;
    if (!(flags & HAS_OIL) && !((round_winner == 1 || round_winner == 2) && has_oil(round_winner == 1))) return false;
    if (model == SHARED) return mesh <= 12 || within(mesh, 145, 161);
    return model == SHARED_2 && (within(mesh, 36, 40) || within(mesh, 74, 99) || within(mesh, 124, 152));
}

/* ---- vapour ------------------------------------------------------------------------------------------------------------------------------- */

/* A wisp of Sub-Zero's cold, but gray, and it rises faster and spreads. */
void wisp_of_smoke(void) {
    struct motion *m = MOTION(AR1);
    m->flags |= SIZED;
    m->flags |= SMOKY;
    m->size = 1.0_f;
    m->draw = 0x0005D040;
}
PORT(0005d040) {
    if (!paused_by) {
        const ref object = part_object(AR0);
        struct object *wisp = OBJECT(object);
        struct motion *m = MOTION(AR1);
        if (m->size < 1.85_f) m->size = m->size + 0.041_f;
        wisp->velocity.y = wisp->velocity.y - 0.0034_f;
        wisp->velocity.x = wisp->velocity.x + fixed{((int32_t)(object % 7) - 3) * (0.00065_f).bits};
    }
    port_call(0x00427220);
}
/* When he vanishes, the cloud is not Reptile's green one, but one of these wisps, three times as large and twice as fast. */
static uint32_t cloud, flash;
static void cloud_made(void) {
    enum : uint32_t { WISP = 0x004E0700, WORDS = 24, FRAMES = 0x7F000000, ORANGE_FLASH = 0x004D3E40, BRIGHT = 5, END = 0x00405DD0 };
    flash = room(4 * (BRIGHT + 2));                /* the first ones of an explosion, before it gets dark and red */
    memcpy(PLACE(flash), PLACE(ORANGE_FLASH), 4 * BRIGHT);
    GLOBAL(uint32_t, flash + 4 * BRIGHT) = GLOBAL(uint32_t, flash + 4 * BRIGHT - 4) | 1u << 31;
    GLOBAL(uint32_t, flash + 4 * BRIGHT + 4) = END;
    cloud = room(4 * WORDS);
    for (uint32_t i = 0; i < WORDS; i++) {
        const uint32_t word = GLOBAL(uint32_t, WISP + 4 * i);
        GLOBAL(uint32_t, cloud + 4 * i) = word >> 31 || i == WORDS - 1 ? word : (word & ~(uint32_t)FRAMES) | (word & FRAMES) >> 1;
    }
}
ref cloud_of_smoke(void) { return REF(cloud); }
ref flash_of_ice(void) { return REF(flash); }

/* ---- Cyber Sub-Zero's bomb ------------------------------------------------------------------------------------------------------------------- */

/* It is Cyrax's, but what it does to somebody near is what Sub-Zero's ice does. */
static uint32_t bomb, blow;
static void bomb_made(void) {
    enum : uint32_t { FROM_AFAR = 0x00540DC8, ICE = 3, CYRAX_BOMB = 24, BLOW_WORDS = 6, BOX_WORDS = 4 };
    bomb = piece_of(record_of("OURS_BOM"), 0, 0x100898);
    blow = room(4);
    const uint32_t his = room(4 * BLOW_WORDS);
    memcpy(PLACE(his), PLACE(ADDRESS(*VIEW(ref, in_table(FROM_AFAR, CYRAX_BOMB)))), 4 * BOX_WORDS);
    memcpy(PLACE(his + 4 * BOX_WORDS), PLACE(ADDRESS(*VIEW(ref, REF(FROM_AFAR) + ICE)) + 4 * BOX_WORDS), 4 * (BLOW_WORDS - BOX_WORDS));
    GLOBAL(ref, blow) = REF(his);
}
ref freeze_bomb(void) { return REF(bomb); }
ref freezing_blow(void) { return REF(blow); }

void ours_made(void) {
    free_from = OURS_PLACE;
    rows_there = 0;
    bodies_made();
    pictures_made();
    rows_made();
    lists_made();
    harpoon_made();
    cloud_made();
    bomb_made();
}
#endif
