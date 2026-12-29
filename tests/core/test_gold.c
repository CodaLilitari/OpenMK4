/*
 * OpenMK4 - Tests of the reader for Mortal Kombat Gold's disc and models.
 *
 * The discs and models here are made up, with files of a few bytes. If OPENMK4_GOLD_DISC names the player's own (an image or a folder), all
 * models on it are read, too.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_gold.h"
#include "omk4_gold_film.h"
#include "omk4_gold_ours.h"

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

enum { STRIP = 5, GEO_BYTES = 32 + 3 * 32 + 4 * 32 + (STRIP + 3 + 4 + STRIP) * 32, IMG_BYTES = 32 + 32 + 2 * 8 * 4 };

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
    mesh[0] = 0x80;                                                             /* a flat picture: 512 to 1, so 2 wide and 1 high, at 3, -1 */
    put16(mesh + 4, 1024);
    put16(mesh + 6, 512);
    put16(mesh + 8, 1536);
    put16(mesh + 10, (uint32_t)-512);
    put32(mesh + 12, (uint32_t)(at - (mesh + 12)));
    at = strip_make(at, 4, 1, 0, 4);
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
    CHECK(m.meshes == 3 && m.corners == 17 && m.indices == 3 * (3 + 1 + 2 + 3) && m.pages == 1);
    CHECK(m.runs == 3);                                                         /* two strips with the same page and mode are one */
    CHECK(!m.mesh[0].flat && m.mesh[0].kind == 1 && m.mesh[0].runs == 1 && m.run[0].count == 3 * 4 && m.run[0].mode == OMK4_GOLD_SOLID);
    CHECK(m.mesh[1].flat && m.mesh[1].runs == 1 && m.run[1].first == 12 && m.run[1].count == 6 && m.run[1].page == 1 && m.run[1].mode == OMK4_GOLD_DARKENS);
    CHECK(m.mesh[2].first_run == 2 && m.run[2].first == 18 && m.run[2].count == 9 && m.run[2].page == 1 && m.run[2].mode == OMK4_GOLD_ADDED);
    float left = 9, right = -9, top = 9, bottom = -9;                           /* its four corners come after the 5 and 3 of the first mesh */
    for (uint32_t i = 8; i < 12; i++) {
        const float *at = m.corner[i].place;
        left = at[0] < left ? at[0] : left;
        right = at[0] > right ? at[0] : right;
        top = at[1] < top ? at[1] : top;
        bottom = at[1] > bottom ? at[1] : bottom;
    }
    CHECK(left == 3.0f && right == 5.0f && top == -1.0f && bottom == 0.0f);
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

/* ---- sounds ----------------------------------------------------------------------------------------------------------------- */

enum { BANK_BYTES = 4 + 2 * 44 + 4 };
static struct { int sounds; uint32_t number[2], samples[2], rate[2]; int16_t first[2][4]; } heard;
static void sound_met(void *user, uint32_t number, const Omk4PcmBuffer *sound)
{
    CHECK(user == &heard && sound->samples && sound->channels == 1);
    if (heard.sounds < 2) {
        heard.number[heard.sounds] = number;
        heard.samples[heard.sounds] = sound->frame_count;
        heard.rate[heard.sounds] = sound->sample_rate;
        for (uint32_t i = 0; i < 4 && i < sound->frame_count; i++) heard.first[heard.sounds][i] = sound->samples[i];
    }
    heard.sounds++;
}
static void test_bank(void)
{
    static const uint32_t numbers[2] = {1420, 7};
    uint8_t kat[BANK_BYTES] = {0};
    put32(kat, 2);
    for (uint32_t i = 0; i < 2; i++) {
        uint8_t *entry = kat + 4 + 44 * i;
        put32(entry + 4, 4 + 2 * 44 + 2 * i);                                   /* where, how long, how fast, and which kind */
        put32(entry + 8, 2);
        put32(entry + 12, i ? 11025 : 22050);
        put32(entry + 20, 4);
    }
    memcpy(kat + 4 + 2 * 44, "\x00\x80\x07\x00", 4);
    CHECK(omk4_gold_bank_parse(kat, sizeof kat, numbers, 2, sound_met, &heard) && heard.sounds == 2);
    CHECK(heard.number[0] == 1420 && heard.number[1] == 7 && heard.samples[0] == 4 && heard.rate[0] == 22050 && heard.rate[1] == 11025);
    static const int16_t first[4] = {15, 30, 45, 30};                           /* an eighth of 127 up, or down */
    CHECK(!memcmp(heard.first[0], first, sizeof first));
    CHECK(heard.first[1][0] == 127 * 15 / 8 && heard.first[1][1] == 127 * 15 / 8 + 127 * 614 / 256 / 8);                    /* the steps grow */
    CHECK(omk4_gold_bank_parse(kat, sizeof kat, numbers, 1, sound_met, &heard) && heard.sounds == 3);                       /* one has no number */
    for (size_t n = 0; n < sizeof kat; n++) CHECK(!omk4_gold_bank_parse(kat, n, numbers, 2, sound_met, &heard));
    for (int i = 0; i < 20000; i++) {
        uint8_t bad[BANK_BYTES];
        memcpy(bad, kat, sizeof kat);
        for (uint32_t k = dice() % 3; k < 3; k++) bad[dice() % sizeof bad] = (uint8_t)dice();
        (void)omk4_gold_bank_parse(bad, sizeof bad, numbers, 2, sound_met, &heard);
    }
}

