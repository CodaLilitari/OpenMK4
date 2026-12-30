/*
 * OpenMK4 - The player's own copy of Mortal Kombat Gold: its disc, and the models on it.
 *
 * The readers of .gdi and .chd images come from OpenMKGold's toolkit (katana-recomp/runtime/src/kr_disc.c, by the same people and
 * under the same licence), without what only a running Dreamcast needs. libchdr reads the CHD's hunks.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE) && !defined(_DEFAULT_SOURCE)
#define _POSIX_C_SOURCE 200809L /* fseeko and ftello */
#endif
#include "omk4_gold.h"
#include "omk4_fsys.h"

#include <libchdr/chd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <wchar.h>
#endif

enum {
    SECTOR = 2048,       /* the bytes of a sector that are a file's */
    RAW_SECTOR = 2352,   /* all of them */
    RAW_HEAD = 16,       /* those before the file's */
    HIGH_DENSITY = 45000, /* the first sector of the area where a game's files are */
    CHD_FRAME = 2448,    /* a CHD keeps 96 bytes of subcode with each sector, */
    CHD_TOGETHER = 4,    /* and a multiple of so many sectors for each track */
    MOST_TRACKS = 99,
    HUNKS_KEPT = 4
};
#define PROGRAM      "1ST_READ.BIN"
#define PROGRAM_HASH UINT64_C(0x1dd814a8602d5d79) /* FNV-1a of the US version's, V1.006 */

typedef struct Track {
    bool     data;
    uint32_t lba, sectors;     /* up to where the next one begins */
    FILE    *file;             /* its own handle, or NULL: it is in the CHD */
    int64_t  offset;           /* in the file */
    uint32_t width, stored;    /* bytes for each sector, and how many sectors. Those behind them are empty */
    uint32_t first;            /* in the CHD */
} Track;

struct Omk4GoldDisc {
    char      folder[OMK4_MAX_PATH]; /* or an image: */
    Track     track[MOST_TRACKS];
    int       tracks;
    chd_file *chd;
    FILE     *chd_handle;
    uint32_t  hunk_bytes, hunk_frames, clock;
    struct { uint32_t number, used; uint8_t *data; } hunk[HUNKS_KEPT]; /* those that were read last */
    uint8_t  *program;
    size_t    program_bytes;
};

/* ---- files ---------------------------------------------------------------------------------------------------------------- */

/* Paths are UTF-8. The fopen of Windows takes something else. */
static FILE *file_open(const char *path)
{
#ifdef _WIN32
    wchar_t wide[OMK4_MAX_PATH];
    size_t n = 0;
    for (const unsigned char *s = (const unsigned char *)path; *s;) {
        uint32_t code = *s;
        int more = code < 0x80 ? 0 : (code & 0xE0) == 0xC0 ? 1 : (code & 0xF0) == 0xE0 ? 2 : (code & 0xF8) == 0xF0 ? 3 : -1;
        if (more < 0 || n + 3 >= OMK4_MAX_PATH) return NULL;
        if (more) code &= 0x3Fu >> more;
        for (s++; more; more--, s++) {
            if ((*s & 0xC0) != 0x80) return NULL;
            code = code << 6 | (*s & 0x3Fu);
        }
        if (code >= 0x10000u) {
            code -= 0x10000u;
            wide[n++] = (wchar_t)(0xD800u | (code >> 10 & 0x3FFu));
            code = 0xDC00u | (code & 0x3FFu);
        }
        wide[n++] = (wchar_t)code;
    }
    wide[n] = 0;
    return _wfopen(wide, L"rb");
#else
    return fopen(path, "rb");
#endif
}
static bool file_seek(FILE *f, int64_t at)
{
#ifdef _WIN32
    return _ftelli64(f) == at || _fseeki64(f, at, SEEK_SET) == 0;
#else
    return ftello(f) == (off_t)at || fseeko(f, (off_t)at, SEEK_SET) == 0;
#endif
}
static int64_t file_size(FILE *f)
{
#ifdef _WIN32
    return _fseeki64(f, 0, SEEK_END) ? -1 : _ftelli64(f);
#else
    return fseeko(f, 0, SEEK_END) ? -1 : (int64_t)ftello(f);
#endif
}
uint8_t *omk4_file_read_all(const char *path, size_t *bytes)
{
    FILE *f = file_open(path);
    uint8_t *data = NULL;
    if (!f) return NULL;
    int64_t size = file_size(f);
    if (size > 0 && size < 0x10000000 && file_seek(f, 0) && (data = malloc((size_t)size)) != NULL) {
        *bytes = (size_t)size;
        if (fread(data, 1, *bytes, f) != *bytes) {
            free(data);
            data = NULL;
        }
    }
    fclose(f);
    return data;
}
static bool ends_with(const char *path, const char *ending)
{
    size_t n = strlen(path), m = strlen(ending);
    for (size_t i = 0; i < m; i++) {
        char c = n < m ? 0 : path[n - m + i];
        if ((c >= 'A' && c <= 'Z' ? c + 32 : c) != ending[i]) return false;
    }
    return true;
}

