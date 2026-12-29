/*
 * OpenMK4 - Install folder & disk image (.cue / .iso / .bin) asset importer.
 *
 * Implements clean-room ISO-9660 directory traversal over 2048-byte ISO and
 * 2352-byte raw MODE1/MODE2 CD-ROM binary tracks referenced directly or via
 * CUE sheets, plus folder validation for CD, GOG, and mounted CD-ROM installs.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "omk4_importer.h"
#include "omk4_cdmusic.h"
#include "omk4_fsys.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <direct.h>
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

#define OMK4_ISO_SECTOR_USER_BYTES 2048u
#define OMK4_ISO_PVD_LBA           16u
#define OMK4_ISO_MAX_FILES         128u
#define OMK4_ISO_MAX_DEPTH         5u

typedef struct Omk4IsoFileEntry {
    char     name[64];
    uint32_t extent_lba;
    uint32_t size;
    uint32_t dir_lba;
    bool     is_fsys;
    bool     is_ecm;
} Omk4IsoFileEntry;

typedef struct Omk4IsoScan {
    FILE            *fp;
    uint64_t         file_size;
    uint64_t         base_offset;
    uint32_t         sector_size;
    uint32_t         sector_data_offset;
    Omk4IsoFileEntry files[OMK4_ISO_MAX_FILES];
    uint32_t         file_count;
    int32_t          fsys_index;
    uint32_t         fsys_entry_count;
} Omk4IsoScan;

static int imp_fseek64(FILE *fp, int64_t off, int whence)
{
#if defined(_WIN32)
    return _fseeki64(fp, off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static int64_t imp_ftell64(FILE *fp)
{
#if defined(_WIN32)
    return (int64_t)_ftelli64(fp);
#else
    return (int64_t)ftello(fp);
#endif
}

static int imp_tolower(int c)
{
    return (c >= 'A' && c <= 'Z') ? (c + 0x20) : c;
}

static int imp_strcasecmp(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = imp_tolower((unsigned char)*a);
        int cb = imp_tolower((unsigned char)*b);
        if (ca != cb) {
            return ca - cb;
        }
        ++a;
        ++b;
    }
    return imp_tolower((unsigned char)*a) - imp_tolower((unsigned char)*b);
}

static bool imp_ends_with_ci(const char *str, const char *suffix)
{
    if (!str || !suffix) return false;
    size_t sl = strlen(str);
    size_t xl = strlen(suffix);
    if (sl < xl) return false;
    return imp_strcasecmp(str + sl - xl, suffix) == 0;
}

static void imp_copy_str(char *dst, size_t cap, const char *src)
{
    if (!dst || cap == 0u) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) n = cap - 1u;
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void imp_strip_trailing_seps(char *path)
{
    if (!path) return;
    size_t len = strlen(path);
    while (len > 1u && (path[len - 1u] == '/' || path[len - 1u] == '\\')) {
        /* Preserve Windows drive root like "C:\" */
        if (len == 3u && path[1] == ':') {
            break;
        }
        path[--len] = '\0';
    }
}

static void imp_parent_dir(const char *path, char *out, size_t cap)
{
    imp_copy_str(out, cap, path);
    imp_strip_trailing_seps(out);
    size_t len = strlen(out);
    while (len > 0u && out[len - 1u] != '/' && out[len - 1u] != '\\') {
        --len;
    }
    if (len == 0u) {
        imp_copy_str(out, cap, ".");
    } else {
        while (len > 1u && (out[len - 1u] == '/' || out[len - 1u] == '\\')) {
            if (len == 3u && out[1] == ':') break;
            --len;
        }
        out[len] = '\0';
    }
}

static bool imp_is_dir(const char *path)
{
    if (!path || !path[0]) return false;
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) != 0);
#else
    struct stat st;
    if (stat(path, &st) != 0) return false;
    return S_ISDIR(st.st_mode);
#endif
}

static bool imp_is_file(const char *path)
{
    if (!path || !path[0]) return false;
#if defined(_WIN32)
    DWORD attr = GetFileAttributesA(path);
    return (attr != INVALID_FILE_ATTRIBUTES) && ((attr & FILE_ATTRIBUTE_DIRECTORY) == 0);
#else
    struct stat st;
    if (stat(path, &st) != 0) return false;
    return S_ISREG(st.st_mode);
#endif
}

static bool imp_file_size(const char *path, uint64_t *out_size)
{
    if (!path || !path[0]) return false;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    if (imp_fseek64(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    int64_t sz = imp_ftell64(fp);
    fclose(fp);
    if (sz < 0) return false;
    if (out_size) *out_size = (uint64_t)sz;
    return true;
}

static bool imp_is_absolute(const char *path)
{
    if (!path || !path[0]) return false;
    if (path[0] == '/' || path[0] == '\\') return true;
    if (isalpha((unsigned char)path[0]) && path[1] == ':') return true;
    return false;
}

static bool imp_mkdir_one(const char *path)
{
    if (!path || !path[0]) return false;
    if (imp_is_dir(path)) return true;
#if defined(_WIN32)
    if (_mkdir(path) == 0) return true;
    return errno == EEXIST || imp_is_dir(path);
#else
    if (mkdir(path, 0755) == 0) return true;
    return errno == EEXIST || imp_is_dir(path);
#endif
}

Omk4Result omk4_importer_mkdir_p(const char *dir_path)
{
    if (!dir_path || !dir_path[0]) return OMK4_ERR_INVALID_ARG;
    char tmp[OMK4_MAX_PATH];
    imp_copy_str(tmp, sizeof(tmp), dir_path);
    imp_strip_trailing_seps(tmp);
    if (imp_is_dir(tmp)) return OMK4_OK;

    size_t len = strlen(tmp);
    size_t start = 0u;
    if (len >= 2u && isalpha((unsigned char)tmp[0]) && tmp[1] == ':') {
        start = 2u;
        if (tmp[start] == '/' || tmp[start] == '\\') start++;
    } else if (tmp[0] == '/' || tmp[0] == '\\') {
        start = 1u;
    }

    for (size_t i = start; i < len; ++i) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char saved = tmp[i];
            tmp[i] = '\0';
            if (tmp[0] && !imp_mkdir_one(tmp)) {
                tmp[i] = saved;
                return OMK4_ERR_IO;
            }
            tmp[i] = saved;
        }
    }
    return imp_mkdir_one(tmp) ? OMK4_OK : OMK4_ERR_IO;
}

