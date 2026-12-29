/*
 * OpenMK4 - What the fighters of OpenMKGold look like who are on no disc (omk4_gold_ours.h).
 *
 * The colours, the portraits and the names are Coda's, from OpenMKGold (native/mkg_cyber.h, mkg_roster.c and mkg_hud_labels.h).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_gold_ours.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

enum { SIDE = 58 };                                /* of a portrait on the disc */

/* ---- colours ------------------------------------------------------------------------------------------------------------------------ */

/* The disc's texels have 5 bits for each colour, and so have these. */
typedef struct Texel { uint32_t r, g, b; } Texel;
static Texel texel_of(const uint8_t *rgba) { return (Texel){rgba[0] >> 3, rgba[1] >> 3, rgba[2] >> 3}; }
static void texel_to(uint8_t *rgba, Texel t)
{
    rgba[0] = (uint8_t)(t.r << 3 | t.r >> 2);
    rgba[1] = (uint8_t)(t.g << 3 | t.g >> 2);
    rgba[2] = (uint8_t)(t.b << 3 | t.b >> 2);
}

/* Sektor's red plates become blue. His visor, metal and shadows stay as they are. */
static Texel blue(Texel t)
{
    if (t.r <= t.g + 1 || t.r <= t.b + 1) return t;
    return (Texel){t.b, t.g + (t.r - t.g) / 3, t.r + (31 - t.r) * (t.r - t.g) / 48};
}
/* The pictures from before a match have pink and golden lights on the plates. */
static Texel blue_picture(Texel t)
{
    if (t.r <= t.b + 1 || t.g > t.r + 1) return t;
    uint32_t base = t.b * (48 - (t.r - t.b)) / 48;
    return (Texel){base, base + (t.r - base) * 2 / 5, t.r};
}
/* Sektor's other suit gives another blue. His one picture needs a cooler light for it. */
static Texel ice_picture(Texel t)
{
    t = blue_picture(t);
    if (t.b <= t.r + 1 || t.b <= t.g + 1) return t;
    t.g += (t.b - t.g) / 2;
    return t;
}
/* Smoke: the warm plates of either cyborg. */
static bool is_plate(Texel t) { return t.r > t.b + 1 && t.g <= t.r + 2; }
static Texel charcoal(Texel t)
{
    if (!is_plate(t)) return t;
    uint32_t light = (t.r * 3 + t.b) / 7;
    return (Texel){light, light, light + (t.r - light) / 9};
}
static Texel purple(Texel t) { return is_plate(t) ? (Texel){(7 * t.r + 4 * t.b) / 16, (6 * t.r + 4 * t.b) / 16, (11 * t.r + 2 * t.b) / 16} : t; }
static Texel purple_picture(Texel t) { return is_plate(t) ? (Texel){(6 * t.r + 3 * t.b) / 16, (5 * t.r + 3 * t.b) / 16, (10 * t.r + 2 * t.b) / 16} : t; }
static Texel silver(Texel t)
{
    if (!is_plate(t)) return t;
    uint32_t steel = (3 * t.r + t.b) / 4;
    return (Texel){steel, steel, steel + (t.r - steel) / 3};
}
static Texel violet(Texel t) { return is_plate(t) ? (Texel){(11 * t.r + 3 * t.b) / 16, (7 * t.r + 4 * t.b) / 16, (15 * t.r + t.b) / 16} : t; }
/* Human Smoke: Sub-Zero's blue cloth. */
static Texel gray(Texel t)
{
    if (t.b <= t.r + 1 || t.b + 1 < t.g) return t;
    uint32_t light = (t.r + 2 * t.g + 5 * t.b) / 8;
    return (Texel){light, light, light};
}
/* His other costume has silver gloves and legs. A picture has only the cloth to show which one it is. */
static Texel gray_silver(Texel t)
{
    const Texel g = gray(t);
    if (g.r == t.r && g.g == t.g && g.b == t.b) return t;
    uint32_t light = g.b + g.b * (31 - g.b) / 36;
    return (Texel){light, light, light};
}

typedef Texel Colours(Texel);
static void page_coloured(Omk4GoldPage *p, Colours *of)
{
    for (size_t i = 0; i < (size_t)p->width * p->height; i++) texel_to(p->rgba + 4 * i, of(texel_of(p->rgba + 4 * i)));
}

/* ---- Sub-Zero has a scar, and Smoke has not ------------------------------------------------------------------------------------------- */

static uint8_t *at(const Omk4GoldPage *p, uint32_t x, uint32_t y) { return p->rgba + 4 * ((size_t)y * p->width + x); }
/* A stretch of skin between two clean places. */
static void skin_between(const Omk4GoldPage *p, uint32_t x, uint32_t y, uint32_t wide)
{
    const Texel a = texel_of(at(p, x, y)), b = texel_of(at(p, x + wide, y));
    for (uint32_t i = 1; i < wide; i++) {
        texel_to(at(p, x + i, y), (Texel){(a.r * (wide - i) + b.r * i + wide / 2) / wide, (a.g * (wide - i) + b.g * i + wide / 2) / wide,
                                          (a.b * (wide - i) + b.b * i + wide / 2) / wide});
    }
}
/* On his model's page there is a strip with both eyes, 96 by 48. What is beside the scar comes from the other half. */
static void scar_heals(const Omk4GoldPage *p, uint32_t left, uint32_t top)
{
    enum { WIDE = 96, HIGH = 48, FROM = 18, BROW = 14, CHEEK = 31 };
    if (p->width < left + WIDE || p->height < top + HIGH) return;
    for (uint32_t y = 0; y < HIGH; y++) {
        if (y >= BROW && y < CHEEK) continue;
        for (uint32_t x = FROM; x <= (y < BROW ? 34u : 30u); x++) memcpy(at(p, left + x, top + y), at(p, left + WIDE - 1 - x, top + y), 3);
    }
}
static void scar_heals_picture(const Omk4GoldPage *p)
{
    if (p->width < 80 || p->height < 42) return;
    for (uint32_t y = 22; y <= 41; y++) if (y <= 28 || y >= 35) skin_between(p, y < 29 ? 68 : 70, y, 8);
}

/* ---- models in other colours ------------------------------------------------------------------------------------------------------------- */

static const struct other_colours {
    const char *name;
    Colours *model, *picture;                      /* the pictures' files begin with VS */
} other_colours[] = {
    {"CHARCOAL", charcoal, charcoal}, {"PURPLE", purple, purple_picture}, {"SILVER", silver, silver}, {"VIOLET", violet, violet},
    {"BLUE", blue, blue_picture}, {"ICE", blue, ice_picture}, {"GRAY", gray, gray}, {"GRAYER", gray, gray_silver}};
