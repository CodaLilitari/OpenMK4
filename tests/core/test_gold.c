/*
 * OpenMK4 - Tests of the reader for Mortal Kombat Gold's disc and models.
 *
 * The discs and models here are made up, with files of a few bytes. If OPENMK4_GOLD_DISC names the player's own (an image or a folder), all
 * models on it are read, too.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_gold.h"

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
    static uint32_t state = 0x1999;
    state ^= state << 13;
    state ^= state >> 17;
    return state ^= state << 5;
}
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

enum { STRIP = 5, GEO_BYTES = 32 + 3 * 32 + 3 * 32 + (STRIP + 3 + STRIP) * 32, IMG_BYTES = 32 + 32 + 2 * 8 * 4 };

/* A strip in a zigzag. Its first triangle goes one way round, or the other. */
static uint8_t *strip_make(uint8_t *at, uint32_t corners, uint32_t page, uint32_t round, uint32_t mode)
{
    at[0] = (uint8_t)page;
    at[4] = (uint8_t)round;
    put16(at + 6, corners);
    at[10] = (uint8_t)mode;
    at += 32;
    for (uint32_t i = 0; i < corners; i++, at += 32) {
        const float place[3] = {(float)(i / 2), (float)((i ^ round) & 1), 3.0f};
        for (size_t k = 0; k < 3; k++) {
            put_real(at + 4 * k, k == 2 ? -1.0f : 0.0f);
            put_real(at + 12 + 4 * k, place[k]);
        }
        put_real(at + 24, 0.25f);
        put_real(at + 28, 0.75f);
    }
    return at;
}
static void geo_make(uint8_t geo[GEO_BYTES])
{
    memset(geo, 0, GEO_BYTES);
    memcpy(geo, "0.1v", 4);
    put32(geo + 4, GEO_BYTES);
    put32(geo + 8, 3);
    uint8_t *mesh = geo + 32, *strips = mesh + 3 * 32, *at = strips;
    mesh[0] = 1;
    put16(mesh + 2, 2);
    put32(mesh + 4, (uint32_t)(at - (mesh + 4)));
    at = strip_make(at, STRIP, 0, 0, OMK4_GOLD_SOLID);
    at = strip_make(at, 3, 0, 1, OMK4_GOLD_SOLID);
    mesh += 32;
    mesh[0] = 0x80;                                                             /* a flat picture */
    put16(mesh + 2, 9);
    mesh += 32;
    put16(mesh + 2, 1);
    put32(mesh + 4, (uint32_t)(at - (mesh + 4)));
    at = strip_make(at, STRIP, 1, 1, OMK4_GOLD_ADDED);
    CHECK(at == geo + GEO_BYTES);
}
static void img_make(uint8_t img[IMG_BYTES])
{
    memset(img, 0, IMG_BYTES);
    memcpy(img, "0.1v", 4);
    put32(img + 8, 1);
    put16(img + 32, 8);
    put16(img + 34, 4);
    put16(img + 64, 0x8000 | 31 << 10 | 16 << 5 | 1);                           /* one texel, and nothing in all the others */
}
static void test_model(void)
{
    uint8_t geo[GEO_BYTES], img[IMG_BYTES];
    Omk4GoldModel m;
    geo_make(geo);
    img_make(img);
    CHECK(omk4_gold_model_parse(geo, sizeof geo, img, sizeof img, &m));
    CHECK(m.meshes == 3 && m.corners == 13 && m.indices == 3 * (3 + 1 + 3) && m.pages == 1);
    CHECK(m.runs == 2);                                                         /* two strips with the same page and mode are one */
    CHECK(!m.mesh[0].flat && m.mesh[0].kind == 1 && m.mesh[0].runs == 1 && m.run[0].count == 3 * 4 && m.run[0].mode == OMK4_GOLD_SOLID);
    CHECK(m.mesh[1].flat && m.mesh[1].runs == 0);
    CHECK(m.mesh[2].first_run == 1 && m.run[1].first == 12 && m.run[1].count == 9 && m.run[1].page == 1 && m.run[1].mode == OMK4_GOLD_ADDED);
    for (uint32_t i = 0; i + 2 < m.indices; i += 3) {                           /* every triangle is the same way round */
        const float *a = m.corner[m.index[i]].place, *b = m.corner[m.index[i + 1]].place, *c = m.corner[m.index[i + 2]].place;
        CHECK((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]) > 0.0f);
    }
    CHECK(fabsf(m.corner[1].place[1] - 1.0f) < 1e-6f && fabsf(m.corner[1].normal[2] + 1.0f) < 1e-6f && fabsf(m.corner[1].v - 0.75f) < 1e-6f);

    const Omk4GoldPage *p = &m.page[0];
    CHECK(p->width == 8 && p->height == 4);
    CHECK(p->rgba[0] == 255 && p->rgba[1] == (16 << 3 | 16 >> 2) && p->rgba[2] == 8 && p->rgba[3] == 255);
    CHECK(p->rgba[4 * 4 + 0] == 255 && p->rgba[4 * 4 + 3] == 0);                /* its colour goes on for four texels, */
    CHECK(p->rgba[4 * 5 + 0] == 0 && p->rgba[4 * 5 + 3] == 0);                  /* and no farther */
    omk4_gold_model_free(&m);
    CHECK(!m.mesh && !m.page[0].rgba && !m.meshes);

    for (size_t n = 0; n < sizeof geo; n++) CHECK(!omk4_gold_model_parse(geo, n, img, sizeof img, &m) && !m.corner);
    for (size_t n = 0; n < sizeof img; n++) CHECK(!omk4_gold_model_parse(geo, sizeof geo, img, n, &m) && !m.corner);
    CHECK(!omk4_gold_model_parse(NULL, 0, img, sizeof img, &m) && !omk4_gold_model_parse(geo, sizeof geo, NULL, 0, &m));

    for (int i = 0; i < 20000; i++) {                                           /* damaged ones do no harm */
        uint8_t bad_geo[GEO_BYTES], bad_img[IMG_BYTES];
        memcpy(bad_geo, geo, sizeof geo);
        memcpy(bad_img, img, sizeof img);
        for (uint32_t k = dice() % 4; k < 4; k++) {
            if (dice() % 3) bad_geo[dice() % 200] = (uint8_t)dice();
            else bad_img[dice() % 40] = (uint8_t)dice();
        }
        if (!omk4_gold_model_parse(bad_geo, sizeof bad_geo, bad_img, sizeof bad_img, &m)) continue;
        for (uint32_t k = 0; k < m.indices; k++) if (m.index[k] >= m.corners) CHECK(!"an index without a corner");
        for (uint32_t k = 0; k < m.meshes; k++) if (m.mesh[k].first_run + m.mesh[k].runs > m.runs) CHECK(!"a mesh without its runs");
        omk4_gold_model_free(&m);
    }
}

