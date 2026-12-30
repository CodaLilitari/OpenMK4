/*
 * OpenMK4 - A prototype of Mortal Kombat 4 for the Dreamcast (omk4_proto.h). docs/file-formats.md describes its files.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_proto.h"

#include "omk4_fsys.h"
#include "omk4_lost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PROGRAM      "MK4S4FL.elf"
#define PROGRAM_HASH UINT64_C(0x6e1d44743d333698) /* FNV-1a */

struct Omk4Proto {
    char     folder[OMK4_MAX_PATH]; /* where the program is */
    uint8_t *lists;
};

/* ---- its files ---- */

/* An ELF for the SH-4: where each part of it goes is said in the program headers. */
static bool lists_load(const uint8_t *elf, size_t bytes, uint8_t *to)
{
    enum { HEAD = 52, PART = 32, LOADED = 1 };
    if (bytes < HEAD || memcmp(elf, "\177ELF", 4) != 0) return false;
    const size_t parts = omk4_read_u32_le(elf + 28), count = omk4_read_u16_le(elf + 44);
    if (parts > bytes || (bytes - parts) / PART < count) return false;
    bool any = false;
    for (size_t i = 0; i < count; i++) {
        const uint8_t *part = elf + parts + i * PART;
        const uint32_t offset = omk4_read_u32_le(part + 4), address = omk4_read_u32_le(part + 8), size = omk4_read_u32_le(part + 16);
        if (omk4_read_u32_le(part) != LOADED || !size || address < OMK4_PROTO_LISTS || address >= OMK4_PROTO_LISTS_END) continue;
        if (size > OMK4_PROTO_LISTS_END - address || offset > bytes || bytes - offset < size) return false;
        memcpy(to + (address - OMK4_PROTO_LISTS), elf + offset, size);
        any = true;
    }
    return any;
}
/* `folder`, and then what is in it. False: that is too long. */
static bool path_of(char to[OMK4_MAX_PATH], const char *folder, const char *inside)
{
    const size_t length = strlen(folder);
    const char *between = length && folder[length - 1] != '/' && folder[length - 1] != '\\' ? "/" : "";
    const int all = snprintf(to, OMK4_MAX_PATH, "%s%s%s", folder, between, inside);
    return all > 0 && all < (int)OMK4_MAX_PATH;
}
static Omk4Proto *proto_open(const char *path, const char **why, bool any)
{
    const char *nobody = NULL;
    if (!why) why = &nobody;
    *why = "There is no prototype for the Dreamcast.";
    if (!path || !*path || strlen(path) >= OMK4_MAX_PATH) return NULL;
    *why = "This is not the prototype's program, MK4S4FL.elf, nor a folder that has it.";
    /* The program itself, or where it may be in a folder. */
    static const char *const places[] = {PROGRAM, "EXE/" PROGRAM, "MK4 Dreamcast prototype/EXE/" PROGRAM};
    char      file[OMK4_MAX_PATH];
    size_t    bytes = 0;
    uint8_t  *elf = NULL;
    const size_t length = strlen(path);
    if (length > 4 && path[length - 4] == '.') {
        strcpy(file, path);
        elf = omk4_file_read_all(file, &bytes);
    }
    for (size_t i = 0; !elf && i < sizeof places / sizeof *places; i++) if (path_of(file, path, places[i])) elf = omk4_file_read_all(file, &bytes);
    if (!elf) return NULL;
    Omk4Proto *p = calloc(1, sizeof *p);
    if (p) p->lists = calloc(1, OMK4_PROTO_LISTS_END - OMK4_PROTO_LISTS);
    if (!any && omk4_fnv1a64(elf, bytes) != PROGRAM_HASH) *why = "This is another prototype than the one of 13 October 1998, or it is damaged.";
    else if (p && p->lists && lists_load(elf, bytes, p->lists)) *why = NULL;
    free(elf);
    if (*why) {
        omk4_proto_close(p);
        return NULL;
    }
    size_t end = strlen(file);
    while (end && file[end - 1] != '/' && file[end - 1] != '\\') end--;
    memcpy(p->folder, file, end);
    if (!end) strcpy(p->folder, "./");
    return p;
}
Omk4Proto *omk4_proto_open(const char *path, const char **why) { return proto_open(path, why, false); }
Omk4Proto *omk4_proto_open_any(const char *path, const char **why) { return proto_open(path, why, true); }
void omk4_proto_close(Omk4Proto *p)
{
    if (!p) return;
    free(p->lists);
    free(p);
}
const uint8_t *omk4_proto_lists(const Omk4Proto *p, size_t *bytes)
{
    if (bytes) *bytes = p ? OMK4_PROTO_LISTS_END - OMK4_PROTO_LISTS : 0;
    return p ? p->lists : NULL;
}