static bool coloured(Omk4GoldModel *m, const char *file, const char *colours)
{
    const bool picture = !strncmp(file, "VS", 2);
    for (size_t i = 0; i < sizeof other_colours / sizeof *other_colours; i++) {
        const struct other_colours *c = &other_colours[i];
        if (strcmp(colours, c->name)) continue;
        if (!m->pages) return true;
        if (!strncmp(colours, "GRAY", 4)) {
            if (picture) scar_heals_picture(&m->page[0]);
            else if (!strcmp(file, "SZ_G_GEO")) scar_heals(&m->page[0], 416, 142);
            else scar_heals(&m->page[0], 160, 132);
        }
        for (uint32_t p = 0; p < m->pages; p++) page_coloured(&m->page[p], picture ? c->picture : c->model);
        return true;
    }
    return false;
}

/* ---- a picture of Meat ----------------------------------------------------------------------------------------------------------------- */

/* No version has one, because nobody can choose him. So his model is drawn here, once from nearby and once with his arms. The poses, the
 * light and the way of drawing are Coda's (native/mkg_meat_art.h). */
enum { DRAWN = 512, PICTURE = DRAWN / 2 };         /* twice as fine as the picture */
typedef struct Vec { float x, y, z; } Vec;
typedef struct Pose { Vec origin, x, y, z; } Pose;
typedef struct Drawing {
    const Omk4GoldModel *model;
    float   wide, high;                            /* of the model's units */
    float   depth[DRAWN][DRAWN];
    uint8_t rgb[DRAWN][DRAWN][3];
} Drawing;
static Vec plus(Vec a, Vec b) { return (Vec){a.x + b.x, a.y + b.y, a.z + b.z}; }
static Vec scaled(Vec a, float f) { return (Vec){a.x * f, a.y * f, a.z * f}; }
static Vec turned(const Pose *t, float x, float y, float z) { return plus(scaled(t->x, x), plus(scaled(t->y, y), scaled(t->z, z))); }
static Pose pose_of(Vec origin, float angle, float roll, float tilt)
{
    const float c = cosf(angle), s = sinf(angle), a = cosf(roll), b = sinf(roll), d = cosf(tilt), e = sinf(tilt);
    const Vec up = {-b, a, 0}, out = {s * a, s * b, c};
    return (Pose){origin, {c * a, c * b, -s}, plus(scaled(up, d), scaled(out, e)), plus(scaled(out, d), scaled(up, -e))};
}
static float within(float x) { return fminf(fmaxf(x, 0), 1); }
static Vec page_at(const Omk4GoldPage *p, float u, float v)
{
    const float x = ((float)p->width - 0.001f) * within(u), y = ((float)p->height - 0.001f) * within(v);
    const uint32_t ix = (uint32_t)x, iy = (uint32_t)y;
    Vec sum = {0, 0, 0};
    for (uint32_t k = 0; k < 4; k++) {
        const uint32_t tx = ix + ((k & 1) && ix + 1 < p->width), ty = iy + (k >> 1 && iy + 1 < p->height);
        const float fx = x - (float)ix, fy = y - (float)iy, by = (k & 1 ? fx : 1 - fx) * (k >> 1 ? fy : 1 - fy) / 255;
        const uint8_t *t = at(p, tx, ty);
        sum = plus(sum, (Vec){by * t[0], by * t[1], by * t[2]});
    }
    return sum;
}
typedef struct Drawn { Vec place, normal; float u, v; } Drawn;
static void triangle_draw(Drawing *d, const Omk4GoldPage *page, const Drawn *a, const Drawn *b, const Drawn *c)
{
    const float ax = a->place.x, ay = a->place.y, bx = b->place.x - ax, by = b->place.y - ay, cx = c->place.x - ax, cy = c->place.y - ay;
    const float area = bx * cy - by * cx;
    if (fabsf(area) < 0.0001f) return;
    const int left = (int)fmaxf(0, ceilf(ax + fminf(0, fminf(bx, cx)))), right = (int)fminf(DRAWN - 1, ax + fmaxf(0, fmaxf(bx, cx)));
    const int top = (int)fmaxf(0, ceilf(ay + fminf(0, fminf(by, cy)))), bottom = (int)fminf(DRAWN - 1, ay + fmaxf(0, fmaxf(by, cy)));
    for (int y = top; y <= bottom; y++) {
        for (int x = left; x <= right; x++) {
            const float px = (float)x - ax, py = (float)y - ay, wb = (px * cy - py * cx) / area, wc = (py * bx - px * by) / area, wa = 1 - wb - wc;
            if (wa < 0 || wb < 0 || wc < 0) continue;
            const float z = wa * a->place.z + wb * b->place.z + wc * c->place.z + 4;
            if (z <= d->depth[y][x]) continue;
            d->depth[y][x] = z;
            Vec n = plus(scaled(a->normal, wa), plus(scaled(b->normal, wb), scaled(c->normal, wc)));
            n = scaled(n, 1 / sqrtf(0.00001f + n.x * n.x + n.y * n.y + n.z * n.z));
            const Vec colour = page_at(page, wa * a->u + wb * b->u + wc * c->u, wa * a->v + wb * b->v + wc * c->v);
            const float lamp = within(0.52f * n.z - 0.51f * n.x - 0.68f * n.y), rim = within(0.92f * n.x - 0.37f * n.y - 0.15f * n.z);
            const float light = 0.29f + 0.94f * lamp + 0.54f * rim, shine = 0.37f * powf(within(0.86f * n.z - 0.32f * n.x - 0.395f * n.y), 28) + 0.19f * powf(rim, 9);
            d->rgb[y][x][0] = (uint8_t)(255 * within(colour.x * light + shine));
            d->rgb[y][x][1] = (uint8_t)(255 * within(colour.y * light + shine * 0.86f));
            d->rgb[y][x][2] = (uint8_t)(255 * within(colour.z * light + shine * 0.79f));
        }
    }
}
static void mesh_draw(Drawing *d, uint32_t number, const Pose *pose)
{
    if (number >= d->model->meshes) return;
    const Omk4GoldMesh *mesh = &d->model->mesh[number];
    for (uint32_t r = mesh->first_run; r < mesh->first_run + mesh->runs; r++) {
        const Omk4GoldRun *run = &d->model->run[r];
        if (run->page >= d->model->pages) continue;
        for (uint32_t i = 0; i + 2 < run->count; i += 3) {
            Drawn three[3];
            for (uint32_t k = 0; k < 3; k++) {
                const Omk4GoldCorner *c = &d->model->corner[d->model->index[run->first + i + k]];
                three[k] = (Drawn){plus(pose->origin, turned(pose, c->place[0], c->place[1], c->place[2])), turned(pose, c->normal[0], c->normal[1], c->normal[2]), c->u, c->v};
                three[k].place.x = DRAWN * three[k].place.x / d->wide - 0.5f;
                three[k].place.y = DRAWN * three[k].place.y / d->high - 0.5f;
            }
            triangle_draw(d, &d->model->page[run->page], &three[0], &three[1], &three[2]);
        }
    }
}
/* His face and his breastbone look down their own -z. He stands round the middle of the skull, and each arm goes on from the shoulder. The
 * picture has 256 by 256 texels, or NULL. */
