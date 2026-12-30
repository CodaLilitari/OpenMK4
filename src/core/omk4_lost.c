/*
 * OpenMK4 - Hell, as a place to fight in (omk4_lost.h).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_lost.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the shapes ---- */

enum { PIECES = 16, MOST_SIDES = PIECES + 4, ONE_UNIT = 256 };
#define HALF     2.5f  /* of a piece of the wall */
#define HIGH     5.0f
#define SHORE    8.0f  /* where the shore ends, and where it begins */
#define ROCK     5.5f
#define UNDER    0.04f /* so far the floor goes on below that. Its edge has other corners, and there would be cracks */
#define ACROSS   2.5f  /* so much floor is one picture of rock */
#define ALONG    1.4f

typedef struct Point { float x, z, u, v; } Point;
typedef struct Shapes {
    const Omk4HellTile *tile;
    Omk4HellTriangle   *to;
    uint32_t            count, mesh;
} Shapes;

static void triangle_add(Shapes *s, Omk4HellPicture picture, const float place[3][3], const float uv[3][2])
{
    if (s->count >= OMK4_HELL_MOST) return;
    const Omk4HellTile *t = &s->tile[picture];
    Omk4HellTriangle *to = &s->to[s->count++];
    for (int i = 0; i < 3; i++) {
        /* What meets has to meet exactly. */
        for (int k = 0; k < 3; k++) to->place[i][k] = roundf(place[i][k] * ONE_UNIT) / ONE_UNIT;
        to->uv[i][0] = t->left + (t->right - t->left) * uv[i][0];
        to->uv[i][1] = t->top + (t->bottom - t->top) * uv[i][1];
    }
    to->page = t->page;
    to->mesh = s->mesh;
}
/* Its corners one after the other, and for each where it is on the picture. */
static void rectangle_add(Shapes *s, Omk4HellPicture picture, const float place[4][3], const float uv[4][2])
{
    static const int corner[2][3] = {{0, 1, 2}, {0, 2, 3}};
    for (int i = 0; i < 2; i++) {
        float p[3][3], t[3][2];
        for (int j = 0; j < 3; j++) {
            memcpy(p[j], place[corner[i][j]], sizeof p[j]);
            memcpy(t[j], uv[corner[i][j]], sizeof t[j]);
        }
        triangle_add(s, picture, (const float(*)[3])p, (const float(*)[2])t);
    }
}

static float turn_of(int piece) { return 6.2831853f * (float)piece / PIECES; }
static float half_at(float away) { return away * tanf(3.1415927f / PIECES); } /* half as wide as a piece that is so far away */

/* Flat on the ground, from one distance to another. Every other piece is the other way round, so that they join. */
static void ground_add(Shapes *s, Omk4HellPicture picture, int piece, float from, float to, float wide)
{
    const float side = sinf(turn_of(piece)), ahead = cosf(turn_of(piece)), way = piece & 1 ? -1.0f : 1.0f;
    const float at[4][2] = {{-half_at(to), to}, {half_at(to), to}, {half_at(from), from}, {-half_at(from), from}};
    float place[4][3], uv[4][2];
    for (int i = 0; i < 4; i++) {
        place[i][0] = at[i][0] * ahead + at[i][1] * side;
        place[i][1] = 0;
        place[i][2] = at[i][1] * ahead - at[i][0] * side;
        uv[i][0] = 0.5f + way * at[i][0] / wide;
        uv[i][1] = (to - at[i][1]) / (to - from);
    }
    rectangle_add(s, picture, (const float(*)[3])place, (const float(*)[2])uv);
}
static void wall_add(Shapes *s, int piece, float away)
{
    const float side = sinf(turn_of(piece)), ahead = cosf(turn_of(piece)), left = piece & 1 ? 1.0f : 0.0f;
    for (int row = 0; row < 2; row++) {
        const float top = row ? -HIGH / 2 : -HIGH, bottom = row ? 0 : -HIGH / 2;
        const float at[4][2] = {{-HALF, top}, {HALF, top}, {HALF, bottom}, {-HALF, bottom}};
        float place[4][3], uv[4][2];
        for (int i = 0; i < 4; i++) {
            place[i][0] = at[i][0] * ahead + away * side;
            place[i][1] = at[i][1];
            place[i][2] = away * ahead - at[i][0] * side;
            uv[i][0] = at[i][0] < 0 ? left : 1 - left;
            uv[i][1] = i < 2 ? 0.0f : 1.0f;
        }
        rectangle_add(s, row ? OMK4_HELL_BELOW : OMK4_HELL_ABOVE, (const float(*)[3])place, (const float(*)[2])uv);
    }
}

