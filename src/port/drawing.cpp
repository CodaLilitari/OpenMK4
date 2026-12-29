/* From the objects of a scene to triangles on the screen. This is the PC version's own code: Gold leaves it to the Dreamcast's
 * graphics chip. Triangles go on one list, and only their depth says which one hides another.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "drawing.h"
#include "extras.h"
#include "gold.h"
#include "memory.h"
#include "roster.h"
#include "turns.h"
#include <math.h>

/* ---- the projector ------------------------------------------------------------------------------------------------ */

/* Three corners at a time. A place has 256 to one of the game's units here. */
struct projector {
    int16_t x[3], y[3], z[3], unused;
    int32_t seen_x[3], seen_y[3], seen_z[3];       /* from the camera */
    struct turn turn;                              /* turn_now */
    struct whole at;
    int32_t winding;
    struct point shown[3];
    struct whole lamp[2], lamp_seen[2];            /* where the light comes from; and the same for who is turned that way */
    uint16_t dark;                                 /* the colour where no light falls */
    uint8_t blue[2], green[2], red[2];             /* of the two lamps */
    uint16_t lit[3];
};
static_assert(offsetof(struct projector, lit) == 0xA0);
#define P GLOBAL(struct projector, 0x007AD838u)
static struct fine fine_shown[3];
static struct { float x, y, z; } fine_at;
static float fine_unit;                            /* 256 / how many there are to one of the game's units now, on the way to what is seen */

static void projector_at(const struct vector *place, int flat, int deep) {             /* how many bits to give up */
    P.at = {place->x.bits >> flat, place->y.bits >> flat, place->z.bits >> deep};
    fine_at = {ldexpf((float)place->x.bits, -flat), ldexpf((float)place->y.bits, -flat), ldexpf((float)place->z.bits, -deep)};
    fine_unit = ldexpf(1, deep - 8);
}

static int32_t times(int32_t a, int32_t b) { return (int32_t)((uint32_t)a * (uint32_t)b); }
static void project(int i) {
    const int16_t *m = P.turn.m;
    int32_t x = P.x[i], y = P.y[i], z = P.z[i];
    int32_t seen[3];
    float exact[3];
    for (int row = 0; row < 3; row++, m += 3) {
        int32_t sum = (int32_t)((uint32_t)(m[0] * x) + (uint32_t)(m[1] * y) + (uint32_t)(m[2] * z));
        seen[row] = (int16_t)((sum >> 12) + (&P.at.x)[row]);
        exact[row] = (float)sum / 4096 + (&fine_at.x)[row];
    }
    P.winding = 1;
    P.seen_x[i] = seen[0];
    P.seen_y[i] = seen[1];
    P.seen_z[i] = seen[2];
    int32_t by = seen[2] <= 1 ? 0x2000000 : 0x2000000 / seen[2];
    P.shown[i].x = (int16_t)((times(times(by, seen[0]) >> 16, 0x1999A) >> 16) + SCREEN_WIDTH / 2);
    P.shown[i].y = (int16_t)((times(times(by, seen[1]) >> 16, 15 << 13) >> 16) + SCREEN_HEIGHT / 2);
    float away = exact[2] < 1 ? 1 : exact[2];
    fine_shown[i] = {819.2f * exact[0] / away + SCREEN_WIDTH / 2, 960 * exact[1] / away + SCREEN_HEIGHT / 2, away, 0, 0, away * fine_unit};
}
static void corner_set(int i, int32_t x, int32_t y, int32_t z) {
    P.x[i] = (int16_t)x;
    P.y[i] = (int16_t)y;
    P.z[i] = (int16_t)z;
}
static void project_all(void) { for (int i = 0; i < 3; i++) project(i); }
static void second_leaves(void) {                  /* the third takes its place */
    P.shown[1] = P.shown[2];
    P.seen_z[1] = P.seen_z[2];
    fine_shown[1] = fine_shown[2];
}
static void first_leaves(void) {
    P.shown[0] = P.shown[1];
    P.seen_z[0] = P.seen_z[1];
    fine_shown[0] = fine_shown[1];
    second_leaves();
}
PORT(004b2000) { project_all(); }
PORT(004b2230) { project((int)c->argument[0]); }
PORT(004b2390) { project(2); }
PORT(004b24a0) {
    first_leaves();
    corner_set(2, (int32_t)c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2]);
}
PORT(004b24f0) {
    second_leaves();
    corner_set(2, (int32_t)c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2]);
}

static int32_t nearest(void) {
    int32_t z = P.seen_z[0];
    if (P.seen_z[1] < z) z = P.seen_z[1];
    return P.seen_z[2] < z ? P.seen_z[2] : z;
}
static int32_t farthest(void) {
    int32_t z = P.seen_z[0];
    if (P.seen_z[1] > z) z = P.seen_z[1];
    return P.seen_z[2] > z ? P.seen_z[2] : z;
}
PORT(004b3270) { c->result = (uint32_t)nearest(); }
PORT(004b3290) { c->result = (uint32_t)farthest(); }
static bool in_front(void) { return P.seen_z[0] > 0 && P.seen_z[1] > 0 && P.seen_z[2] > 0; }

/* ---- light --------------------------------------------------------------------------------------------------------------- */

static uint32_t five_bits(int32_t colour) { return (uint32_t)(colour < 0 ? 0 : colour > 255 ? 255 : colour) >> 3; }
static void dark_is(int32_t red, int32_t green, int32_t blue) {
    P.dark = (uint16_t)((P.dark & 0x8000) | five_bits(red) << 10 | five_bits(green) << 5 | five_bits(blue));
}
PORT(004b2530) { dark_is((int32_t)c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2]); }
static void lamp_colour(uint32_t which, int32_t red, int32_t green, int32_t blue) {
    P.red[which] = (uint8_t)five_bits(red);
    P.green[which] = (uint8_t)five_bits(green);
    P.blue[which] = (uint8_t)five_bits(blue);
}
PORT(004b25c0) { lamp_colour(c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2], (int32_t)c->argument[3]); }

int32_t cut_to_whole(double number) { return (int32_t)(int64_t)number; }
/* The same way, and 4,096 long. */
static struct whole as_direction(int32_t x, int32_t y, int32_t z) {
    double length = sqrt((double)(int32_t)((uint32_t)times(x, x) + (uint32_t)times(y, y) + (uint32_t)times(z, z)));
    if (!(length > 0)) return {x, y, z};
    double by = 4096 / length;
    return {(int16_t)cut_to_whole(x * by), (int16_t)cut_to_whole(y * by), (int16_t)cut_to_whole(z * by)};
}
static void lamp_direction(uint32_t which, int32_t x, int32_t y, int32_t z) { P.lamp[which] = P.lamp_seen[which] = as_direction(x, y, z); }
PORT(004b2630) { lamp_direction(c->argument[0], (int32_t)c->argument[1], (int32_t)c->argument[2], (int32_t)c->argument[3]); }

static void lamps_turn(void) {
    struct turn back;
    turn_back(&P.turn, &back);
    for (int i = 0; i < 2; i++) {
        const struct whole *lamp = &P.lamp[i];
        for (int row = 0; row < 3; row++) {
            const int16_t *m = back.m + 3 * row;
            (&P.lamp_seen[i].x)[row] = (int32_t)((uint32_t)times(m[0], lamp->x) + (uint32_t)times(m[1], lamp->y) + (uint32_t)times(m[2], lamp->z)) >> 12;
        }
    }
}
PORT(004b26e0) { lamps_turn(); }

/* How a corner is lit that faces this way. The two before it move up. */
static void corner_light(int16_t x, int16_t y, int16_t z) {
    P.lit[0] = P.lit[1];
    P.lit[1] = P.lit[2];
    int32_t red = P.dark >> 10 & 31, green = P.dark >> 5 & 31, blue = P.dark & 31;
    for (int i = 0; i < 2; i++) {
        const struct whole *lamp = &P.lamp_seen[i];
        int32_t light = (int32_t)((uint32_t)times(lamp->x, x) + (uint32_t)times(lamp->y, y) + (uint32_t)times(lamp->z, z)) >> 12;
        if (light <= 0) continue;
        red += times(P.red[i], light) >> 12;
        green += times(P.green[i], light) >> 12;
        blue += times(P.blue[i], light) >> 12;
    }
    red = red > 31 ? 31 : red;
    green = green > 31 ? 31 : green;
    blue = blue > 31 ? 31 : blue;
    P.lit[2] = (uint16_t)((P.lit[2] & 0x8000) | (red & 31) << 10 | (green & 31) << 5 | (blue & 31));
}
PORT(004b2810) { corner_light((int16_t)c->argument[0], (int16_t)c->argument[1], (int16_t)c->argument[2]); }

/* The farther away, the darker. */
static void lit_by_depth(struct triangle *t, uint32_t bits) {
    for (int i = 0; i < 3; i++) {
        int32_t dark = P.seen_z[i] >> (bits & 31);
        uint32_t grey = 31 - (uint32_t)(dark < 0 ? 0 : dark > 31 ? 31 : dark);
        t->colour[i] = (uint16_t)((t->colour[i] & 0x8000) | grey << 10 | grey << 5 | grey);
    }
}
PORT(004b2990) { lit_by_depth(&GLOBAL(struct triangle, c->argument[0]), c->argument[1]); }