static uint8_t *meat_drawn(Omk4GoldDisc *disc, bool with_arms)
{
    enum { CHEST = 36, HEAD, ARM_2, FOREARM_2, HAND_2, ARM_1, FOREARM_1, HAND_1 };       /* of SHARE3_G's meshes */
    Omk4GoldModel m;
    if (!omk4_gold_model_read(disc, "SHARE3_G", &m)) return NULL;
    Drawing *d = calloc(1, sizeof *d);
    uint8_t *picture = calloc((size_t)PICTURE * PICTURE, 4), *to = picture;
    if (!d || !picture) {
        free(d);
        free(picture);
        omk4_gold_model_free(&m);
        return NULL;
    }
    d->model = &m;
    d->wide = with_arms ? 0.634f : 0.326f;
    d->high = with_arms ? 0.578f : 0.318f;
    const Vec middle = {d->wide * (with_arms ? 0.42f : 0.395f), 0.17f, 0};
    Pose head = pose_of(middle, with_arms ? 0.83f : 0.65f, 0.135f, 0.036f), chest = pose_of(middle, with_arms ? 0.56f : 0.48f, 0.237f, 0);
    head.z = scaled(head.z, -1);
    chest.z = scaled(chest.z, -1);
    chest.origin = plus(middle, turned(&chest, 0.019f, 0.509f, -0.139f));
    mesh_draw(d, CHEST, &chest);
    mesh_draw(d, HEAD, &head);
    if (with_arms) {
        const Pose arm_1 = pose_of(plus(chest.origin, turned(&chest, -0.206f, -0.315f, 0.097f)), 0.22f, 3.11f, -0.91f);
        const Pose arm_2 = pose_of(plus(chest.origin, turned(&chest, 0.206f, -0.315f, 0.094f)), 0.08f, 2.86f, -0.71f);
        const Pose forearm_1 = pose_of(plus(arm_1.origin, turned(&arm_1, 0, -0.315f, 0)), 0.17f, 1.34f, 0.40f);
        const Pose forearm_2 = pose_of(plus(arm_2.origin, turned(&arm_2, 0, -0.306f, 0)), 0.03f, 0.25f, -0.60f);
        const Pose hand_1 = pose_of(plus(forearm_1.origin, turned(&forearm_1, 0, -0.27f, 0)), -1.29f, 0.78f, -0.03f);
        const Pose hand_2 = pose_of(plus(forearm_2.origin, turned(&forearm_2, 0, -0.258f, 0)), 1.56f, -0.45f, -0.72f);
        const struct { uint32_t mesh; const Pose *pose; } parts[] = {
            {ARM_1, &arm_1}, {FOREARM_1, &forearm_1}, {HAND_1, &hand_1}, {ARM_2, &arm_2}, {FOREARM_2, &forearm_2}, {HAND_2, &hand_2}};
        for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) mesh_draw(d, parts[i].mesh, parts[i].pose);
    }
    for (uint32_t y = 0; y < PICTURE; y++) {
        for (uint32_t x = 0; x < PICTURE; x++, to += 4) {
            uint32_t sum[3] = {0, 0, 0}, n = 0;
            for (uint32_t k = 0; k < 4; k++) {
                if (d->depth[2 * y + k / 2][2 * x + k % 2] <= 0) continue;
                for (int c = 0; c < 3; c++) sum[c] += d->rgb[2 * y + k / 2][2 * x + k % 2][c];
                n++;
            }
            for (int c = 0; c < 3; c++) to[c] = (uint8_t)(n ? sum[c] / n : 0);
            to[3] = (uint8_t)(n * 255 / 4);
        }
    }
    free(d);
    omk4_gold_model_free(&m);
    return picture;
}
/* Behind his portrait is cool stone that fades into shadow. */
static bool meat_portrait(Omk4GoldDisc *disc, uint8_t to[SIDE][SIDE][4])
{
    uint8_t *drawn = meat_drawn(disc, false);
    for (uint32_t y = 0; drawn && y < SIDE; y++) {
        for (uint32_t x = 0; x < SIDE; x++) {
            const uint32_t light = (SIDE - y) * (x + 30) / 64, stone[3] = {16 + light, 19 + light, 26 + light * 3 / 2};
            uint32_t sum[3] = {0, 0, 0};
            for (uint32_t k = 0; k < 16; k++) {
                const uint8_t *from = drawn + 4 * ((4 * y + k / 4) * PICTURE + 12 + 4 * x + k % 4);
                for (int c = 0; c < 3; c++) sum[c] += from[3] ? from[c] : stone[c];
            }
            for (int c = 0; c < 3; c++) to[y][x][c] = (uint8_t)(sum[c] / 16);
        }
    }
    free(drawn);
    return drawn != NULL;
}

/* ---- pictures of our own --------------------------------------------------------------------------------------------------------------- */

/* A model with so many rectangles on one page. Each has the corners and the mode of a mesh that is on the disc. */
static bool rectangles_new(Omk4GoldModel *m, uint32_t count, uint32_t width, uint32_t height)
{
    memset(m, 0, sizeof *m);
    m->mesh = calloc(count, sizeof *m->mesh);
    m->run = calloc(count, sizeof *m->run);
    m->corner = calloc(4 * (size_t)count, sizeof *m->corner);
    m->index = calloc(6 * (size_t)count, sizeof *m->index);
    m->page[0] = (Omk4GoldPage){width, height, calloc((size_t)width * height, 4)};
    m->pages = 1;
    return m->mesh && m->run && m->corner && m->index && m->page[0].rgba;
}
/* The first of a rectangle's four corners. The left ones are first, and of each two the lower one. NULL: it is none. */
static const Omk4GoldCorner *rectangle_of(const Omk4GoldModel *from, uint32_t mesh)
{
    if (mesh >= from->meshes || from->mesh[mesh].runs != 1) return NULL;
    const Omk4GoldRun *run = &from->run[from->mesh[mesh].first_run];
    uint32_t first = UINT32_MAX;
    if (run->count != 6) return NULL;
    for (uint32_t i = 0; i < 6; i++) if (from->index[run->first + i] < first) first = from->index[run->first + i];
    if (first > from->corners || from->corners - first < 4) return NULL;
    for (uint32_t i = 0; i < 6; i++) if (from->index[run->first + i] - first > 3) return NULL;
    return &from->corner[first];
}
static bool rectangle_like(Omk4GoldModel *m, const Omk4GoldModel *from, uint32_t mesh, const float where[4]) /* u and v of the left upper corner, and of the right lower one */
{
    const Omk4GoldCorner *its = rectangle_of(from, mesh);
    if (!its) return false;
    const Omk4GoldRun *run = &from->run[from->mesh[mesh].first_run];
    m->mesh[m->meshes++] = (Omk4GoldMesh){from->mesh[mesh].flat, from->mesh[mesh].kind, m->runs, 1};
    m->run[m->runs++] = (Omk4GoldRun){m->indices, 6, 0, run->mode};
    for (uint32_t i = 0; i < 6; i++) m->index[m->indices++] = m->corners + from->index[run->first + i] - (uint32_t)(its - from->corner);
    for (uint32_t c = 0; c < 4; c++) {
        Omk4GoldCorner *to = &m->corner[m->corners++];
        *to = its[c];
        to->u = where[c < 2 ? 0 : 2];
        to->v = where[c & 1 ? 1 : 3];
    }
    return true;
}