/* ---- .gdi: a list of files, one for each track ------------------------------------------------------------------------------- */

static bool number(const char *s, uint32_t *out)
{
    uint32_t value = 0;
    if (!s || !*s) return false;
    for (; *s; s++) {
        uint32_t digit = (uint32_t)(*s - '0');
        if (digit > 9 || value > (0xFFFFFFFFu - digit) / 10) return false;
        value = value * 10 + digit;
    }
    *out = value;
    return true;
}
static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

/* A line has a number, the first sector, 4 for data, bytes for each sector, the file's name (in quotes, if there are spaces in it) and
 * where in that file the track begins. */
static bool gdi_fields(char *s, char *field[6])
{
    for (int n = 0;; n++) {
        while (is_space(*s)) s++;
        if (!*s || n == 6) return !*s && n == 6;
        char ending = *s == '"' ? '"' : 0;
        if (ending) s++;
        field[n] = s;
        while (*s && (ending ? *s != ending : !is_space(*s))) s++;
        if (ending && !*s) return false;
        if (*s) *s++ = 0;
    }
}
static bool gdi_open(Omk4GoldDisc *d, const char *path)
{
    static char names[MOST_TRACKS][260];
    char line[1024], name[2 * OMK4_MAX_PATH];
    size_t folder = 0;
    uint32_t expected = 0;
    FILE *list = file_open(path);
    if (!list) return false;
    for (size_t i = 0; path[i]; i++) if (path[i] == '/' || path[i] == '\\') folder = i + 1;
    bool good = folder < OMK4_MAX_PATH;
    while (good && fgets(line, sizeof line, list)) {
        char *field[6], *s = line, *end = line + strlen(line);
        while (is_space(*s)) s++;
        while (end > s && is_space(end[-1])) *--end = 0;
        if (!*s) continue;
        if (!expected) {
            good = number(s, &expected) && expected && expected <= MOST_TRACKS;
            continue;
        }
        Track *t = &d->track[d->tracks];
        uint32_t control, offset;
        good = d->tracks < (int)expected && gdi_fields(s, field) && number(field[1], &t->lba) && number(field[2], &control) &&
               number(field[3], &t->width) && number(field[5], &offset) && (t->width == SECTOR || t->width == RAW_SECTOR) &&
               t->lba < 1000000u && strlen(field[4]) < sizeof names[0];
        if (!good) break;
        t->data = control & 4;
        t->offset = offset;
        snprintf(name, sizeof name, "%.*s%s", (int)folder, path, field[4]);
        strcpy(names[d->tracks++], field[4]);
        t->file = file_open(name);
        good = t->file != NULL || !t->data; /* the music is not needed here */
    }
    fclose(list);
    if (!good || !d->tracks || d->tracks != (int)expected) return false;
    for (int i = 0; i < d->tracks; i++) {
        Track *t = &d->track[i];
        int64_t end = t->file ? file_size(t->file) : 0;
        for (int j = 0; j < d->tracks; j++) /* two may share a file */
            if (j != i && !strcmp(names[j], names[i]) && d->track[j].offset > t->offset && d->track[j].offset < end) end = d->track[j].offset;
        t->stored = end > t->offset ? (uint32_t)((end - t->offset) / t->width) : 0;
        t->sectors = i + 1 < d->tracks ? d->track[i + 1].lba - t->lba : t->stored;
        if (i + 1 < d->tracks && d->track[i + 1].lba < t->lba + t->stored) return false;
    }
    return true;
}

/* ---- .chd: all tracks in one file, compressed ---------------------------------------------------------------------------------- */

