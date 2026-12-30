/*
 * OpenMK4 - Tests of the reader for the prototype of Mortal Kombat 4 for the Dreamcast, and of hell as a place to fight in.
 *
 * The program and the models here are made up. If OPENMK4_PROTOTYPE names the player's own copy (the program, or a folder with it), its arenas
 * are read, too.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_assets.h"
#include "omk4_lost.h"
#include "omk4_proto.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(what) (checks++, (what) || (failures++, printf("%s:%d: %s\n", __FILE__, __LINE__, #what)))

static void put16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}
static void put32(uint8_t *p, uint32_t v)
{
    put16(p, v);
    put16(p + 2, v >> 16);
}
static void put_real(uint8_t *p, float v)
{
    uint32_t bits;
    memcpy(&bits, &v, sizeof bits);
    put32(p, bits);
}
static uint32_t dice(void)
{
    static uint32_t state = 0x1998;
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}
static float chance(float from, float to) { return from + (to - from) * (float)(dice() >> 8) / (float)(1 << 24); }
static const char *folder(void)
{
    const char *names[] = {"TMPDIR", "TEMP"};
    for (int i = 0; i < 2; i++) {
        const char *s = getenv(names[i]);
        if (s && *s) return s;
    }
#ifdef _WIN32
    return ".";
#else
    return "/tmp";
#endif
}
static const char *path_of(const char *name)
{
    static char path[4][OMK4_MAX_PATH];
    static int next;
    char *to = path[next++ % 4];
    snprintf(to, OMK4_MAX_PATH, "%s/%s", folder(), name);
    return to;
}
static void file_make(const char *name, const void *data, size_t bytes)
{
    FILE *f = fopen(path_of(name), "wb");
    CHECK(f != NULL);
    if (!f) return;
    CHECK(fwrite(data, 1, bytes, f) == bytes);
    fclose(f);
}

/* ---- models ---------------------------------------------------------------------------------------------------------------- */

typedef struct Geo { uint8_t bytes[16384]; size_t count; } Geo;
enum { HEAD = 12, MESH = 16, STRIP = 4, CORNER = 24, FACE = 28, CUT_OUT = 0x100, ADDED = 0x100, FLAT = 0x80 };