/* Cyber Sub-Zero has no portrait to colour that would look at us as the others do. This is Sektor's head from the picture before a match,
 * in front of the clouds of another portrait. */
static bool cyber_portrait(Omk4GoldDisc *disc, const Omk4GoldPage *ladder, uint8_t to[SIDE][SIDE][4], Colours *colours)
{
    enum { TWICE = 2 * SIDE };
    Omk4GoldModel head;
    if (!omk4_gold_model_read(disc, "VS_SE_GE", &head)) return false;
    const Omk4GoldPage *p = &head.page[0];
    const bool good = head.pages && p->width >= 146 && p->height >= 96;
    for (uint32_t y = 0; good && y < SIDE; y++) {
        for (uint32_t x = 0; x < SIDE; x++) {
            uint32_t sum[3] = {0, 0, 0};
            for (uint32_t k = 0; k < 4; k++) {
                const uint32_t sx = 2 * x + (k & 1), sy = 2 * y + (k >> 1);
                const uint8_t *from = at(p, 145 - sx * 104 / TWICE, 6 + sy * 90 / TWICE);
                uint8_t one[4];
                if (from[3]) texel_to(one, colours(texel_of(from)));
                else memcpy(one, at(ladder, 268 + sx * 2 < ladder->width ? 268 + sx * 2 : ladder->width - 1, 123 + sy), 4);
                for (int c = 0; c < 3; c++) sum[c] += one[c];
            }
            for (int c = 0; c < 3; c++) to[y][x][c] = (uint8_t)(sum[c] / 4);
        }
    }
    omk4_gold_model_free(&head);
    return good;
}
static bool portraits_make(Omk4GoldDisc *disc, Omk4GoldModel *m)
{
    enum { TILE = 64, ACROSS = 8, DOWN = 2, CYRAX = 33, SEKTOR = 35, MASKED = 17 };           /* of LADDER_G's meshes */
    static const struct { uint16_t x, y; Colours *colours; bool turned; } from[] = {        /* what is at that place, looking the other way */
        {121, 439, charcoal, true}, {121, 439, purple_picture, true}, {121, 439, silver, true}, {121, 439, violet, true},
        {241, 439, blue, false}, {241, 439, blue, false}, {125, 317, gray, false}, {125, 317, gray_silver, false}, {181, 439, gray, false}};
    enum { COUNT = sizeof from / sizeof *from, CYBER = 4, HUMAN = 6, MEAT = OMK4_OURS_MEAT };
    _Static_assert((int)COUNT == (int)OMK4_OURS_PORTRAITS && MEAT == COUNT - 1, "as many as the others count on");
    Omk4GoldModel ladder;
    if (!omk4_gold_model_read(disc, "LADDER_G", &ladder)) return false;
    const Omk4GoldPage *p = &ladder.page[0];
    bool good = ladder.pages && p->width >= 512 && p->height >= 497 && rectangles_new(m, 3 * COUNT, ACROSS * TILE, DOWN * TILE);
    if (good) for (uint32_t y = 0; y < 17; y++) if (y < 4 || y >= 11) skin_between(p, 152, 334 + y, 7);           /* the scar of number 17 */
    for (uint32_t i = 0; good && i < COUNT; i++) {
        uint8_t tile[SIDE][SIDE][4];
        if (i < CYBER || (i >= HUMAN && i < MEAT) || !(i == MEAT ? meat_portrait(disc, tile) : cyber_portrait(disc, p, tile, i == CYBER ? blue_picture : ice_picture))) {
            for (uint32_t y = 0; y < SIDE; y++)
                for (uint32_t x = 0; x < SIDE; x++) texel_to(tile[y][from[i].turned ? SIDE - 1 - x : x], from[i].colours(texel_of(at(p, from[i].x + x, from[i].y + y))));
        }
        for (uint32_t y = 0; y < SIDE + 2; y++) {  /* and once more round the edge, so that nothing else shines in */
            const uint32_t sy = y ? y > SIDE ? SIDE - 1 : y - 1 : 0;
            for (uint32_t x = 0; x < SIDE + 2; x++) {
                uint8_t *to = at(&m->page[0], TILE * (i % ACROSS) + x, TILE * (i / ACROSS) + y);
                memcpy(to, tile[sy][x ? x > SIDE ? SIDE - 1 : x - 1 : 0], 3);
                to[3] = 255;
            }
        }
    }
    /* whole ones, and then their left and their right halves, for two players who look at the same one */
    for (uint32_t k = 0; good && k < 3 * COUNT; k++) {
        const uint32_t i = k % COUNT, half = k / COUNT, first = m->corners;
        const float left = ((float)(TILE * (i % ACROSS)) + 0.5f) / (ACROSS * TILE), wide = (float)(SIDE + 1) / (ACROSS * TILE), top = (float)(i / ACROSS) / DOWN;
        const float from_left = half == 2 ? 0.5f : 0, to_right = half == 1 ? 0.5f : 1;
        good = rectangle_like(m, &ladder, i < CYBER ? CYRAX : i < HUMAN ? SEKTOR : MASKED,
                              (const float[4]){left + from_left * wide, top + 0.5f / (DOWN * TILE), left + to_right * wide, top + (SIDE + 1.5f) / (DOWN * TILE)});
        if (!good) break;
        const float x = m->corner[first].place[0], across = m->corner[first + 2].place[0] - x;
        for (uint32_t c = 0; c < 4; c++) m->corner[first + c].place[0] = x + across * (c < 2 ? from_left : to_right);
    }
    omk4_gold_model_free(&ladder);
    return good;
}