/* ---- a film ------------------------------------------------------------------------------------------------------------------ */

/* Two pictures. The first has lines of 16 points, each a bit brighter than the one above it, and the second is the same again. What is heard
 * goes up on the left and down on the right for 40 samples. */
enum { FILM_SECTORS = 4, FILM_BYTES = FILM_SECTORS * 2048 - 700, LINES = OMK4_GOLD_FILM_HEIGHT / 16, HEARD = 40 };
struct bits { uint8_t *to; size_t at; };                                        /* counted in bits */
static void bits_put(struct bits *b, uint32_t value, int count)
{
    while (count--) {
        if (value >> count & 1) b->to[b->at / 8] |= (uint8_t)(0x80 >> (b->at & 7));
        b->at++;
    }
}
static void unit_begins(struct bits *b, uint32_t code)
{
    b->at = (b->at + 7) & ~(size_t)7;
    bits_put(b, 0x100 | code, 32);
}
static size_t video_make(uint8_t *to)
{
    struct bits b = {to, 0};
    unit_begins(&b, 0xB3);
    bits_put(&b, OMK4_GOLD_FILM_WIDTH, 12);
    bits_put(&b, OMK4_GOLD_FILM_HEIGHT, 12);
    bits_put(&b, 1 << 4 | 5, 8);                                                /* 30 a second */
    bits_put(&b, 0, 18);
    bits_put(&b, 1, 1);
    bits_put(&b, 0, 11 + 2);
    for (uint32_t second = 0; second < 2; second++) {
        unit_begins(&b, 0);
        bits_put(&b, second, 10);
        bits_put(&b, 1 + second, 3);
        bits_put(&b, 0, 16);
        if (second) bits_put(&b, 1, 4);
        bits_put(&b, 0, 1);
        for (uint32_t line = 0; line < LINES; line++) {
            unit_begins(&b, 1 + line);
            bits_put(&b, 8, 5);
            bits_put(&b, 0, 1);
            for (int i = 0; i < OMK4_GOLD_FILM_WIDTH / 16; i++) {
                bits_put(&b, 1, 1);
                if (second) {
                    bits_put(&b, 1, 3);                                         /* as before, and it has not moved */
                    bits_put(&b, 3, 2);
                    continue;
                }
                bits_put(&b, 1, 1);
                for (int k = 0; k < 4; k++) {
                    if (i || k) bits_put(&b, 4, 3);                             /* no brighter than the last one, */
                    else bits_put(&b, 14, 4), bits_put(&b, 16 + line, 5);       /* or so much brighter than 128 */
                    bits_put(&b, 2, 2);
                }
                for (int k = 0; k < 2; k++) bits_put(&b, 2, 4);
            }
        }
    }
    unit_begins(&b, 0xB7);
    return b.at / 8;
}
static void big32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (24 - 8 * i));
}
static void packet_make(uint8_t *to, uint32_t channel, const uint8_t *data, size_t bytes)
{
    big32(to, 0x1BA);
    big32(to + 12, 0x100 | channel);
    to[16] = (uint8_t)((bytes + 3) >> 8);
    to[17] = (uint8_t)(bytes + 3);
    to[18] = to[19] = 0xFF;                                                     /* nothing, twice */
    to[20] = 0x0F;
    memcpy(to + 21, data, bytes);
}
static void film_make(uint8_t *to)
{
    static uint8_t video[8192];
    uint8_t sound[20 + 2 * 36] = {0x80, 0, 0, 16, 3, 18, 4, 2};
    big32(sound + 8, OMK4_GOLD_FILM_RATE);
    big32(sound + 12, HEARD);
    sound[16] = 1;
    sound[17] = 0xF4;
    sound[18] = 3;
    for (uint32_t i = 0; i < 4; i++) {
        uint8_t *block = sound + 20 + 18 * i;
        block[1] = 100;
        memset(block + 2, i & 1 ? 0xFF : 0x11, 16);
    }
    memset(video, 0, sizeof video);
    size_t bytes = video_make(video), first = 1001;                             /* in the middle of something */
    CHECK(bytes > first && bytes < first + 1000);
    packet_make(to, 0xC0, sound, sizeof sound);
    packet_make(to + 2048, 0xE0, video, first);
    packet_make(to + 2 * 2048, 0xBE, sound, sizeof sound);                      /* something else, */
    packet_make(to + 3 * 2048, 0xE0, video + first, bytes - first);             /* and the rest: the last sector is not full */
}
static void film_look(Omk4GoldDisc *d)
{
    static uint8_t picture[4 * OMK4_GOLD_FILM_WIDTH * OMK4_GOLD_FILM_HEIGHT];
    int16_t sound[2 * OMK4_GOLD_FILM_SAMPLES];
    Omk4GoldFilm *f = omk4_gold_film_open(d, "test.sfd");
    CHECK(f != NULL);
    if (!f) return;
    omk4_gold_film_sound(f, sound);
    CHECK(sound[0] == 100 && sound[1] == -100 && sound[2] > 100 && sound[3] < -100);
    CHECK(sound[2 * (HEARD - 1)] > 0 && sound[2 * HEARD - 1] < 0 && !sound[2 * HEARD] && !sound[2 * HEARD + 1]);
    omk4_gold_film_sound(f, sound);
    CHECK(!sound[0] && !sound[2 * OMK4_GOLD_FILM_SAMPLES - 1]);
    for (int n = 0; n < 2; n++) {
        memset(picture, 0, sizeof picture);
        CHECK(omk4_gold_film_picture(f, picture));
        int wrong = 0;
        for (size_t i = 0; i < sizeof picture / 4; i++) {
            int line = (int)(i / OMK4_GOLD_FILM_WIDTH / 16), grey = (298 * (128 + 16 + line - 16) + 128) >> 8;
            const uint8_t *p = picture + 4 * i;
            wrong += p[0] != grey || p[1] != grey || p[2] != grey || p[3] != 255;
        }
        CHECK(!wrong);
    }
    CHECK(!omk4_gold_film_picture(f, picture));
    omk4_gold_film_close(f);
    CHECK(!omk4_gold_film_open(d, "long") && !omk4_gold_film_open(d, "none.sfd"));
}