/* ---- the list ----------------------------------------------------------------------------------------------------------------- */

struct fine fine_corners[MOST_TRIANGLES][3];
#define least GLOBAL(int32_t, 0x00F6EE4Cu)
#define most  GLOBAL(int32_t, 0x00F6EE54u)
/* For each depth its place in the order: the farther away, the fewer differ. */
#define depth_order(depth) GLOBAL(uint16_t, DEPTH_ORDER + 2 * (uint32_t)(depth))

int32_t screen_wider;
static bool past_the_lens;                         /* what is added now is too near to be seen */
/* What is added now may be hidden by one of Gold's meshes if that is nearer than so much of its distance. 0: by none. Less: by all of them. */
static float hidden_from = 1;
struct hidden_while {
    float before;
    explicit hidden_while(float from) : before(hidden_from) { hidden_from = from; }
    ~hidden_while() { hidden_from = before; }
};
static constexpr float ON_THE_FLOOR = 0.99f, A_PICTURE = 0.996f, IN_FRONT = 0, FAR_BEHIND = -1;
static uint32_t flashes;                           /* so many fall on what is added now */
static uint16_t oily_now;                          /* OMK4_PORT_OILY for a picture of blood that is oil (roster.h) */
static bool outside(int32_t a, int32_t b, int32_t d, bool upright, int32_t size, int32_t more) {
    least = most = a;
    if (!upright) {
        if (b < a) least = b;
        else most = b;
    }
    if (d < least) least = d;
    if (d > most) most = d;
    return most < -more || least > size + more || (least < -100 - more && most > size + 100 + more);
}
/* A strip names the texel that is in its corner, `into` the middle of it. A picture reaches from the first one's edge to the last one's. */
static void triangle_add(const struct triangle *t, const struct fine *exact, float into = 0) {
    if (triangle_count >= MOST_TRIANGLES || past_the_lens) return;
    const struct point *p = t->corner;
    bool upright = t->how & UPRIGHT;
    if (outside(p[0].y, p[1].y, p[2].y, upright, SCREEN_HEIGHT, 0) || outside(p[0].x, p[1].x, p[2].x, upright, SCREEN_WIDTH, screen_wider)) return;
    struct triangle *mine = the_triangles + triangle_count;
    memcpy(mine, t, sizeof *mine);
    mine->depth = depth_order(mine->depth);
    if (flashes) mine->how = (uint16_t)((mine->how & ~FLASHED) | (flashes < 3 ? flashes : 3) * FLASHED_ONCE);
    mine->how |= oily_now;
    if (triangle_count >= 0) {
        struct fine *f = fine_corners[triangle_count];
        memcpy(f, exact, sizeof *fine_corners);
        for (int i = 0; i < 3; i++) {
            f[i].u = t->texture[i][0] + into;
            f[i].v = t->texture[i][1] + into;
            f[i].behind = hidden_from > 0 ? hidden_from * f[i].behind : hidden_from;
        }
    }
    triangle_count++;
}
PORT(004c2070) { triangle_add(&GLOBAL(struct triangle, c->argument[0]), fine_shown); }

/* Which way round they are. Far outside of the screen the products no longer fit, and it goes by what is left of them. */
static bool other_way(const struct point *p) {
    return (int32_t)((uint32_t)times(p[1].x - p[0].x, p[2].y - p[0].y) - (uint32_t)times(p[2].x - p[0].x, p[1].y - p[0].y)) <= 0;
}
static void corners_take(struct triangle *t) {     /* and which way round they go */
    memcpy(t->corner, P.shown, sizeof t->corner);
    P.winding = other_way(P.shown);
    t->how = (uint16_t)((t->how & ~WINDING) | P.winding << 10);
}

/* ---- what there is to draw ------------------------------------------------------------------------------------------------------ */

#define light_sourcing GLOBAL(uint32_t, 0x00541A10u)       /* one of the options */
#define the_display    GLOBAL(uint32_t, 0x004F2B24u)

#define part_place    GLOBAL(struct vector, 0x00AB2278u)   /* the part's, as the camera sees it */
#define object_seen   GLOBAL(struct vector, 0x00AB2C80u)
#define from_camera   GLOBAL(struct vector, 0x00AB2B98u)
#define camera_place  GLOBAL(struct vector, 0x00AB2BD8u)
#define camera_height GLOBAL(fixed, 0x00AB2CE4u)
#define scratch       GLOBAL(struct whole, SPARE_TURN)

#define list_depth    GLOBAL(uint16_t, 0x00AB2CE0u)        /* flat pictures' own, or 0 */
#define pushed_back   GLOBAL(int32_t, 0x00AB2C5Cu)         /* so much farther than it is */
#define push_world    GLOBAL(uint32_t, 0x00AB2C58u)
#define stops_at_floor GLOBAL(uint32_t, 0x00AB2CE8u)       /* what would be below it is not */
#define floor_line    GLOBAL(uint16_t, 0x004F41C4u)
#define mesh_kind     GLOBAL(uint32_t, 0x00AB2CF4u)
#define drawn_object  GLOBAL(ref, 0x00AB2CF8u)
#define which_fighter GLOBAL(int32_t, 0x00AB2CFCu)         /* 0 or 1, or -1 for something else */
#define big_heads     GLOBAL(uint32_t, 0x00AB2D00u)
#define part_light    GLOBAL(uint32_t, 0x00AB2D1Cu)
#define light_used    GLOBAL(int32_t, 0x00AB2D20u)
#define flash_frames  GLOBAL(int32_t, 0x00AB2D24u)
#define light_at_most GLOBAL(uint32_t, 0x00AB2D28u)        /* all_light, but not above 256 */
#define object_light  GLOBAL(uint32_t, 0x00AB2D2Cu)
#define only_front    GLOBAL(uint32_t, 0x00AB2D30u)

/* How a phase of the game, or one of its scenes, is drawn. */
struct scene_way { uint8_t shadows, unused; uint16_t push; uint8_t by_distance, from_last; };
#define scene_ways 0x004F41C8u
#define phase_ways 0x004F4230u
#define way_now GLOBAL(uint32_t, 0x00AB2CECu)
#define WAY GLOBAL(struct scene_way, way_now)

/* More of a part's flags. NOT_SEEN: it was not last time. ITS_OWN: its angles are the camera's, not its object's. */
enum { PLAIN_ONLY = 0x40, TO_CAMERA = 0x600, ITS_OWN = 0x1000, NOT_SEEN = 0x2000, WAITS = 0xF00000 };
/* And of an object's. LIT: by the lamps, if a light is with it. */
enum { FIXED = 2, FLAT_ONES = 0x60, FALLS_APART = 0x4000, HAS_LETTERS = 0x20000, HAS_SHADOW = 0x40000, LIT = 0x80000, A_FIGHTERS = 0x180000 };

static int32_t grey_level(void) { return light_used < 16 ? 0 : light_used / 8 - 1; }
static uint16_t grey(int32_t level) { return (uint16_t)((level << 5 | level) << 5 | level); }
#ifdef OMK4_APART
/* Smoke's vapour, Cyber Sub-Zero's frost and so on are pictures that others have, in other colours (ours.cpp): so many 256ths of red, green
 * and blue. */
static uint32_t tint_now;                          /* of the picture that is drawn */
static uint16_t coloured(int32_t level) {
    static constexpr uint16_t tints[][3] = {{256, 256, 256}, {154, 128, 102}, {40, 140, 256}};
    const uint16_t *by = tints[tint_now >> 16 < sizeof tints / sizeof *tints ? tint_now >> 16 : 0];
    return (uint16_t)((level * by[0] >> 8 << 5 | level * by[1] >> 8) << 5 | level * by[2] >> 8);
}
#else
static constexpr auto coloured = grey;
#endif

static void push_back(int32_t by) {
    static const int16_t more[8] = {0, 512, 1024, 1408, 1664, 1824, 1920, 1984};
    for (int i = 0; i < 8; i++) (&pushed_back)[i] = by + more[i];
}
PORT(004b82a0) { push_back((int32_t)c->argument[0]); }
PORT(004b8300) { memset(&pushed_back, 0, 8 * 4); }

/* The page a picture of a model's is on now. */
static uint16_t page_now(uint32_t model, int32_t page) {
    uint16_t slot = GLOBAL(struct page_slot, model + 8 + GLOBAL(uint32_t, model + 4) + 4 * (uint32_t)page).same;
    return (uint16_t)((slot & PAGE) | (slot < 32 ? (slot & 16) << 7 : 0));
}
static uint32_t mesh_at(uint32_t model, uint32_t number) { return model + 12 + 16 * number; }
/* What part->mesh leads to. `model` is the address of a model_record here. */
struct mesh { uint32_t unknown0, model, unknown8[4], number; };
static uint32_t model_data(uint32_t model) { return GLOBAL(struct model_record, model).data; }

/* ---- meshes ------------------------------------------------------------------------------------------------------------------------- */

/* A part's triangles are kept, with all that does not change from frame to frame. */
struct ready { uint32_t key; int32_t bytes; };     /* and then the triangles */
#define READY(address) GLOBAL(struct ready, address)
static struct triangle *ready_triangles(uint32_t ready) { return &GLOBAL(struct triangle, ready + sizeof(struct ready)); }