/* What is behind "KEY:" in a track's description. */
static bool chd_field(const char *all, const char *key, char *out, size_t room)
{
    size_t n = strlen(key);
    for (const char *s = all; *s;) {
        while (*s == ' ') s++;
        size_t length = strcspn(s, " ");
        if (length > n && !strncmp(s, key, n) && s[n] == ':') {
            length -= n + 1;
            if (length >= room) return false;
            memcpy(out, s + n + 1, length);
            out[length] = 0;
            return true;
        }
        s += length;
    }
    return false;
}
static bool chd_open_disc(Omk4GoldDisc *d, const char *path)
{
    if (!(d->chd_handle = file_open(path))) return false;
    if (chd_open_file(d->chd_handle, CHD_OPEN_READ, NULL, &d->chd) != CHDERR_NONE) {
        d->chd = NULL;
        return false;
    }
    const chd_header *h = chd_get_header(d->chd);
    if (h->unitbytes != CHD_FRAME || !h->hunkbytes || h->hunkbytes % CHD_FRAME) return false;
    d->hunk_bytes = h->hunkbytes;
    d->hunk_frames = h->hunkbytes / CHD_FRAME;
    uint64_t first = 0, total = h->logicalbytes / CHD_FRAME;
    uint32_t lba = 0;
    for (uint32_t i = 0; i < MOST_TRACKS; i++) {
        char all[512], type[16], frames[16];
        uint32_t length = 0, count;
        if (chd_get_metadata(d->chd, GDROM_TRACK_METADATA_TAG, i, all, sizeof all - 1, &length, NULL, NULL) != CHDERR_NONE) break;
        all[length < sizeof all ? length : sizeof all - 1] = 0;
        if (!chd_field(all, "TYPE", type, sizeof type) || !chd_field(all, "FRAMES", frames, sizeof frames) || !number(frames, &count) ||
            !count || first + count > total || count > 1000000u) return false;
        Track *t = &d->track[d->tracks++];
        t->data = !strcmp(type, "MODE1") || !strcmp(type, "MODE1_RAW");
        t->width = strcmp(type, "MODE1") ? RAW_SECTOR : SECTOR;
        t->lba = lba;
        t->sectors = t->stored = count;
        t->first = (uint32_t)first;
        lba += count;
        first += (count + CHD_TOGETHER - 1) / CHD_TOGETHER * CHD_TOGETHER;
    }
    return d->tracks > 0;
}
static const uint8_t *chd_frame(Omk4GoldDisc *d, uint32_t frame)
{
    uint32_t number = frame / d->hunk_frames, at = frame % d->hunk_frames * CHD_FRAME;
    int oldest = 0;
    for (int i = 0; i < HUNKS_KEPT; i++) {
        if (d->hunk[i].used && d->hunk[i].number == number) {
            d->hunk[i].used = ++d->clock;
            return d->hunk[i].data + at;
        }
        if (d->hunk[i].used < d->hunk[oldest].used) oldest = i;
    }
    if (!d->hunk[oldest].data && !(d->hunk[oldest].data = malloc(d->hunk_bytes))) return NULL;
    d->hunk[oldest].used = 0;
    if (chd_read(d->chd, number, d->hunk[oldest].data) != CHDERR_NONE) return NULL;
    d->hunk[oldest].number = number;
    d->hunk[oldest].used = ++d->clock;
    return d->hunk[oldest].data + at;
}

/* ---- the file system ------------------------------------------------------------------------------------------------------------- */