/* ---- what is on no disc (omk4_gold_ours.h) -------------------------------------------------------------------------------------- */

/* The one texel of the made up model is as orange as armour. What is made of files that this disc doesn't have is not there, and does no harm. */
static void ours_look(Omk4GoldDisc *d)
{
    static const char *const missing[] = {"OURS_LAD", "OURS_NAM", "OURS_MEA", "OURS_FOR", "OURS_BOM", "OURS", "TOAST:BLUE", "TEST:", "TEST:PINK", "TEST:CHARCOALS",
                                          "A_NAME_THAT_IS_TOO_LONG:BLUE", ""};
    Omk4GoldModel m;
    CHECK(omk4_gold_ours_read(d, "TEST", &m) && m.meshes == 3 && m.page[0].rgba[0] == 255 && m.page[0].rgba[2] == 8);
    omk4_gold_model_free(&m);
    CHECK(omk4_gold_ours_read(d, "TEST:CHARCOAL", &m) && m.meshes == 3);
    CHECK(m.page[0].rgba[0] == m.page[0].rgba[1] && m.page[0].rgba[0] < 128 && m.page[0].rgba[2] < 128 && m.page[0].rgba[3] == 255);
    omk4_gold_model_free(&m);
    CHECK(omk4_gold_ours_read(d, "TEST:BLUE", &m) && m.page[0].rgba[2] > m.page[0].rgba[1] && m.page[0].rgba[1] > m.page[0].rgba[0]);
    omk4_gold_model_free(&m);
    CHECK(omk4_gold_ours_read(d, "TEST:GRAY", &m) && m.page[0].rgba[0] == 255 && m.page[0].rgba[2] == 8);        /* only what is blue is cloth */
    omk4_gold_model_free(&m);
    for (size_t i = 0; i < sizeof missing / sizeof *missing; i++) {
        memset(&m, 0xAA, sizeof m);
        CHECK(!omk4_gold_ours_read(d, missing[i], &m) && !m.mesh && !m.page[0].rgba);
    }
    CHECK(!omk4_gold_ours_speech(d, sound_met, &heard));
}