/* Meat before a match of two, in the places of Sektor's picture and its light. Both look to the left. */
static bool meat_picture(Omk4GoldDisc *disc, Omk4GoldModel *m)
{
    enum { WIDE = 512, HIGH = 256, ITS_WIDTH = 234, ITS_HEIGHT = 184, LIGHT_X = 234, LIGHT_WIDTH = 128, LIGHT_HEIGHT = 100 };
    Omk4GoldModel like;
    if (!omk4_gold_model_read(disc, "VS_SE_GE", &like)) return false;
    uint8_t *drawn = meat_drawn(disc, true);
    bool good = drawn && like.pages && like.meshes == 2 && like.page[0].width == WIDE && like.page[0].height == HIGH && rectangles_new(m, 2, WIDE, HIGH);
    for (uint32_t y = 0; good && y < ITS_HEIGHT; y++) {
        for (uint32_t x = 0; x < ITS_WIDTH; x++) {
            const uint8_t *from = drawn + 4 * (y * PICTURE / ITS_HEIGHT * PICTURE + PICTURE - 1 - x * PICTURE / ITS_WIDTH);
            memcpy(at(&m->page[0], x, y), from, 3);
            at(&m->page[0], x, y)[3] = from[3] >= 127 ? 255 : 0;
        }
    }
    for (uint32_t y = 0; good && y < LIGHT_HEIGHT; y++) {                                 /* the whole of him in gray, on black */
        for (uint32_t x = 0; x < LIGHT_WIDTH; x++) {
            const uint8_t *from = drawn + 4 * (y * PICTURE / LIGHT_HEIGHT * PICTURE + PICTURE - 1 - x * PICTURE / LIGHT_WIDTH);
            const uint8_t gray_there = from[3] >= 127 ? 132 : 0;
            memcpy(at(&m->page[0], LIGHT_X + x, y), (const uint8_t[4]){gray_there, gray_there, gray_there, 255}, 4);
        }
    }
    for (uint32_t i = 0; good && i < 2; i++) {
        const Omk4GoldCorner *c = rectangle_of(&like, i);
        good = c && rectangle_like(m, &like, i, (const float[4]){c[0].u, c[1].v, c[2].u, c[0].v});
    }
    free(drawn);
    omk4_gold_model_free(&like);
    return good;
}

static bool names_make(Omk4GoldDisc *disc, Omk4GoldModel *m)
{
    enum { WIDE = 128, HIGH = 16, LINE = 8, LETTERS_HIGH = 8, LIKE = 4 };                 /* LIKE: any of MK4FONTN's names */
    static const struct { uint8_t wide; struct { uint8_t x, y, to, wide; } part[5]; } names[] = {
        {OMK4_OURS_SMOKE_WIDE, {{0, 0, 0, 9}, {66, 16, 9, 11}, {60, 0, 20, 10}, {89, 0, 30, 9}, {42, 0, 39, 9}}},       /* S, M from Mileena, O, K from Sektor, E */
        {OMK4_OURS_CYBER_WIDE, {{47, 32, 0, 18}, {20, 0, 18, 9}, {42, 0, 27, 18}, {0, 0, 49, 71}}}};    /* CY from Cyrax, B, ER, and Sub-Zero */
    Omk4GoldModel font;
    if (!omk4_gold_model_read(disc, "MK4FONTN", &font)) return false;
    bool good = font.pages && font.page[0].width == 128 && font.page[0].height == 64 && rectangles_new(m, 2, WIDE, HIGH);
    for (uint32_t n = 0; good && n < 2; n++) {
        for (int i = 0; i < 5; i++)
            for (uint32_t y = 0; y < LETTERS_HIGH; y++)
                memcpy(at(&m->page[0], names[n].part[i].to, LINE * n + y), at(&font.page[0], names[n].part[i].x, names[n].part[i].y + y), 4 * (size_t)names[n].part[i].wide);
        /* as the disc's names: from the first texel to the last */
        good = rectangle_like(m, &font, LIKE, (const float[4]){0, (float)(LINE * n) / HIGH, (float)(names[n].wide - 1) / WIDE, (float)(LINE * n + LETTERS_HIGH - 1) / HIGH});
        for (uint32_t c = 0; good && c < 4; c++) m->corner[4 * n + c].place[0] = c < 2 ? 0 : (float)names[n].wide / 512;
    }
    omk4_gold_model_free(&font);
    return good;
}

/* ---- weapons ------------------------------------------------------------------------------------------------------------------------------- */

/* A new model that is put together strip by strip, with corners that lie on another model's page. Of that page only what they need is kept. */
typedef struct Builder { Omk4GoldModel *m; uint32_t meshes, corners, indices; } Builder;
static bool builder_new(Builder *b, Omk4GoldModel *m, uint32_t meshes, uint32_t runs, uint32_t corners, uint32_t indices)
{
    memset(m, 0, sizeof *m);
    *b = (Builder){m, meshes, corners, indices};
    m->mesh = calloc(meshes, sizeof *m->mesh);
    m->run = calloc(runs, sizeof *m->run);
    m->corner = calloc(corners, sizeof *m->corner);
    m->index = calloc(indices, sizeof *m->index);
    return m->mesh && m->run && m->corner && m->index;
}
static void mesh_begins(Builder *b, uint8_t kind) { b->m->mesh[b->m->meshes++] = (Omk4GoldMesh){false, kind, b->m->runs, 0}; }
static void run_begins(Builder *b, uint8_t mode)
{
    b->m->run[b->m->runs++] = (Omk4GoldRun){b->m->indices, 0, 0, mode};
    b->m->mesh[b->m->meshes - 1].runs++;
}
static void triangle_add(Builder *b, uint32_t one, uint32_t two, uint32_t three)
{
    if (b->m->indices + 3 > b->indices) return;
    b->m->index[b->m->indices++] = one;
    b->m->index[b->m->indices++] = two;
    b->m->index[b->m->indices++] = three;
    b->m->run[b->m->runs - 1].count += 3;
}
static uint32_t corner_add(Builder *b, Omk4GoldCorner c)
{
    if (b->m->corners == b->corners) return 0;
    b->m->corner[b->m->corners] = c;
    return b->m->corners++;
}
static bool page_from(Omk4GoldModel *m, const Omk4GoldPage *p)
{
    enum { ROUND = 2 };                            /* texels, for smoothing */
    float least[2] = {1, 1}, most[2] = {0, 0};
    for (uint32_t i = 0; i < m->corners; i++) {
        const float at_[2] = {m->corner[i].u, m->corner[i].v};
        for (int k = 0; k < 2; k++) {
            least[k] = fminf(least[k], at_[k]);
            most[k] = fmaxf(most[k], at_[k]);
        }
    }
    const uint32_t size[2] = {p->width, p->height};
    uint32_t from[2], to[2];
    for (int k = 0; k < 2; k++) {
        const float first = floorf(least[k] * (float)size[k]) - ROUND, last = ceilf(most[k] * (float)size[k]) + ROUND;
        from[k] = first > 0 ? (uint32_t)first : 0;
        to[k] = last < (float)size[k] ? (uint32_t)last : size[k];
        if (to[k] <= from[k]) return false;
    }
    const uint32_t wide = to[0] - from[0], high = to[1] - from[1];
    m->page[0] = (Omk4GoldPage){wide, high, malloc(4 * (size_t)wide * high)};
    m->pages = 1;
    if (!m->page[0].rgba) return false;
    for (uint32_t y = 0; y < high; y++) memcpy(at(&m->page[0], 0, y), at(p, from[0], from[1] + y), 4 * (size_t)wide);
    for (uint32_t i = 0; i < m->corners; i++) {
        m->corner[i].u = (m->corner[i].u * (float)p->width - (float)from[0]) / (float)wide;
        m->corner[i].v = (m->corner[i].v * (float)p->height - (float)from[1]) / (float)high;
    }
    return true;
}