static uint32_t key_of(uint32_t mesh) { return mesh << 5 | (AR6 >> 16 & 8) | mesh_kind; }
static uint32_t faces_ready(ref part, uint32_t model, uint32_t number, bool there_are_some) {
    uint32_t place = ADDRESS(part) + offsetof(struct part, unknown48), data = model_data(model), at = mesh_at(data, number);
    const struct mesh_head *m = &GLOBAL(struct mesh_head, at);
    int32_t count = m->count, bytes = count * (int32_t)sizeof(struct triangle);
    if (!count) return AR2 = GLOBAL(uint32_t, place) = 0;
    uint32_t ready = GLOBAL(uint32_t, place);
    if (there_are_some && ((READY(ready).key & 9) != ((AR6 >> 16 & 8) | mesh_kind) || bytes > READY(ready).bytes)) {
        faces_drop(AR0);
        there_are_some = false;
    }
    if (!there_are_some) {
        ready = memory_take(place, (uint32_t)bytes + 12, FACES_READY);
        if (!ready) return AR2 = GLOBAL(uint32_t, place) = 0;
        READY(ready).bytes = bytes;
    }
    AR2 = ready;
    READY(ready).key = key_of(at);
    const struct face *face = &GLOBAL(struct face, at + 12 + (uint32_t)m->faces);
    for (struct triangle *t = ready_triangles(ready); count > 0; count--, t++, face++) {
        memset(t, 0, sizeof *t);
        memcpy(t->texture, face->texture, sizeof t->texture);
        t->how = page_now(model_data(model), (int8_t)face->page);
    }
    return ready;
}
PORT(004bb840) { faces_ready(AR0, AR1, c->argument[0], c->argument[1]); }

/* Where the floor below a place is on the screen: nothing of the one who is there shows below that. */
static void floor_find(const struct vector *at, bool is_seen) {
    struct turn kept = turn_now;
    struct vector below = *at;
    if (is_seen) {
        turn_use(&camera_turn_back);
        below = turned_place(at);
    }
    turn_use(&camera_turn_drawn);
    below.y = -camera_height;
    below = turned_place(&below);
    if (is_seen) turn_use(&kept);
    floor_line = SCREEN_HEIGHT;
    if (below.z.bits <= 0) return;
    int32_t line = (times((int32_t)((uint32_t)below.y.bits << 9) / below.z.bits, 15 << 13) >> 16) + SCREEN_HEIGHT / 2;
    R0 = (uint32_t)line;
    if (line > 0 && line < SCREEN_HEIGHT) floor_line = (uint16_t)line;
}
PORT(004b8c20) { floor_find(&GLOBAL(struct vector, c->argument[0]), c->argument[1]); }
static void cut_at_floor(struct triangle *t, struct fine *exact) {
    for (int i = 0; i < 3; i++) {
        if (t->corner[i].y <= (int16_t)floor_line) continue;
        t->corner[i].y = (int16_t)floor_line;
        if (exact[i].y > floor_line) exact[i].y = floor_line;
    }
}

/* The life bars are 1 away from the camera, and the arcade let blood come nearer: then it is on the lens, in front of them. The PC version
 * draws them over everything, and gives all the drops of a burst the depth of its middle. */
static uint16_t lens_depth(uint16_t depth, int32_t per_unit) {
    enum { LETTERS = 64, BLOODY = 0xC0 };          /* nothing else is as near as the letters; three kinds of objects are blood */
    bool on_the_lens = extras.arcade && R6 & 0x80 && OBJECT(drawn_object)->kind - BLOODY < 3 && P.at.z < per_unit;
    past_the_lens = on_the_lens && (P.at.z < per_unit * 3 / 10 || nearest() < per_unit / 6);
    return on_the_lens ? (uint16_t)(P.at.z * LETTERS / per_unit) : depth;
}

#ifdef OMK4_APART
/* The mesh that is drawn now may have twins on Gold's disc. They are drawn instead. */
static struct gold_mesh gold_now[GOLD_AT_ONCE];
static int gold_count;

static uint16_t times_flashed(void) { return (uint16_t)((flashes < 3 ? flashes : 3) * FLASHED_ONCE); }
static uint16_t order_of(float away) {
    float by = away + (float)(pushed_back * 32);
    return depth_order(by < 0 ? 0 : by > 0xFFFF ? 0xFFFF : (uint32_t)by);
}
static float brightness_of(uint32_t five) { return (float)(five * 8 + (five & 1 ? 7 : 0)) / 255; }                   /* as the 3dfx version has it */
static float light_now(void) { return (float)(light_used < 0 ? 0 : light_used > 256 ? 256 : light_used) / 256; }
static void gold_twins_add(void) {
    for (int i = 0; i < gold_count; i++) {
        Omk4PortPiece *p = gold_piece(gold_now[i]);
        if (!p) return;
        for (int k = 0; k < 9; k++) p->turn[k] = (float)P.turn.m[k] / 16;
        if (i && rope_now.mesh) for (int k = 2; k < 9; k += 3) p->turn[k] *= rope_now.longer;
        memcpy(p->place, &fine_at, sizeof p->place);
        p->place[2] -= gold_nearer(gold_now[i].file);
        if (i && roster_there) rope_meets_barrel(p, drawn_object);
        p->depth = order_of(fine_at.z);
        p->how = (uint16_t)(times_flashed() | oily_now);
        p->light = light_now();
        if (!(AR6 & LIT) || !light_sourcing) continue;
        p->how |= SHADED;
        for (int c = 0; c < 3; c++) {
            p->dark[c] = brightness_of(P.dark >> (10 - 5 * c) & 31);
            for (int lamp = 0; lamp < 2; lamp++) {
                p->lamp[lamp][c] = (float)(&P.lamp[lamp].x)[c] / 4096;
                p->lamp_colour[lamp][c] = brightness_of((c == 0 ? P.red : c == 1 ? P.green : P.blue)[lamp]);
            }
        }
    }
}
#endif

/* A mesh's triangles come in strips: each has a corner of its own and two from the one before it. */
enum shading { EVEN, IN_FRONT_OF_NOTHING, BY_LAMPS, BY_DEPTH };
static void strips_add(uint32_t mesh, bool mirrored, bool by_farthest, enum shading shading) {
    const struct mesh_head *m = &GLOBAL(struct mesh_head, mesh);
    if (nothing_drawn || !m->corners) return;
    if ((shading == EVEN || shading == BY_LAMPS) && stops_at_floor && which_fighter < 0) floor_find(&part_place, true);
#ifdef OMK4_APART
    if (gold_count) {
        gold_twins_add();
        return;
    }
#endif
    int32_t level = grey_level();
    if (shading == BY_LAMPS) lamps_turn();
    const struct corner *corner = &GLOBAL(struct corner, mesh + 4 + (uint32_t)m->corners);
    const int16_t *strip = &GLOBAL(int16_t, mesh + 8 + (uint32_t)m->strips);
    struct triangle *t = ready_triangles(AR2 - 4);
    for (;;) {
        uint16_t head = (uint16_t)*strip++;
        int32_t count = *strip++;
        bool this_way = head & 1;                  /* the first one's corners go round this way, the next one's the other */
        if (mirrored) this_way = !this_way;
        if (count < 0) break;
        corner_set(0, 0, 0, 0);
        for (int i = 1; i < 3; i++) corner_set(i, corner[i - 1].x, corner[i - 1].y, corner[i - 1].z);
        if (shading == BY_LAMPS) {
            corner_light(corner[0].normal_x, corner[0].normal_y, corner[0].normal_z);
            corner_light(corner[1].normal_x, corner[1].normal_y, corner[2].normal_z);          /* the original's mistake: z is the next one's */
        }
        project_all();
        corner += 2;
        for (count++; count; count--, corner++, t++, this_way = !this_way) {
            first_leaves();
            corner_set(2, corner->x, corner->y, corner->z);
            if (shading == BY_LAMPS) corner_light(corner->normal_x, corner->normal_y, corner->normal_z);
            project(2);
            P.winding = other_way(P.shown);
            if (this_way != (bool)P.winding || !in_front()) continue;
            corners_take(t);
            t->how = (uint16_t)((t->how & ~(MIXING | SHADED)) | (head >> 8 & 1) << 7 | (shading >= BY_LAMPS ? SHADED : 0));
            int32_t depth = by_farthest ? farthest() : nearest();
            if (shading != BY_DEPTH) depth += pushed_back * 32;
            t->depth = lens_depth((uint16_t)depth, 256);
            struct fine exact[3];
            memcpy(exact, fine_shown, sizeof exact);
            switch (shading) {
            case IN_FRONT_OF_NOTHING:
                t->depth += 2000;
                t->colour[0] = grey(level);
                break;
            case EVEN:
                t->colour[0] = grey(level);
                if (stops_at_floor) cut_at_floor(t, exact);
                break;
            case BY_LAMPS:
                for (int i = 0; i < 3; i++) {
                    uint32_t lit = P.lit[i];
                    if ((uint16_t)level < 32) lit = (lit & 0x8000) | (lit >> 10 & 31) * (uint32_t)level >> 5 << 10 | (lit >> 5 & 31) * (uint32_t)level >> 5 << 5 | (lit & 31) * (uint32_t)level >> 5;
                    t->colour[i] = (uint16_t)lit;
                }
                if (stops_at_floor) cut_at_floor(t, exact);
                break;
            case BY_DEPTH:
                lit_by_depth(t, 9);
                break;
            }
            triangle_add(t, exact, 0.5f);
        }
    }
    past_the_lens = false;
}
static void mesh_even(uint32_t mesh, bool mirrored, bool by_farthest) { strips_add(mesh, mirrored, by_farthest, EVEN); }
static void mesh_lit(uint32_t mesh, bool mirrored, bool by_farthest) { strips_add(mesh, mirrored, by_farthest, light_sourcing ? BY_LAMPS : EVEN); }
PORT(004baa60) { mesh_even(c->argument[0], c->argument[1], c->argument[2]); }
PORT(004ba630) { mesh_lit(c->argument[0], c->argument[1], c->argument[2]); }
PORT(004bad10) { strips_add(c->argument[0], c->argument[1], true, IN_FRONT_OF_NOTHING); }
PORT(004baf60) { strips_add(c->argument[0], c->argument[1], c->argument[2], BY_DEPTH); }