static bool sector_read(Omk4GoldDisc *d, uint32_t lba, uint8_t to[SECTOR])
{
    Track *t = NULL;
    for (int i = 0; i < d->tracks; i++)
        if (d->track[i].data && lba >= d->track[i].lba && lba - d->track[i].lba < d->track[i].sectors) t = &d->track[i];
    if (!t) return false;
    lba -= t->lba;
    memset(to, 0, SECTOR);
    if (lba >= t->stored) return true;
    uint32_t head = t->width == RAW_SECTOR ? RAW_HEAD : 0;
    if (d->chd) {
        const uint8_t *frame = chd_frame(d, t->first + lba);
        if (frame) memcpy(to, frame + head, SECTOR);
        return frame != NULL;
    }
    return file_seek(t->file, t->offset + (int64_t)lba * t->width + head) && fread(to, 1, SECTOR, t->file) == SECTOR;
}
static bool same_name(const uint8_t *text, size_t length, const char *name)
{
    size_t n = 0;
    while (n < length && text[n] != ';') n++;
    if (n && text[n - 1] == '.') n--;
    if (n != strlen(name)) return false;
    for (size_t i = 0; i < n; i++) {
        int a = text[i], b = (unsigned char)name[i];
        if ((a >= 'a' && a <= 'z' ? a - 32 : a) != (b >= 'a' && b <= 'z' ? b - 32 : b)) return false;
    }
    return true;
}
/* A file in the root directory. That is where all of this game's are. */
static bool file_find(Omk4GoldDisc *d, const char *name, uint32_t *lba, uint32_t *bytes)
{
    uint8_t s[SECTOR];
    uint32_t area = 0, directory = 0, size = 0;
    for (int i = 0; i < d->tracks && !area; i++) if (d->track[i].data && d->track[i].lba >= HIGH_DENSITY) area = d->track[i].lba;
    if (!area) return false;
    for (uint32_t i = 16; i < 32 && !size; i++) {
        if (!sector_read(d, area + i, s)) return false;
        if (memcmp(s, "\1CD001", 6)) continue;
        directory = omk4_read_u32_le(s + 156 + 2);
        size = omk4_read_u32_le(s + 156 + 10);
    }
    if (size > 0x100000u) return false;
    for (uint32_t done = 0; done < size; done += SECTOR) {
        if (!sector_read(d, directory + done / SECTOR, s)) return false;
        for (uint32_t at = 0; at + 34 <= SECTOR && s[at]; at += s[at]) {
            uint32_t length = s[at];
            if (length < 34 || at + length > SECTOR || 33u + s[at + 32] > length) return false;
            if (s[at + 25] & 2 || !same_name(s + at + 33, s[at + 32], name)) continue;
            *lba = omk4_read_u32_le(s + at + 2);
            *bytes = omk4_read_u32_le(s + at + 10);
            return true;
        }
    }
    return false;
}

uint8_t *omk4_gold_read(Omk4GoldDisc *d, const char *name, size_t *bytes)
{
    size_t size = 0;
    uint8_t *data = NULL;
    if (bytes) *bytes = 0;
    if (!d || !name) return NULL;
    if (d->folder[0]) {
        char path[OMK4_MAX_PATH];
        if (omk4_fsys_find_file_ci(d->folder, name, path, sizeof path) == OMK4_OK) data = omk4_file_read_all(path, &size);
    } else {
        uint32_t lba, length;
        if (!file_find(d, name, &lba, &length) || !length || length > 0x10000000u || !(data = malloc(length + (size_t)SECTOR))) return NULL;
        for (uint32_t done = 0; done < length; done += SECTOR) {
            if (sector_read(d, lba + done / SECTOR, data + done)) continue;
            free(data);
            return NULL;
        }
        size = length;
    }
    if (bytes && data) *bytes = size;
    return data;
}
bool omk4_gold_file_open(Omk4GoldDisc *d, const char *name, Omk4GoldFile *f)
{
    *f = (Omk4GoldFile){0, 0, NULL};
    if (!d || !name) return false;
    if (!d->folder[0]) return file_find(d, name, &f->lba, &f->bytes) && f->bytes;
    char path[OMK4_MAX_PATH];
    int64_t bytes;
    if (omk4_fsys_find_file_ci(d->folder, name, path, sizeof path) != OMK4_OK || !(f->file = file_open(path))) return false;
    if ((bytes = file_size(f->file)) > 0 && bytes < 0x10000000) f->bytes = (uint32_t)bytes;
    if (!f->bytes) omk4_gold_file_close(f);
    return f->bytes != 0;
}
bool omk4_gold_file_read(Omk4GoldDisc *d, const Omk4GoldFile *f, uint32_t sector, uint8_t to[OMK4_GOLD_SECTOR])
{
    if (!d || (uint64_t)sector * SECTOR >= f->bytes) return false;
    if (!f->file) return sector_read(d, f->lba + sector, to);
    memset(to, 0, SECTOR);
    return file_seek(f->file, (int64_t)sector * SECTOR) && fread(to, 1, SECTOR, f->file) > 0;
}
void omk4_gold_file_close(Omk4GoldFile *f)
{
    if (f->file) fclose(f->file);
    *f = (Omk4GoldFile){0, 0, NULL};
}
const uint8_t *omk4_gold_program(const Omk4GoldDisc *d, size_t *bytes)
{
    if (bytes) *bytes = d ? d->program_bytes : 0;
    return d ? d->program : NULL;
}