/* What is left of a shape on this side of a line: x * ahead of it is no more than `most`. */
static int cut(Point *p, int count, float side, float ahead, float most)
{
    Point left[MOST_SIDES];
    int n = 0;
    for (int i = 0; i < count; i++) {
        const Point a = p[i], b = p[(i + 1) % count];
        const float da = a.x * side + a.z * ahead - most, db = b.x * side + b.z * ahead - most;
        if (da <= 0 && n < MOST_SIDES) left[n++] = a;
        if ((da < 0) != (db < 0) && n < MOST_SIDES && da != db) {
            const float t = da / (da - db);
            left[n++] = (Point){a.x + (b.x - a.x) * t, a.z + (b.z - a.z) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t};
        }
    }
    memcpy(p, left, (size_t)n * sizeof *p);
    return n;
}
/* Squares of rock, each the mirror of those beside it, as far as the shore. */
static void floor_add(Shapes *s)
{
    enum { COLUMNS = 3, ROWS = 4 };                /* on each side of the middle */
    for (int row = -ROWS; row < ROWS; row++) {
        for (int column = -COLUMNS; column < COLUMNS; column++) {
            const float x = (float)column * ACROSS, z = (float)row * ALONG, u = column & 1 ? 1.0f : 0.0f, v = row & 1 ? 1.0f : 0.0f;
            Point p[MOST_SIDES] = {{x, z + ALONG, u, v}, {x + ACROSS, z + ALONG, 1 - u, v}, {x + ACROSS, z, 1 - u, 1 - v}, {x, z, u, 1 - v}};
            int count = 4;
            for (int piece = 0; piece < PIECES && count > 2; piece++) count = cut(p, count, sinf(turn_of(piece)), cosf(turn_of(piece)), ROCK + UNDER);
            for (int i = 2; i < count; i++) {
                const Point *corner[3] = {&p[0], &p[i - 1], &p[i]};
                float place[3][3], uv[3][2];
                for (int j = 0; j < 3; j++) {
                    place[j][0] = corner[j]->x, place[j][1] = 0, place[j][2] = corner[j]->z;
                    uv[j][0] = corner[j]->u, uv[j][1] = corner[j]->v;
                }
                triangle_add(s, OMK4_HELL_ROCK, (const float(*)[3])place, (const float(*)[2])uv);
            }
        }
    }
}

uint32_t omk4_hell_triangles(const Omk4HellTile tile[OMK4_HELL_PICTURES], Omk4HellTriangle to[OMK4_HELL_MOST])
{
    Shapes s = {tile, to, 0, 0};
    const float away = HALF / tanf(3.1415927f / PIECES); /* there sixteen of them close the ring */
    floor_add(&s);
    s.mesh = 1;
    for (int i = 0; i < PIECES; i++) {
        ground_add(&s, OMK4_HELL_SHORE, i, ROCK, SHORE, 2 * half_at(SHORE));
        ground_add(&s, OMK4_HELL_LAVA, i, SHORE, away, 2 * HALF);
    }
    s.mesh = 2;
    for (int i = 0; i < PIECES; i++) wall_add(&s, i, away);
    return s.count;
}

/* ---- as a .GEO file: docs/file-formats.md ---- */

enum { HEAD = 12, MESH = 16, STRIP = 4, ONE_PAGE = 256, GROUND = 0x40 /* the game draws such a mesh before what stands on it */ };
static void put16(uint8_t *at, int32_t value) { at[0] = (uint8_t)value, at[1] = (uint8_t)(value >> 8); }
static void put32(uint8_t *at, uint32_t value) { put16(at, (int32_t)(value & 0xFFFF)), put16(at + 2, (int32_t)(value >> 16)); }
static void put_real(uint8_t *at, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    put32(at, bits);
}
static uint32_t word_at(const uint8_t *at) { return at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16 | (uint32_t)at[3] << 24; }
static int32_t rounded(float x) { return (int32_t)lroundf(x); }