/* Validate a 0x3000-byte FILESYS.DAT header buffer against total file size. */
static bool imp_validate_fsys_header(const uint8_t *hdr, size_t hdr_len,
                                     uint64_t fsys_size, uint32_t *out_entries)
{
    if (!hdr || hdr_len < OMK4_FSYS_HEADER_SIZE || fsys_size < OMK4_FSYS_HEADER_SIZE) {
        return false;
    }
    uint32_t count = 0u;
    for (uint32_t i = 0u; i < OMK4_FSYS_MAX_ENTRIES; ++i) {
        uint32_t h = omk4_read_u32_le(hdr + (size_t)i * 12u + 0u);
        uint32_t off = omk4_read_u32_le(hdr + (size_t)i * 12u + 4u);
        uint32_t sz = omk4_read_u32_le(hdr + (size_t)i * 12u + 8u);
        if (h == 0u && off == 0u && sz == 0u) {
            break;
        }
        if ((uint64_t)off + (uint64_t)sz > fsys_size) {
            return false;
        }
        count++;
    }
    if (count == 0u) {
        return false;
    }
    if (out_entries) *out_entries = count;
    return true;
}

static uint32_t imp_count_ecm_in_dir(const char *dir)
{
    if (!dir || !dir[0]) return 0u;
    uint32_t count = 0u;
#if defined(_WIN32)
    char pattern[OMK4_MAX_PATH];
    if (snprintf(pattern, sizeof(pattern), "%s\\*", dir) >= (int)sizeof(pattern)) return 0u;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0u;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        if (imp_ends_with_ci(fd.cFileName, ".ecm")) count++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *dp = opendir(dir);
    if (!dp) return 0u;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (imp_ends_with_ci(de->d_name, ".ecm")) count++;
    }
    closedir(dp);
#endif
    return count;
}

static bool imp_find_first_ext_in_dir(const char *dir, const char *ext,
                                      char *out_path, size_t out_cap)
{
    if (!dir || !dir[0] || !ext || !out_path || out_cap == 0u) return false;
#if defined(_WIN32)
    char pattern[OMK4_MAX_PATH];
    if (snprintf(pattern, sizeof(pattern), "%s\\*", dir) >= (int)sizeof(pattern)) return false;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool found = false;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) continue;
        if (imp_ends_with_ci(fd.cFileName, ext)) {
            int n = snprintf(out_path, out_cap, "%s\\%s", dir, fd.cFileName);
            if (n > 0 && (size_t)n < out_cap) found = true;
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
#else
    DIR *dp = opendir(dir);
    if (!dp) return false;
    bool found = false;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (imp_ends_with_ci(de->d_name, ext)) {
            int n = snprintf(out_path, out_cap, "%s/%s", dir, de->d_name);
            if (n > 0 && (size_t)n < out_cap && imp_is_file(out_path)) {
                found = true;
                break;
            }
        }
    }
    closedir(dp);
    return found;
#endif
}

/* ---- ISO-9660 + CUE/BIN Track Reader ---- */

static bool iso_read_sector(Omk4IsoScan *sc, uint32_t lba, uint8_t out_2048[OMK4_ISO_SECTOR_USER_BYTES])
{
    if (!sc || !sc->fp || sc->sector_size < OMK4_ISO_SECTOR_USER_BYTES) return false;
    uint64_t off = sc->base_offset +
                   (uint64_t)lba * (uint64_t)sc->sector_size +
                   (uint64_t)sc->sector_data_offset;
    if (off + OMK4_ISO_SECTOR_USER_BYTES > sc->file_size) return false;
    if (imp_fseek64(sc->fp, (int64_t)off, SEEK_SET) != 0) return false;
    return fread(out_2048, 1u, OMK4_ISO_SECTOR_USER_BYTES, sc->fp) == OMK4_ISO_SECTOR_USER_BYTES;
}

static bool iso_detect_geometry(Omk4IsoScan *sc, uint32_t hint_sector_size,
                                uint32_t hint_data_offset,
                                uint8_t pvd_out[OMK4_ISO_SECTOR_USER_BYTES])
{
    typedef struct GeomCand {
        uint32_t sec_sz;
        uint32_t data_off;
    } GeomCand;

    GeomCand cands[4];
    size_t n = 0u;
    if (hint_sector_size >= OMK4_ISO_SECTOR_USER_BYTES) {
        cands[n].sec_sz = hint_sector_size;
        cands[n].data_off = hint_data_offset;
        n++;
    }
    cands[n].sec_sz = 2048u; cands[n].data_off = 0u;  n++;
    cands[n].sec_sz = 2352u; cands[n].data_off = 16u; n++;
    cands[n].sec_sz = 2352u; cands[n].data_off = 24u; n++;

    for (size_t i = 0u; i < n; ++i) {
        sc->sector_size = cands[i].sec_sz;
        sc->sector_data_offset = cands[i].data_off;
        if (iso_read_sector(sc, OMK4_ISO_PVD_LBA, pvd_out)) {
            if (pvd_out[0] == 1u && memcmp(pvd_out + 1, "CD001\x01", 6) == 0) {
                return true;
            }
        }
    }
    return false;
}