/* ---- models: as the PC version's, but corners and places on a page are floats ---- */

enum { HEAD = 12, MESH = 16, CORNER = 24, FACE = 28, FLAT = 0x80, SIDE = 256, MOST_PAGES = 32, MOST_TRIANGLES = 60000 };

typedef struct Reader {
    const uint8_t *geo;
    size_t         bytes, pages_at;
    uint32_t       pages, rock;                    /* the page that rock_add gave it */
    const uint8_t *page[MOST_PAGES], *end[MOST_PAGES];                /* its head, and where its texels end */
    bool           solid[MOST_PAGES], cut[MOST_PAGES];                /* what its triangles are like */
    uint32_t       solid_tile[MOST_PAGES], cut_tile[MOST_PAGES];
} Reader;

static float real(const uint8_t *p)
{
    const uint32_t bits = omk4_read_u32_le(p);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value > -1e5f && value < 1e5f ? value : 0;
}
/* Distances count from the place where they stand. */
static size_t from_here(const Reader *r, size_t at) { return at + (size_t)(int64_t)(int32_t)omk4_read_u32_le(r->geo + at); }
static bool is_there(const Reader *r, size_t at, size_t size) { return at >= HEAD && at <= r->pages_at && r->pages_at - at >= size; }

static bool pages_find(Reader *r)
{
    enum { ITS_HEAD = 8 };
    if (r->bytes < HEAD + 4 || memcmp(r->geo, "0.1v", 4) != 0) return false;
    r->pages_at = 4 + (size_t)omk4_read_u32_le(r->geo + 4);
    if (r->pages_at < HEAD || r->pages_at > r->bytes - 4) return false;
    r->pages = omk4_read_u32_le(r->geo + r->pages_at);
    if (r->pages > MOST_PAGES) return false;
    size_t at = r->pages_at + 4;
    for (uint32_t i = 0; i < r->pages; i++) {
        if (r->bytes - at < ITS_HEAD) return false;
        r->page[i] = r->geo + at;
        size_t packed = omk4_read_u32_le(r->geo + at + 4) & ~1u, left = r->bytes - at - ITS_HEAD;
        if (packed == left + 1) packed = left;     /* it is rounded up, but the file ends */
        if (omk4_read_u16_le(r->geo + at) > SIDE || omk4_read_u16_le(r->geo + at + 2) > SIDE || left < packed) return false;
        at += ITS_HEAD + packed;
        r->end[i] = r->geo + at;
    }
    return true;
}
/* Four rocks float around Wind World, two meshes of WIND_GEO. In this prototype their sides show the sky and lightning: these pictures lie where
 * that of the rock should be, which is not in the file. But the cliff has the same one, in the same corner of a page of FOREST_G. */