uint8_t *omk4_hell_geo(const uint8_t *endings, size_t bytes, bool prototype, size_t *made)
{
    /* The pages have them here. The rock has a picture of its own, but half of that lies in the dark. Lava lies beside the uppermost edge of the wall,
     * and must not get into it. */
    static const Omk4HellTile coarse[OMK4_HELL_PICTURES] = {
        [OMK4_HELL_ABOVE] = {2, 1, 105, 254, 206}, [OMK4_HELL_BELOW] = {2, 1, 1, 254, 101}, [OMK4_HELL_LAVA] = {0, 1, 171, 62, 232},
        [OMK4_HELL_SHORE] = {1, 1, 176, 62, 237}, [OMK4_HELL_ROCK] = {1, 1, 203, 62, 237}};
    static const Omk4HellTile fine[OMK4_HELL_PICTURES] = {
        [OMK4_HELL_ABOVE] = {0, 0.5f, 130, 255.5f, 255.5f}, [OMK4_HELL_BELOW] = {0, 0.5f, 0.5f, 255.5f, 126},
        [OMK4_HELL_LAVA] = {3, 0.5f, 0.5f, 255.5f, 255.5f}, [OMK4_HELL_SHORE] = {2, 0.5f, 0.5f, 255.5f, 254.5f},
        [OMK4_HELL_ROCK] = {1, 0.5f, 0.5f, 255.5f, 140}};
    const uint32_t its_pages = prototype ? 7 : 3;
    const size_t   corner_bytes = prototype ? 24 : 12, face_bytes = prototype ? 28 : 8;
    if (made) *made = 0;
    if (!endings || !made || bytes < HEAD || memcmp(endings, "0.1v", 4) != 0) return NULL;
    const uint64_t pages = 4 + (uint64_t)word_at(endings + 4);
    if (pages + 4 > bytes || word_at(endings + pages) != its_pages) return NULL;

    Omk4HellTriangle *t = malloc(OMK4_HELL_MOST * sizeof *t);
    if (!t) return NULL;
    const uint32_t count = omk4_hell_triangles(prototype ? fine : coarse, t);
    /* Mesh after mesh: its strips, its corners and its faces. Each triangle is a strip of its own, and behind the last one there is one that says so. */
    const size_t heads = HEAD + OMK4_HELL_MESHES * MESH, each = 3 * corner_bytes + face_bytes;
    const size_t own = heads + (count + OMK4_HELL_MESHES) * STRIP + count * each, all = own + (bytes - (size_t)pages);
    uint8_t *geo = all <= INT32_MAX ? calloc(1, all) : NULL;
    if (geo) {
        memcpy(geo, "0.1v", 4);
        put32(geo + 4, (uint32_t)(own - 4));
        put32(geo + 8, (uint32_t)all);
        memcpy(geo + own, endings + pages, bytes - (size_t)pages);
        const Omk4HellTriangle *now = t, *end = t + count;
        size_t at = heads;
        for (uint32_t mesh = 0; mesh < OMK4_HELL_MESHES; mesh++) {
            size_t here = 0;                       /* so many triangles */
            while (now + here < end && now[here].mesh == mesh) here++;
            const size_t head = HEAD + mesh * MESH, corners = at + (here + 1) * STRIP, faces = corners + here * 3 * corner_bytes;
            /* A distance counts from the place where it stands. */
            geo[head] = mesh < OMK4_HELL_GROUND ? GROUND : 0;
            put16(geo + head + 2, (int32_t)here);
            put32(geo + head + 4, (uint32_t)(corners - (head + 4)));
            put32(geo + head + 8, (uint32_t)(at - (head + 8)));
            put32(geo + head + 12, (uint32_t)(faces - (head + 12)));
            for (size_t i = 0; i < here; i++, now++) { /* a strip of 0 and 0: clockwise, and one triangle, and no more */
                uint8_t *corner = geo + corners + i * 3 * corner_bytes, *face = geo + faces + i * face_bytes;
                face[0] = (uint8_t)now->page;
                for (int j = 0; j < 3; j++, corner += corner_bytes) {
                    for (int k = 0; k < 3; k++) {
                        if (prototype) put_real(corner + 4 * k, now->place[j][k]);
                        else put16(corner + 2 * k, rounded(now->place[j][k] * ONE_UNIT));
                    }
                    for (int k = 0; k < 2; k++) {
                        if (prototype) put_real(face + 4 + 8 * j + 4 * k, now->uv[j][k] / ONE_PAGE);
                        else face[2 + 2 * j + k] = (uint8_t)rounded(now->uv[j][k]);
                    }
                }
            }
            put16(geo + at + here * STRIP + 2, -1);
            at = faces + here * face_bytes;
        }
        *made = all;
    }
    free(t);
    return geo;
}

/* Is it this one? `name` has its folder, too. */
static bool is_file(const char *name, const char *file)
{
    const size_t length = strlen(name), its = strlen(file);
    return length >= its && !strcmp(name + length - its, file);
}
uint8_t *omk4_lost_file(const Omk4FsysArchive *fsys, const char *name, size_t *bytes)
{
    static const char hell[] = "hell_geo.geo", made_of[] = "endings_.geo", cliff[] = "cliff_ge.geo";
    uint8_t *data = NULL;
    *bytes = 0;
    if (!is_file(name, hell)) {
        if (omk4_fsys_read_path(fsys, name, &data, bytes) != OMK4_OK) return NULL;
        if (is_file(name, cliff) && *bytes > HEAD) data[HEAD] |= GROUND;
        return data;
    }
    char path[OMK4_MAX_PATH];
    const int folder = (int)(strlen(name) - (sizeof hell - 1));
    if (snprintf(path, sizeof path, "%.*s%s", folder, name, made_of) >= (int)sizeof path || omk4_fsys_read_path(fsys, path, &data, bytes) != OMK4_OK) return NULL;
    uint8_t *made = omk4_hell_geo(data, *bytes, false, bytes);
    free(data);
    return made;
}