static void geo_begin(Geo *g, uint32_t meshes)
{
    memset(g, 0, sizeof *g);
    memcpy(g->bytes, "0.1v", 4);
    g->count = HEAD + (size_t)meshes * MESH;
}
/* A mesh of strips in a zigzag, each with a word that says how it is drawn, how many triangles it has, and the word for their page. */
static void mesh_put(Geo *g, uint32_t number, uint32_t kind, uint32_t strips, const uint32_t strip[][3])
{
    uint8_t *head = g->bytes + HEAD + number * MESH, *at = g->bytes + g->count, *corner = at + ((size_t)strips + 1) * STRIP;
    uint32_t triangles = 0;
    for (uint32_t i = 0; i < strips; i++) triangles += strip[i][1];
    uint8_t *face = corner + ((size_t)triangles + 2u * (size_t)strips) * CORNER;
    put16(head, kind);
    put16(head + 2, triangles);
    put32(head + 4, (uint32_t)(corner - (head + 4)));
    put32(head + 8, (uint32_t)(at - (head + 8)));
    put32(head + 12, (uint32_t)(face - (head + 12)));
    for (uint32_t i = 0; i < strips; i++, at += STRIP) {
        const uint32_t how = strip[i][0], count = strip[i][1];
        put16(at, how);
        put16(at + 2, count - 1);
        for (uint32_t k = 0; k < count + 2; k++, corner += CORNER) {
            const float place[3] = {(float)(k / 2), (float)((k ^ how) & 1), 3.0f}, normal[3] = {-1.0f, 0.0f, 0.25f};         /* z, x and y */
            for (size_t n = 0; n < 3; n++) {
                put_real(corner + 4 * n, place[n]);
                put_real(corner + 12 + 4 * n, normal[n]);
            }
        }
        for (uint32_t k = 0; k < count; k++, face += FACE) {
            put32(face, strip[i][2]);
            for (size_t n = 0; n < 3; n++) {
                put_real(face + 4 + 8 * n, 0.25f);
                put_real(face + 8 + 8 * n, n ? 1.0f : 0.0f);
            }
        }
    }
    put16(at + 2, 0xFFFF);
    g->count = (size_t)(face - g->bytes);
}
/* So many pages, each 256 wide and two high: a texel of its own colour and then green ones, and then nothing but a white one at the end. */
static uint32_t own_colour(uint32_t page) { return 31u << 10 | (page + 1) << 5 | 1; }
static void pages_put(Geo *g, uint32_t pages)
{
    uint8_t *at = g->bytes + g->count;
    put32(g->bytes + 4, (uint32_t)g->count - 4);
    put32(at, pages);
    at += 4;
    for (uint32_t i = 0; i < pages; i++) {
        put16(at, 256);
        put16(at + 2, 2);
        put32(at + 4, 10);
        put16(at + 8, own_colour(i));
        put16(at + 10, 0x8000 | 31 << 5);
        at[12] = 255;
        put16(at + 13, 0x8000);
        at[15] = 255;
        put16(at + 16, 0x7FFF);
        at += 18;
    }
    g->count = (size_t)(at - g->bytes);
    put32(g->bytes + 8, (uint32_t)g->count);
}
static void model_put(Geo *g)
{
    static const uint32_t first[2][3] = {{0, 3, 0}, {1, 1, 0}}, third[3][3] = {{1 | ADDED, 2, 1}, {0, 2, 1 | CUT_OUT}, {0, 1, 1}};
    geo_begin(g, 4);
    mesh_put(g, 0, 1, 2, first);
    uint8_t *flat = g->bytes + HEAD + MESH;
    flat[0] = FLAT;
    put32(flat + 12, (uint32_t)(g->bytes + g->count - (flat + 12)));            /* its place on the page */
    g->count += 16;
    mesh_put(g, 2, 0, 3, third);                                                /* and the fourth is nothing at all */
    pages_put(g, 2);
}
static const uint8_t *texel(const Omk4GoldPage *p, uint32_t x, uint32_t y) { return p->rgba + 4 * ((size_t)y * p->width + x); }
static bool is_colour(const uint8_t *t, uint32_t five_bits, uint32_t alpha)
{
    for (uint32_t c = 0; c < 3; c++) if (t[c] >> 3 != (five_bits >> (10 - 5 * c) & 31)) return false;
    return t[3] == alpha;
}
/* What is there has to be right, and otherwise nothing. */
static void model_look(const Omk4GoldModel *m)
{
    for (uint32_t i = 0; i < m->indices; i++) if (m->index[i] >= m->corners) CHECK(!"an index without a corner");
    for (uint32_t i = 0; i < m->meshes; i++) if (m->mesh[i].first_run + m->mesh[i].runs > m->runs) CHECK(!"a mesh without its runs");
    for (uint32_t i = 0; i < m->runs; i++) {
        if ((uint64_t)m->run[i].first + m->run[i].count > m->indices || m->run[i].page >= m->pages) CHECK(!"a run without its triangles");
    }
}
static void test_model(void)
{
    enum { EDGE = 8, WIDE = 256 + 2 * EDGE };
    static Geo g;
    Omk4GoldModel m;
    model_put(&g);
    CHECK(omk4_proto_model_parse(g.bytes, g.count, &m));
    CHECK(m.meshes == 4 && m.runs == 4 && m.indices == 3 * (3 + 1 + 2 + 2 + 1) && m.corners == m.indices && m.pages == 1);
    if (m.meshes != 4 || m.runs != 4 || m.pages != 1) return;
    CHECK(m.mesh[0].kind == 1 && !m.mesh[0].flat && m.mesh[0].runs == 1 && m.run[0].count == 12 && m.run[0].mode == OMK4_GOLD_SOLID);
    CHECK(m.mesh[1].flat && !m.mesh[1].runs && !m.mesh[3].flat && !m.mesh[3].runs);
    CHECK(m.mesh[2].first_run == 1 && m.mesh[2].runs == 3);
    CHECK(m.run[1].mode == OMK4_GOLD_ADDED && m.run[2].mode == OMK4_GOLD_CUT_OUT && m.run[3].mode == OMK4_GOLD_SOLID);
    for (uint32_t i = 0; i + 2 < m.indices; i += 3) {                           /* every triangle is the same way round */
        const float *a = m.corner[m.index[i]].place, *b = m.corner[m.index[i + 1]].place, *c = m.corner[m.index[i + 2]].place;
        CHECK((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0.0f);
    }
    CHECK(m.corner[0].normal[0] == 0.0f && m.corner[0].normal[1] == 0.25f && m.corner[0].normal[2] == -1.0f);

    /* Page 0, page 1, and page 1 once more with holes: side by side, each with its edge around it. */
    const Omk4GoldPage *p = &m.page[0];
    CHECK(p->width == 3 * WIDE && p->height == WIDE);
    CHECK(is_colour(texel(p, EDGE, EDGE), own_colour(0), 255) && is_colour(texel(p, 0, 0), own_colour(0), 255));
    CHECK(is_colour(texel(p, EDGE + 1, EDGE), 31 << 5, 255) && is_colour(texel(p, WIDE - 1, EDGE), 31 << 5, 255));
    CHECK(is_colour(texel(p, EDGE + 9, EDGE + 1), 0, 255) && is_colour(texel(p, WIDE - 1, EDGE + 1), 0x7FFF, 255));                /* black is a colour, */
    CHECK(is_colour(texel(p, WIDE + EDGE, EDGE), own_colour(1), 255) && is_colour(texel(p, 2 * WIDE + EDGE, EDGE), own_colour(1), 255));
    CHECK(texel(p, WIDE + EDGE + 99, EDGE + 1)[3] == 255 && texel(p, 2 * WIDE + EDGE + 99, EDGE + 1)[3] == 0);                     /* or a hole. Beside that */
    CHECK(is_colour(texel(p, 2 * WIDE + EDGE + 99, EDGE + 1), 31 << 5, 0) && is_colour(texel(p, 2 * WIDE + EDGE + 99, EDGE + 9), 0, 0));  /* the colour goes on */
    const float u[4] = {(EDGE + 64.0f) / (float)p->width, (WIDE + EDGE + 64.0f) / (float)p->width, (2 * WIDE + EDGE + 64.0f) / (float)p->width,
                        (WIDE + EDGE + 64.0f) / (float)p->width};
    for (uint32_t i = 0; i < 4; i++) {
        const Omk4GoldCorner *c = &m.corner[m.index[m.run[i].first]];
        CHECK(fabsf(c[0].u - u[i]) < 1e-6f && fabsf(c[0].v - (float)EDGE / WIDE) < 1e-6f && fabsf(c[1].v - (EDGE + 256.0f) / WIDE) < 1e-6f);
    }
    omk4_gold_model_free(&m);

    CHECK(omk4_proto_model_parse(g.bytes, g.count - 1, &m) && m.meshes == 4);   /* some of its files end a byte early */
    omk4_gold_model_free(&m);
    for (size_t n = 0; n < g.count - 1; n++) CHECK(!omk4_proto_model_parse(g.bytes, n, &m) && !m.corner);
    CHECK(!omk4_proto_model_parse(NULL, 0, &m) && !omk4_proto_model_parse(g.bytes, g.count, NULL));
    for (int i = 0; i < 20000; i++) {                                           /* damaged ones do no harm */
        static uint8_t bad[sizeof g.bytes];
        memcpy(bad, g.bytes, g.count);
        for (uint32_t k = dice() % 4; k < 4; k++) bad[dice() % (dice() % 2 ? HEAD + 4 * MESH + 40 : g.count)] = (uint8_t)dice();
        if (!omk4_proto_model_parse(bad, g.count, &m)) continue;
        model_look(&m);
        omk4_gold_model_free(&m);
    }
}

/* ---- the program ------------------------------------------------------------------------------------------------------------- */

#define PROGRAM "MK4S4FL.elf"
enum { ELF_HEAD = 52, ELF_PART = 32, LISTS_AT = ELF_HEAD + 3 * ELF_PART, LISTS = 64, OFFSET = 0x1234, ELF_BYTES = LISTS_AT + LISTS };
static void elf_make(uint8_t elf[ELF_BYTES])
{
    static const uint32_t part[3][3] = {{LISTS_AT, 0x8C010000, 16}, {LISTS_AT, OMK4_PROTO_LISTS + OFFSET, LISTS}, {LISTS_AT, OMK4_PROTO_LISTS_END, 16}};
    memset(elf, 0, ELF_BYTES);
    memcpy(elf, "\177ELF", 4);
    put32(elf + 28, ELF_HEAD);
    put16(elf + 44, 3);
    for (uint32_t i = 0; i < 3; i++) {
        uint8_t *p = elf + ELF_HEAD + i * ELF_PART;
        put32(p, 1);
        put32(p + 4, part[i][0]);
        put32(p + 8, part[i][1]);
        put32(p + 16, part[i][2]);
    }
    for (uint32_t i = 0; i < LISTS; i++) elf[LISTS_AT + i] = (uint8_t)(i + 1);
}
static void test_program(void)
{
    static Geo g;
    uint8_t elf[ELF_BYTES];
    const char *why = "";
    elf_make(elf);
    file_make(PROGRAM, elf, sizeof elf);
    CHECK(!omk4_proto_open(folder(), &why) && why && strstr(why, "another prototype"));     /* it is not that one */
    CHECK(!omk4_proto_open(path_of(PROGRAM), &why) && why && strstr(why, "another prototype"));
    CHECK(!omk4_proto_open_any(path_of("nothing_like_this.elf"), &why) && why && strstr(why, "MK4S4FL.elf"));
    CHECK(!omk4_proto_open_any(NULL, &why) && !omk4_proto_open_any("", NULL));
    Omk4Proto *p = omk4_proto_open_any(path_of(PROGRAM), &why);
    CHECK(p && !why);
    omk4_proto_close(p);
    p = omk4_proto_open_any(folder(), &why);
    CHECK(p && !why);
    if (!p) return;
    size_t bytes = 0;
    const uint8_t *lists = omk4_proto_lists(p, &bytes);
    CHECK(lists && bytes == OMK4_PROTO_LISTS_END - OMK4_PROTO_LISTS && !memcmp(lists + OFFSET, elf + LISTS_AT, LISTS));
    CHECK(!lists[OFFSET - 1] && !lists[OFFSET + LISTS] && !lists[0] && !lists[bytes - 1]);

    Omk4GoldModel m;
    model_put(&g);
    file_make("TEST.GEO", g.bytes, g.count);
    CHECK(omk4_proto_model_read(p, "TEST", &m) && m.meshes == 4);
    omk4_gold_model_free(&m);
    CHECK(!omk4_proto_model_read(p, "TOAST", &m) && !m.mesh && !omk4_proto_model_read(p, "HELL_GEO", &m) && !omk4_proto_model_read(NULL, "TEST", &m));

    /* The rocks of Wind World are its meshes 6 and 7, and get a page of the forest instead of page 0. */
    static const uint32_t strip[1][3] = {{0, 1, 0}}, other[1][3] = {{0, 1, 1}};
    geo_begin(&g, 9);
    for (uint32_t i = 0; i < 9; i++) mesh_put(&g, i, 1, 1, i == 7 ? other : strip);
    pages_put(&g, 2);
    file_make("WIND_GEO.GEO", g.bytes, g.count);
    CHECK(omk4_proto_model_read(p, "WIND_GEO", &m) && m.meshes == 9 && m.corner[3 * 6].u == m.corner[0].u);       /* there is no forest */
    omk4_gold_model_free(&m);
    geo_begin(&g, 1);
    mesh_put(&g, 0, 1, 1, strip);
    pages_put(&g, 3);
    file_make("FOREST_G.GEO", g.bytes, g.count);
    CHECK(omk4_proto_model_read(p, "WIND_GEO", &m) && m.meshes == 9 && m.pages == 1);
    if (m.meshes == 9) {
        const Omk4GoldPage *page = &m.page[0];
        const uint32_t first = (uint32_t)(m.corner[0].u * (float)page->width) - 64, rock = (uint32_t)(m.corner[3 * 6].u * (float)page->width) - 64;
        CHECK(is_colour(texel(page, first, 8), own_colour(0), 255) && is_colour(texel(page, rock, 8), own_colour(2), 255));
        CHECK(m.corner[3 * 5].u == m.corner[0].u && m.corner[3 * 8].u == m.corner[0].u && m.corner[3 * 7].u != m.corner[3 * 6].u);
    }
    omk4_gold_model_free(&m);
    omk4_proto_close(p);

    for (int i = 0; i < 400; i++) {                                             /* a damaged program does no harm */
        uint8_t bad[ELF_BYTES];
        memcpy(bad, elf, sizeof bad);
        for (uint32_t k = dice() % 3; k < 3; k++) bad[dice() % LISTS_AT] = (uint8_t)dice();
        file_make(PROGRAM, bad, dice() % 4 ? sizeof bad : dice() % sizeof bad);
        omk4_proto_close(omk4_proto_open_any(folder(), &why));
    }
    file_make(PROGRAM, elf, sizeof elf);
}

/* ---- hell -------------------------------------------------------------------------------------------------------------------- */

static void minus(float to[3], const float a[3], const float b[3]) { for (int k = 0; k < 3; k++) to[k] = a[k] - b[k]; }
static float dot(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static void cross(float to[3], const float a[3], const float b[3])
{
    for (int k = 0; k < 3; k++) to[k] = a[(k + 1) % 3] * b[(k + 2) % 3] - a[(k + 2) % 3] * b[(k + 1) % 3];
}
static bool is_met(const Omk4HellTriangle *t, const float from[3], const float way[3])
{
    float side[2][3], across[3], to[3], other[3];
    minus(side[0], t->place[1], t->place[0]);
    minus(side[1], t->place[2], t->place[0]);
    cross(across, way, side[1]);
    const float all = dot(side[0], across);
    if (fabsf(all) < 1e-9f) return false;
    minus(to, from, t->place[0]);
    const float u = dot(to, across) / all;
    cross(other, to, side[0]);
    const float v = dot(way, other) / all;
    return u >= -1e-4f && v >= -1e-4f && u + v <= 1.0002f && dot(side[1], other) / all > 0;
}
static void test_hell(void)
{
    enum { DIRECTIONS = 4000 };
    static const Omk4HellTile tiles[OMK4_HELL_PICTURES] = {{0, 10, 20, 30, 40}, {1, 10, 20, 30, 40}, {2, 0, 0, 255, 255}, {3, 1, 2, 3, 4}, {4, 9, 7, 5, 3}};
    static const float eyes[3] = {0.5f, -1.7f, -0.25f};
    static Omk4HellTriangle t[OMK4_HELL_MOST];
    const uint32_t count = omk4_hell_triangles(tiles, t);
    uint32_t meshes[OMK4_HELL_MESHES] = {0, 0, 0};
    CHECK(count > 100 && count < OMK4_HELL_MOST);
    for (uint32_t i = 0; i < count; i++) {
        CHECK(t[i].mesh < OMK4_HELL_MESHES && (!i || t[i].mesh >= t[i - 1].mesh) && t[i].page < OMK4_HELL_PICTURES);
        meshes[t[i].mesh % OMK4_HELL_MESHES]++;
        const Omk4HellTile *on = &tiles[t[i].page % OMK4_HELL_PICTURES];
        for (int j = 0; j < 3; j++) {
            const float u = (t[i].uv[j][0] - on->left) / (on->right - on->left), v = (t[i].uv[j][1] - on->top) / (on->bottom - on->top);
            CHECK(u > -1e-3f && u < 1.001f && v > -1e-3f && v < 1.001f);
            CHECK(t[i].mesh < 2 ? t[i].place[j][1] == 0.0f : t[i].place[j][1] <= 0.0f);
        }
        float side[2][3], out[3], to[3];
        minus(side[0], t[i].place[1], t[i].place[0]);
        minus(side[1], t[i].place[2], t[i].place[0]);
        cross(out, side[0], side[1]);
        minus(to, t[i].place[0], eyes);
        CHECK(dot(out, to) >= 0.0f);                                            /* clockwise */
    }
    CHECK(meshes[1] == 64 && meshes[2] == 64);
    for (int i = 0; i < DIRECTIONS; i++) {                                      /* from the middle there is no gap, up to the edge of the wall */
        const float round = chance(0, 6.2831853f), way[3] = {sinf(round), chance(-0.2f, 3.0f), cosf(round)};
        uint32_t met = 0;
        for (uint32_t k = 0; k < count; k++) met += is_met(&t[k], eyes, way);
        CHECK(met > 0);
    }

    /* As a file for the PC version: three meshes, and the pages of the file it is made of. */
    static Geo g;
    size_t bytes = 0;
    geo_begin(&g, 0);
    pages_put(&g, 3);
    uint8_t *made = omk4_hell_geo(g.bytes, g.count, false, &bytes);
    Omk4GeoAsset pc;
    CHECK(made && omk4_geo_decode(made, bytes, "hell", &pc) == OMK4_OK);
    if (made) {
        CHECK(pc.tex_count == 3 && pc.submesh_count == OMK4_HELL_MESHES);
        uint32_t at = 0;
        for (uint32_t i = 0; i < pc.submesh_count && i < OMK4_HELL_MESHES; i++) {
            CHECK(pc.submeshes[i].triangle_count == meshes[i] && pc.submeshes[i].block_type == (i < 2 ? 0x40 : 0));                    /* two are ground */
            for (uint32_t k = 0; k < pc.submeshes[i].vertex_count && at + k / 3 < count; k++) {
                const Omk4GeoVertex *v = &pc.submeshes[i].vertices[k];
                const float *place = t[at + k / 3].place[k % 3];                /* 256 to a unit */
                CHECK(v->px == 256 * place[0] && v->py == 256 * place[1] && v->pz == 256 * place[2]);
            }
            at += pc.submeshes[i].triangle_count;
        }
        omk4_geo_free(&pc);
    }
    free(made);
    CHECK(!omk4_hell_geo(g.bytes, g.count, true, &bytes) && !bytes);            /* the prototype's has seven pages */
    CHECK(!omk4_hell_geo(NULL, 0, false, &bytes) && !omk4_hell_geo(g.bytes, g.count, false, NULL));
    for (size_t n = 0; n < HEAD + 4; n++) CHECK(!omk4_hell_geo(g.bytes, n, false, &bytes));

    /* And for the prototype. */
    geo_begin(&g, 0);
    pages_put(&g, 7);
    file_make("ENDINGS_.GEO", g.bytes, g.count);
    Omk4Proto *p = omk4_proto_open_any(folder(), NULL);
    Omk4GoldModel m;
    CHECK(p && omk4_proto_model_read(p, "HELL_GEO", &m) && m.meshes == OMK4_HELL_MESHES && m.indices == 3 * count);
    if (p && m.indices == 3 * count) {
        for (uint32_t i = 0; i < count; i++) {
            static const int order[3] = {0, 2, 1};                              /* the reader begins with another corner, and goes the other way */
            for (int j = 0; j < 3; j++) CHECK(!memcmp(m.corner[m.index[3 * i + (uint32_t)j]].place, t[i].place[order[j]], sizeof t[i].place[0]));
        }
        omk4_gold_model_free(&m);
    }
    omk4_proto_close(p);
    CHECK(!omk4_hell_geo(g.bytes, g.count, false, &bytes));
}

/* What the 1998 game gets out of an archive with two files: its own, a cliff that is ground, and hell. */
static void test_files(void)
{
#define FOLDER "c:\\source\\mk4\\win\\geogfx\\"
    static const char *const names[2] = {FOLDER "endings_.geo", FOLDER "cliff_ge.geo"};
    static Geo g;
    static uint8_t data[OMK4_FSYS_HEADER_SIZE + 2 * sizeof g.bytes];
    geo_begin(&g, 0);
    pages_put(&g, 3);
    const int first = omk4_fsys_hash_name(names[0]) > omk4_fsys_hash_name(names[1]);          /* they are in order */
    for (int i = 0; i < 2; i++) {
        const uint32_t at = OMK4_FSYS_HEADER_SIZE + (uint32_t)i * (uint32_t)g.count;
        put32(data + 12 * i, omk4_fsys_hash_name(names[i ^ first]));
        put32(data + 12 * i + 4, at);
        put32(data + 12 * i + 8, (uint32_t)g.count);
        memcpy(data + at, g.bytes, g.count);
    }
    file_make("FILESYS.DAT", data, OMK4_FSYS_HEADER_SIZE + 2 * g.count);
    Omk4FsysArchive archive;
    CHECK(omk4_fsys_open(&archive, path_of("FILESYS.DAT")) == OMK4_OK);
    size_t bytes = 0;
    uint8_t *file = omk4_lost_file(&archive, names[0], &bytes);
    CHECK(file && bytes == g.count && !memcmp(file, g.bytes, bytes));
    free(file);
    file = omk4_lost_file(&archive, names[1], &bytes);
    CHECK(file && bytes == g.count && file[12] == (g.bytes[12] | 0x40));
    if (file) file[12] = g.bytes[12];
    CHECK(file && !memcmp(file, g.bytes, bytes));
    free(file);
    size_t hells = 0;
    uint8_t *hell = omk4_hell_geo(g.bytes, g.count, false, &hells);
    file = omk4_lost_file(&archive, FOLDER "hell_geo.geo", &bytes);
    CHECK(file && hell && bytes == hells && !memcmp(file, hell, bytes));
    free(file);
    free(hell);
    CHECK(!omk4_lost_file(&archive, FOLDER "heaven.geo", &bytes) && !bytes && !omk4_lost_file(&archive, "c:\\hell_geo.geo", &bytes) && !bytes);
    omk4_fsys_close(&archive);
#undef FOLDER
}

/* ---- the player's own copy ------------------------------------------------------------------------------------------------------ */

static void test_own(const char *path)
{
    static const char *const names[] = {"LAIR_GEO", "WELL_GEO", "ELDER_GE", "TOMB_GEO", "WIND_GEO", "SNAKE_GE", "SHAOLIN_",
                                        "FOREST_G", "PRISON_G", "ICE_PIT_", "SKULL_GE", "HELL_GEO"};
    const char *why = NULL;
    Omk4Proto *p = omk4_proto_open(path, &why);
    CHECK(p != NULL);
    if (!p) printf("%s: %s\n", path, why);
    for (size_t i = 0; p && i < sizeof names / sizeof *names; i++) {
        Omk4GoldModel m;
        CHECK(omk4_proto_model_read(p, names[i], &m));
        printf("%s: %u meshes, %u triangles, %u pages\n", names[i], (unsigned)m.meshes, (unsigned)m.indices / 3, (unsigned)m.pages);
        CHECK(m.meshes && m.indices > 300 && m.pages);
        model_look(&m);
        omk4_gold_model_free(&m);
    }
    omk4_proto_close(p);
}

int main(void)
{
    test_model();
    test_program();
    test_hell();
    test_files();
    const char *own = getenv("OPENMK4_PROTOTYPE");
    if (own && *own) test_own(own);
    static const char *const made[] = {PROGRAM, "TEST.GEO", "WIND_GEO.GEO", "FOREST_G.GEO", "ENDINGS_.GEO", "FILESYS.DAT"};
    for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove(path_of(made[i]));
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