/* Cyborg Smoke's fork: spans between rings with four corners. It looks to +z, as the spear does. */
typedef struct Ring { float x, y, z, wide, high; } Ring;
static const float ring_x[4] = {1, 0, -1, 0}, ring_y[4] = {0, 1, 0, -1};
static void span_add(Builder *b, Ring from, Ring to)
{
    for (uint32_t side = 0; side < 4; side++) {
        uint32_t four[4];
        for (uint32_t k = 0; k < 4; k++) {
            const uint32_t which = (side + (k >> 1)) & 3;
            const Ring *r = k & 1 ? &to : &from;
            four[k] = corner_add(b, (Omk4GoldCorner){{ring_x[which], ring_y[which], 0}, {r->x + r->wide * ring_x[which], r->y + r->high * ring_y[which], r->z},
                                                     0.837f + 0.003f * ring_y[which], k & 1 ? 0.29f : 0.27f});
        }
        triangle_add(b, four[0], four[1], four[2]);
        triangle_add(b, four[2], four[1], four[3]);
    }
}
static void fork_add(Builder *b)
{
    static const Ring tail = {0, 0, -0.20f, 0.024f, 0.024f}, hub = {0, 0, -0.095f, 0.052f, 0.058f}, base = {0, 0, -0.025f, 0.037f, 0.040f}, tip = {0, 0, 0.335f, 0, 0};
    mesh_begins(b, 0);
    run_begins(b, OMK4_GOLD_SOLID);
    span_add(b, tail, hub);
    span_add(b, hub, base);
    span_add(b, base, tip);
    for (int side = -1; side <= 1; side += 2) {
        const float y = (float)side;
        const Ring elbow = {0, y * 0.110f, -0.016f, 0.022f, 0.022f}, barb = {0, y * 0.124f, 0.064f, 0.032f, 0.038f}, point = {0, y * 0.103f, 0.245f, 0, 0};
        span_add(b, hub, elbow);
        span_add(b, elbow, barb);
        span_add(b, barb, point);
    }
}
/* Its rope goes back from there, so long. As long as it flies it is coiled, but straight right behind the fork and at the chest. */
enum { ROPE_STEPS = 72 };
static void rope_add(Builder *b, float length, bool coiled)
{
    const uint32_t steps = coiled ? ROPE_STEPS : 6;
    uint32_t before[4] = {0, 0, 0, 0};
    mesh_begins(b, 0);
    run_begins(b, OMK4_GOLD_SOLID);
    for (uint32_t j = 0; j <= steps; j++) {
        const float along = length * (float)j / (float)steps, wave = fminf(1, fminf((along - 0.17f) / 0.21f, (length - along) / 0.16f));
        const float away = coiled ? 0.077f * fmaxf(0, wave) : 0, phase = (along - 0.17f) * (6.2831853f / 0.46f), x = away * cosf(phase), y = away * sinf(phase);
        uint32_t now[4];
        for (uint32_t k = 0; k < 4; k++) {
            now[k] = corner_add(b, (Omk4GoldCorner){{ring_x[k], ring_y[k], 0}, {x + 0.018f * ring_x[k], y + 0.018f * ring_y[k], 0.016f - along},
                                                    0.837f + 0.004f * ring_y[k], 0.426f + 0.084f * (float)(j % 6) / 6});
        }
        for (uint32_t k = 0; j && k < 4; k++) {
            const uint32_t next = (k + 1) & 3;
            triangle_add(b, before[k], now[k], before[next]);
            triangle_add(b, before[next], now[k], now[next]);
        }
        memcpy(before, now, sizeof before);
    }
}
static bool harpoon_make(Omk4GoldDisc *disc, Omk4GoldModel *m)
{
    enum { SPANS = 9, FORK_CORNERS = SPANS * 16, FORK_INDICES = SPANS * 24, ROPES = OMK4_OURS_COILS + 1, ROPE_CORNERS = (ROPE_STEPS + 1) * 4, ROPE_INDICES = ROPE_STEPS * 24 };
    Omk4GoldModel weapons;
    if (!omk4_gold_model_read(disc, "WEAPON_G", &weapons)) return false;
    Builder b;
    bool good = weapons.pages && builder_new(&b, m, 1 + ROPES, 1 + ROPES, FORK_CORNERS + ROPES * ROPE_CORNERS, FORK_INDICES + ROPES * ROPE_INDICES);
    if (good) {
        fork_add(&b);
        rope_add(&b, 1, false);
        for (uint32_t i = 1; i <= OMK4_OURS_COILS; i++) rope_add(&b, (float)i * OMK4_OURS_COIL_STEP, true);
        good = page_from(m, &weapons.page[0]);
    }
    omk4_gold_model_free(&weapons);
    return good;
}

/* The same mesh, but some of its corners in a row are elsewhere on the page: so many of them, and how far away in texels. */
typedef struct Elsewhere { uint32_t corners; float right, down; } Elsewhere;
static bool mesh_copy(Builder *b, const Omk4GoldModel *from, uint32_t number, const Elsewhere *elsewhere)
{
    const Omk4GoldMesh *mesh = &from->mesh[number];
    const Omk4GoldPage *p = &from->page[0];
    uint32_t first = UINT32_MAX, last = 0, own = b->m->corners, left = elsewhere->corners;
    for (uint32_t r = mesh->first_run; r < mesh->first_run + mesh->runs; r++) {
        for (uint32_t i = from->run[r].first; i < from->run[r].first + from->run[r].count; i++) {
            if (from->index[i] < first) first = from->index[i];
            if (from->index[i] > last) last = from->index[i];
        }
    }
    if (first > last || last - first >= b->corners - own) return false;
    for (uint32_t i = first; i <= last; i++) {
        while (!left) left = (++elsewhere)->corners;
        Omk4GoldCorner c = from->corner[i];
        c.u += elsewhere->right / (float)p->width;
        c.v += elsewhere->down / (float)p->height;
        corner_add(b, c);
        left--;
    }
    mesh_begins(b, mesh->kind);
    for (uint32_t r = mesh->first_run; r < mesh->first_run + mesh->runs; r++) {
        run_begins(b, from->run[r].mode);
        for (uint32_t i = from->run[r].first; i + 2 < from->run[r].first + from->run[r].count; i += 3)
            triangle_add(b, own + from->index[i] - first, own + from->index[i + 1] - first, own + from->index[i + 2] - first);
    }
    return true;
}
/* Cyrax's bomb, but where it is red and orange there is ice from the same page, and its fuse is silver. */
static bool bomb_make(Omk4GoldDisc *disc, Omk4GoldModel *m)
{
    enum { BALL = 76, CORNERS = 216, INDICES = 3 * CORNERS };
    static const Elsewhere elsewhere[] = {{24, -208, 10}, {103, 64, -49}, {UINT32_MAX, 128, -53}};
    Omk4GoldModel weapons;
    if (!omk4_gold_model_read(disc, "WEAPON_G", &weapons)) return false;
    Builder b;
    bool good = weapons.pages && weapons.meshes > BALL && builder_new(&b, m, 1, weapons.mesh[BALL].runs, CORNERS, INDICES);
    good = good && mesh_copy(&b, &weapons, BALL, elsewhere) && page_from(m, &weapons.page[0]);
    omk4_gold_model_free(&weapons);
    return good;
}