static void iso_scan_directory(Omk4IsoScan *sc, uint32_t dir_lba, uint32_t dir_size, uint32_t depth)
{
    if (!sc || dir_size == 0u || depth > OMK4_ISO_MAX_DEPTH) return;
    /* Cap directory read to 1 MB to stay safe on malformed images. */
    if (dir_size > 1024u * 1024u) dir_size = 1024u * 1024u;

    uint32_t sectors = (dir_size + OMK4_ISO_SECTOR_USER_BYTES - 1u) / OMK4_ISO_SECTOR_USER_BYTES;
    uint8_t *buf = (uint8_t *)malloc((size_t)sectors * OMK4_ISO_SECTOR_USER_BYTES);
    if (!buf) return;

    for (uint32_t s = 0u; s < sectors; ++s) {
        if (!iso_read_sector(sc, dir_lba + s, buf + (size_t)s * OMK4_ISO_SECTOR_USER_BYTES)) {
            free(buf);
            return;
        }
    }

    uint32_t pos = 0u;
    while (pos < dir_size) {
        uint8_t rec_len = buf[pos];
        if (rec_len == 0u) {
            /* Advance to next 2048-byte sector boundary. */
            uint32_t next_sec = ((pos / OMK4_ISO_SECTOR_USER_BYTES) + 1u) * OMK4_ISO_SECTOR_USER_BYTES;
            if (next_sec <= pos) break;
            pos = next_sec;
            continue;
        }
        if (rec_len < 34u || pos + rec_len > dir_size) {
            break;
        }
        uint32_t ext_lba = omk4_read_u32_le(buf + pos + 2u);
        uint32_t file_sz = omk4_read_u32_le(buf + pos + 10u);
        uint8_t flags = buf[pos + 25u];
        uint8_t name_len = buf[pos + 32u];

        if (name_len > 0u && (uint32_t)(33u + name_len) <= rec_len) {
            bool is_dot = (name_len == 1u && (buf[pos + 33u] == 0u || buf[pos + 33u] == 1u));
            if (!is_dot) {
                char name[64];
                size_t cn = name_len < (sizeof(name) - 1u) ? (size_t)name_len : (sizeof(name) - 1u);
                memcpy(name, buf + pos + 33u, cn);
                name[cn] = '\0';
                char *semi = strchr(name, ';');
                if (semi) *semi = '\0';

                if ((flags & 0x02u) != 0u) {
                    /* Subdirectory: recurse (skip DIRECTX/3DFX if huge, still tiny though). */
                    iso_scan_directory(sc, ext_lba, file_sz, depth + 1u);
                } else {
                    bool is_fsys = (imp_strcasecmp(name, "FILESYS.DAT") == 0);
                    bool is_ecm = imp_ends_with_ci(name, ".ecm");
                    bool is_exe = (imp_strcasecmp(name, "MK4.EXE") == 0);
                    if ((is_fsys || is_ecm || is_exe) && sc->file_count < OMK4_ISO_MAX_FILES) {
                        Omk4IsoFileEntry *e = &sc->files[sc->file_count];
                        imp_copy_str(e->name, sizeof(e->name), name);
                        e->extent_lba = ext_lba;
                        e->size = file_sz;
                        e->dir_lba = dir_lba;
                        e->is_fsys = is_fsys;
                        e->is_ecm = is_ecm;
                        if (is_fsys && sc->fsys_index < 0) {
                            sc->fsys_index = (int32_t)sc->file_count;
                        }
                        sc->file_count++;
                    }
                }
            }
        }
        pos += rec_len;
    }

    free(buf);
}

static bool iso_open_and_scan(const char *track_path, uint64_t base_offset,
                              uint32_t hint_sec_sz, uint32_t hint_data_off,
                              Omk4IsoScan *sc, char *err_buf, size_t err_cap)
{
    memset(sc, 0, sizeof(*sc));
    sc->fsys_index = -1;
    sc->base_offset = base_offset;

    sc->fp = fopen(track_path, "rb");
    if (!sc->fp) {
        snprintf(err_buf, err_cap, "Cannot open disk image track: %s", track_path);
        return false;
    }
    if (imp_fseek64(sc->fp, 0, SEEK_END) != 0) {
        fclose(sc->fp);
        sc->fp = NULL;
        snprintf(err_buf, err_cap, "Cannot seek disk image: %s", track_path);
        return false;
    }
    int64_t sz = imp_ftell64(sc->fp);
    if (sz <= (int64_t)(OMK4_ISO_PVD_LBA * OMK4_ISO_SECTOR_USER_BYTES)) {
        fclose(sc->fp);
        sc->fp = NULL;
        snprintf(err_buf, err_cap, "File is too small to be an MK4 CD image.");
        return false;
    }
    sc->file_size = (uint64_t)sz;

    uint8_t pvd[OMK4_ISO_SECTOR_USER_BYTES];
    if (!iso_detect_geometry(sc, hint_sec_sz, hint_data_off, pvd)) {
        fclose(sc->fp);
        sc->fp = NULL;
        snprintf(err_buf, err_cap, "Not a valid ISO-9660 / CD-ROM disk image (missing CD001).");
        return false;
    }

    /* Root directory record starts at byte 156 of the Primary Volume Descriptor. */
    uint32_t root_lba = omk4_read_u32_le(pvd + 156u + 2u);
    uint32_t root_sz = omk4_read_u32_le(pvd + 156u + 10u);
    iso_scan_directory(sc, root_lba, root_sz, 0u);

    if (sc->fsys_index < 0) {
        fclose(sc->fp);
        sc->fp = NULL;
        snprintf(err_buf, err_cap, "Disk image is valid ISO-9660, but FILESYS.DAT was not found.");
        return false;
    }

    /* The game's MK4.EXE is the one beside FILESYS.DAT. */
    const uint32_t game_dir = sc->files[sc->fsys_index].dir_lba;
    uint32_t kept = 0u;
    int32_t kept_fsys = -1;
    for (uint32_t i = 0u; i < sc->file_count; ++i) {
        Omk4IsoFileEntry e = sc->files[i];
        if (!e.is_fsys && !e.is_ecm && e.dir_lba != game_dir) continue;
        if ((int32_t)i == sc->fsys_index) kept_fsys = (int32_t)kept;
        sc->files[kept++] = e;
    }
    sc->fsys_index = kept_fsys;
    sc->file_count = kept;

    /* Validate the 0x3000-byte FILESYS.DAT header directly from the ISO sectors. */
    const Omk4IsoFileEntry *fe = &sc->files[sc->fsys_index];
    uint8_t hdr[OMK4_FSYS_HEADER_SIZE];
    uint32_t hdr_sectors = OMK4_FSYS_HEADER_SIZE / OMK4_ISO_SECTOR_USER_BYTES;
    for (uint32_t s = 0u; s < hdr_sectors; ++s) {
        if (!iso_read_sector(sc, fe->extent_lba + s, hdr + (size_t)s * OMK4_ISO_SECTOR_USER_BYTES)) {
            fclose(sc->fp);
            sc->fp = NULL;
            snprintf(err_buf, err_cap, "Truncated FILESYS.DAT inside disk image.");
            return false;
        }
    }
    if (!imp_validate_fsys_header(hdr, sizeof(hdr), fe->size, &sc->fsys_entry_count)) {
        fclose(sc->fp);
        sc->fp = NULL;
        snprintf(err_buf, err_cap, "FILESYS.DAT inside disk image has an invalid header.");
        return false;
    }
    return true;
}