void omk4_gold_close(Omk4GoldDisc *d)
{
    if (!d) return;
    for (int i = 0; i < d->tracks; i++) if (d->track[i].file) fclose(d->track[i].file);
    if (d->chd) chd_close(d->chd);
    if (d->chd_handle) fclose(d->chd_handle);
    for (int i = 0; i < HUNKS_KEPT; i++) free(d->hunk[i].data);
    free(d->program);
    free(d);
}
static Omk4GoldDisc *disc_open(const char *path, const char **why, bool any)
{
    const char *nobody = NULL;
    if (!why) why = &nobody;
    *why = "There is no disc of Mortal Kombat Gold.";
    if (!path || !*path) return NULL;
    Omk4GoldDisc *d = calloc(1, sizeof *d);
    if (!d) return NULL;
    bool there;
    if (ends_with(path, ".gdi")) {
        *why = "The .gdi file or one of its tracks can't be read.";
        there = gdi_open(d, path);
    } else if (ends_with(path, ".chd")) {
        *why = "This .chd file is not the image of a Dreamcast disc.";
        there = chd_open_disc(d, path);
    } else {
        *why = "This is neither a .chd or .gdi image nor a folder with Mortal Kombat Gold's files.";
        there = strlen(path) < sizeof d->folder;
        if (there) strcpy(d->folder, path);
    }
    if (there) {
        d->program = omk4_gold_read(d, PROGRAM, &d->program_bytes);
        if (!d->folder[0] || d->program) *why = "This is not the US version (V1.006) of Mortal Kombat Gold.";
        there = d->program && (any || omk4_fnv1a64(d->program, d->program_bytes) == PROGRAM_HASH);
    }
    if (!there) {
        omk4_gold_close(d);
        return NULL;
    }
    *why = NULL;
    return d;
}
Omk4GoldDisc *omk4_gold_open(const char *path, const char **why) { return disc_open(path, why, false); }
Omk4GoldDisc *omk4_gold_open_any(const char *path, const char **why) { return disc_open(path, why, true); }

/* ---- models ------------------------------------------------------------------------------------------------------------------------ */

/* NAME.GEO: "0.1v", two words, of which the second says how many meshes there are, and 20 bytes of nothing. Then 32 bytes for each mesh:
 * its kind in 16 bits, how many strips of triangles in the next 16, and how far from this word on the first strip is. A strip has a head
 * of 32 bytes (0: which page, 4: which way round the first triangle is, 6: how many corners, 10: the mode) and 32 bytes for each corner. */