/* ---- flat pictures ----------------------------------------------------------------------------------------------------------------------- */

struct picture {                                   /* a mesh_head that has FLAT is one of these */
    uint8_t kind, mixing, page, unused;
    int16_t width, height, x, y;
    uint8_t u, v, wide, high;                      /* on its page */
};
static_assert(sizeof(struct picture) == sizeof(struct mesh_head));
enum { HAS_TWO = 1, LIKE_DEPTH = 2, FARTHER = 0x40, FLAT = 0x80 };                     /* of a mesh's kind */
#define PICTURE(address) GLOBAL(struct picture, address)

static void corners_of(int32_t x, int32_t y, const struct picture *m) {                /* all but the last */
    corner_set(0, x, y, 0);
    corner_set(1, x + m->width, y, 0);
    corner_set(2, x + m->width, y + m->height, 0);
    project_all();
}
static void last_corner(int32_t x, int32_t y, const struct picture *m) {               /* instead of the second */
    second_leaves();
    corner_set(2, x, y + m->height, 0);
    project(2);
}

/* What is drawn next is where a particle of the part is, so many bits of whose place are given up. */
struct origin { struct whole at; decltype(fine_at) fine; };
static struct origin origin_now(void) { return {P.at, fine_at}; }
static void origin_moves(const struct origin *from, ref particle, ref above, int bits) {
    const struct vector *at = &VIEW(struct particle, particle)->position;
    const float whole = ldexpf(1, bits);
    int32_t by[3] = {at->x.bits >> bits, at->y.bits >> bits, at->z.bits >> bits};
    float fine_by[3] = {(float)at->x.bits / whole, (float)at->y.bits / whole, (float)at->z.bits / whole};
    if (!(R6 & 0x4000)) {
        const int16_t *t = VIEW(struct turn, above)->m;
        int32_t turned[3];
        float fine_turned[3];
        for (int row = 0; row < 3; row++, t += 3) {
            turned[row] = (int32_t)((uint32_t)times(t[0], by[0]) + (uint32_t)times(t[1], by[1]) + (uint32_t)times(t[2], by[2])) >> 12;
            fine_turned[row] = (t[0] * fine_by[0] + t[1] * fine_by[1] + t[2] * fine_by[2]) / 4096;
        }
        memcpy(by, turned, sizeof by);
        memcpy(fine_by, fine_turned, sizeof fine_by);
    }
    P.at = {from->at.x + by[0], from->at.y + by[1], from->at.z + by[2]};
    fine_at = {from->fine.x + fine_by[0], from->fine.y + fine_by[1], from->fine.z + fine_by[2]};
}

/* A picture says how it mixes with what is behind it. One of the four ways is drawn like another one. */
static uint16_t mixing_of(const struct picture *m) { return (uint16_t)((GLOBAL(uint8_t, 0x004F41C0u + (m->mixing & 3u)) & 3) << 7); }
/* The part's picture, and then once more for each of its particles. */
static void picture_add(uint32_t picture, ref above) {
    if (nothing_drawn) return;
    const struct picture *m = &PICTURE(picture);
    projector_at(&part_place, AR6 & 0x60 ? 16 : 7, 7);
    uint8_t right = (uint8_t)(m->u + m->wide), low = (uint8_t)(m->v + m->high);
    struct triangle a = {}, b = {};
    a.colour[0] = b.colour[0] = coloured(grey_level());
    a.how = b.how = (uint16_t)(mixing_of(m) | page_now(model_data(AR1), m->page));
    const uint8_t first[3][2] = {{m->u, m->v}, {right, m->v}, {right, low}}, second[3][2] = {{m->u, m->v}, {right, low}, {m->u, low}};
    memcpy(a.texture, first, sizeof first);
    memcpy(b.texture, second, sizeof second);
    struct fine exact[3];

    corners_of(m->x, m->y, m);
    const uint16_t depth = list_depth ? list_depth : (uint16_t)((int16_t)farthest() / 2 + pushed_back * 32);
    const hidden_while from(!list_depth ? A_PICTURE : list_depth < 0x8000 ? IN_FRONT : FAR_BEHIND);
    a.depth = b.depth = lens_depth(depth, 512);
    if (!(R6 & 0x40)) {
        corners_take(&a);
        memcpy(exact, fine_shown, sizeof exact);
        if (in_front()) {
            last_corner(m->x, m->y, m);
            corners_take(&b);
            if (in_front()) {
                if (a.corner[0].y == a.corner[1].y && a.corner[0].x == b.corner[2].x && a.corner[2].x == a.corner[1].x && a.corner[2].y == b.corner[2].y) {
                    a.how |= UPRIGHT;
                    triangle_add(&a, exact);
                    a.how &= (uint16_t)~UPRIGHT;
                } else {
                    triangle_add(&a, exact);
                    triangle_add(&b, fine_shown);
                }
            }
        }
    }

    AR0 = PART(AR0)->particles;
    const struct origin origin = origin_now();
    for (; AR0; AR0 = VIEW(struct particle, AR0)->next) {
        origin_moves(&origin, AR0, above, 7);
        corners_of(m->x, m->y, m);
        a.depth = b.depth = lens_depth(depth, 512);
        corners_take(&a);
        if (in_front()) triangle_add(&a, fine_shown);
        last_corner(m->x, m->y, m);
        corners_take(&b);
        if (in_front()) triangle_add(&b, fine_shown);
    }
    past_the_lens = false;
}
PORT(004bb180) { picture_add(c->argument[0], c->argument[1]); }

/* Words: each letter is a particle with a picture of its own. */
struct letter { ref next; fixed x, y; ref mesh; };
static void letters_add(void) {
    if (nothing_drawn) return;
    projector_at(&part_place, 16, 7);
    const hidden_while from(IN_FRONT);
    struct triangle t = {};
    t.depth = 64;
    t.colour[0] = grey(grey_level());
    t.how = 0x40 | UPRIGHT;
    for (AR0 = PART(AR0)->particles;;) {
        const struct letter *l = VIEW(struct letter, AR0);
        uint32_t data = 0;
        R0 = l->mesh;
        if (l->mesh) data = model_data(AR1 = VIEW(struct mesh, l->mesh)->model);
        if (data) {
            const struct picture *m = &PICTURE(mesh_at(data, VIEW(struct mesh, l->mesh)->number));
            t.how = (uint16_t)((t.how & ~(MIXING | PAGE | MORE_PAGE)) | mixing_of(m) | page_now(data, m->page));
            corners_of((int16_t)(m->x + (l->x.bits >> 7)), (int16_t)(m->y + (l->y.bits >> 7)), m);
            const uint8_t texture[3][2] = {{m->u, m->v}, {}, {(uint8_t)(m->u + m->wide), (uint8_t)(m->v + m->high)}};
            memcpy(t.texture, texture, sizeof texture);
            memcpy(t.corner, P.shown, sizeof t.corner);
            t.how = (uint16_t)((t.how & ~WINDING) | (P.winding & 1) << 10);
            if (in_front()) triangle_add(&t, fine_shown);
        }
        if (!l->next) break;
        AR0 = l->next;
    }
    AR0 = 0;
}
PORT(004ba410) { letters_add(); }

/* The frame around what is chosen. It is brighter and darker by turns. */
#define frame_light GLOBAL(int32_t, 0x004F4508u)
#define frame_step  GLOBAL(int32_t, 0x00AB30BCu)
#define frame_corners(which, i) GLOBAL(struct point, 0x004F4320u + 16 * (which) + 4 * (uint32_t)(i))
static void frame_add(void) {
    frame_light += frame_step;
    if (frame_light < 100) {
        frame_step = 16;
        frame_light = 100;
    }
    if (frame_light > 256) {
        frame_light = 256;
        frame_step = -8;
    }
    if (nothing_drawn) return;
    projector_at(&part_place, 16, 7);
    const hidden_while from(IN_FRONT);
    struct point at[4];
    struct fine exact[4];
    for (int i = 0; i < 4; i++) {
        struct point p = frame_corners(AR1 - 1, i);
        first_leaves();
        corner_set(2, p.x, p.y, 0);
        project(2);
        at[i] = {P.shown[2].x, (int16_t)(P.shown[2].y - 1)};
        exact[i] = {fine_shown[2].x, fine_shown[2].y - 1, fine_shown[2].away, 0, 0, 0};
    }
    if (!in_front()) return;
    int32_t level = (int32_t)all_light;
    level = level < 16 ? 0 : level / 8 - 1;
    struct triangle t = {};
    t.how = UPRIGHT | PAGE;
    t.colour[0] = grey(frame_light * (int16_t)level >> 8);
    t.depth = 1;
    t.texture[0][0] = t.texture[2][0] = 1;
    t.texture[0][1] = t.texture[2][1] = 100;
    enum { THICK = 4 };
    static const struct { int8_t from, to; int8_t from_y, to_x, to_y; } side[4] = {{0, 1, 0, 0, THICK}, {2, 3, -THICK, 0, 0}, {0, 2, 0, THICK, 0}, {1, 3, 0, -THICK, 0}};
    for (const auto &s : side) {
        t.corner[0] = {at[s.from].x, (int16_t)(at[s.from].y + s.from_y)};
        t.corner[2] = {(int16_t)(at[s.to].x + s.to_x), (int16_t)(at[s.to].y + s.to_y)};
        struct fine drawn[3] = {exact[s.from], {}, exact[s.to]};
        drawn[0].y += s.from_y;
        drawn[2].x += s.to_x;
        drawn[2].y += s.to_y;
        triangle_add(&t, drawn);
    }
}
PORT(004bc3b0) { frame_add(); }