static void iso_close_scan(Omk4IsoScan *sc)
{
    if (sc && sc->fp) {
        fclose(sc->fp);
        sc->fp = NULL;
    }
}

/* Parse a CUE sheet to find Track 01 data file + sector geometry + audio track count. */
static bool cue_parse_data_track(const char *cue_path,
                                 char *out_track_path, size_t out_track_cap,
                                 uint64_t *out_base_offset,
                                 uint32_t *out_sec_size,
                                 uint32_t *out_data_offset,
                                 uint32_t *out_audio_tracks,
                                 char *err_buf, size_t err_cap)
{
    FILE *fp = fopen(cue_path, "rb");
    if (!fp) {
        snprintf(err_buf, err_cap, "Cannot open CUE file: %s", cue_path);
        return false;
    }

    char cue_dir[OMK4_MAX_PATH];
    imp_parent_dir(cue_path, cue_dir, sizeof(cue_dir));

    char cur_file[OMK4_MAX_PATH] = {0};
    bool found_data = false;
    bool in_data_track = false;
    uint32_t audio_tracks = 0u;
    uint32_t sec_sz = 2352u;
    uint32_t data_off = 16u;
    uint64_t base_off = 0u;

    char line[1024];
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = line;
        while (*p == ' ' || *p == '\t') ++p;
        size_t len = strlen(p);
        while (len > 0u && (p[len - 1u] == '\r' || p[len - 1u] == '\n' ||
                            p[len - 1u] == ' ' || p[len - 1u] == '\t')) {
            p[--len] = '\0';
        }
        if (len == 0u) continue;

        if (len >= 5u && imp_tolower((unsigned char)p[0]) == 'f' &&
            imp_tolower((unsigned char)p[1]) == 'i' &&
            imp_tolower((unsigned char)p[2]) == 'l' &&
            imp_tolower((unsigned char)p[3]) == 'e' &&
            (p[4] == ' ' || p[4] == '\t')) {
            char *q = p + 5;
            while (*q == ' ' || *q == '\t') ++q;
            char fname[OMK4_MAX_PATH] = {0};
            if (*q == '"') {
                ++q;
                char *end = strchr(q, '"');
                if (end) {
                    size_t fn = (size_t)(end - q);
                    if (fn >= sizeof(fname)) fn = sizeof(fname) - 1u;
                    memcpy(fname, q, fn);
                    fname[fn] = '\0';
                }
            } else {
                char *end = q;
                while (*end && *end != ' ' && *end != '\t') ++end;
                size_t fn = (size_t)(end - q);
                if (fn >= sizeof(fname)) fn = sizeof(fname) - 1u;
                memcpy(fname, q, fn);
                fname[fn] = '\0';
            }
            if (fname[0]) {
                if (imp_is_absolute(fname)) {
                    imp_copy_str(cur_file, sizeof(cur_file), fname);
                } else {
                    if (omk4_fsys_find_file_ci(cue_dir, fname, cur_file, sizeof(cur_file)) != OMK4_OK) {
                        int wn = snprintf(cur_file, sizeof(cur_file), "%s/%s", cue_dir, fname);
                        if (wn < 0 || (size_t)wn >= sizeof(cur_file)) {
                            cur_file[0] = '\0';
                        }
                    }
                }
            }
            in_data_track = false;
        } else if (len >= 6u && imp_tolower((unsigned char)p[0]) == 't' &&
                   imp_tolower((unsigned char)p[1]) == 'r' &&
                   imp_tolower((unsigned char)p[2]) == 'a' &&
                   imp_tolower((unsigned char)p[3]) == 'c' &&
                   imp_tolower((unsigned char)p[4]) == 'k' &&
                   (p[5] == ' ' || p[5] == '\t')) {
            unsigned tnum = 0u;
            char tmode[64] = {0};
            if (sscanf(p + 6, "%u %63s", &tnum, tmode) == 2) {
                if (imp_strcasecmp(tmode, "AUDIO") == 0) {
                    audio_tracks++;
                    in_data_track = false;
                } else if (!found_data && cur_file[0]) {
                    found_data = true;
                    in_data_track = true;
                    imp_copy_str(out_track_path, out_track_cap, cur_file);
                    if (imp_strcasecmp(tmode, "MODE1/2048") == 0) {
                        sec_sz = 2048u;
                        data_off = 0u;
                    } else if (imp_strcasecmp(tmode, "MODE2/2352") == 0) {
                        sec_sz = 2352u;
                        data_off = 24u;
                    } else {
                        sec_sz = 2352u;
                        data_off = 16u;
                    }
                    base_off = 0u;
                } else {
                    in_data_track = false;
                }
            }
        } else if (in_data_track && len >= 6u &&
                   imp_tolower((unsigned char)p[0]) == 'i' &&
                   imp_tolower((unsigned char)p[1]) == 'n' &&
                   imp_tolower((unsigned char)p[2]) == 'd' &&
                   imp_tolower((unsigned char)p[3]) == 'e' &&
                   imp_tolower((unsigned char)p[4]) == 'x' &&
                   (p[5] == ' ' || p[5] == '\t')) {
            unsigned idx = 0u, mm = 0u, ss = 0u, ff = 0u;
            if (sscanf(p + 6, "%u %u:%u:%u", &idx, &mm, &ss, &ff) == 4 && idx == 1u) {
                uint64_t lba = ((uint64_t)mm * 60u + (uint64_t)ss) * 75u + (uint64_t)ff;
                base_off = lba * (uint64_t)sec_sz;
            }
        }
    }
    fclose(fp);

    if (!found_data || !out_track_path[0]) {
        snprintf(err_buf, err_cap, "CUE sheet contains no readable data track.");
        return false;
    }
    if (out_base_offset) *out_base_offset = base_off;
    if (out_sec_size) *out_sec_size = sec_sz;
    if (out_data_offset) *out_data_offset = data_off;
    if (out_audio_tracks) *out_audio_tracks = audio_tracks;
    return true;
}