/* A folder will do for a disc, too: here it is the one for all of these files. The cyborgs' bodies in it have nothing but their meshes, one
 * triangle for each, and the page for their textures. */
enum { BODY_BYTES = 32 + 39 * 32 + 4 * 32, SKIN_WIDE = 512, SKIN_HIGH = 256, SKIN_BYTES = 32 + 32 + 2 * SKIN_WIDE * SKIN_HIGH, PLATE_CORNERS = 124 };
static uint8_t body[BODY_BYTES], skin[SKIN_BYTES];
static void body_file(const char *name, uint32_t meshes, uint32_t wide)
{
    memset(body, 0, sizeof body);
    memcpy(body, "0.1v", 4);
    put32(body + 8, meshes);
    const uint32_t strip = 32 + 39 * 32;
    CHECK(strip_make(body + strip, 3, 0, 0, OMK4_GOLD_SOLID) == body + sizeof body);
    for (uint32_t i = 0, head = 32; i < meshes; i++, head += 32) {
        body[head] = 1;
        put16(body + head + 2, 1);
        put32(body + head + 4, strip - (head + 4));
    }
    memcpy(skin, "0.1v", 4);
    put32(skin + 8, 1);
    put16(skin + 32, wide);
    put16(skin + 34, SKIN_HIGH);
    char file[32];
    snprintf(file, sizeof file, "%s.GEO", name);
    file_make(file, body, sizeof body);
    snprintf(file, sizeof file, "%s.IMG", name);
    file_make(file, skin, sizeof skin);
}
/* What a cyborg's body has more than on the disc: 16 times the plates, each time farther open. */
static void plates_look(const Omk4GoldModel *m)
{
    CHECK(m->meshes == OMK4_OURS_PLATES + OMK4_OURS_PLATES_STEPS);
    if (m->meshes != OMK4_OURS_PLATES + OMK4_OURS_PLATES_STEPS) return;
    float wide_before = 0;
    for (uint32_t step = 1; step <= OMK4_OURS_PLATES_STEPS; step++) {
        const Omk4GoldMesh *mesh = &m->mesh[OMK4_OURS_PLATES + step - 1];
        const Omk4GoldRun *run = &m->run[mesh->first_run];
        CHECK(mesh->kind == 1 && !mesh->flat && mesh->runs == 1 && run->mode == OMK4_GOLD_SOLID && !run->page && run->count == PLATE_CORNERS / 4 * 6);
        CHECK(run->first + run->count <= m->indices);
        const float barrel[3] = {OMK4_OURS_BARREL((float)step / OMK4_OURS_PLATES_STEPS)};
        float top = 9, bottom = -9, sum[2] = {0, 0};
        int wrong = 0, at_the_end = 0;
        for (uint32_t i = run->first; i < run->first + run->count; i++) {
            if (m->index[i] >= m->corners) {
                wrong++;
                continue;
            }
            const Omk4GoldCorner *c = &m->corner[m->index[i]];
            wrong += !(c->u >= 0 && c->u <= 1 && c->v >= 0 && c->v <= 1 && fabsf(c->place[0]) < 0.2f && fabsf(c->place[2]) < 0.4f);
            top = c->place[1] < top ? c->place[1] : top;
            bottom = c->place[1] > bottom ? c->place[1] : bottom;
            if (fabsf(c->place[2] - barrel[2]) > 1e-6f || fabsf(c->place[0]) > 0.0731f || fabsf(c->place[1] - barrel[1]) > 0.0731f) continue;
            at_the_end++;
            for (int k = 0; k < 2; k++) sum[k] += c->place[k] - barrel[k];
        }
        CHECK(!wrong && at_the_end >= 60 && fabsf(sum[0]) < 0.001f * (float)at_the_end && fabsf(sum[1]) < 0.001f * (float)at_the_end);
        CHECK(fabsf(top + bottom - 2 * barrel[1]) < 1e-5f && bottom - top >= wide_before);      /* the upper one is as far open as the lower one */
        wide_before = bottom - top;
    }
    CHECK(wide_before > 0.26f);
}
static void test_plates(void)
{
    static const struct { const char *name; uint32_t meshes, wide; } bodies[] = {
        {"SE_GEO", 38, SKIN_WIDE}, {"CY_A_GEO", 37, SKIN_WIDE},                 /* he has no mask, and one mesh less */
        {"CY_GEO", 38, SKIN_WIDE / 2}, {"SE_A_GEO", 39, SKIN_WIDE}, {"SC_GEO", 38, SKIN_WIDE}};      /* these are not theirs */
    file_make("1ST_READ.BIN", "no program.", 11);
    for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) body_file(bodies[i].name, bodies[i].meshes, bodies[i].wide);
    const char *why = NULL;
    Omk4GoldDisc *d = omk4_gold_open_any(folder(), &why);
    CHECK(d != NULL);
    if (d) {
        Omk4GoldModel m;
        for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) {
            CHECK(omk4_gold_ours_read(d, bodies[i].name, &m));
            if (i < 2) plates_look(&m);
            else CHECK(m.meshes == bodies[i].meshes);
            for (uint32_t k = 0; k < bodies[i].meshes && k < m.meshes; k++) CHECK(m.mesh[k].runs == 1 && m.run[m.mesh[k].first_run].count == 3);
            if (i == 1) CHECK(!m.mesh[37].runs);
            omk4_gold_model_free(&m);
        }
        CHECK(omk4_gold_ours_read(d, "SE_GEO:CHARCOAL", &m));
        plates_look(&m);
        omk4_gold_model_free(&m);
        body[32 + 4] ^= 0x80;                                                   /* its first strip is somewhere else */
        put32(body + 32 + 4, 0x10000);
        file_make("SE_GEO.GEO", body, sizeof body);
        CHECK(!omk4_gold_ours_read(d, "SE_GEO", &m) && !m.mesh);
        file_make("SE_GEO.IMG", skin, 64);
        CHECK(!omk4_gold_ours_read(d, "SE_GEO:BLUE", &m) && !m.mesh);
    }
    omk4_gold_close(d);
    remove(path_of("1ST_READ.BIN"));
    for (size_t i = 0; i < sizeof bodies / sizeof *bodies; i++) {
        char file[32];
        snprintf(file, sizeof file, "%s.GEO", bodies[i].name);
        remove(path_of(file));
        snprintf(file, sizeof file, "%s.IMG", bodies[i].name);
        remove(path_of(file));
    }
}

