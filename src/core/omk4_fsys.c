/*
 * OpenMK4 - FILESYS.DAT archive reader, path discovery, and loose overrides.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "omk4_fsys.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static int omk4_fseek64(FILE *fp, int64_t off, int whence)
{
#if defined(_WIN32)
    return _fseeki64(fp, off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static int64_t omk4_ftell64(FILE *fp)
{
#if defined(_WIN32)
    return (int64_t)_ftelli64(fp);
#else
    return (int64_t)ftello(fp);
#endif
}

static int omk4_ascii_tolower(int c)
{
    if (c >= 'A' && c <= 'Z') {
        return c + 0x20;
    }
    return c;
}

static int omk4_strcasecmp_ascii(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        int ca = omk4_ascii_tolower((unsigned char)*a);
        int cb = omk4_ascii_tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        ++a;
        ++b;
    }
    return omk4_ascii_tolower((unsigned char)*a) - omk4_ascii_tolower((unsigned char)*b);
}

static bool omk4_is_dir(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
#else
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    return S_ISDIR(st.st_mode);
#endif
}

static bool omk4_is_file(const char *path)
{
    if (path == NULL || path[0] == '\0') {
        return false;
    }
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
#else
    struct stat st;
    if (stat(path, &st) != 0) {
        return false;
    }
    return S_ISREG(st.st_mode);
#endif
}

static void omk4_copy_str(char *dst, size_t dst_cap, const char *src)
{
    if (dst == NULL || dst_cap == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_cap) {
        n = dst_cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void omk4_parent_dir(const char *path, char *out_dir, size_t out_cap)
{
    omk4_copy_str(out_dir, out_cap, path);
    size_t len = strlen(out_dir);
    while (len > 0u && (out_dir[len - 1u] == '/' || out_dir[len - 1u] == '\\')) {
        out_dir[--len] = '\0';
    }
    while (len > 0u && out_dir[len - 1u] != '/' && out_dir[len - 1u] != '\\') {
        --len;
    }
    if (len == 0u) {
        omk4_copy_str(out_dir, out_cap, ".");
    } else {
        while (len > 1u && (out_dir[len - 1u] == '/' || out_dir[len - 1u] == '\\')) {
            --len;
        }
        out_dir[len] = '\0';
    }
}

void omk4_fsys_normalize_path(const char *path, char *out, size_t out_cap)
{
    if (out == NULL || out_cap == 0u) {
        return;
    }
    if (path == NULL) {
        out[0] = '\0';
        return;
    }
    size_t limit = out_cap - 1u;
    if (limit > OMK4_FSYS_MAX_PATH) {
        limit = OMK4_FSYS_MAX_PATH;
    }
    size_t i = 0u;
    for (; i < limit && path[i] != '\0'; ++i) {
        uint8_t c = (uint8_t)path[i];
        if (c >= 'a' && c <= 'z') {
            c = (uint8_t)(c - 0x20u);
        }
        out[i] = (char)c;
    }
    out[i] = '\0';
}

uint32_t omk4_fsys_hash_name(const char *path)
{
    if (path == NULL) {
        return 0u;
    }
    uint32_t h = 0u;
    size_t i = 0u;
    for (; i < OMK4_FSYS_MAX_PATH && path[i] != '\0'; ++i) {
        uint8_t c = (uint8_t)path[i];
        if (c >= 'a' && c <= 'z') {
            c = (uint8_t)(c - 0x20u);
        }
        /* Match CD FSYS_HashName (0x004B14C0): sign-extend as signed char. */
        int32_t sc = (int32_t)(int8_t)c;
        uint32_t shift = (uint32_t)((i & 3u) * 8u);
        h += ((uint32_t)sc) << shift;
    }
    return h + (uint32_t)i;
}