/* ---- discs ------------------------------------------------------------------------------------------------------------------- */

enum { SECTOR = 2048, AREA = 45000, SECTORS = 24, DIRECTORY = 18, PROGRAM = 19, GEO = 20, IMG = 21, LONG = 22, LONG_BYTES = SECTOR + 100 };
static uint8_t area[SECTORS * SECTOR];                                          /* the third track */
static uint8_t *sector(int i) { return area + (size_t)i * SECTOR; }

static void entry_make(uint8_t **at, const char *name, uint32_t where, uint32_t bytes, uint32_t flags)
{
    size_t length = strlen(name), all = (33 + length + 1) & ~(size_t)1;
    uint8_t *e = *at;
    e[0] = (uint8_t)all;
    put32(e + 2, AREA + where);
    put32(e + 10, bytes);
    e[25] = (uint8_t)flags;
    e[32] = (uint8_t)length;
    memcpy(e + 33, name, length);
    *at += all;
}
static void area_make(void)
{
    memset(area, 0, sizeof area);
    memcpy(sector(16), "\1CD001\1", 7);
    uint8_t *root = sector(16) + 156, *at = sector(DIRECTORY);
    entry_make(&root, "X", DIRECTORY, SECTOR, 2);
    entry_make(&at, "X", DIRECTORY, SECTOR, 2);
    entry_make(&at, "Y", DIRECTORY, SECTOR, 2);
    entry_make(&at, "1ST_READ.BIN;1", PROGRAM, 11, 0);
    entry_make(&at, "TEST.GEO;1", GEO, GEO_BYTES, 0);
    entry_make(&at, "TEST.IMG;1", IMG, IMG_BYTES, 0);
    entry_make(&at, "LONG.;1", LONG, LONG_BYTES, 0);
    memcpy(sector(PROGRAM), "no program.", 11);
    geo_make(sector(GEO));
    img_make(sector(IMG));
    for (int i = 0; i < LONG_BYTES; i++) sector(LONG)[i] = (uint8_t)(i * 7);
}
/* A sector as it is on the disc: 16 bytes before it, and 288 behind. */
static void raw_make(uint8_t raw[2352], const uint8_t *data)
{
    memset(raw, 0xEE, 2352);
    memcpy(raw + 16, data, SECTOR);
}