/* A mesh without a model is a quad in the game's data, as on the arcade's board. The PC version only draws the four that the
 * life bars are made of, and the frames above: the arcade's other ones are never seen. */
struct quad { uint32_t kind; struct { uint32_t place, texture; } corner[4]; };         /* x in the lower half of a place, y in the upper */
enum { BARS = 0x004EB000, BAR_BYTES = 0x20, FULL = 0xA000 };
static void quad_corner(int i, uint32_t place) { corner_set(i, (int32_t)(place << 16) >> 19, (int32_t)place >> 19, 0); }
static void bar_add(void) {
    AR1 = VIEW(struct mesh, AR3)->number;
    if ((int32_t)AR1 < 8) {
        frame_add();
        return;
    }
    uint32_t mesh = ADDRESS(AR3);
    if (nothing_drawn || (mesh != BARS && mesh != BARS + BAR_BYTES && mesh != BARS + 2 * BAR_BYTES && mesh != BARS + 3 * BAR_BYTES)) return;
    const struct quad *q = VIEW(struct quad, AR1);
    const hidden_while from(IN_FRONT);
    bool is_full = q->kind == FULL;
    int32_t level = (int32_t)all_light;
    struct triangle t = {};
    t.colour[0] = grey(level < 16 ? 0 : level / 8 - 1);
    t.depth = list_depth;
    t.how = PAGE;
    for (auto &corner : t.texture) {
        corner[0] = is_full ? 10 : 22;
        corner[1] = 100;
    }
    for (int i = 0; i < 3; i++) quad_corner(i, q->corner[i].place);
    for (int second = 0; second < 2; second++) {   /* two triangles: the second one has the last corner for the second */
        if (second) quad_corner(1, q->corner[3].place);
        project_all();
        corners_take(&t);
        struct fine exact[3];
        memcpy(exact, fine_shown, sizeof exact);
        if (the_display != 1 && the_display != 2) {
            for (struct point &p : t.corner) p.x++;
            if (!is_full) {
                t.corner[2].y++;
                if (second) t.corner[1].y++;
            }
        } else if (is_full) {
            for (struct point &p : t.corner) {
                p.x++;
                p.y--;
            }
        }
        if (in_front()) triangle_add(&t, exact);
    }
}
PORT(004bc040) { bar_add(); }

/* ---- shadows ------------------------------------------------------------------------------------------------------------------------------- */

/* A fighter's shadow has a line on the floor for each part that is listed here. */
#define shadow_points GLOBAL(uint32_t, 0x00AB30B4u)
#define shadow_point(i) GLOBAL(struct short_place, 0x00AB23D8u + 6 * (uint32_t)(i))
#define shadow_lines(number) GLOBAL(struct shadow_line, 0x004F4370u + 16 * (number))
#define no_shadows    GLOBAL(uint32_t, 0x00AB30B8u)        /* some fatalities ask for it */
#define light_falls   (&GLOBAL(int16_t, 0x00AB26D8u))      /* from where the first lamp is, down to the floor */
struct short_place { int16_t x, y, z; };
struct shadow_line { uint8_t none, unused; int16_t y1, y2, z1, z2; };                  /* from one point of the part to another */
static_assert(offsetof(struct shadow_line, z2) == 8);

static struct short_place on_the_part(int32_t y, int32_t z) {
    const int16_t *m = P.turn.m;
    int32_t seen[3];
    for (int row = 0; row < 3; row++, m += 3) seen[row] = (m[1] * y + m[2] * z) >> 12;
    return {(int16_t)(seen[0] + P.at.x), (int16_t)(seen[1] + P.at.y), (int16_t)(seen[2] + P.at.z)};
}
static void shadow_note(ref part) {
    int32_t number = (int32_t)PART(part)->number;
    R0 = (uint32_t)number;
    if (number <= 0 || number > 16) return;
    const struct shadow_line *line = &shadow_lines((uint32_t)number);
    if (line->none) return;
    if (way_now == scene_ways + 36) {
        if (no_shadows) return;
    } else {
        no_shadows = 0;
        if (WAY.shadows != 1) return;
    }
    shadow_point(shadow_points) = on_the_part(line->y1, line->z1);
    corner_set(0, 0, line->y2, line->z2);
    struct short_place end = shadow_point(shadow_points + 1) = on_the_part(line->y2, line->z2);
    P.seen_x[0] = end.x;
    P.seen_y[0] = end.y;
    P.seen_z[0] = end.z;
    AR0 = (uint32_t)end.x;
    AR1 = (uint32_t)end.y;
    R1 = (uint32_t)end.z;
    shadow_points += 2;
}
PORT(004bb970) { shadow_note(AR1); }

static void light_falls_straight(void) {
    light_falls[2] = 4096;
    light_falls[0] = light_falls[1] = 0;
}
PORT(004bc020) { light_falls_straight(); }

static void shadows_add(void) {
    if (nothing_drawn || !shadow_points) return;
    light_falls_straight();
    turn_use(&camera_turn_drawn);
    P.at = {0, 0, 0};
    fine_at = {0, 0, 0};
    fine_unit = 1;
    const hidden_while from(ON_THE_FLOOR);
    AR0 = the_camera;
    int32_t height = (int32_t)((uint32_t)OBJECT(the_camera)->position.y.bits << 8) >> 16;
    struct triangle t = {};
    t.how = PAGE;
    for (auto &corner : t.texture) {
        corner[0] = 28;
        corner[1] = 100;
    }
    for (int32_t i = 0, count = (int32_t)shadow_points / 2; i < count; i++) {
        int32_t x[2], z[2];
        turn_use(&camera_turn_back);
        for (int end = 0; end < 2; end++) {
            struct short_place at = shadow_point(2 * i + end);
            struct whole p = turned_whole(at.x, at.y, at.z);
            AR0 = (uint32_t)p.x;
            AR1 = (uint32_t)p.y;
            AR2 = (uint32_t)p.z;
            int32_t down = -(p.y + height);
            x[end] = (down * light_falls[0] >> 12) + p.x;
            z[end] = (down * light_falls[2] >> 12) + p.z;
        }
        /* Half as wide as it is long, with the line in the middle. */
        int32_t across_x = (z[1] - z[0]) / 4, across_z = (x[1] - x[0]) / 4;
        corner_set(0, x[0] - across_x, -height, across_z + z[0]);
        corner_set(1, x[0] + across_x, -height, z[0] - across_z);
        corner_set(2, x[1] - across_x, -height, across_z + z[1]);
        turn_use(&camera_turn_drawn);
        project_all();
        corners_take(&t);
        t.depth = (uint16_t)farthest();
        if (in_front()) triangle_add(&t, fine_shown);
        first_leaves();
        corner_set(2, x[1] + across_x, -height, z[1] - across_z);
        project(2);
        corners_take(&t);
        t.depth = (uint16_t)farthest();
        if (in_front()) triangle_add(&t, fine_shown);
    }
}
PORT(004bbbb0) { shadows_add(); }

/* ---- parts ------------------------------------------------------------------------------------------------------------------------------------- */