Omk4Result omk4_fsys_find_file_ci(const char *dir, const char *filename,
                                  char *out_path, size_t out_cap)
{
    if (dir == NULL || filename == NULL || out_path == NULL || out_cap == 0u) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (dir[0] == '\0' || filename[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }

    /* Fast exact check first. */
    int n = snprintf(out_path, out_cap, "%s/%s", dir, filename);
    if (n > 0 && (size_t)n < out_cap && omk4_is_file(out_path)) {
        return OMK4_OK;
    }

#if defined(_WIN32)
    char pattern[OMK4_MAX_PATH];
    int pn = snprintf(pattern, sizeof(pattern), "%s\\*", dir);
    if (pn <= 0 || (size_t)pn >= sizeof(pattern)) {
        return OMK4_ERR_BOUNDS;
    }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return OMK4_ERR_NOT_FOUND;
    }
    Omk4Result res = OMK4_ERR_NOT_FOUND;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            continue;
        }
        if (omk4_strcasecmp_ascii(fd.cFileName, filename) == 0) {
            int wn = snprintf(out_path, out_cap, "%s\\%s", dir, fd.cFileName);
            res = (wn > 0 && (size_t)wn < out_cap) ? OMK4_OK : OMK4_ERR_BOUNDS;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return res;
#else
    DIR *dp = opendir(dir);
    if (dp == NULL) {
        return OMK4_ERR_NOT_FOUND;
    }
    Omk4Result res = OMK4_ERR_NOT_FOUND;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (omk4_strcasecmp_ascii(de->d_name, filename) == 0) {
            int wn = snprintf(out_path, out_cap, "%s/%s", dir, de->d_name);
            if (wn > 0 && (size_t)wn < out_cap && omk4_is_file(out_path)) {
                res = OMK4_OK;
                break;
            }
        }
    }
    closedir(dp);
    return res;
#endif
}

static bool omk4_dir_has_fsys(const char *dir, char *out_dir, size_t out_cap)
{
    char probe[OMK4_MAX_PATH];
    if (!omk4_is_dir(dir)) {
        return false;
    }
    if (omk4_fsys_find_file_ci(dir, "FILESYS.DAT", probe, sizeof(probe)) == OMK4_OK) {
        omk4_copy_str(out_dir, out_cap, dir);
        return true;
    }
    const char *subdirs[2] = { "DATA", "data" };
    for (size_t i = 0u; i < 2u; ++i) {
        char sub[OMK4_MAX_PATH];
        int n = snprintf(sub, sizeof(sub), "%s/%s", dir, subdirs[i]);
        if (n > 0 && (size_t)n < sizeof(sub) && omk4_is_dir(sub)) {
            if (omk4_fsys_find_file_ci(sub, "FILESYS.DAT", probe, sizeof(probe)) == OMK4_OK) {
                omk4_copy_str(out_dir, out_cap, sub);
                return true;
            }
        }
    }
    return false;
}

Omk4Result omk4_fsys_discover_data_dir(const char *cli_data_dir,
                                       char *out_dir, size_t out_cap)
{
    if (out_dir == NULL || out_cap == 0u) {
        return OMK4_ERR_INVALID_ARG;
    }
    out_dir[0] = '\0';

    if (cli_data_dir != NULL && cli_data_dir[0] != '\0') {
        if (omk4_is_file(cli_data_dir)) {
            omk4_parent_dir(cli_data_dir, out_dir, out_cap);
            return OMK4_OK;
        }
        if (omk4_dir_has_fsys(cli_data_dir, out_dir, out_cap)) {
            return OMK4_OK;
        }
        return OMK4_ERR_NOT_FOUND;
    }

    const char *env_dir = getenv("OPENMK4_DATA_DIR");
    if (env_dir != NULL && env_dir[0] != '\0') {
        if (omk4_is_file(env_dir)) {
            omk4_parent_dir(env_dir, out_dir, out_cap);
            return OMK4_OK;
        }
        if (omk4_dir_has_fsys(env_dir, out_dir, out_cap)) {
            return OMK4_OK;
        }
    }

    const char *candidates[] = {
        ".",
        "..",
        "./install",
        "../install",
        "./gog",
        "../gog"
    };
    for (size_t i = 0u; i < sizeof(candidates) / sizeof(candidates[0]); ++i) {
        if (omk4_dir_has_fsys(candidates[i], out_dir, out_cap)) {
            return OMK4_OK;
        }
    }

    return OMK4_ERR_NOT_FOUND;
}