/* ---- Public Importer API ---- */

const char *omk4_import_source_kind_name(Omk4ImportSourceKind kind)
{
    switch (kind) {
    case OMK4_SRC_CD_INSTALL:    return "PC CD INSTALL";
    case OMK4_SRC_GOG_INSTALL:   return "GOG INSTALL";
    case OMK4_SRC_CD_FOLDER:     return "CD-ROM FOLDER";
    case OMK4_SRC_ISO_IMAGE:     return "DISK IMAGE (.ISO/.BIN)";
    case OMK4_SRC_CUE_BIN_IMAGE: return "CD IMAGE (.CUE/.BIN)";
    case OMK4_SRC_NONE:
    default:                     return "NOT CONFIGURED";
    }
}

static Omk4Result probe_folder_with_fsys(const char *orig_input,
                                         const char *data_dir,
                                         bool via_data_subdir,
                                         Omk4ImportProbe *out)
{
    char fsys_path[OMK4_MAX_PATH];
    if (omk4_fsys_find_file_ci(data_dir, "FILESYS.DAT", fsys_path, sizeof(fsys_path)) != OMK4_OK) {
        snprintf(out->error_msg, sizeof(out->error_msg), "FILESYS.DAT not found in %s", data_dir);
        return OMK4_ERR_NOT_FOUND;
    }

    Omk4FsysArchive arc;
    memset(&arc, 0, sizeof(arc));
    if (omk4_fsys_open(&arc, fsys_path) != OMK4_OK) {
        snprintf(out->error_msg, sizeof(out->error_msg), "FILESYS.DAT in %s is invalid or unreadable.", data_dir);
        return OMK4_ERR_FORMAT;
    }
    out->fsys_size = arc.file_size;
    out->fsys_entry_count = arc.entry_count;
    omk4_fsys_close(&arc);

    imp_copy_str(out->input_path, sizeof(out->input_path), orig_input);
    imp_copy_str(out->resolved_data_dir, sizeof(out->resolved_data_dir), data_dir);
    out->ecm_count = imp_count_ecm_in_dir(data_dir);

    /* Detect GOG vs CD folder vs regular CD install. */
    char music_dir[OMK4_MAX_PATH];
    char inmm_path[OMK4_MAX_PATH];
    bool is_gog = false;
    if (snprintf(music_dir, sizeof(music_dir), "%s/Music", data_dir) < (int)sizeof(music_dir) &&
        imp_is_dir(music_dir)) {
        is_gog = true;
    } else if (omk4_fsys_find_file_ci(data_dir, "_inmm.dll", inmm_path, sizeof(inmm_path)) == OMK4_OK) {
        is_gog = true;
    }

    if (via_data_subdir) {
        out->kind = OMK4_SRC_CD_FOLDER;
    } else if (is_gog) {
        out->kind = OMK4_SRC_GOG_INSTALL;
    } else {
        out->kind = OMK4_SRC_CD_INSTALL;
    }

    /* Check for sibling CUE or loose OGG/WAV CD-DA music tracks. */
    char cue_cand[OMK4_MAX_PATH] = {0};
    if (imp_find_first_ext_in_dir(data_dir, ".cue", cue_cand, sizeof(cue_cand))) {
        imp_copy_str(out->resolved_cue_path, sizeof(out->resolved_cue_path), cue_cand);
    } else if (imp_is_dir(orig_input) &&
               imp_find_first_ext_in_dir(orig_input, ".cue", cue_cand, sizeof(cue_cand))) {
        imp_copy_str(out->resolved_cue_path, sizeof(out->resolved_cue_path), cue_cand);
    }

    Omk4CdMusic cd;
    memset(&cd, 0, sizeof(cd));
    if (omk4_cdmusic_init(&cd, data_dir,
                          out->resolved_cue_path[0] ? out->resolved_cue_path : NULL) == OMK4_OK) {
        out->music_track_count = omk4_cdmusic_track_count(&cd);
        if (!out->resolved_cue_path[0] && cd.cue_path[0]) {
            imp_copy_str(out->resolved_cue_path, sizeof(out->resolved_cue_path), cd.cue_path);
        }
        omk4_cdmusic_shutdown(&cd);
    }

    out->valid = true;
    snprintf(out->summary, sizeof(out->summary),
             "%s | FILESYS %.1f MB (%u entries) | %u ECM | %u MUSIC TRACKS",
             omk4_import_source_kind_name(out->kind),
             (double)out->fsys_size / (1024.0 * 1024.0),
             out->fsys_entry_count,
             out->ecm_count,
             out->music_track_count);
    return OMK4_OK;
}