enum { MODEL_HEAD = 32, MESH_HEAD = 32, STRIP_HEAD = 32, CORNER_BYTES = 32, FLAT = 0x80, MOST_MESHES = 2000, MOST_CORNERS = 1000000 };
static float real(const uint8_t *p)
{
    uint32_t bits = omk4_read_u32_le(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}
static bool strip_at(const uint8_t *geo, size_t bytes, size_t at, uint32_t *corners)
{
    if (at > bytes || bytes - at < STRIP_HEAD) return false;
    *corners = omk4_read_u16_le(geo + at + 6);
    return (bytes - at - STRIP_HEAD) / CORNER_BYTES >= *corners;
}
/* A picture's head goes on differently: how wide and how high it is, and where its corner is, each in 16 bits and 512 to one of the game's
 * units. Then comes how far from this word on its strip is, whose four corners only say where they are on the page: the left ones first, and
 * of each two the lower one. */
static bool picture_parse(const uint8_t *geo, size_t bytes, size_t head, Omk4GoldModel *m, Omk4GoldMesh *mesh)
{
    enum { ITS_STRIP = 12, UNIT = 512 };
    size_t at = head + ITS_STRIP + omk4_read_u32_le(geo + head + ITS_STRIP);
    uint32_t n;
    if (!strip_at(geo, bytes, at, &n) || n != 4) return false;
    if (!mesh) return true;
    int16_t is[4]; /* wide, high, x and y */
    for (size_t i = 0; i < 4; i++) is[i] = (int16_t)omk4_read_u16_le(geo + head + 4 + 2 * i);
    static const uint8_t modes[] = {OMK4_GOLD_SOLID, OMK4_GOLD_CUT_OUT, OMK4_GOLD_ADDED, OMK4_GOLD_ADDED, OMK4_GOLD_DARKENS};
    uint8_t mode = geo[at + 10];
    m->run[m->runs++] = (Omk4GoldRun){m->indices, 6, geo[at] & 1, mode < sizeof modes ? modes[mode] : (uint8_t)OMK4_GOLD_SOLID};
    mesh->runs = 1;
    static const uint8_t two[6] = {0, 1, 2, 2, 1, 3};
    for (size_t i = 0; i < 6; i++) m->index[m->indices++] = m->corners + two[i];
    for (size_t c = 0; c < 4; c++) {
        const uint8_t *from = geo + at + STRIP_HEAD + c * CORNER_BYTES;
        Omk4GoldCorner *to = &m->corner[m->corners++];
        *to = (Omk4GoldCorner){.normal = {0, 0, -1}, .u = real(from + 24), .v = real(from + 28)};
        to->place[0] = (float)(is[2] + (c < 2 ? 0 : is[0])) / UNIT;
        to->place[1] = (float)(is[3] + (c & 1 ? 0 : is[1])) / UNIT;
    }
    return true;
}
static bool meshes_parse(const uint8_t *geo, size_t bytes, Omk4GoldModel *m)
{
    if (bytes < MODEL_HEAD || memcmp(geo, "0.1v", 4)) return false;
    m->meshes = omk4_read_u32_le(geo + 8);
    if (m->meshes > MOST_MESHES || bytes < MODEL_HEAD + (size_t)m->meshes * MESH_HEAD) return false;
    uint32_t strips = 0, corners = 0, triangles = 0;
    for (int pass = 0; pass < 2; pass++) { /* count, and then take */
        if (pass) {
            m->mesh = calloc(m->meshes ? m->meshes : 1, sizeof *m->mesh);
            m->run = calloc(strips ? strips : 1, sizeof *m->run);
            m->corner = calloc(corners ? corners : 1, sizeof *m->corner);
            m->index = calloc(triangles ? triangles * 3u : 1, sizeof *m->index);
            if (!m->mesh || !m->run || !m->corner || !m->index) return false;
        }
        for (uint32_t i = 0; i < m->meshes; i++) {
            size_t head = MODEL_HEAD + (size_t)i * MESH_HEAD, at = head + 4 + omk4_read_u32_le(geo + head + 4);
            uint32_t kind = geo[head], count = omk4_read_u16_le(geo + head + 2);
            Omk4GoldMesh *mesh = pass ? &m->mesh[i] : NULL;
            if (mesh) *mesh = (Omk4GoldMesh){(kind & FLAT) != 0, (uint8_t)kind, m->runs, 0};
            if (kind & FLAT) {
                if (!picture_parse(geo, bytes, head, mesh ? m : NULL, mesh)) return false;
                strips++;
                corners += 4;
                triangles += 2;
                continue;
            }
            for (uint32_t s = 0; s < count; s++) {
                uint32_t n;
                if (!strip_at(geo, bytes, at, &n)) return false;
                if (!mesh) {
                    strips++;
                    corners += n;
                    triangles += n > 2 ? n - 2 : 0;
                    if (corners > MOST_CORNERS) return false;
                } else {
                    uint8_t page = geo[at] & 1, mode = geo[at + 10], round = geo[at + 4] & 1;
                    if (mode > OMK4_GOLD_ADDED) mode = OMK4_GOLD_SOLID;
                    Omk4GoldRun *run = mesh->runs ? &m->run[m->runs - 1] : NULL;
                    if (!run || run->page != page || run->mode != mode) {
                        run = &m->run[m->runs++];
                        *run = (Omk4GoldRun){m->indices, 0, page, mode};
                        mesh->runs++;
                    }
                    for (uint32_t c = 0; c < n; c++) {
                        const uint8_t *from = geo + at + STRIP_HEAD + (size_t)c * CORNER_BYTES;
                        Omk4GoldCorner *to = &m->corner[m->corners++];
                        for (size_t k = 0; k < 3; k++) {
                            to->normal[k] = real(from + 4 * k);
                            to->place[k] = real(from + 12 + 4 * k);
                        }
                        to->u = real(from + 24);
                        to->v = real(from + 28);
                        if (c < 2) continue;
                        uint32_t *three = &m->index[m->indices], turned = (c & 1) == round; /* so that all are the same way round */
                        three[0] = m->corners - 3 + turned;
                        three[1] = m->corners - 2 - turned;
                        three[2] = m->corners - 1;
                        m->indices += 3;
                        run->count += 3;
                    }
                }
                at += STRIP_HEAD + (size_t)n * CORNER_BYTES;
            }
        }
    }
    return true;
}

/* The colour goes on for a few texels where nothing is, or else a smoothed picture has dark edges. */
static void colours_go_on(Omk4GoldPage *p)
{
    enum { TEXELS = 4 };
    size_t count = (size_t)p->width * p->height;
    uint8_t *done = malloc(count);
    if (!done) return;
    for (size_t i = 0; i < count; i++) done[i] = p->rgba[4 * i + 3] ? 1 : 0;
    for (int step = 1; step <= TEXELS; step++) {
        for (uint32_t y = 0; y < p->height; y++) {
            for (uint32_t x = 0; x < p->width; x++) {
                size_t i = (size_t)y * p->width + x;
                if (done[i]) continue;
                uint32_t sum[3] = {0, 0, 0}, from = 0;
                for (int k = 0; k < 9; k++) {
                    uint32_t nx = x + (uint32_t)(k % 3) - 1u, ny = y + (uint32_t)(k / 3) - 1u;
                    if (nx >= p->width || ny >= p->height) continue;
                    size_t n = (size_t)ny * p->width + nx;
                    if (!done[n] || done[n] > step) continue;
                    for (size_t c = 0; c < 3; c++) sum[c] += p->rgba[4 * n + c];
                    from++;
                }
                if (!from) continue;
                for (size_t c = 0; c < 3; c++) p->rgba[4 * i + c] = (uint8_t)(sum[c] / from);
                done[i] = (uint8_t)(step + 1);
            }
        }
    }
    free(done);
}
/* NAME.IMG: "0.1v", a word, how many pages, and 20 bytes of nothing. Then for each page a head of 32 bytes that begins with its width and
 * height, and its texels in 16 bits: 5 for each colour, and one that says there is something. */
static bool pages_parse(const uint8_t *img, size_t bytes, Omk4GoldModel *m)
{
    enum { HEAD = 32, MOST_SIDE = 1024 };
    if (bytes < HEAD || memcmp(img, "0.1v", 4)) return false;
    size_t at = HEAD;
    uint32_t count = omk4_read_u32_le(img + 8);
    if (count > OMK4_GOLD_PAGES) return false;
    for (; m->pages < count; m->pages++) {
        Omk4GoldPage *p = &m->page[m->pages];
        if (bytes - at < HEAD) return false;
        p->width = omk4_read_u16_le(img + at);
        p->height = omk4_read_u16_le(img + at + 2);
        at += HEAD;
        size_t texels = (size_t)p->width * p->height;
        if (!texels || p->width > MOST_SIDE || p->height > MOST_SIDE || (bytes - at) / 2 < texels || !(p->rgba = malloc(4 * texels))) return false;
        for (size_t i = 0; i < texels; i++, at += 2) {
            uint32_t texel = omk4_read_u16_le(img + at);
            for (uint32_t c = 0; c < 3; c++) {
                uint32_t five = texel >> (10 - 5 * c) & 31u;
                p->rgba[4 * i + c] = (uint8_t)(five << 3 | five >> 2);
            }
            p->rgba[4 * i + 3] = texel & 0x8000u ? 255 : 0;
        }
        colours_go_on(p);
    }
    return true;
}

bool omk4_gold_model_parse(const uint8_t *geo, size_t geo_bytes, const uint8_t *img, size_t img_bytes, Omk4GoldModel *m)
{
    if (!m) return false;
    memset(m, 0, sizeof *m);
    if (geo && img && meshes_parse(geo, geo_bytes, m) && pages_parse(img, img_bytes, m)) return true;
    omk4_gold_model_free(m);
    return false;
}
bool omk4_gold_model_read(Omk4GoldDisc *d, const char *name, Omk4GoldModel *m)
{
    char file[64];
    size_t geo_bytes = 0, img_bytes = 0;
    if (!d || !name || !m || strlen(name) > 32) return false;
    snprintf(file, sizeof file, "%s.GEO", name);
    uint8_t *geo = omk4_gold_read(d, file, &geo_bytes);
    snprintf(file, sizeof file, "%s.IMG", name);
    uint8_t *img = omk4_gold_read(d, file, &img_bytes);
    bool good = omk4_gold_model_parse(geo, geo_bytes, img, img_bytes, m);
    free(geo);
    free(img);
    return good;
}
void omk4_gold_model_free(Omk4GoldModel *m)
{
    if (!m) return;
    free(m->mesh);
    free(m->run);
    free(m->corner);
    free(m->index);
    for (int i = 0; i < OMK4_GOLD_PAGES; i++) free(m->page[i].rgba);
    memset(m, 0, sizeof *m);
}

/* ---- sounds ------------------------------------------------------------------------------------------------------------------------ */

/* The sound chip's ADPCM: 4 bits for each step, the lower ones first. Three say how large it is, from 1/8 to 15/8 of the step size, and the
 * fourth is its sign. The larger it was, the larger the steps become. */
static void sound_decode(const uint8_t *from, uint32_t count, int16_t *to)
{
    enum { SMALLEST = 127, LARGEST = 24576 };
    static const int16_t grows[8] = {230, 230, 230, 230, 307, 409, 512, 614}; /* 256 is as large as before */
    int32_t now = 0, size = SMALLEST;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t four = from[i / 2] >> (4 * (i & 1)) & 15u;
        int32_t by = size * (int32_t)(1 + 2 * (four & 7u)) / 8;
        if (by > INT16_MAX) by = INT16_MAX;
        now += four & 8u ? -by : by;
        now = now > INT16_MAX ? INT16_MAX : now < INT16_MIN ? INT16_MIN : now;
        to[i] = (int16_t)now;
        size = size * grows[four & 7u] / 256;
        size = size > LARGEST ? LARGEST : size < SMALLEST ? SMALLEST : size;
    }
}
/* A .KAT file: how many sounds there are, and 44 bytes for each: a 1, where it is, how many bytes it has, how many samples a second, a
 * word, and a 4 for this kind of ADPCM. */