static void turn_plain(struct turn *t, int16_t x) {
    for (int i = 0; i < 9; i++) t->m[i] = i % 4 ? 0 : 4096;
    t->m[0] = x;
}
static void part_waits(ref part) {                 /* what was not seen is looked at again after a while */
    R1 = WAITS;
    R0 = (R6 & WAITS) + 0x100000;
    MATCHES = (int32_t)R0 >= GLOBAL(int32_t, 0x00538664u);
    if (MATCHES) R0 = 0;
    PART(part)->flags = R6 = (R6 & ~(uint32_t)WAITS) | R0;
}
PORT(004b99b0) { part_waits(AR0); }
/* A turn of its own, at spare_turn. */
static void part_turn_own(ref part) {
    AR1 = part + offsetof(struct part, angles) / 4;
    AR0 = AR2 = REF(SPARE_TURN);
    turn_by(R6 & ANIMATED ? (R6 >> 24 & 7) + ROUND : R6 >> 24 & 15);
    if (LEAVE) return;
    R0 = R6 | AR6;
    if (R0 & MIRRORED) turn_mirror(EDIT(struct turn, AR0));
    FLAGS |= NEW_TURN | IS_TURNED;
}
PORT(004b9420) { part_turn_own(c->argument[0]); }
static void part_size(const struct motion *m, ref turn) {
    int32_t by = m->size.bits >> 4;
    if (FLAGS & (NEW_TURN | IS_TURNED)) turn_stretch(EDIT(struct turn, turn), by, by, by);
    else {
        int16_t *t = EDIT(struct turn, turn)->m;
        for (int i = 0; i < 9; i++) t[i] = (int16_t)(i % 4 ? 0 : by);
        t[1] = t[5] = (int16_t)(by >> 16);         /* it writes two at a time */
        EDIT(struct turn, turn)->unused = (uint16_t)(by >> 16);
    }
    FLAGS |= NEW_TURN | IS_TURNED;
}
PORT(004b9a10) { part_size(MOTION(AR1), AR2); }
static void turn_if_new(ref turn) {
    if (!(FLAGS & NEW_TURN)) return;
    turn_use(VIEW(struct turn, turn));
    FLAGS &= ~(uint32_t)NEW_TURN;
}
PORT(004b9aa0) {
    turn_if_new(AR2);
    c->result = 0;
}

/* A kode: the head is large and some other parts are small. The head swells and shrinks. */
#define head_size GLOBAL(double, 0x004F44F8u)
#define head_step GLOBAL(double, 0x004F4500u)
#define part_sizes(number) GLOBAL(fixed, 0x004F4490u + 4 * (number))
static void part_big_head(ref part, ref turn) {
    enum { HEAD = 2, SEVERED_HEAD = -20 };
    if (!(AR6 & A_FIGHTERS)) return;
    int32_t number = (int32_t)PART(part)->number;
    if (number == SEVERED_HEAD) number = HEAD;
    if (number <= 0 || number > 24) return;
    fixed size = part_sizes((uint32_t)number);
    R0 = (uint32_t)size.bits;
    if (size == 1.0_f) return;
    if (number == HEAD) {
        double now = head_size + head_step;
        head_size = now;
        if (now < 0.9) {
            head_size = 0.9;
            head_step = 0.016;
        }
        if (head_size > 1.1) {
            head_size = 1.1;
            head_step = -0.006;
        }
        size.bits = cut_to_whole(size.bits * head_size);
        R0 = (uint32_t)size.bits;
    }
    int32_t by = size.bits >> 4;
    turn_stretch(EDIT(struct turn, turn), by, by, by);
    FLAGS |= NEW_TURN | IS_TURNED;
}
PORT(004b8a20) { part_big_head(c->argument[0], AR2); }

/* Those that hang on a part, the last one first. */
static bool part_draw(ref part, ref above, const struct vector *from, uint32_t stack);
static void children_draw(const struct part *p, ref turn, const struct vector *place, uint32_t stack) {
    ref child = p->children.last;
    if (p->children.count == 1) {
        part_draw(child, turn, place, stack);
        return;
    }
    while (child) {
        part_draw(child, turn, place, stack);
        if (LEAVE) return;
        if (FLAGS & CARRY) break;
        child = VIEW(struct part, child)->siblings.previous;
    }
    AR0 = child;
    set_flag(ZERO, !child);
}
#ifdef OMK4_APART
/* A flat picture that only Gold has. It comes when the PC version's would (picture_add). Or it is a portrait in a menu, which is one of
 * those for the ladder. There they are small, and beside their middle. Here one is as large as a tile of the choosing board, and on
 * its front. */
static void gold_picture_add(bool portrait) {
    Omk4PortPiece *p = nothing_drawn ? nullptr : gold_piece(gold_now[0]);
    if (!p) return;
    for (int k = 0; k < 9; k++) p->turn[k] = (float)P.turn.m[k] / 16;
    memcpy(p->place, &fine_at, sizeof p->place);
    p->depth = list_depth ? depth_order(list_depth) : order_of(fine_at.z);
    if (portrait) {
        static constexpr float LARGER = 6.64f, MIDDLE[3] = {0.128f, -0.2175f, -0.301f}, FRONT = -0.047f;
        for (int to = 0; to < 3; to++) {
            float *row = &p->turn[3 * to];
            p->place[to] += row[2] * FRONT;
            if (to == 2) p->depth = order_of(p->place[to]);
            for (int k = 0; k < 3; k++) p->place[to] -= (row[k] *= LARGER) * MIDDLE[k];
        }
    }
    p->how = (uint16_t)(times_flashed() | OMK4_PORT_IN_ORDER);
    p->light = light_now();
}
/* One that the PC version does not have (roster.h): the address of what stands for its head, or 0. */
static uint32_t mesh_only_golds(uint32_t model, uint32_t number) {
    enum { LIT_BY_LAMPS = 1, LIT_TOO = 2 };
    const int kind = gold_only(model, number, gold_now);
    if (kind < 0) return 0;
    if (kind & FLAT || AR6 & FLAT_ONES) {
        gold_picture_add(!(kind & FLAT));
        return 0;
    }
    GLOBAL(struct mesh_head, GOLDS_MESH) = {(uint16_t)(kind == LIT_BY_LAMPS || kind == LIT_TOO), 1, 1, 0, 0};
    gold_count = 1;
    enum { CHEST = 1 };
    const uint32_t more = rope_now.mesh ? rope_now.mesh : number == CHEST && gold_has_plates(gold_now[0].file) ? plates_of(drawn_object) : 0;
    if (more) gold_now[gold_count++] = {gold_now[0].file, (uint16_t)more};
    return GOLDS_MESH;
}
#endif
static bool own_light;                             /* the arcade: a light goes round it that is nobody else's. An ice clone has one */
static void part_mesh_draw(ref part, ref above) {
    const struct part *p = PART(part);
    AR0 = part;
    AR3 = p->mesh;
    if (!p->mesh) {
        if (AR6 & HAS_LETTERS) letters_add();
        return;
    }
    const struct mesh *mesh = VIEW(struct mesh, p->mesh);
    AR1 = mesh->model;
    if (!mesh->model) {
        bar_add();
        return;
    }
    uint32_t data = model_data(mesh->model);
    if ((int32_t)data <= 0) return;
    uint32_t at = mesh_at(data, mesh->number);
#ifdef OMK4_APART
    struct until_then { ~until_then() { gold_count = oily_now = 0; } } only_this;
    if (roster_on && shows_oil(AR6, mesh->model, mesh->number)) oily_now = OMK4_PORT_OILY;
    const bool only_golds = is_golds(mesh->model);
    if (only_golds && !(at = mesh_only_golds(mesh->model, mesh->number))) return;
#else
    const bool only_golds = false;
#endif
    mesh_kind = GLOBAL(uint8_t, at);
    if (mesh_kind & FLAT) {
        if (mesh_kind & HAS_TWO) {
            picture_add(at + sizeof(struct picture), above);
            AR1 = mesh->model;
            AR0 = part;
        }
        picture_add(at, above);
        return;
    }
    const bool lit = AR6 & LIT && (mesh_kind & HAS_TWO || own_light);
    ref each = extras.arcade && !lit && !(mesh_kind & (FARTHER | LIKE_DEPTH)) ? p->particles : 0;    /* the arcade drew a solid piece once for each */
    if (R6 & PLAIN_ONLY && !each) return;
    R0 = 0;
    AR2 = (uint32_t)p->unknown48.bits;
    if (!only_golds && (!AR2 || READY(AR2).key != key_of(at))) {
        R0 = AR2 != 0;
        if (!faces_ready(part, mesh->model, mesh->number, R0)) return;
    }
#ifdef OMK4_APART
    if (!only_golds) gold_count = gold_twins(mesh->model, mesh->number, gold_now);
    if (gold_count == GOLD_HIDES) return;
#endif
    AR7 = 0x1FFF;
    AR2 += 4;
    R0 = AR6 & MIRRORED;
    AR1 = 0x00AB2C5Cu;
    bool mirrored = AR6 & MIRRORED, by_farthest = !only_golds && GLOBAL(struct file_entry, GLOBAL(struct model_record, mesh->model).files).far & 0xFFFF;
    if (mesh_kind & FARTHER) strips_add(at, mirrored, true, IN_FRONT_OF_NOTHING);
    else if (lit) {
        stops_at_floor = AR6 & 0x1000;
        mesh_lit(at, mirrored, by_farthest);
        stops_at_floor = 0;
        if (AR6 & HAS_SHADOW && !own_light) {
            AR1 = part;
            shadow_note(part);
        }
    } else if (mesh_kind & LIKE_DEPTH) strips_add(at, mirrored, by_farthest, BY_DEPTH);
    else {
        if (!(R6 & PLAIN_ONLY)) mesh_even(at, mirrored, by_farthest);
        for (const struct origin origin = origin_now(); each; each = VIEW(struct particle, each)->next) {
            origin_moves(&origin, each, above, 8);
            mesh_even(at, mirrored, by_farthest);
        }
    }
}

/* A part, and what hangs on it. `from` is where the one above it is, and `stack` the last turn that is in use. False if it is
 * gone, or if a process has given up the CPU. */