/* ---- plates that open ----------------------------------------------------------------------------------------------------------------------- */

/* What the cyborgs fire from the chest comes out from between two plates. The upper one lifts and the lower one drops, and a short barrel
 * comes out of the dark behind them. How large they are, how they turn and where their texels lie is Coda's (native/mkg_launcher.h). */
enum { BARREL_SIDES = 10, PLATES_FACES = 1 + 2 * 5 + 2 * BARREL_SIDES, PAGE_WIDE = 512, PAGE_HIGH = 256 };
typedef struct Point { float x, y, z, u, v; } Point;  /* u and v in texels */
static void face_add(Builder *b, Point one, Point two, Point three, Point four)
{
    const Point *of[4] = {&one, &two, &three, &four};
    uint32_t corner[4];
    for (int k = 0; k < 4; k++) corner[k] = corner_add(b, (Omk4GoldCorner){{0, 0, -1}, {of[k]->x, of[k]->y, of[k]->z}, of[k]->u / PAGE_WIDE, of[k]->v / PAGE_HIGH});
    triangle_add(b, corner[0], corner[1], corner[2]);
    triangle_add(b, corner[2], corner[1], corner[3]);
}
/* From one line across the chest to another. */
typedef struct Across { float y, z; } Across;
static void band_add(Builder *b, float half, Across from, Across to, float u, float half_u, float from_v, float to_v)
{
    face_add(b, (Point){-half, from.y, from.z, u - half_u, from_v}, (Point){half, from.y, from.z, u + half_u, from_v},
             (Point){-half, to.y, to.z, u - half_u, to_v}, (Point){half, to.y, to.z, u + half_u, to_v});
}
static void plates_at(Builder *b, float open)
{
    const float barrel[3] = {OMK4_OURS_BARREL(open)}, middle = barrel[1], end = barrel[2], half = 0.123f, angle = 1.7f * open;
    band_add(b, 0.132f, (Across){middle - 0.117f, -0.142f}, (Across){middle + 0.117f, -0.153f}, 233, 2, 85, 89);         /* the dark */
    for (int side = -1; side <= 1; side += 2) {
        const float s = (float)side, thick_y = 0.021f * s * sinf(angle), thick_z = -0.021f * cosf(angle);
        const Across hinge = {middle + 0.113f * s, -0.149f}, lip = {hinge.y - 0.114f * s * cosf(angle), hinge.z - 0.139f * sinf(angle)};
        const Across hinge_out = {hinge.y + thick_y, hinge.z + thick_z}, lip_out = {lip.y + thick_y, lip.z + thick_z};
        band_add(b, half, hinge_out, lip_out, 47, 20, side < 0 ? 32 : 84, 58);
        band_add(b, half, hinge, lip, 201, 4, 57, 77);
        band_add(b, half, lip, lip_out, 47, 20, 53, 57);
        for (int edge = -1; edge <= 1; edge += 2) {
            const float x = half * (float)edge;
            face_add(b, (Point){x, hinge.y, hinge.z, 204, 61}, (Point){x, lip.y, lip.z, 204, 70}, (Point){x, hinge_out.y, hinge_out.z, 210, 61},
                     (Point){x, lip_out.y, lip_out.z, 210, 70});
        }
    }
    for (int i = 0; i < BARREL_SIDES; i++) {
        const float t = (float)i * (6.2831853f / BARREL_SIDES), next = (float)(i + 1) * (6.2831853f / BARREL_SIDES);
        const float x[2] = {cosf(t), cosf(next)}, y[2] = {sinf(t), sinf(next)}, u = 279 + x[0];
        const int rim = y[0] < -0.25f ? 0 : y[0] > 0.25f ? 1 : 2;                         /* one colour for each side of it */
        static const float rim_u[] = {29, 322, 396}, rim_v[] = {113, 89, 209};
        Point outside[2], inside[2], front[2];
        for (int k = 0; k < 2; k++) {
            front[k] = (Point){0.073f * x[k], middle + 0.073f * y[k], end, u, 65};
            outside[k] = (Point){front[k].x, front[k].y, -0.139f, u, 67};
            inside[k] = (Point){0.051f * x[k], middle + 0.051f * y[k], end + 0.009f, rim_u[rim], rim_v[rim]};
        }
        face_add(b, front[0], front[1], outside[0], outside[1]);
        for (int k = 0; k < 2; k++) front[k].u = rim_u[rim], front[k].v = rim_v[rim];
        face_add(b, front[0], front[1], inside[0], inside[1]);
    }
}
static bool plates_add(Omk4GoldModel *m)
{
    enum { MESHES = 1 + OMK4_OURS_PLATES_STEPS, CORNERS = OMK4_OURS_PLATES_STEPS * PLATES_FACES * 4, INDICES = OMK4_OURS_PLATES_STEPS * PLATES_FACES * 6 };
    if (!m->pages || m->page[0].width != PAGE_WIDE || m->page[0].height != PAGE_HIGH || m->meshes > OMK4_OURS_PLATES || m->meshes + 1 < OMK4_OURS_PLATES) return true;
    Omk4GoldMesh *mesh = realloc(m->mesh, (m->meshes + MESHES) * sizeof *mesh);
    if (mesh) m->mesh = mesh;
    Omk4GoldRun *run = realloc(m->run, (m->runs + MESHES) * sizeof *run);
    if (run) m->run = run;
    Omk4GoldCorner *corner = realloc(m->corner, (m->corners + CORNERS) * sizeof *corner);
    if (corner) m->corner = corner;
    uint32_t *index = realloc(m->index, (m->indices + INDICES) * sizeof *index);
    if (index) m->index = index;
    if (!mesh || !run || !corner || !index) return false;
    Builder b = {m, m->meshes + MESHES, m->corners + CORNERS, m->indices + INDICES};
    if (m->meshes < OMK4_OURS_PLATES) mesh_begins(&b, 0);                                /* Cyrax without his mask has one mesh less */
    for (int step = 1; step <= OMK4_OURS_PLATES_STEPS; step++) {
        mesh_begins(&b, 1);
        run_begins(&b, OMK4_GOLD_SOLID);
        plates_at(&b, (float)step / OMK4_OURS_PLATES_STEPS);
    }
    return true;
}
static bool has_plates(const char *file) { return !strcmp(file, "CY_GEO") || !strcmp(file, "CY_A_GEO") || !strcmp(file, "SE_GEO") || !strcmp(file, "SE_A_GEO"); }

/* ---- by their names ------------------------------------------------------------------------------------------------------------------------- */