enum { ROCKS = 6, ROCKS_END = 8, NOT_THE_ROCK = 0, CLIFFS_PAGE = 2 };
static void rock_add(Reader *r, const Reader *forest)
{
    if (forest->pages <= CLIFFS_PAGE || !r->pages || r->pages >= MOST_PAGES) return;
    r->rock = r->pages++;
    r->page[r->rock] = forest->page[CLIFFS_PAGE];
    r->end[r->rock] = forest->end[CLIFFS_PAGE];
}
/* A page's texels, 5 bits for each colour. One whose uppermost bit is set is followed by how often it comes. What is missing stays 0. */
static void page_unpack(const Reader *r, uint32_t page, uint16_t to[SIDE * SIDE])
{
    const uint8_t *from = r->page[page], *end = r->end[page];
    const uint32_t wide = omk4_read_u16_le(from), high = omk4_read_u16_le(from + 2);
    memset(to, 0, SIDE * SIDE * sizeof *to);
    from += 8;
    for (uint32_t y = 0; y < high; y++) {
        for (uint32_t x = 0; x < wide;) {
            if (end - from < 2) return;
            const uint16_t texel = omk4_read_u16_le(from);
            uint32_t       times = 1;
            from += 2;
            if (texel & 0x8000u) {
                if (from == end) return;
                times = *from++;
            }
            for (; times && x < wide; times--) to[y * SIDE + x++] = texel & 0x7FFFu;
        }
    }
}
/* Where nothing is, a colour from beside it. Otherwise the edges of what is cut out get dark when the picture is made larger. */
static void colours_go_on(uint8_t *rgba, size_t row, uint32_t wide, uint32_t high)
{
    enum { TEXELS = 3 };
    for (int step = 0; step < TEXELS; step++) {
        for (uint32_t y = 0; y < high; y++) {
            for (uint32_t x = 0; x < wide; x++) {
                uint8_t *to = rgba + y * row + 4 * (size_t)x;
                if (to[3]) continue;
                uint32_t sum[3] = {0, 0, 0}, count = 0;
                for (int k = 0; k < 9; k++) {
                    const uint32_t nx = x + (uint32_t)(k % 3) - 1u, ny = y + (uint32_t)(k / 3) - 1u;
                    if (nx >= wide || ny >= high) continue;
                    const uint8_t *n = rgba + ny * row + 4 * (size_t)nx;
                    if (!n[3] || n[3] == step + 1) continue; /* only what was there before this step */
                    for (size_t c = 0; c < 3; c++) sum[c] += n[c];
                    count++;
                }
                if (!count) continue;
                for (size_t c = 0; c < 3; c++) to[c] = (uint8_t)(sum[c] / count);
                to[3] = (uint8_t)(step + 1);       /* for now. It ends as 0 */
            }
        }
    }
    for (uint32_t y = 0; y < high; y++) for (uint32_t x = 0; x < wide; x++) if (rgba[y * row + 4 * (size_t)x + 3] != 255) rgba[y * row + 4 * (size_t)x + 3] = 0;
}
/* Sixteen of the pages go on one of ours, four in a row, and each gets a wider edge: when a picture is made smaller, what lies side by side flows
 * together. A page with cut out pictures is there a second time, because black is a colour for the others. */
enum { IN_A_ROW = 4, ON_ONE = IN_A_ROW * IN_A_ROW, EDGE = 8, TILE = SIDE + 2 * EDGE };
static size_t without_edge(size_t at) { return at < EDGE ? 0 : at - EDGE < SIDE ? at - EDGE : SIDE - 1; }
static bool pages_make(Reader *r, Omk4GoldModel *m)
{
    uint32_t tiles = 0;
    for (uint32_t i = 0; i < r->pages; i++) if (r->solid[i]) r->solid_tile[i] = tiles++;
    for (uint32_t i = 0; i < r->pages; i++) if (r->cut[i]) r->cut_tile[i] = tiles++;
    if (tiles > OMK4_GOLD_PAGES * ON_ONE) return false;
    uint16_t *texel = malloc(SIDE * SIDE * sizeof *texel);
    if (!texel) return false;
    for (; m->pages * ON_ONE < tiles; m->pages++) {
        Omk4GoldPage *p = &m->page[m->pages];
        const uint32_t here = tiles - m->pages * ON_ONE < ON_ONE ? tiles - m->pages * ON_ONE : ON_ONE;
        p->width = (here < IN_A_ROW ? here : IN_A_ROW) * TILE;
        p->height = (here + IN_A_ROW - 1) / IN_A_ROW * TILE;
        if (!(p->rgba = calloc((size_t)p->width * p->height, 4))) {
            free(texel);
            return false;
        }
    }
    for (uint32_t i = 0; i < 2 * r->pages; i++) {
        const uint32_t page = i / 2;
        const bool     cut = i & 1;
        if (!(cut ? r->cut : r->solid)[page]) continue;
        const uint32_t tile = (cut ? r->cut_tile : r->solid_tile)[page], column = tile % IN_A_ROW, row = tile % ON_ONE / IN_A_ROW;
        Omk4GoldPage  *p = &m->page[tile / ON_ONE];
        const size_t   line = 4 * (size_t)p->width;
        uint8_t       *at = p->rgba + row * TILE * line + 4 * (size_t)column * TILE;
        page_unpack(r, page, texel);
        for (size_t y = 0; y < TILE; y++) {
            for (size_t x = 0; x < TILE; x++) {
                const uint16_t t = texel[without_edge(y) * SIDE + without_edge(x)];
                uint8_t       *to = at + y * line + 4 * x;
                for (uint32_t c = 0; c < 3; c++) {
                    const uint32_t five = t >> (10 - 5 * c) & 31u;
                    to[c] = (uint8_t)(five << 3 | five >> 2);
                }
                to[3] = !cut || t ? 255 : 0;
            }
        }
        if (cut) colours_go_on(at, line, TILE, TILE);
    }
    free(texel);
    return true;
}