bool omk4_gold_bank_parse(const uint8_t *kat, size_t bytes, const uint32_t *numbers, uint32_t count, Omk4GoldSound *give, void *user)
{
    enum { HEAD = 4, ENTRY = 44, ADPCM = 4, MOST_BYTES = 1 << 20 };
    if (!kat || bytes < HEAD) return false;
    uint32_t there = omk4_read_u32_le(kat);
    if (there > (bytes - HEAD) / ENTRY) return false;
    for (uint32_t i = 0; i < there && i < count; i++) {
        const uint8_t *entry = kat + HEAD + (size_t)i * ENTRY;
        uint32_t at = omk4_read_u32_le(entry + 4), length = omk4_read_u32_le(entry + 8), rate = omk4_read_u32_le(entry + 12);
        if (omk4_read_u32_le(entry + 20) != ADPCM || rate < 4000 || rate > 48000 || !length || length > MOST_BYTES || at > bytes || bytes - at < length) return false;
        Omk4PcmBuffer sound = {.samples = malloc(2 * sizeof(int16_t) * (size_t)length), .frame_count = 2 * length, .sample_rate = rate, .channels = 1, .orig_bits = 16};
        if (!sound.samples) return false;
        sound_decode(kat + at, sound.frame_count, sound.samples);
        give(user, numbers[i], &sound);
        free(sound.samples);
    }
    return true;
}
/* In the program there are two lists with an address for each bank. One goes to the name of its file, and the other to a pair of words for
 * each of its sounds: five times its number, and how loud it is. A -1 ends them. */