bool omk4_gold_ours_read(Omk4GoldDisc *disc, const char *name, Omk4GoldModel *m)
{
    if (!disc || !name || !m) return false;
    memset(m, 0, sizeof *m);
    bool good;
    const char *colon = strchr(name, ':');
    if (!strcmp(name, "OURS_LAD")) good = portraits_make(disc, m);
    else if (!strcmp(name, "OURS_NAM")) good = names_make(disc, m);
    else if (!strcmp(name, "OURS_MEA")) good = meat_picture(disc, m);
    else if (!strcmp(name, "OURS_FOR")) good = harpoon_make(disc, m);
    else if (!strcmp(name, "OURS_BOM")) good = bomb_make(disc, m);
    else {
        char file[16];
        const size_t length = colon ? (size_t)(colon - name) : strlen(name);
        if (length >= sizeof file) return false;
        memcpy(file, name, length);
        file[length] = 0;
        if (!omk4_gold_model_read(disc, file, m)) return false;
        good = (!colon || coloured(m, file, colon + 1)) && (!has_plates(file) || plates_add(m));
    }
    if (!good) omk4_gold_model_free(m);
    return good;
}

/* ---- what the announcer says ------------------------------------------------------------------------------------------------------------- */

/* There are no such names on the disc, but others have what is in them. The cuts are Coda's (native/mkg_robot_speech.h). They are places in
 * sounds with 11,025 samples a second. */
typedef enum Clip { SUB_ZERO_SAID, JAREK, BARAKA, CYRAX, MILEENA, SEKTOR, SUPERB, SUB_ZERO_WINS, CLIPS } Clip;
enum { RATE = 11025, LONGEST = 34000 };
typedef struct Wanted { Omk4PcmBuffer clip[CLIPS]; int bank; } Wanted;
static const struct { uint8_t bank, number; } clips[CLIPS] = {{0, 16}, {0, 28}, {0, 75}, {0, 76}, {0, 79}, {0, 80}, {1, 133}, {2, 22}};
static void clip_kept(void *user, uint32_t number, const Omk4PcmBuffer *sound)
{
    Wanted *w = user;
    for (int i = 0; i < CLIPS; i++) {
        if (clips[i].bank != w->bank || clips[i].number != number || w->clip[i].samples || sound->sample_rate != RATE) continue;
        w->clip[i] = *sound;
        w->clip[i].samples = malloc(sizeof(int16_t) * (size_t)sound->frame_count);
        if (w->clip[i].samples) memcpy(w->clip[i].samples, sound->samples, sizeof(int16_t) * (size_t)sound->frame_count);
    }
}
/* From which sample to which, how fast and how loud in percent, how many samples it overlaps with what is there already, or how many are
 * silent before it if that is below 0, and over how many the end fades then. */
typedef struct Cut { uint8_t clip; uint16_t first, end; uint8_t speed, loud; int16_t over; uint16_t fades; } Cut;
static uint32_t line_say(int16_t line[LONGEST], const Wanted *w, const Cut *cut, int cuts)
{
    uint32_t used = 0;
    for (; cuts--; cut++) {
        const Omk4PcmBuffer *clip = &w->clip[cut->clip];
        const uint32_t count = ((uint32_t)(cut->end - cut->first) * 100 + cut->speed - 1) / cut->speed, begins = (uint32_t)((int32_t)used - cut->over);
        if (!clip->samples || cut->end > clip->frame_count || (int32_t)used < cut->over || begins + count > LONGEST) return 0;
        for (uint32_t j = 0; j < count; j++) {
            const uint32_t p = j * cut->speed, i = cut->first + p / 100;
            int32_t x = clip->samples[i];
            if (i + 1 < cut->end) x += (clip->samples[i + 1] - x) * (int32_t)(p % 100) / 100;
            x = x * cut->loud / 100;
            if ((int32_t)j < cut->over) x = (line[begins + j] * (cut->over - (int32_t)j) + x * (int32_t)j) / cut->over;
            line[begins + j] = (int16_t)(x > INT16_MAX ? INT16_MAX : x < INT16_MIN ? INT16_MIN : x);
        }
        used = begins + count;
        for (uint32_t j = 0; j < cut->fades && j < used; j++) line[used - j - 1] = (int16_t)(line[used - j - 1] * (int32_t)j / cut->fades);
    }
    return used;
}
bool omk4_gold_ours_speech(Omk4GoldDisc *disc, Omk4GoldSound *give, void *user)
{
    enum { MOST_SOUNDS = 256 };
    static const char *const banks[] = {"MENU.KAT", "FX.KAT", "CH_SUBZ.KAT"};
    static const Cut smoke[] = {{SEKTOR, 0, 1800, 100, 100, 0, 0}, {MILEENA, 0, 810, 81, 81, 220, 0}, {SUB_ZERO_SAID, 8050, 10250, 79, 140, 230, 0},   /* S, M, O, */
                                {JAREK, 5750, 9500, 100, 93, 175, 200}, {SUB_ZERO_WINS, 11870, 24200, 100, 100, -420, 0}};                           /* K, and "wins" */
    static const Cut cyber[] = {{CYRAX, 0, 3920, 100, 100, 0, 145}, {BARAKA, 180, 970, 100, 90, -40, 0}, {SUPERB, 3650, 7760, 100, 64, 230, 650},     /* Cy, b, er */
                                {SUB_ZERO_SAID, 0, 12238, 100, 100, -220, 0}};
    static const Cut cyber_wins[] = {{CYRAX, 0, 3920, 100, 100, 0, 145}, {BARAKA, 180, 970, 100, 90, -40, 0}, {SUPERB, 3650, 7760, 100, 64, 230, 650},
                                     {SUB_ZERO_WINS, 0, 24514, 100, 100, -220, 0}};
    static const struct { const Cut *cut; int cuts; } lines[] = {{smoke, 4}, {smoke, 5}, {cyber, 4}, {cyber_wins, 4}};
    if (!disc || !give) return false;
    Wanted w;
    memset(&w, 0, sizeof w);
    uint32_t number[MOST_SOUNDS];
    for (uint32_t i = 0; i < MOST_SOUNDS; i++) number[i] = i;
    for (w.bank = 0; w.bank < 3; w.bank++) {
        size_t bytes = 0;
        uint8_t *kat = omk4_gold_read(disc, banks[w.bank], &bytes);
        (void)omk4_gold_bank_parse(kat, bytes, number, MOST_SOUNDS, clip_kept, &w);
        free(kat);
    }
    int16_t *line = malloc(sizeof(int16_t) * LONGEST);
    bool good = line != NULL;
    for (uint32_t i = 0; good && i < sizeof lines / sizeof *lines; i++) {
        memset(line, 0, sizeof(int16_t) * LONGEST);
        const Omk4PcmBuffer said = {.samples = line, .frame_count = line_say(line, &w, lines[i].cut, lines[i].cuts), .sample_rate = RATE, .channels = 1, .orig_bits = 16};
        good = said.frame_count != 0;
        if (good) give(user, OMK4_OURS_FIRST_SOUND + i, &said);
    }
    free(line);
    for (int i = 0; i < CLIPS; i++) free(w.clip[i].samples);
    return good;
}