static bool part_draw(ref part, ref above, const struct vector *from, uint32_t stack) {
    if (!drawn_object) {
        FLAGS &= ~(uint32_t)CARRY;
        return true;
    }
    AR0 = part;
    AR1 = above;
    struct part *p = PART(part);
    R6 = p->flags;
    if (R6 & NOT_SEEN) {
        part_waits(part);
        if (LEAVE) return false;
        if (!MATCHES) {
            R2 = p->children.last;
            if (!R2) {
                FLAGS &= ~(uint32_t)CARRY;
                return true;
            }
        }
    }
    AR3 = REF(address_of(from));
    uint32_t mine = stack;                         /* the turn's address */
    if (p->angles.x == 0.0_f && p->angles.y == 0.0_f && p->angles.z == 0.0_f) {
        mine = ADDRESS(above);
        turn_use(VIEW(struct turn, above));
        FLAGS &= ~(uint32_t)NEW_TURN;
    } else {
        AR4 = mine += sizeof(struct turn);
        AR1 = part + offsetof(struct part, angles) / 4;
        AR0 = REF(mine);
        turn_by((R6 >> 24 & 7) + (R6 & ANIMATED ? ROUND : ALWAYS));
        if (LEAVE) return false;
        turn_use(VIEW(struct turn, above));
        turn_times(&GLOBAL(struct turn, mine), &GLOBAL(struct turn, mine));
    }
    AR4 = mine;
    ref turn = REF(mine);
    R0 = (uint32_t)from->x.bits;
    R1 = (uint32_t)from->y.bits;
    AR1 = (uint32_t)from->z.bits;
    struct vector turned = turned_place(&p->position), place = {turned.x + from->x, turned.y + from->y, turned.z + from->z};
    part_place = place;

    if (R6 & WAITS || R6 & UNSEEN) {
        AR0 = part;
        p->flags = R6 |= NOT_SEEN;
        if (AR6 & FALLS_APART) {
            port_call(0x00405DD0u);
            if (LEAVE) return false;
            drawn_object = 0;
            FLAGS &= ~(uint32_t)CARRY;
            return false;
        }
        faces_drop(part);
    } else {
        projector_at(&part_place, AR6 & FLAT_ONES ? 17 : 8, 8);
        AR2 = turn;
        if (!((R6 | AR6) & 0x80) && p->mesh && (VIEW(struct mesh, p->mesh)->model >> 12 & 0x7FF)) turn_if_new(turn);
        p->flags = R6 &= ~(uint32_t)NOT_SEEN;
        AR2 = turn;
        if (R6 & ITS_OWN) {
            part_turn_own(part);
            turn = REF(SPARE_TURN);
        } else if (R6 & TO_CAMERA && !(AR6 & FIXED)) {
            AR0 = SPARE_TURN;
            if (FLAGS & (NEW_TURN | IS_TURNED)) {
                turn_use(&camera_turn_back);
                turn_times(VIEW(struct turn, turn), &spare_turn);
            } else {
                turn_plain(&spare_turn, 4096);
                spare_turn.unused = 0;
            }
            FLAGS |= NEW_TURN | IS_TURNED;
            turn = REF(SPARE_TURN);
        }
        AR2 = turn;
        light_used = (int32_t)all_light;
        part_light = object_light;
        if (flash_frames) light_used = (int32_t)object_light;
        AR0 = part;
        AR1 = p->motion;
        bool shows = true;
        if (p->motion) {
            R0 = MOTION(p->motion)->draw;
            if (R0) {
                port_call(R0);
                if (LEAVE) return false;
                if (!AR0) {
                    drawn_object = 0;
                    FLAGS &= ~(uint32_t)CARRY;
                    return false;
                }
                shows = AR0 != 0xFFFFFFFFu;
            }
            if (shows) {
                R0 = MOTION(AR1)->flags;
#ifdef OMK4_APART
                if (roster_there) tint_now = R0 & ITS_TINT;
#endif
                AR2 = turn;
                if (R0 & SIZED) part_size(MOTION(AR1), turn);
                if (big_heads) part_big_head(part, turn);
            }
        } else if (push_world) push_back((int32_t)push_world);
        if (shows) {
            if (FLAGS & NEW_TURN) turn_use(VIEW(struct turn, turn));
            part_mesh_draw(part, above);
        }
#ifdef OMK4_APART
        tint_now = 0;
        rope_now = {};
#endif
    }

    AR0 = part;
    R0 = p->children.last;
    if (R0) {
        AR1 = REF(mine);
        children_draw(p, AR1, &place, mine);
        if (LEAVE) return false;
    }
    AR1 = above;
    AR4 = stack;
    FLAGS &= ~(uint32_t)CARRY;
    return true;
}
PORT(004b9b00) {
    ref from = AR2;
    if (part_draw(AR0, AR1, VIEW(struct vector, from), AR4)) AR2 = from;
}

/* The walls of a round arena, which come in four quarters. A quarter on the camera's side is not drawn. */
PORT(004ba320) {
    enum { QUARTER = 0x1921F, ROUND_ANGLE = 0x6487E, HALF = 0x330CF };
    light_used = (int32_t)all_light;
    part_light = (uint32_t)((int32_t)all_light / 2);
    flash_frames = 2;
    const struct object *o = OBJECT(AR5);
    int32_t angle = (int32_t)(MOTION(AR1)->shade * QUARTER + (uint32_t)o->angles.y.bits + (o->position.x < 1.0_f ? 0xC90u : 0x6487u));
    if (angle < 0) angle += (ROUND_ANGLE - 1 - angle) / ROUND_ANGLE * ROUND_ANGLE;
    if (angle >= ROUND_ANGLE) angle %= ROUND_ANGLE;
    if (angle < 0 || angle >= HALF) AR0 = 0xFFFFFFFFu;
    else if ((&pushed_back)[7]) memset(&pushed_back, 0, 8 * 4);
}
PORT(004bc720) {}

/* ---- objects ------------------------------------------------------------------------------------------------------------------------------------ */

#define flash_place GLOBAL(struct vector, 0x00AB2D10u)
#define flash_glow(i) GLOBAL(uint32_t, 0x00AB2D04u + 4 * (uint32_t)(i))
#define lamp_colours(channel, i) GLOBAL(int16_t, 0x00AB23B8u + 6 * (uint32_t)(channel) + 2 * (uint32_t)(i))
#define direction_1 (&GLOBAL(int16_t, 0x00AB26DEu))
#define direction_2 (&GLOBAL(int16_t, 0x00AB26E4u))
static void between_them(const struct vector *a, const struct vector *b) { scratch = {(a->x - b->x).bits >> 8, (a->y - b->y).bits >> 8, (a->z - b->z).bits >> 8}; }

/* Two lamps for someone: the light of his, and the last flash. */
static void lamps_set(ref object, ref light) {
    ref ar2 = AR2;
    part_light = light_at_most * 3 * 32 >> 8;
    light_used = (int32_t)all_light;
    int32_t bright = OBJECT(light)->brightness.bits >> 8;
    bright = bright < 96 ? 96 : bright > 160 ? 160 : bright;
    R0 = (uint32_t)bright;
    int32_t strong = (int32_t)((uint32_t)times((int32_t)all_light, bright) << 3) >> 8;
    for (int channel = 0; channel < 3; channel++) {
        lamp_colours(channel, 0) = (int16_t)strong;
        lamp_colours(channel, 1) = (int16_t)-(strong >> 1);
    }
    object_light = (uint32_t)(times((int32_t)all_light, bright) >> 8);

    const struct vector *here = &OBJECT(object)->position;
    AR1 = object + offsetof(struct object, position) / 4;
    between_them(here, &OBJECT(light)->position);
    turn_use(&camera_turn_back);
    struct vector as_place = {fixed{scratch.x}, fixed{scratch.y}, fixed{scratch.z}};
    as_place = turned_place(&as_place);
    scratch = {as_place.x.bits, as_place.y.bits, as_place.z.bits};
    struct whole way = as_direction((int16_t)scratch.x, (int16_t)scratch.y, (int16_t)scratch.z);
    for (int i = 0; i < 3; i++) {
        direction_1[i] = (int16_t)(&way.x)[i];
        light_falls[i] = (int16_t)-direction_1[i];
    }
    lamp_direction(0, direction_1[0], direction_1[1], -direction_1[2]);
    dark_is(80, 80, 80);
    lamp_colour(0, strong >> 1, strong >> 1, strong >> 1);

    between_them(&flash_place, here);
    int32_t x = scratch.x, y = scratch.y, z = scratch.z, away = (times(z, z) >> 12) + (times(y, y) >> 12) + (times(x, x) >> 12);
    if (away) {
        int32_t near = 0x180000 / away >> 8;
        way = as_direction((int16_t)x, (int16_t)y, (int16_t)z);
        for (int i = 0; i < 3; i++) direction_2[i] = (int16_t)(&way.x)[i];
        near = near > 256 ? 256 : near;
        int32_t by = (int32_t)((uint32_t)near * light_at_most >> 8);
        for (int channel = 0; channel < 3; channel++) lamp_colours(channel, 2) = (int16_t)times(((int32_t)(flash_glow(channel) & 0xFFFF) - 0x8000) >> 8, by);
        lamp_direction(1, direction_2[0], direction_2[1], direction_2[2]);
        lamp_colour(1, lamp_colours(0, 2), lamp_colours(1, 2), lamp_colours(2, 2));
    }
    if (AR6 & A_FIGHTERS && big_heads) object_seen.y.bits += 0x2B85;
    if (AR6 & 0x1000 && which_fighter >= 0) floor_find(&from_camera, false);
    AR0 = object;
    AR2 = ar2;
}
PORT(004b8d90) { lamps_set(AR0, AR1); }