/* What there is to say about a disc that has the files from above. */
static void disc_look(const char *path)
{
    const char *why = "";
    CHECK(!omk4_gold_open(path, &why) && why && strstr(why, "V1.006"));         /* it is not the game */
    Omk4GoldDisc *d = omk4_gold_open_any(path, &why);
    CHECK(d != NULL);
    if (!d) {
        printf("%s: %s\n", path, why);
        return;
    }
    CHECK(why == NULL);
    size_t bytes = 0;
    const uint8_t *program = omk4_gold_program(d, &bytes);
    CHECK(program && bytes == 11 && !memcmp(program, "no program.", 11));
    uint8_t *data = omk4_gold_read(d, "long", &bytes);                          /* more than one sector */
    CHECK(data && bytes == LONG_BYTES && !memcmp(data, sector(LONG), LONG_BYTES));
    free(data);
    CHECK(!omk4_gold_read(d, "LON", &bytes) && !bytes && !omk4_gold_read(d, "LONGER", NULL));
    Omk4GoldModel m;
    CHECK(omk4_gold_model_read(d, "TEST", &m) && m.meshes == 3 && m.pages == 1);
    omk4_gold_model_free(&m);
    CHECK(!omk4_gold_model_read(d, "TOAST", &m) && !m.mesh);
    omk4_gold_close(d);
}

static void test_gdi(void)
{
    static uint8_t raw[3 + SECTORS][2352];
    const char *why = NULL;
    file_make("omk4 gold.bin", area, sizeof area);                              /* only the files' bytes, and a space in the name */
    const char *cooked = "3\r\n1 0 4 2352 omk4gold1.bin 0\r\n2 600 0 2352 omk4gold2.raw 0\r\n3 45000 4 2048 \"omk4 gold.bin\" 0\r\n";
    file_make("omk4gold1.bin", raw, 2 * sizeof raw[0]);
    file_make("omk4goldA.gdi", cooked, strlen(cooked));                         /* the music is not there, and need not be */
    disc_look(path_of("omk4goldA.gdi"));

    for (int i = 0; i < SECTORS; i++) raw_make(raw[3 + i], sector(i));            /* whole sectors, which begin somewhere in the file */
    file_make("omk4gold3.bin", raw, sizeof raw);
    const char *whole = "2\n1 0 4 2352 omk4gold1.bin 0\n\n  2 45000 4 2352 omk4gold3.bin 7056\n";
    file_make("omk4goldB.GDI", whole, strlen(whole));
    disc_look(path_of("omk4goldB.GDI"));

    static const char *const bad[] = {
        "", "0\n", "x\n", "100\n", "2\n1 0 4 2352 omk4gold1.bin 0\n", "1\n1 45000 4 2352 omk4gold3.bin 7056\n2 60000 0 2352 a 0\n",
        "1\n1 45000 4 2352 nothing_like_this.bin 0\n", "1\n1 45000 4 2000 omk4gold3.bin 0\n", "1\n1 45000 4 2352 \"omk4gold3.bin 0\n",
        "1\n1 45000 4 2352 omk4gold3.bin\n", "1\n1 45000 4 2352 omk4gold3.bin 0 0\n", "1\n1 99999999999 4 2352 omk4gold3.bin 0\n",
        "2\n1 0 4 2352 omk4gold3.bin 0\n2 5 4 2352 omk4gold3.bin 0\n", "1\n1 0 4 2352 omk4gold3.bin 7056\n"};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
        file_make("omk4goldC.gdi", bad[i], strlen(bad[i]));
        why = NULL;
        CHECK(!omk4_gold_open_any(path_of("omk4goldC.gdi"), &why) && why);
    }
    CHECK(!omk4_gold_open_any(path_of("nothing_like_this.gdi"), &why) && why);
    CHECK(!omk4_gold_open_any(NULL, &why) && !omk4_gold_open_any("", NULL));
}