static Omk4Result probe_disk_image(const char *path, bool is_cue, Omk4ImportProbe *out)
{
    char track_path[OMK4_MAX_PATH] = {0};
    uint64_t base_off = 0u;
    uint32_t sec_sz = 0u;
    uint32_t data_off = 0u;
    uint32_t audio_tracks = 0u;

    if (is_cue) {
        if (!cue_parse_data_track(path, track_path, sizeof(track_path),
                                  &base_off, &sec_sz, &data_off, &audio_tracks,
                                  out->error_msg, sizeof(out->error_msg))) {
            return OMK4_ERR_FORMAT;
        }
        imp_copy_str(out->resolved_cue_path, sizeof(out->resolved_cue_path), path);
        out->kind = OMK4_SRC_CUE_BIN_IMAGE;
    } else {
        imp_copy_str(track_path, sizeof(track_path), path);
        out->kind = OMK4_SRC_ISO_IMAGE;
        /* Check if a sibling .cue exists alongside a selected .bin! */
        char parent[OMK4_MAX_PATH];
        imp_parent_dir(path, parent, sizeof(parent));
        char sib_cue[OMK4_MAX_PATH];
        if (imp_find_first_ext_in_dir(parent, ".cue", sib_cue, sizeof(sib_cue))) {
            Omk4CdMusic cd;
            memset(&cd, 0, sizeof(cd));
            if (omk4_cdmusic_load_cue(&cd, sib_cue) == OMK4_OK && omk4_cdmusic_track_count(&cd) > 0u) {
                audio_tracks = omk4_cdmusic_track_count(&cd);
                imp_copy_str(out->resolved_cue_path, sizeof(out->resolved_cue_path), sib_cue);
            }
            omk4_cdmusic_shutdown(&cd);
        }
    }

    Omk4IsoScan sc;
    if (!iso_open_and_scan(track_path, base_off, sec_sz, data_off,
                           &sc, out->error_msg, sizeof(out->error_msg))) {
        return OMK4_ERR_FORMAT;
    }

    imp_copy_str(out->input_path, sizeof(out->input_path), path);
    imp_copy_str(out->iso_track_path, sizeof(out->iso_track_path), track_path);
    out->iso_base_offset = sc.base_offset;
    out->sector_size = sc.sector_size;
    out->sector_data_offset = sc.sector_data_offset;
    out->fsys_size = sc.files[sc.fsys_index].size;
    out->fsys_entry_count = sc.fsys_entry_count;
    out->music_track_count = audio_tracks;

    uint32_t ecm_cnt = 0u;
    uint64_t total_bytes = 0u;
    for (uint32_t i = 0u; i < sc.file_count; ++i) {
        total_bytes += sc.files[i].size;
        if (sc.files[i].is_ecm) ecm_cnt++;
    }
    out->ecm_count = ecm_cnt;
    out->total_extract_bytes = total_bytes;
    iso_close_scan(&sc);

    out->valid = true;
    snprintf(out->summary, sizeof(out->summary),
             "%s | FILESYS %.1f MB (%u entries) | %u ECM | %u CD TRACKS",
             omk4_import_source_kind_name(out->kind),
             (double)out->fsys_size / (1024.0 * 1024.0),
             out->fsys_entry_count,
             out->ecm_count,
             out->music_track_count);
    return OMK4_OK;
}

Omk4Result omk4_importer_probe(const char *path, Omk4ImportProbe *out_probe)
{
    if (!out_probe) return OMK4_ERR_INVALID_ARG;
    memset(out_probe, 0, sizeof(*out_probe));
    if (!path || !path[0]) {
        snprintf(out_probe->error_msg, sizeof(out_probe->error_msg), "No path provided.");
        return OMK4_ERR_INVALID_ARG;
    }

    char clean[OMK4_MAX_PATH];
    imp_copy_str(clean, sizeof(clean), path);
    /* Trim surrounding quotes or whitespace if user pasted a quoted path. */
    size_t len = strlen(clean);
    while (len > 0u && (clean[len - 1u] == '\r' || clean[len - 1u] == '\n' ||
                        clean[len - 1u] == ' ' || clean[len - 1u] == '\t')) {
        clean[--len] = '\0';
    }
    const char *start = clean;
    while (*start == ' ' || *start == '\t') ++start;
    if (start != clean) {
        memmove(clean, start, strlen(start) + 1u);
        len = strlen(clean);
    }
    if (len >= 2u && ((clean[0] == '"' && clean[len - 1u] == '"') ||
                      (clean[0] == '\'' && clean[len - 1u] == '\''))) {
        clean[len - 1u] = '\0';
        memmove(clean, clean + 1, len - 1u);
    }
    imp_strip_trailing_seps(clean);
    imp_copy_str(out_probe->input_path, sizeof(out_probe->input_path), clean);

    if (imp_is_dir(clean)) {
        char probe_file[OMK4_MAX_PATH];
        if (omk4_fsys_find_file_ci(clean, "FILESYS.DAT", probe_file, sizeof(probe_file)) == OMK4_OK) {
            return probe_folder_with_fsys(clean, clean, false, out_probe);
        }
        static const char *const k_subdirs[] = { "DATA", "data", "app", "files/DATA", "files" };
        for (size_t i = 0u; i < sizeof(k_subdirs) / sizeof(k_subdirs[0]); ++i) {
            char sub[OMK4_MAX_PATH];
            int n = snprintf(sub, sizeof(sub), "%s/%s", clean, k_subdirs[i]);
            if (n > 0 && (size_t)n < sizeof(sub) && imp_is_dir(sub)) {
                if (omk4_fsys_find_file_ci(sub, "FILESYS.DAT", probe_file, sizeof(probe_file)) == OMK4_OK) {
                    return probe_folder_with_fsys(clean, sub, true, out_probe);
                }
            }
        }
        /* Folder might contain a .cue or .iso image directly! */
        char img[OMK4_MAX_PATH];
        if (imp_find_first_ext_in_dir(clean, ".cue", img, sizeof(img))) {
            return probe_disk_image(img, true, out_probe);
        }
        if (imp_find_first_ext_in_dir(clean, ".iso", img, sizeof(img))) {
            return probe_disk_image(img, false, out_probe);
        }
        snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                 "No FILESYS.DAT, DATA/FILESYS.DAT, .cue, or .iso found in folder.");
        return OMK4_ERR_NOT_FOUND;
    }

    if (imp_is_file(clean)) {
        if (imp_ends_with_ci(clean, ".cue")) {
            return probe_disk_image(clean, true, out_probe);
        }
        if (imp_ends_with_ci(clean, ".iso") || imp_ends_with_ci(clean, ".bin")) {
            return probe_disk_image(clean, false, out_probe);
        }
        if (imp_ends_with_ci(clean, "filesys.dat")) {
            char parent[OMK4_MAX_PATH];
            imp_parent_dir(clean, parent, sizeof(parent));
            return probe_folder_with_fsys(clean, parent, false, out_probe);
        }
        snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                 "Unsupported file type. Select a folder, .cue, .iso, .bin, or FILESYS.DAT.");
        return OMK4_ERR_UNSUPPORTED;
    }

    snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
             "Path does not exist: %s", clean);
    return OMK4_ERR_NOT_FOUND;
}