Omk4Result omk4_fsys_open(Omk4FsysArchive *arc, const char *data_dir_or_file)
{
    if (arc == NULL || data_dir_or_file == NULL || data_dir_or_file[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(arc, 0, sizeof(*arc));

    char fsys_path[OMK4_MAX_PATH];
    if (omk4_is_file(data_dir_or_file)) {
        omk4_copy_str(fsys_path, sizeof(fsys_path), data_dir_or_file);
        omk4_parent_dir(fsys_path, arc->data_dir, sizeof(arc->data_dir));
    } else if (omk4_is_dir(data_dir_or_file)) {
        char resolved_dir[OMK4_MAX_PATH];
        if (!omk4_dir_has_fsys(data_dir_or_file, resolved_dir, sizeof(resolved_dir))) {
            return OMK4_ERR_NOT_FOUND;
        }
        omk4_copy_str(arc->data_dir, sizeof(arc->data_dir), resolved_dir);
        Omk4Result fr = omk4_fsys_find_file_ci(resolved_dir, "FILESYS.DAT",
                                               fsys_path, sizeof(fsys_path));
        if (fr != OMK4_OK) {
            return fr;
        }
    } else {
        return OMK4_ERR_NOT_FOUND;
    }

    FILE *fp = fopen(fsys_path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_IO;
    }

    if (omk4_fseek64(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    int64_t fsz = omk4_ftell64(fp);
    if (fsz < (int64_t)OMK4_FSYS_HEADER_SIZE) {
        fclose(fp);
        return OMK4_ERR_FORMAT;
    }
    if (omk4_fseek64(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }

    uint8_t header[OMK4_FSYS_HEADER_SIZE];
    if (fread(header, 1u, OMK4_FSYS_HEADER_SIZE, fp) != OMK4_FSYS_HEADER_SIZE) {
        fclose(fp);
        return OMK4_ERR_IO;
    }

    uint32_t count = 0u;
    uint32_t prev_hash = 0u;
    for (uint32_t i = 0u; i < OMK4_FSYS_MAX_ENTRIES; ++i) {
        const uint8_t *p = header + (size_t)i * 12u;
        uint32_t h = omk4_read_u32_le(p + 0u);
        uint32_t off = omk4_read_u32_le(p + 4u);
        uint32_t sz = omk4_read_u32_le(p + 8u);
        if (h == 0u) {
            break;
        }
        if (count > 0u && h < prev_hash) {
            fclose(fp);
            return OMK4_ERR_FORMAT;
        }
        if ((uint64_t)off + (uint64_t)sz > (uint64_t)fsz) {
            fclose(fp);
            return OMK4_ERR_FORMAT;
        }
        arc->entries[count].hash = h;
        arc->entries[count].offset = off;
        arc->entries[count].size = sz;
        prev_hash = h;
        ++count;
    }

    arc->fp = fp;
    arc->file_size = (uint64_t)fsz;
    arc->entry_count = count;
    omk4_copy_str(arc->archive_path, sizeof(arc->archive_path), fsys_path);
    return OMK4_OK;
}

void omk4_fsys_close(Omk4FsysArchive *arc)
{
    if (arc == NULL) {
        return;
    }
    if (arc->fp != NULL) {
        fclose(arc->fp);
    }
    memset(arc, 0, sizeof(*arc));
}

void omk4_fsys_set_override_dir(Omk4FsysArchive *arc, const char *override_dir)
{
    if (arc == NULL) {
        return;
    }
    if (override_dir == NULL || override_dir[0] == '\0') {
        arc->override_dir[0] = '\0';
        arc->has_override_dir = false;
        return;
    }
    omk4_copy_str(arc->override_dir, sizeof(arc->override_dir), override_dir);
    arc->has_override_dir = true;
}

uint32_t omk4_fsys_entry_count(const Omk4FsysArchive *arc)
{
    return (arc != NULL) ? arc->entry_count : 0u;
}

const Omk4FsysEntry *omk4_fsys_entry_at(const Omk4FsysArchive *arc, uint32_t index)
{
    if (arc == NULL || index >= arc->entry_count) {
        return NULL;
    }
    return &arc->entries[index];
}

int32_t omk4_fsys_find_hash(const Omk4FsysArchive *arc, uint32_t hash)
{
    if (arc == NULL || arc->entry_count == 0u || hash == 0u) {
        return -1;
    }
    uint32_t lo = 0u;
    uint32_t hi = arc->entry_count;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        uint32_t mh = arc->entries[mid].hash;
        if (mh == hash) {
            return (int32_t)mid;
        }
        if (mh < hash) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return -1;
}

int32_t omk4_fsys_find_path(const Omk4FsysArchive *arc, const char *dev_path)
{
    if (arc == NULL || dev_path == NULL) {
        return -1;
    }
    return omk4_fsys_find_hash(arc, omk4_fsys_hash_name(dev_path));
}

/* Resolve a dev-machine path (e.g. c:\source\mk4\win\geogfx\sc_geo.geo) to a
 * loose override file under arc->override_dir, if present. */
static bool omk4_fsys_resolve_override(const Omk4FsysArchive *arc, const char *dev_path,
                                       char *out_path, size_t out_cap)
{
    if (arc == NULL || !arc->has_override_dir || dev_path == NULL) {
        return false;
    }

    /* Strip up to "\win\" if present, else strip leading drive prefix. */
    const char *rel = dev_path;
    for (const char *p = dev_path; *p != '\0'; ++p) {
        if ((p[0] == '\\' || p[0] == '/')
            && omk4_ascii_tolower((unsigned char)p[1]) == 'w'
            && omk4_ascii_tolower((unsigned char)p[2]) == 'i'
            && omk4_ascii_tolower((unsigned char)p[3]) == 'n'
            && (p[4] == '\\' || p[4] == '/')) {
            rel = p + 5;
            break;
        }
    }
    if (rel == dev_path && dev_path[0] != '\0' && dev_path[1] == ':') {
        rel = dev_path + 2;
        while (*rel == '\\' || *rel == '/') {
            ++rel;
        }
    }

    char clean[OMK4_MAX_PATH];
    size_t j = 0u;
    for (size_t i = 0u; rel[i] != '\0' && j + 1u < sizeof(clean); ++i) {
        char c = rel[i];
        clean[j++] = (c == '\\') ? '/' : c;
    }
    clean[j] = '\0';

    /* Reject path traversal attempts. */
    if (strstr(clean, "..") != NULL) {
        return false;
    }

    /* Split clean into subdir + basename and probe case-insensitively. */
    char *slash = strrchr(clean, '/');
    char dir_buf[OMK4_MAX_PATH];
    const char *base = clean;
    if (slash != NULL) {
        *slash = '\0';
        base = slash + 1;
        int n = snprintf(dir_buf, sizeof(dir_buf), "%s/%s", arc->override_dir, clean);
        if (n <= 0 || (size_t)n >= sizeof(dir_buf)) {
            return false;
        }
    } else {
        omk4_copy_str(dir_buf, sizeof(dir_buf), arc->override_dir);
    }

    if (omk4_fsys_find_file_ci(dir_buf, base, out_path, out_cap) == OMK4_OK) {
        return true;
    }
    /* Also allow flat override directory (basename directly inside override_dir). */
    if (slash != NULL
        && omk4_fsys_find_file_ci(arc->override_dir, base, out_path, out_cap) == OMK4_OK) {
        return true;
    }
    return false;
}

static Omk4Result omk4_read_whole_file(const char *path, uint8_t **out_data, size_t *out_size)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_IO;
    }
    if (omk4_fseek64(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    int64_t sz = omk4_ftell64(fp);
    if (sz < 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    if (omk4_fseek64(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    size_t alloc_sz = (sz > 0) ? (size_t)sz : 1u;
    uint8_t *buf = (uint8_t *)malloc(alloc_sz);
    if (buf == NULL) {
        fclose(fp);
        return OMK4_ERR_NO_MEM;
    }
    if (sz > 0 && fread(buf, 1u, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return OMK4_ERR_IO;
    }
    fclose(fp);
    *out_data = buf;
    *out_size = (size_t)sz;
    return OMK4_OK;
}

Omk4Result omk4_fsys_read_index(const Omk4FsysArchive *arc, uint32_t index,
                                uint8_t **out_data, size_t *out_size)
{
    if (arc == NULL || arc->fp == NULL || out_data == NULL || out_size == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    *out_data = NULL;
    *out_size = 0u;
    if (index >= arc->entry_count) {
        return OMK4_ERR_BOUNDS;
    }
    const Omk4FsysEntry *e = &arc->entries[index];
    if (omk4_fseek64(arc->fp, (int64_t)e->offset, SEEK_SET) != 0) {
        return OMK4_ERR_IO;
    }
    size_t alloc_sz = (e->size > 0u) ? (size_t)e->size : 1u;
    uint8_t *buf = (uint8_t *)malloc(alloc_sz);
    if (buf == NULL) {
        return OMK4_ERR_NO_MEM;
    }
    if (e->size > 0u && fread(buf, 1u, (size_t)e->size, arc->fp) != (size_t)e->size) {
        free(buf);
        return OMK4_ERR_IO;
    }
    *out_data = buf;
    *out_size = (size_t)e->size;
    return OMK4_OK;
}

Omk4Result omk4_fsys_read_hash(const Omk4FsysArchive *arc, uint32_t hash,
                               uint8_t **out_data, size_t *out_size)
{
    int32_t idx = omk4_fsys_find_hash(arc, hash);
    if (idx < 0) {
        return OMK4_ERR_NOT_FOUND;
    }
    return omk4_fsys_read_index(arc, (uint32_t)idx, out_data, out_size);
}

Omk4Result omk4_fsys_read_path(const Omk4FsysArchive *arc, const char *dev_path,
                               uint8_t **out_data, size_t *out_size)
{
    if (arc == NULL || dev_path == NULL || out_data == NULL || out_size == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    char ov_path[OMK4_MAX_PATH];
    if (omk4_fsys_resolve_override(arc, dev_path, ov_path, sizeof(ov_path))) {
        return omk4_read_whole_file(ov_path, out_data, out_size);
    }
    int32_t idx = omk4_fsys_find_path(arc, dev_path);
    if (idx < 0) {
        return OMK4_ERR_NOT_FOUND;
    }
    return omk4_fsys_read_index(arc, (uint32_t)idx, out_data, out_size);
}

Omk4Result omk4_fsys_read_geo(const Omk4FsysArchive *arc, const char *geo_filename,
                              uint8_t **out_data, size_t *out_size)
{
    if (arc == NULL || geo_filename == NULL || geo_filename[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    char path[OMK4_MAX_PATH];
    int n = snprintf(path, sizeof(path), "%s%s", OMK4_FSYS_PREFIX_GEOGFX, geo_filename);
    if (n <= 0 || (size_t)n >= sizeof(path)) {
        return OMK4_ERR_BOUNDS;
    }
    return omk4_fsys_read_path(arc, path, out_data, out_size);
}

Omk4Result omk4_fsys_read_sound(const Omk4FsysArchive *arc, uint32_t sound_id,
                                uint8_t **out_data, size_t *out_size)
{
    if (arc == NULL || sound_id > 9999u) {
        return OMK4_ERR_INVALID_ARG;
    }
    char path[OMK4_MAX_PATH];
    int n = snprintf(path, sizeof(path), "%spcmk%04u.esf", OMK4_FSYS_PREFIX_SOUND, sound_id);
    if (n <= 0 || (size_t)n >= sizeof(path)) {
        return OMK4_ERR_BOUNDS;
    }
    return omk4_fsys_read_path(arc, path, out_data, out_size);
}

Omk4Result omk4_fsys_stream_open_index(const Omk4FsysArchive *arc, uint32_t index,
                                       Omk4FsysStream *st)
{
    if (arc == NULL || st == NULL || index >= arc->entry_count) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(st, 0, sizeof(*st));
    /* Open an independent FILE handle so multiple streams never collide. */
    FILE *fp = fopen(arc->archive_path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_IO;
    }
    const Omk4FsysEntry *e = &arc->entries[index];
    if (omk4_fseek64(fp, (int64_t)e->offset, SEEK_SET) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    st->fp = fp;
    st->owns_fp = true;
    st->base_offset = e->offset;
    st->size = e->size;
    st->pos = 0u;
    return OMK4_OK;
}

Omk4Result omk4_fsys_stream_open_path(const Omk4FsysArchive *arc, const char *dev_path,
                                      Omk4FsysStream *st)
{
    if (arc == NULL || dev_path == NULL || st == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(st, 0, sizeof(*st));
    char ov_path[OMK4_MAX_PATH];
    if (omk4_fsys_resolve_override(arc, dev_path, ov_path, sizeof(ov_path))) {
        FILE *fp = fopen(ov_path, "rb");
        if (fp == NULL) {
            return OMK4_ERR_IO;
        }
        if (omk4_fseek64(fp, 0, SEEK_END) != 0) {
            fclose(fp);
            return OMK4_ERR_IO;
        }
        int64_t sz = omk4_ftell64(fp);
        if (sz < 0 || omk4_fseek64(fp, 0, SEEK_SET) != 0) {
            fclose(fp);
            return OMK4_ERR_IO;
        }
        st->fp = fp;
        st->owns_fp = true;
        st->base_offset = 0u;
        st->size = (uint64_t)sz;
        st->pos = 0u;
        return OMK4_OK;
    }
    int32_t idx = omk4_fsys_find_path(arc, dev_path);
    if (idx < 0) {
        return OMK4_ERR_NOT_FOUND;
    }
    return omk4_fsys_stream_open_index(arc, (uint32_t)idx, st);
}

size_t omk4_fsys_stream_read(Omk4FsysStream *st, void *dst, size_t bytes)
{
    if (st == NULL || st->fp == NULL || dst == NULL || bytes == 0u) {
        return 0u;
    }
    if (st->pos >= st->size) {
        return 0u;
    }
    uint64_t avail = st->size - st->pos;
    size_t to_read = ((uint64_t)bytes > avail) ? (size_t)avail : bytes;
    size_t got = fread(dst, 1u, to_read, st->fp);
    st->pos += (uint64_t)got;
    return got;
}

Omk4Result omk4_fsys_stream_seek(Omk4FsysStream *st, int64_t offset, int whence)
{
    if (st == NULL || st->fp == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    int64_t target = 0;
    if (whence == SEEK_SET) {
        target = offset;
    } else if (whence == SEEK_CUR) {
        target = (int64_t)st->pos + offset;
    } else if (whence == SEEK_END) {
        target = (int64_t)st->size + offset;
    } else {
        return OMK4_ERR_INVALID_ARG;
    }
    if (target < 0 || (uint64_t)target > st->size) {
        return OMK4_ERR_BOUNDS;
    }
    if (omk4_fseek64(st->fp, (int64_t)st->base_offset + target, SEEK_SET) != 0) {
        return OMK4_ERR_IO;
    }
    st->pos = (uint64_t)target;
    return OMK4_OK;
}

uint64_t omk4_fsys_stream_tell(const Omk4FsysStream *st)
{
    return (st != NULL) ? st->pos : 0u;
}

uint64_t omk4_fsys_stream_size(const Omk4FsysStream *st)
{
    return (st != NULL) ? st->size : 0u;
}

void omk4_fsys_stream_close(Omk4FsysStream *st)
{
    if (st == NULL) {
        return;
    }
    if (st->fp != NULL && st->owns_fp) {
        fclose(st->fp);
    }
    memset(st, 0, sizeof(*st));
}