bool omk4_gold_bank_read(Omk4GoldDisc *d, uint32_t bank, Omk4GoldSound *give, void *user)
{
    enum { MOST_SOUNDS = 256, MOST_NAME = 16, STEP = 5 };
    const uint32_t base = 0x8C010000u, sounds = 0x8C2EB964u, names = 0x8C2EB9C8u;
    if (!d || !give || bank >= OMK4_GOLD_BANKS || d->program_bytes < names - base + 4 * OMK4_GOLD_BANKS) return false;
    uint32_t list = omk4_read_u32_le(d->program + (sounds - base) + 4 * bank) - base, name = omk4_read_u32_le(d->program + (names - base) + 4 * bank) - base;
    char file[MOST_NAME] = "";
    for (uint32_t i = 0; i + 1 < MOST_NAME && name < d->program_bytes && (file[i] = (char)d->program[name]); i++, name++) {}
    uint32_t number[MOST_SOUNDS], count = 0;
    for (; count < MOST_SOUNDS && list <= d->program_bytes && d->program_bytes - list >= 8; list += 8, count++) {
        uint32_t code = omk4_read_u32_le(d->program + list);
        if (code == UINT32_MAX) break;
        number[count] = code / STEP;
    }
    size_t bytes = 0;
    uint8_t *kat = omk4_gold_read(d, file, &bytes);
    bool good = omk4_gold_bank_parse(kat, bytes, number, count, give, user);
    free(kat);
    return good;
}