static bool iso_extract_file(Omk4IsoScan *sc,
                             const Omk4IsoFileEntry *fe,
                             const char *dest_path,
                             uint32_t files_done,
                             uint32_t files_total,
                             uint64_t *io_bytes_done,
                             uint64_t bytes_total,
                             Omk4ImportProgressFn progress_cb,
                             void *userdata,
                             bool *out_cancelled)
{
    /* Fast path: if already extracted with matching exact size, skip re-copying. */
    uint64_t existing_sz = 0u;
    if (imp_file_size(dest_path, &existing_sz) && existing_sz == fe->size) {
        *io_bytes_done += fe->size;
        if (progress_cb && !progress_cb(files_done + 1u, files_total,
                                        *io_bytes_done, bytes_total,
                                        fe->name, userdata)) {
            if (out_cancelled) *out_cancelled = true;
            return false;
        }
        return true;
    }

    FILE *out = fopen(dest_path, "wb");
    if (!out) return false;

    /* Batch 64 contiguous sectors per fread (~150 KB) for fast extraction across
     * network/WSL/USB drives without hundreds of thousands of 2 KB syscalls. */
    enum { BATCH_SECTORS = 64 };
    const size_t raw_cap = (size_t)BATCH_SECTORS * (size_t)sc->sector_size;
    const size_t pay_cap = (size_t)BATCH_SECTORS * (size_t)OMK4_ISO_SECTOR_USER_BYTES;
    uint8_t *raw_buf = (uint8_t *)malloc(raw_cap);
    uint8_t *pay_buf = (uint8_t *)malloc(pay_cap);
    if (!raw_buf || !pay_buf) {
        free(raw_buf);
        free(pay_buf);
        fclose(out);
        remove(dest_path);
        return false;
    }

    uint64_t start_off = sc->base_offset + (uint64_t)fe->extent_lba * (uint64_t)sc->sector_size;
    uint32_t total_sectors = (fe->size + OMK4_ISO_SECTOR_USER_BYTES - 1u) / OMK4_ISO_SECTOR_USER_BYTES;
    if (start_off + (uint64_t)total_sectors * (uint64_t)sc->sector_size > sc->file_size ||
        imp_fseek64(sc->fp, (int64_t)start_off, SEEK_SET) != 0) {
        free(raw_buf);
        free(pay_buf);
        fclose(out);
        remove(dest_path);
        return false;
    }

    uint32_t remaining = fe->size;
    uint32_t sec_left = total_sectors;
    uint64_t since_cb = 0u;

    while (remaining > 0u && sec_left > 0u) {
        uint32_t batch = sec_left < (uint32_t)BATCH_SECTORS ? sec_left : (uint32_t)BATCH_SECTORS;
        size_t need_raw = (size_t)batch * (size_t)sc->sector_size;
        if (fread(raw_buf, 1u, need_raw, sc->fp) != need_raw) {
            free(raw_buf);
            free(pay_buf);
            fclose(out);
            remove(dest_path);
            return false;
        }

        size_t write_bytes = 0u;
        const uint8_t *write_src = pay_buf;
        if (sc->sector_size == OMK4_ISO_SECTOR_USER_BYTES && sc->sector_data_offset == 0u) {
            write_src = raw_buf;
            write_bytes = (remaining < need_raw) ? (size_t)remaining : need_raw;
        } else {
            uint32_t rem_copy = remaining;
            for (uint32_t s = 0u; s < batch && rem_copy > 0u; ++s) {
                uint32_t chunk = rem_copy < OMK4_ISO_SECTOR_USER_BYTES
                                     ? rem_copy
                                     : OMK4_ISO_SECTOR_USER_BYTES;
                memcpy(pay_buf + write_bytes,
                       raw_buf + (size_t)s * (size_t)sc->sector_size + (size_t)sc->sector_data_offset,
                       chunk);
                write_bytes += chunk;
                rem_copy -= chunk;
            }
        }

        if (fwrite(write_src, 1u, write_bytes, out) != write_bytes) {
            free(raw_buf);
            free(pay_buf);
            fclose(out);
            remove(dest_path);
            return false;
        }
        remaining -= (uint32_t)write_bytes;
        sec_left -= batch;
        *io_bytes_done += write_bytes;
        since_cb += write_bytes;

        if (progress_cb && since_cb >= 262144u) {
            since_cb = 0u;
            if (!progress_cb(files_done, files_total,
                             *io_bytes_done, bytes_total,
                             fe->name, userdata)) {
                free(raw_buf);
                free(pay_buf);
                fclose(out);
                remove(dest_path);
                if (out_cancelled) *out_cancelled = true;
                return false;
            }
        }
    }

    free(raw_buf);
    free(pay_buf);
    fclose(out);
    if (progress_cb && !progress_cb(files_done + 1u, files_total,
                                    *io_bytes_done, bytes_total,
                                    fe->name, userdata)) {
        if (out_cancelled) *out_cancelled = true;
        return false;
    }
    return true;
}