/* All triangles of a mesh. With no model they are only looked at: whether they are there, and what they need of the pages. */
static bool mesh_read(Reader *r, uint32_t number, Omk4GoldModel *m, uint32_t *triangles)
{
    const size_t head = HEAD + (size_t)number * MESH;
    size_t corners = from_here(r, head + 4), strip = from_here(r, head + 8), faces = from_here(r, head + 12);
    Omk4GoldMesh *mesh = m ? &m->mesh[number] : NULL;
    if (!omk4_read_u32_le(r->geo + head + 4)) return true;                        /* nothing at all */
    for (;; strip += 4) {
        if (!is_there(r, strip, 4)) return false;
        const uint32_t how = omk4_read_u16_le(r->geo + strip), more = omk4_read_u16_le(r->geo + strip + 2);
        if (more & 0x8000u) return true;
        const uint32_t count = more + 1;
        if (!is_there(r, corners, (size_t)(count + 2) * CORNER) || !is_there(r, faces, (size_t)count * FACE)) return false;
        for (uint32_t i = 0; i < count; i++, corners += CORNER, faces += FACE) {
            const uint32_t face = omk4_read_u32_le(r->geo + faces), its_page = face & 0xFFu;
            const uint32_t page = r->rock && number >= ROCKS && number < ROCKS_END && its_page == NOT_THE_ROCK ? r->rock : its_page;
            const bool     added = how & 0x100u, cut = !added && face & 0x100u;
            if (page >= r->pages || ++*triangles > MOST_TRIANGLES) return false;
            (cut ? r->cut : r->solid)[page] = true;
            if (!m) continue;
            const uint32_t tile = (cut ? r->cut_tile : r->solid_tile)[page];
            const uint8_t  mode = added ? OMK4_GOLD_ADDED : cut ? OMK4_GOLD_CUT_OUT : OMK4_GOLD_SOLID, on = (uint8_t)(tile / ON_ONE);
            Omk4GoldRun *run = mesh->runs ? &m->run[m->runs - 1] : NULL;
            if (!run || run->page != on || run->mode != mode) {
                run = &m->run[m->runs++];
                *run = (Omk4GoldRun){m->indices, 0, on, mode};
                mesh->runs++;
            }
            /* Every other one of a strip goes round the other way. */
            static const uint8_t ways[2][3] = {{0, 2, 1}, {0, 1, 2}};
            const uint8_t *order = ways[(i ^ how) & 1u];
            for (int c = 0; c < 3; c++) {
                const uint8_t *from = r->geo + corners + (size_t)order[c] * CORNER, *uv = r->geo + faces + 4 + (size_t)order[c] * 8;
                Omk4GoldCorner *to = &m->corner[m->corners];
                for (size_t k = 0; k < 3; k++) {
                    to->place[k] = real(from + 4 * k);
                    to->normal[k] = real(from + 12 + 4 * ((k + 1) % 3));          /* z comes first */
                }
                to->u = (real(uv) * SIDE + (float)(tile % IN_A_ROW * TILE + EDGE)) / (float)m->page[on].width;
                to->v = (real(uv + 4) * SIDE + (float)(tile % ON_ONE / IN_A_ROW * TILE + EDGE)) / (float)m->page[on].height;
                m->index[m->indices++] = m->corners++;
            }
            run->count += 3;
        }
        corners += 2 * CORNER;
    }
}
/* There is no number of meshes. Their heads end where the first of what they point to begins. */
static uint32_t meshes_count(const Reader *r)
{
    size_t end = r->pages_at;
    uint32_t count = 0;
    for (size_t at = HEAD; at + MESH <= end; at += MESH, count++) {
        const bool flat = r->geo[at] & FLAT;
        if (!flat && !omk4_read_u32_le(r->geo + at + 4)) continue;
        const size_t first = from_here(r, at + (flat ? 12 : 8));
        if (first > at && first < end) end = first;
    }
    return count;
}
static bool model_make(Reader *r, Omk4GoldModel *m)
{
    uint32_t triangles = 0;
    const uint32_t meshes = meshes_count(r);
    for (uint32_t i = 0; i < meshes; i++) if (!(r->geo[HEAD + i * MESH] & FLAT) && !mesh_read(r, i, NULL, &triangles)) return false;
    m->mesh = calloc(meshes ? meshes : 1, sizeof *m->mesh);
    m->run = calloc(triangles ? triangles : 1, sizeof *m->run);
    m->corner = calloc(triangles ? 3u * triangles : 1, sizeof *m->corner);
    m->index = calloc(triangles ? 3u * triangles : 1, sizeof *m->index);
    m->meshes = meshes;
    bool good = m->mesh && m->run && m->corner && m->index && pages_make(r, m);
    triangles = 0;
    for (uint32_t i = 0; good && i < meshes; i++) {
        const uint8_t kind = r->geo[HEAD + i * MESH];
        m->mesh[i] = (Omk4GoldMesh){(kind & FLAT) != 0, kind, m->runs, 0};
        if (!(kind & FLAT)) good = mesh_read(r, i, m, &triangles);
    }
    if (!good) omk4_gold_model_free(m);
    return good;
}
bool omk4_proto_model_parse(const uint8_t *geo, size_t bytes, Omk4GoldModel *m)
{
    if (!m) return false;
    memset(m, 0, sizeof *m);
    Reader r = {.geo = geo, .bytes = bytes};
    return geo && pages_find(&r) && model_make(&r, m);
}