/* ---- discs ------------------------------------------------------------------------------------------------------------------- */

enum { SECTOR = 2048, AREA = 45000, SECTORS = 24 + FILM_SECTORS, DIRECTORY = 18, PROGRAM = 19, GEO = 20, IMG = 21, LONG = 22, LONG_BYTES = SECTOR + 100, FILM = 24 };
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
    entry_make(&at, "TEST.SFD;1", FILM, FILM_BYTES, 0);
    memcpy(sector(PROGRAM), "no program.", 11);
    geo_make(sector(GEO));
    img_make(sector(IMG));
    for (int i = 0; i < LONG_BYTES; i++) sector(LONG)[i] = (uint8_t)(i * 7);
    film_make(sector(FILM));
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
    ours_look(d);
    film_look(d);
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
    for (int i = 0; i < 300; i++) {                                             /* a damaged film ends, or shows something, but does no harm */
        static uint8_t bad[sizeof raw];
        static uint8_t picture[4 * OMK4_GOLD_FILM_WIDTH * OMK4_GOLD_FILM_HEIGHT];
        int16_t sound[2 * OMK4_GOLD_FILM_SAMPLES];
        memcpy(bad, raw, sizeof raw);
        for (uint32_t k = dice() % 8; k < 8; k++) bad[(3 + FILM + dice() % FILM_SECTORS) * 2352 + 16 + dice() % 1100] = (uint8_t)dice();
        file_make("omk4gold3.bin", bad, sizeof bad);
        Omk4GoldDisc *d = omk4_gold_open_any(path_of("omk4goldB.GDI"), &why);
        Omk4GoldFilm *f = d ? omk4_gold_film_open(d, "test.sfd") : NULL;
        if (f) {
            for (int n = 0; n < 4 && omk4_gold_film_picture(f, picture); n++) omk4_gold_film_sound(f, sound);
            omk4_gold_film_close(f);
        }
        omk4_gold_close(d);
    }
    file_make("omk4gold3.bin", raw, sizeof raw);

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
static void test_chd(void)
{
    enum { FRAME = 2448, TOGETHER = 8, HUNK = FRAME * TOGETHER, HEAD = 124, FRAMES = AREA + 8 + SECTORS, HUNKS = FRAMES / TOGETHER, STORED = SECTORS / TOGETHER + 1 };
    static uint8_t file[4 * HUNK + STORED * HUNK];
    static const char *const tracks[] = {"TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:601 PAD:0", "TYPE:AUDIO SUBTYPE:NONE FRAMES:44399 PAD:0",
                                         "TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:28 PAD:0"};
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
    static const struct { const char *name; uint32_t meshes; } ours[] = {
        {"OURS_LAD", 3 * OMK4_OURS_PORTRAITS}, {"OURS_NAM", 2}, {"OURS_MEA", 2}, {"OURS_FOR", 2 + OMK4_OURS_COILS}, {"OURS_BOM", 1}};
    for (size_t i = 0; i < sizeof ours / sizeof *ours; i++) {
        Omk4GoldModel m;
        CHECK(omk4_gold_ours_read(d, ours[i].name, &m) && m.meshes == ours[i].meshes && m.pages == 1);
        for (uint32_t k = 0; k < m.indices; k++) if (m.index[k] >= m.corners) CHECK(!"an index without a corner");
        omk4_gold_model_free(&m);
    }
    static const char *const cyborgs[] = {"CY_GEO", "CY_A_GEO", "SE_GEO", "SE_A_GEO", "SE_GEO:CHARCOAL", "SE_A_GEO:BLUE"};
    for (size_t i = 0; i < sizeof cyborgs / sizeof *cyborgs; i++) {
        Omk4GoldModel m;
        CHECK(omk4_gold_ours_read(d, cyborgs[i], &m));
        plates_look(&m);
        omk4_gold_model_free(&m);
    }
    heard.sounds = 0;
    CHECK(omk4_gold_ours_speech(d, sound_met, &heard) && heard.sounds == OMK4_OURS_SOUNDS && heard.number[0] == OMK4_OURS_FIRST_SOUND);
    omk4_gold_close(d);
}

int main(void)
{
    area_make();
    test_model();
    test_bank();
    test_plates();
    test_gdi();
    test_chd();
    const char *own = getenv("OPENMK4_GOLD_DISC");
    if (own && *own) test_own(own);
    static const char *const made[] = {"omk4 gold.bin", "omk4gold1.bin", "omk4gold3.bin", "omk4goldA.gdi", "omk4goldB.GDI", "omk4goldC.gdi", "omk4gold.chd", "omk4goldD.chd"};
    for (size_t i = 0; i < sizeof made / sizeof *made; i++) remove(path_of(made[i]));
    printf("%d checks, %d failed\n", checks, failures);
    return failures != 0;
}