Omk4Result omk4_importer_import(const char *source_path,
                                const char *extract_dest_dir,
                                Omk4ImportProgressFn progress_cb,
                                void *userdata,
                                char *out_data_dir,
                                size_t out_data_cap,
                                char *out_cue_path,
                                size_t out_cue_cap,
                                Omk4ImportProbe *out_probe)
{
    Omk4ImportProbe local_probe;
    Omk4Result pr = omk4_importer_probe(source_path, &local_probe);
    if (out_probe) *out_probe = local_probe;
    if (pr != OMK4_OK || !local_probe.valid) {
        return pr != OMK4_OK ? pr : OMK4_ERR_FORMAT;
    }

    if (local_probe.kind == OMK4_SRC_CD_INSTALL ||
        local_probe.kind == OMK4_SRC_GOG_INSTALL ||
        local_probe.kind == OMK4_SRC_CD_FOLDER) {
        if (out_data_dir && out_data_cap > 0u) {
            imp_copy_str(out_data_dir, out_data_cap, local_probe.resolved_data_dir);
        }
        if (out_cue_path && out_cue_cap > 0u) {
            imp_copy_str(out_cue_path, out_cue_cap, local_probe.resolved_cue_path);
        }
        if (progress_cb) {
            (void)progress_cb(1u, 1u, local_probe.fsys_size, local_probe.fsys_size,
                              "FILESYS.DAT", userdata);
        }
        return OMK4_OK;
    }

    /* Disk image extraction path (.cue / .iso / .bin). */
    if (!extract_dest_dir || !extract_dest_dir[0]) {
        if (out_probe) {
            snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                     "No destination folder specified for disk image extraction.");
        }
        return OMK4_ERR_INVALID_ARG;
    }

    Omk4Result mk = omk4_importer_mkdir_p(extract_dest_dir);
    if (mk != OMK4_OK) {
        if (out_probe) {
            snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                     "Cannot create extraction folder: %s", extract_dest_dir);
        }
        return mk;
    }

    Omk4IsoScan sc;
    char scan_err[256] = {0};
    if (!iso_open_and_scan(local_probe.iso_track_path,
                           local_probe.iso_base_offset,
                           local_probe.sector_size,
                           local_probe.sector_data_offset,
                           &sc, scan_err, sizeof(scan_err))) {
        if (out_probe) imp_copy_str(out_probe->error_msg, sizeof(out_probe->error_msg), scan_err);
        return OMK4_ERR_IO;
    }

    uint64_t bytes_total = 0u;
    for (uint32_t i = 0u; i < sc.file_count; ++i) {
        bytes_total += sc.files[i].size;
    }
    uint64_t bytes_done = 0u;
    bool cancelled = false;

    for (uint32_t i = 0u; i < sc.file_count; ++i) {
        const Omk4IsoFileEntry *fe = &sc.files[i];
        char dst[OMK4_MAX_PATH];
        int n = snprintf(dst, sizeof(dst), "%s/%s", extract_dest_dir, fe->name);
        if (n <= 0 || (size_t)n >= sizeof(dst)) {
            iso_close_scan(&sc);
            return OMK4_ERR_BOUNDS;
        }
        if (progress_cb && !progress_cb(i, sc.file_count, bytes_done, bytes_total,
                                        fe->name, userdata)) {
            cancelled = true;
            break;
        }
        if (!iso_extract_file(&sc, fe, dst, i, sc.file_count,
                              &bytes_done, bytes_total,
                              progress_cb, userdata, &cancelled)) {
            iso_close_scan(&sc);
            if (out_probe) {
                snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                         cancelled ? "Asset extraction cancelled."
                                   : "Failed while extracting %s from disk image.",
                         fe->name);
            }
            return cancelled ? OMK4_ERR_INVALID_ARG : OMK4_ERR_IO;
        }
    }

    iso_close_scan(&sc);
    if (cancelled) {
        if (out_probe) {
            snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
                     "Asset extraction cancelled.");
        }
        return OMK4_ERR_INVALID_ARG;
    }

    if (out_data_dir && out_data_cap > 0u) {
        imp_copy_str(out_data_dir, out_data_cap, extract_dest_dir);
    }
    if (out_cue_path && out_cue_cap > 0u) {
        imp_copy_str(out_cue_path, out_cue_cap, local_probe.resolved_cue_path);
    }
    if (out_probe) {
        imp_copy_str(out_probe->resolved_data_dir, sizeof(out_probe->resolved_data_dir),
                     extract_dest_dir);
    }
    return OMK4_OK;
}

Omk4Result omk4_importer_autodetect(const char *pref_dir, Omk4ImportProbe *out_probe)
{
    if (!out_probe) return OMK4_ERR_INVALID_ARG;
    memset(out_probe, 0, sizeof(*out_probe));

    const char *env_dir = getenv("OPENMK4_DATA_DIR");
    if (env_dir && env_dir[0] && omk4_importer_probe(env_dir, out_probe) == OMK4_OK) {
        return OMK4_OK;
    }

    if (pref_dir && pref_dir[0]) {
        char assets_dir[OMK4_MAX_PATH];
        if (snprintf(assets_dir, sizeof(assets_dir), "%s/assets", pref_dir) < (int)sizeof(assets_dir) &&
            omk4_importer_probe(assets_dir, out_probe) == OMK4_OK) {
            return OMK4_OK;
        }
    }

    static const char *const k_rel_cands[] = { ".", "./data", "./DATA", "./assets" };
    for (size_t i = 0u; i < sizeof(k_rel_cands) / sizeof(k_rel_cands[0]); ++i) {
        if (omk4_importer_probe(k_rel_cands[i], out_probe) == OMK4_OK) {
            return OMK4_OK;
        }
    }

#if defined(_WIN32)
    static const char *const k_win_cands[] = {
        "C:\\GOG Games\\Mortal Kombat 4",
        "C:\\Program Files (x86)\\GOG Galaxy\\Games\\Mortal Kombat 4",
        "C:\\Program Files\\GOG Galaxy\\Games\\Mortal Kombat 4",
        "C:\\Program Files (x86)\\Midway\\Mortal Kombat 4",
        "C:\\Program Files (x86)\\GT Interactive\\Mortal Kombat 4",
        "D:\\GOG Games\\Mortal Kombat 4",
        "E:\\GOG Games\\Mortal Kombat 4"
    };
    for (size_t i = 0u; i < sizeof(k_win_cands) / sizeof(k_win_cands[0]); ++i) {
        if (omk4_importer_probe(k_win_cands[i], out_probe) == OMK4_OK) {
            return OMK4_OK;
        }
    }
#else
    const char *home = getenv("HOME");
    if (home && home[0]) {
        static const char *const k_home_subs[] = {
            "Games/mortal-kombat-4",
            "Games/Mortal Kombat 4",
            "GOG Games/Mortal Kombat 4",
            ".local/share/OpenMK4/OpenMK4/assets",
            "Library/Application Support/OpenMK4/OpenMK4/assets"
        };
        for (size_t i = 0u; i < sizeof(k_home_subs) / sizeof(k_home_subs[0]); ++i) {
            char cand[OMK4_MAX_PATH];
            if (snprintf(cand, sizeof(cand), "%s/%s", home, k_home_subs[i]) < (int)sizeof(cand) &&
                omk4_importer_probe(cand, out_probe) == OMK4_OK) {
                return OMK4_OK;
            }
        }
    }
#endif

    snprintf(out_probe->error_msg, sizeof(out_probe->error_msg),
             "No Mortal Kombat 4 install or disk image auto-detected.");
    return OMK4_ERR_NOT_FOUND;
}