static uint8_t *geo_load(const Omk4Proto *p, const char *name, size_t *bytes)
{
    static const char *const places[] = {"../GEOFL/", "GEOFL/", ""};
    uint8_t *geo = NULL;
    for (size_t i = 0; !geo && i < sizeof places / sizeof *places; i++) {
        char inside[64], file[OMK4_MAX_PATH];
        if (snprintf(inside, sizeof inside, "%s%s.GEO", places[i], name) < (int)sizeof inside && path_of(file, p->folder, inside))
            geo = omk4_file_read_all(file, bytes);
    }
    return geo;
}
bool omk4_proto_model_read(Omk4Proto *p, const char *name, Omk4GoldModel *m)
{
    if (!p || !name || !m) return false;
    memset(m, 0, sizeof *m);
    const bool hell = !strcmp(name, "HELL_GEO");   /* no such file. It is made of another (omk4_lost.h) */
    Reader   r = {0}, forest = {0};
    uint8_t *geo = geo_load(p, hell ? "ENDINGS_" : name, &r.bytes), *more = NULL;
    if (hell && geo) {
        uint8_t *made = omk4_hell_geo(geo, r.bytes, true, &r.bytes);
        free(geo);
        geo = made;
    }
    r.geo = geo;
    bool good = geo && pages_find(&r);
    if (good && !strcmp(name, "WIND_GEO") && (forest.geo = more = geo_load(p, "FOREST_G", &forest.bytes)) && pages_find(&forest)) rock_add(&r, &forest);
    good = good && model_make(&r, m);
    free(more);
    free(geo);
    return good;
}