#ifdef OMK4_APART
/* Gold's arena stands where the PC version's does. This one is gone through all the same, because its parts do things on the way, but
 * nothing of it is seen. */
struct gold_arena_instead {
    enum { STAGE = 11 };
    const struct object *stage;
    const uint32_t before;
    struct gold_place from;
    explicit gold_arena_instead(const struct object *o) : stage(o->kind == STAGE && !nothing_drawn && gold_has_arena() ? o : nullptr), before(nothing_drawn) {
        if (!stage) return;
        for (int i = 0; i < 9; i++) from.turn[i] = (float)the_turns[0].m[i] / 4096;
        from.place[0] = (float)object_seen.x.bits / 65536;
        from.place[1] = (float)object_seen.y.bits / 65536;
        from.place[2] = (float)object_seen.z.bits / 65536;
        nothing_drawn = 1;
    }
    ~gold_arena_instead() {
        if (!stage) return;
        nothing_drawn = before;
        ref wheel = stage->numbered ? *VIEW(ref, stage->numbered + 1) : 0;
        light_used = (int32_t)(flash_frames ? object_light : all_light);
        const Omk4PortPiece *all;
        const int32_t first = gold_pieces(&all);
        gold_arena(&from, light_now(), (int32_t)wheel > 0 ? (float)PART(wheel)->angles.z.bits / 65536 : 0);
        for (int32_t i = first, end = gold_pieces(&all); i < end; i++) {
            Omk4PortPiece *p = const_cast<Omk4PortPiece *>(all + i);
            p->depth = order_of(p->place[2]);
            p->how |= times_flashed();
        }
    }
};
#endif

static void object_draw(ref object) {
    struct object *o = OBJECT(object);
    AR0 = object;
    R0 = o->parts;
    if (!R0) {
        FLAGS &= ~(uint32_t)CARRY;
        return;
    }
    AR6 = o->flags;
    AR5 = object;
    which_fighter = object == fighter_1 ? 0 : object == fighter_2 ? 1 : -1;
    if (AR6 & HIDDEN) {
        parts_drop(o->parts);
        FLAGS &= ~(uint32_t)CARRY;
        return;
    }
    AR1 = object + offsetof(struct object, angles) / 4;
    FLAGS &= ~(uint32_t)(NEW_TURN | IS_TURNED);
    AR0 = AR3 = AR6 & FIXED ? REF(TURN_STACK) : REF(SPARE_TURN);
    ref turn = AR3;
    R4 = 0;
    if (o->angles.x != 0.0_f || o->angles.y != 0.0_f || o->angles.z != 0.0_f) {
        AR2 = REF(TURN_WAYS) + ALWAYS + (AR6 >> 24 & 7);
        turn_by(ALWAYS + (AR6 >> 24 & 7));
        if (LEAVE) return;
        if (AR6 & MIRRORED) turn_mirror(EDIT(struct turn, AR0));
    } else if (AR6 & MIRRORED) {
        turn_plain(EDIT(struct turn, turn), -4096);
        FLAGS |= NEW_TURN | IS_TURNED;
    } else {
        turn_plain(EDIT(struct turn, turn), 4096);
        R4 = 1;
    }

    struct vector place = o->position;
    R0 = o->pose;
    if (o->pose) place = placed(turn, VIEW(struct vector, o->pose), place);
    if (AR6 & FIXED) object_seen = place;
    else {
        turn_use(&camera_turn_drawn);
        if (R4) the_turns[0] = camera_turn_drawn;
        else {
            AR2 = SPARE_TURN;
            turn_times(&spare_turn, &the_turns[0]);
        }
        from_camera = {place.x - camera_place.x, place.y - camera_place.y, place.z - camera_place.z};
        object_seen = turned_place(&from_camera);
    }
    AR0 = REF(0x00AB2C80u);
    o->depth = object_seen.z;
    R0 = (uint32_t)o->depth.bits;
#ifdef OMK4_APART
    const bool lantern = object == light_1 || object == light_2;                         /* they stay if the effects are turned off in their arena */
#else
    const bool lantern = extras.arcade && (object == light_1 || object == light_2);
#endif
    ref light = AR1 = lantern ? 0 : o->light;      /* that word says how bright a lantern is, and nobody lights one */
    own_light = extras.arcade && light && light != light_1 && light != light_2 && light != effect_light && light != the_camera;
    if (AR6 & LIT && (light == light_1 || light == light_2 || light == effect_light || own_light)) {
        AR6 |= R0 = OBJECT(light)->flags & 8;
        lamps_set(object, light);
    } else {
        AR6 &= ~(uint32_t)LIT;
        uint32_t bright = 256;
        if (light) {
            int32_t its = OBJECT(light)->brightness.bits >> 8;
            R0 = (uint32_t)OBJECT(light)->brightness.bits;
            bright = (uint32_t)(its < 80 ? 80 : its > 256 ? 256 : its);
        }
        object_light = light ? bright * light_at_most >> 8 : light_at_most;
    }
    drawn_object = AR5;
    AR0 = o->parts;
    AR4 = TURN_STACK;
#ifdef OMK4_APART
    const gold_arena_instead arena(o);
#endif
    if (part_draw(o->parts, REF(TURN_STACK), &object_seen, TURN_STACK)) AR2 = REF(0x00AB2C80u);
    if (LEAVE) return;
    FLAGS &= ~(uint32_t)CARRY;
}
PORT(004b95a0) { object_draw(AR0); }

/* ---- the scene ------------------------------------------------------------------------------------------------------------------------------------ */

static void way_find(void) {
    uint32_t &before = GLOBAL(uint32_t, 0x00AB2CF0u);
    if (way_now != before) before = way_now;
    way_now = game_phase == 2 ? scene_ways + 6 * scene_number : phase_ways + 6 * game_phase;
}
PORT(004b8330) { way_find(); }

static void camera_look(void) {
    way_find();
    const struct object *camera = OBJECT(the_camera);
    turn_for_camera(REF(0x00AB2758u), the_camera + offsetof(struct object, angles) / 4);
    turn_back(&camera_turn_drawn, &camera_turn_back);
    for (int i = 0; i < 9; i++) {
        GLOBAL(struct rotation, 0x00528A10u).m[i].bits = camera_turn_drawn.m[i] * 16;
        GLOBAL(struct rotation, 0x00535ED0u).m[i].bits = camera_turn_back.m[i] * 16;
    }
    AR1 = the_camera + offsetof(struct object, position) / 4;
    camera_place = camera->position;
    camera_height = camera->position.y;
}
PORT(004b8b50) { camera_look(); }

/* The arcade drew the oldest first, and a flash fell on what was there already: the arena and whoever is older. New ones come first on a
 * list. */
static bool is_flash(ref object) { return OBJECT(object)->model == REF(0x004D37F8u); }
static uint32_t flashes_on(uint32_t list) {
    const struct list *l = &GLOBAL(struct list, list);
    uint32_t count = 0;
    for (ref object = l->first; object; object = VIEW(struct link, object + l->link)->next) count += is_flash(object);
    return count;
}
static bool shows_on(uint32_t list, bool from_last) {
    const struct list *l = &GLOBAL(struct list, list);
    ref object = from_last ? l->last : l->first;
    AR0 = REF(list);
    while (object) {
        ref link = object + l->link, after = VIEW(struct link, link)->next;
        if (extras.arcade && is_flash(object)) flashes += from_last ? (uint32_t)-1 : 1;
        else {
            object_draw(object);
            if (LEAVE) return false;
            if (FLAGS & CARRY) break;
        }
        object = from_last ? VIEW(struct link, link)->previous : after;
    }
    AR0 = R0 = object;
    set_flag(ZERO, !object);
    return true;
}
static void scene_draw(void) {
    enum { WORLD = 0x00533D70 };
    camera_look();
    push_world = 0;
    push_back(0);
    big_heads = GLOBAL(uint8_t, 0x005416A0u) != 0;
    shadow_points = 0;
    light_at_most = all_light > 256 ? 256 : all_light;
    const uint32_t all_flashes = extras.arcade && !only_front ? flashes_on(WORLD) : 0;
    flashes = all_flashes;
    if (!only_front) {
        if (GLOBAL(ref, 0x005386B8u)) {
            list_depth = 0xFFC0;
            if (!shows_on(0x005386B8u, false)) return;
        }
        list_depth = 0;
        if (!shows_on(0x00538160u, false)) return;
        list_depth = WAY.by_distance ? 0 : 0x60;
        flashes = 0;
        if (!shows_on(0x0053FDD0u, GLOBAL(uint32_t, 0x0053FE40u))) return;
        list_depth = game_phase == 7 ? 0xF800 : 0;
        push_world = WAY.push;
        if (WAY.from_last) flashes = all_flashes;
        if (!shows_on(WORLD, WAY.from_last)) return;
        flashes = 0;
        if (!shows_on(0x00538240u, false)) return;
    }
    list_depth = 64;
    if (!shows_on(0x00535FF0u, false)) return;
    if (!only_front) shadows_add();
    if (--flash_frames < 0) flash_frames = 0;
}
PORT(004b9230) { scene_draw(); }