/* An image that holds nothing but the third track, not compressed. What the map says nothing about is empty. */
static void big32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static void test_chd(void)
{
    enum { FRAME = 2448, TOGETHER = 8, HUNK = FRAME * TOGETHER, HEAD = 124, FRAMES = AREA + 8 + SECTORS, HUNKS = FRAMES / TOGETHER, STORED = SECTORS / TOGETHER + 1 };
    static uint8_t file[4 * HUNK + STORED * HUNK];
    static const char *const tracks[] = {"TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:601 PAD:0", "TYPE:AUDIO SUBTYPE:NONE FRAMES:44399 PAD:0",
                                         "TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:24 PAD:0"};
    memset(file, 0, sizeof file);
    memcpy(file, "MComprHD", 8);
    big32(file + 8, HEAD);
    big32(file + 12, 5);
    big32(file + 36, HUNKS * HUNK);                                             /* the upper half of each of these is 0 */
    big32(file + 44, 1024);
    big32(file + 52, HEAD);
    big32(file + 56, HUNK);
    big32(file + 60, FRAME);
    uint32_t at = HEAD;
    for (uint32_t i = 0; i < 3; i++) {
        char text[128];
        int n = snprintf(text, sizeof text, "TRACK:%u %s PREGAP:0 PGTYPE:MODE1 PGSUB:NONE POSTGAP:0", (unsigned)i + 1, tracks[i]) + 1;
        memcpy(file + at, "CHGD", 4);
        big32(file + at + 4, (uint32_t)n);
        big32(file + at + 12, i < 2 ? at + 16 + (uint32_t)n : 0);
        memcpy(file + at + 16, text, (size_t)n);
        at += 16 + (uint32_t)n;
    }
    CHECK(at <= 1024 && 1024 + 4 * HUNKS <= 4 * HUNK);
    /* A multiple of four frames is kept of each track: 601 and 3 more, 44,399 and one more. So the third begins at 45,004. */
    uint32_t first = AREA + 4;
    for (uint32_t i = 0; i < SECTORS; i++) {
        uint32_t frame = first + i, hunk = frame / TOGETHER, stored = 4 + hunk - first / TOGETHER;
        big32(file + 1024 + 4 * hunk, stored);
        raw_make(file + stored * HUNK + frame % TOGETHER * FRAME, sector((int)i));
    }
    file_make("omk4gold.chd", file, sizeof file);
    const char *why = NULL;
    Omk4GoldDisc *d = omk4_gold_open_any(path_of("omk4gold.chd"), &why);
    CHECK(d != NULL);
    if (!d) printf("%s\n", why);
    omk4_gold_close(d);
    disc_look(path_of("omk4gold.chd"));

    for (size_t n = 0; n < 1024; n += 7) {                                      /* the end is missing, or a byte is wrong */
        file_make("omk4goldD.chd", file, n);
        CHECK(!omk4_gold_open_any(path_of("omk4goldD.chd"), &why));
        uint8_t kept = file[n];
        file[n] = (uint8_t)dice();
        file_make("omk4goldD.chd", file, sizeof file);
        file[n] = kept;
        omk4_gold_close(omk4_gold_open_any(path_of("omk4goldD.chd"), &why));
    }
}

/* ---- the player's own ---------------------------------------------------------------------------------------------------------- */

static void test_own(const char *path)
{
    static const char *const names[] = {
        "SC_GEO", "SZ_GEO", "LK_GEO", "KL_GEO", "RA_GEO", "RE_GEO", "JX_GEO", "JC_GEO", "TA_GEO", "SH_GEO", "QC_GEO", "GO_GEO", "WELL_GEO", "WIND_GEO",
        "TOMB_GEO", "FOREST_G", "WEAPON_G"};
    const char *why = NULL;
    Omk4GoldDisc *d = omk4_gold_open(path, &why);
    CHECK(d != NULL);
    if (!d) {
        printf("%s: %s\n", path, why);
        return;
    }
    int found = 0;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
        Omk4GoldModel m;
        if (!omk4_gold_model_read(d, names[i], &m)) continue;
        found++;
        CHECK(m.meshes && m.indices && m.pages);
        omk4_gold_model_free(&m);
    }
    printf("%s: %d models read\n", path, found);
    CHECK(found == (int)(sizeof names / sizeof *names));
    omk4_gold_close(d);
}

int main(void)
{
    area_make();
    test_model();
    test_gdi();
    test_chd();
    const char *own = getenv("OPENMK4_GOLD_DISC");
    if (own && *own) test_own(own);
    static const char *const made[] = {"omk4 gold.bin", "omk4gold1.bin", "omk4gold3.bin", "omk4goldA.gdi", "omk4goldB.GDI", "omk4goldC.gdi", "omk4gold.chd", "omk4goldD.chd"};
    for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove(path_of(made[i]));
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
