#include "rep_fsys.h"
#include "hook.h"
#include "replacements.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CD build (45791cdf...40f5) verified FSYS VAs (symbols/mk4_cd.csv). */
#define OMK4_CD_FSYS_INIT_VA           0x004B1260u /* CSV: AppInit_PreInstall */
#define OMK4_CD_FSYS_SHUTDOWN_VA       0x004B1350u /* CSV: TestCallZero */
#define OMK4_CD_FSYS_FOPEN_VA          0x004B1370u
#define OMK4_CD_FSYS_NORMALIZE_VA      0x004B1430u
#define OMK4_CD_FSYS_HASH_NAME_VA      0x004B14C0u
#define OMK4_CD_FSYS_FCLOSE_VA         0x004B1500u
#define OMK4_CD_FSYS_FREAD_VA          0x004B1520u
#define OMK4_CD_FSYS_FSEEK_VA          0x004B15E0u
#define OMK4_CD_FSYS_FTELL_VA          0x004B1670u
#define OMK4_CD_FSYS_FSIZE_VA          0x004B1690u
#define OMK4_CD_FSYS_FLOAD_VA          0x004B16D0u

#define OMK4_CD_SHOW_ERROR_MSG_VA      0x004C35D0u

/* CD build FSYS globals (0x007A8FC8..0x007AD3D0, 0x004F2A38..0x004F2AB0). */
#define OMK4_VA_FSYS_TABLE             0x007A8FC8u /* struct omk4_fsys_entry[1024] */
#define OMK4_VA_FSYS_SLOTS_BASE        0x007ABFC4u /* slots_base[fh], fh in 1..0x400 */
#define OMK4_VA_FSYS_SLOTS_FIRST       0x007ABFC8u /* int32_t[1024], fh=1 is index 0 */
#define OMK4_VA_FSYS_NORM_BUF          0x007ACFC8u /* char[1024] */
#define OMK4_VA_FSYS_FILE_PTR          0x007AD3C8u /* FILE* */
#define OMK4_VA_FSYS_COUNT             0x007AD3CCu /* uint32_t */
#define OMK4_VA_FSYS_LAST_FH           0x004F2A38u /* uint32_t */

#define OMK4_VA_STR_FSYS_INIT_3        0x004F2A3Cu /* "FSYS_Init(3)" */
#define OMK4_VA_STR_FSYS_INIT_2        0x004F2A4Cu /* "FSYS_Init(2)" */
#define OMK4_VA_STR_FSYS_INIT_1        0x004F2A5Cu /* "FSYS_Init(1)" */
#define OMK4_VA_STR_FILESYS_DAT        0x004F2A6Cu /* "filesys.dat" */
#define OMK4_VA_STR_FSYS_FOPEN_FMT     0x004F2A78u /* "FSYS_fopen(\"%s\")" */
#define OMK4_VA_STR_PARTIAL_FILENAME   0x004F2A8Cu /* "Partial filename" */
#define OMK4_VA_STR_FSYS_FLOAD_ERR     0x004F2AA0u /* "FSYS_fload()" */

/* ---- Portable, OS-free C cores ------------------------------------------- */

char *omk4_core_fsys_normalize_path(const char *path, char dst[1024], int *bad_prefix_out)
{
    uint32_t n = 0;
    if (bad_prefix_out)
        *bad_prefix_out = 0;
    if (!path || path[0] == '\0')
        return NULL;
    while (n < 0x3FFu && path[n] != '\0') {
        unsigned char c = (unsigned char)path[n];
        if (c >= (unsigned char)'a' && c <= (unsigned char)'z')
            c = (unsigned char)(c - 0x20u);
        dst[n++] = (char)c;
    }
    dst[n] = '\0';
    if (dst[1] != ':' || dst[2] != '\\') {
        if (bad_prefix_out)
            *bad_prefix_out = 1;
    }
    return dst;
}

uint32_t omk4_core_fsys_hash_name(const char *s)
{
    uint32_t acc = 0;
    uint32_t shift = 0;
    uint32_t len = 0;
    if (!s)
        return 0;
    while (s[len] != '\0') {
        int32_t sb = (int32_t)(int8_t)s[len];
        acc += ((uint32_t)sb) << shift;
        shift += 8u;
        if (shift > 24u)
            shift = 0;
        len++;
    }
    return acc + len;
}

int32_t omk4_core_fsys_fclose(uint32_t fh, int32_t *slots, uint32_t max_fh)
{
    if (fh <= max_fh)
        slots[fh] = -1;
    return 0;
}

int32_t omk4_core_fsys_ftell(uint32_t fh, const int32_t *slots, uint32_t max_fh)
{
    if (fh > max_fh)
        return -1;
    return slots[fh];
}

int omk4_core_fsys_init(struct omk4_fsys_state *st, const char *archive_name,
                        const struct omk4_fsys_io *io)
{
    uint32_t i, j;
    size_t got;

    if (!st || !io || !io->open_fn || !io->read_at_fn)
        return OMK4_FSYS_ERR_OPEN;

    memset(st->entries, 0, sizeof(st->entries));
    for (i = 0; i < OMK4_FSYS_MAX_ENTRIES; i++)
        st->slots[i] = -1;
    st->count = 0;
    st->last_fh = 0;
    st->norm_buf[0] = '\0';
    st->io = *io;
    st->opened = 0;

    if (!st->io.open_fn(st->io.ctx, archive_name))
        return OMK4_FSYS_ERR_OPEN;
    st->opened = 1;

    got = st->io.read_at_fn(st->io.ctx, 0, st->entries, OMK4_FSYS_HEADER_BYTES);
    if (got != OMK4_FSYS_HEADER_BYTES)
        return OMK4_FSYS_ERR_READ_HDR;

    /* Count entries until first zero hash or table limit (1024). */
    st->count = 0;
    while (st->count < OMK4_FSYS_MAX_ENTRIES && st->entries[st->count].hash != 0u)
        st->count++;

    /* Verify strictly ascending unsigned hash order (matching FSYS_Init(3)). */
    for (i = 0; i < st->count; i++) {
        for (j = i + 1u; j < st->count; j++) {
            if (st->entries[j].hash <= st->entries[i].hash)
                return OMK4_FSYS_ERR_UNSORTED;
        }
    }
    return OMK4_FSYS_OK;
}

void omk4_core_fsys_shutdown(struct omk4_fsys_state *st)
{
    if (!st)
        return;
    if (st->opened && st->io.close_fn)
        st->io.close_fn(st->io.ctx);
    st->opened = 0;
}

/* Exact binary search over st->entries[0..count-1] sorted ascending by u32 hash. */
static int fsys_find_hash(const struct omk4_fsys_state *st, uint32_t hash, uint32_t *idx_out)
{
    uint32_t lo = 0;
    uint32_t hi = st->count;
    if (hi == 0)
        return 0;
    while (lo < hi) {
        uint32_t mid = lo + ((hi - lo) >> 1);
        uint32_t mh = st->entries[mid].hash;
        if (hash == mh) {
            *idx_out = mid;
            return 1;
        }
        if (hash < mh)
            hi = mid;
        else
            lo = mid + 1u;
    }
    return 0;
}

uint32_t omk4_core_fsys_fopen(struct omk4_fsys_state *st, const char *path,
                              int *err_out, int *bad_prefix_out)
{
    char *norm;
    uint32_t hash;
    uint32_t idx = 0;

    if (err_out)
        *err_out = OMK4_FSYS_OK;
    if (bad_prefix_out)
        *bad_prefix_out = 0;
    if (!st)
        return 0;

    norm = omk4_core_fsys_normalize_path(path, st->norm_buf, bad_prefix_out);
    hash = omk4_core_fsys_hash_name(norm ? norm : "");
    if (!fsys_find_hash(st, hash, &idx)) {
        if (err_out)
            *err_out = OMK4_FSYS_ERR_NOT_FOUND;
        return 0;
    }

    st->slots[idx] = 0;
    return idx + 1u;
}

int32_t omk4_core_fsys_state_fclose(struct omk4_fsys_state *st, uint32_t fh)
{
    if (st && fh >= 1u && fh <= OMK4_FSYS_MAX_FH)
        st->slots[fh - 1u] = -1;
    return 0;
}

uint32_t omk4_core_fsys_fread(struct omk4_fsys_state *st, void *dst,
                              uint32_t elem_size, uint32_t count, uint32_t fh)
{
    uint32_t pos;
    uint32_t entry_off;
    uint32_t entry_size;
    uint32_t adj_count = count;
    uint32_t total_bytes;
    size_t bytes_read;
    uint32_t items_read;

    if (!st || !dst || fh == 0u || fh > OMK4_FSYS_MAX_FH || !st->opened || !st->io.read_at_fn)
        return 0;

    pos = (uint32_t)st->slots[fh - 1u];
    entry_off = st->entries[fh - 1u].offset;
    entry_size = st->entries[fh - 1u].size;
    st->last_fh = fh;

    /* Clamp item count identically to CD 0x004B158B..0x004B15A7. */
    if ((uint32_t)(adj_count * elem_size + pos) >= entry_size) {
        uint32_t denom = (elem_size != 0u) ? elem_size : 1u;
        adj_count = (entry_size - pos) / denom;
    }

    total_bytes = adj_count * elem_size;
    if (total_bytes == 0u)
        return 0u;

    bytes_read = st->io.read_at_fn(st->io.ctx, entry_off + pos, dst, total_bytes);
    items_read = (elem_size != 0u) ? (uint32_t)(bytes_read / elem_size) : 0u;
    st->slots[fh - 1u] = (int32_t)(pos + items_read * elem_size);
    return items_read;
}

int32_t omk4_core_fsys_fseek(struct omk4_fsys_state *st, uint32_t fh,
                             int32_t offset, int32_t origin)
{
    uint32_t entry_size;
    uint32_t new_pos;

    if (!st || fh == 0u || fh > OMK4_FSYS_MAX_FH)
        return -1;

    entry_size = st->entries[fh - 1u].size;
    if (origin == 1) { /* SEEK_CUR */
        new_pos = (uint32_t)(st->slots[fh - 1u] + offset);
    } else if (origin == 2) { /* SEEK_END */
        new_pos = (uint32_t)((int32_t)entry_size + offset);
    } else { /* SEEK_SET (0) or default */
        new_pos = (uint32_t)offset;
    }

    /* Unsigned clamp against entry size (matching CD 0x004B1637 jbe). */
    if (new_pos > entry_size)
        new_pos = entry_size;
    st->slots[fh - 1u] = (int32_t)new_pos;
    return 0;
}

int32_t omk4_core_fsys_state_ftell(const struct omk4_fsys_state *st, uint32_t fh)
{
    if (!st || fh == 0u || fh > OMK4_FSYS_MAX_FH)
        return -1;
    return st->slots[fh - 1u];
}

int32_t omk4_core_fsys_fsize(struct omk4_fsys_state *st, const char *path,
                             int *err_out, int *bad_prefix_out)
{
    uint32_t fh;
    int32_t sz;
    fh = omk4_core_fsys_fopen(st, path, err_out, bad_prefix_out);
    if (fh == 0u)
        return -1;
    omk4_core_fsys_fseek(st, fh, 0, 2 /* SEEK_END */);
    sz = omk4_core_fsys_state_ftell(st, fh);
    omk4_core_fsys_state_fclose(st, fh);
    return sz;
}

int omk4_core_fsys_fload(struct omk4_fsys_state *st, const char *path,
                         void *dst, uint32_t size, int *bad_prefix_out)
{
    int err = OMK4_FSYS_OK;
    uint32_t fh;
    uint32_t items;

    fh = omk4_core_fsys_fopen(st, path, &err, bad_prefix_out);
    if (fh == 0u || err != OMK4_FSYS_OK)
        return err ? err : OMK4_FSYS_ERR_NOT_FOUND;

    items = omk4_core_fsys_fread(st, dst, size, 1u, fh);
    omk4_core_fsys_state_fclose(st, fh);
    return (items == 1u) ? OMK4_FSYS_OK : OMK4_FSYS_ERR_FLOAD;
}

/* ---- Win32 read-only file backend for live CD MK4.EXE -------------------- */

struct win32_fsys_ctx {
    HANDLE handle;
    uint32_t cur_pos;
    int pos_valid;
};

static int win32_fsys_open(void *vctx, const char *filename)
{
    struct win32_fsys_ctx *c = (struct win32_fsys_ctx *)vctx;
    if (c->handle && c->handle != INVALID_HANDLE_VALUE) {
        CloseHandle(c->handle);
        c->handle = INVALID_HANDLE_VALUE;
    }
    c->handle = CreateFileA(
        filename, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    c->cur_pos = 0;
    c->pos_valid = (c->handle != INVALID_HANDLE_VALUE);
    return c->pos_valid;
}

static void win32_fsys_close(void *vctx)
{
    struct win32_fsys_ctx *c = (struct win32_fsys_ctx *)vctx;
    if (c->handle && c->handle != INVALID_HANDLE_VALUE) {
        CloseHandle(c->handle);
        c->handle = INVALID_HANDLE_VALUE;
    }
    c->cur_pos = 0;
    c->pos_valid = 0;
}

static size_t win32_fsys_read_at(void *vctx, uint32_t abs_offset, void *dst, size_t nbytes)
{
    struct win32_fsys_ctx *c = (struct win32_fsys_ctx *)vctx;
    DWORD got = 0;
    if (!c->handle || c->handle == INVALID_HANDLE_VALUE)
        return 0;
    if (!c->pos_valid || c->cur_pos != abs_offset) {
        DWORD res = SetFilePointer(c->handle, (LONG)abs_offset, NULL, FILE_BEGIN);
        if (res == INVALID_SET_FILE_POINTER && GetLastError() != NO_ERROR) {
            c->pos_valid = 0;
            return 0;
        }
        c->cur_pos = abs_offset;
        c->pos_valid = 1;
    }
    if (!ReadFile(c->handle, dst, (DWORD)nbytes, &got, NULL)) {
        c->pos_valid = 0;
        return 0;
    }
    c->cur_pos += (uint32_t)got;
    return (size_t)got;
}

/* ---- Live hook adapters & shadow verifier -------------------------------- */

typedef void     (__cdecl *FSYS_Init_fn)(void);
typedef void     (__cdecl *FSYS_Shutdown_fn)(void);
typedef uint32_t (__cdecl *FSYS_fopen_fn)(const char *, const char *);
typedef char    *(__cdecl *FSYS_NormalizePath_fn)(const char *);
typedef uint32_t (__cdecl *FSYS_HashName_fn)(const char *);
typedef int32_t  (__cdecl *FSYS_fclose_fn)(uint32_t);
typedef uint32_t (__cdecl *FSYS_fread_fn)(void *, uint32_t, uint32_t, uint32_t);
typedef int32_t  (__cdecl *FSYS_fseek_fn)(uint32_t, int32_t, int32_t);
typedef int32_t  (__cdecl *FSYS_ftell_fn)(uint32_t);
typedef int32_t  (__cdecl *FSYS_fsize_fn)(const char *);
typedef void     (__cdecl *FSYS_fload_fn)(const char *, void *, uint32_t);
typedef void     (__cdecl *ShowErrorMessage_fn)(const char *);

static FSYS_Init_fn          g_orig_FSYS_Init;
static FSYS_Shutdown_fn      g_orig_FSYS_Shutdown;
static FSYS_fopen_fn         g_orig_FSYS_fopen;
static FSYS_NormalizePath_fn g_orig_FSYS_NormalizePath;
static FSYS_HashName_fn      g_orig_FSYS_HashName;
static FSYS_fclose_fn        g_orig_FSYS_fclose;
static FSYS_fread_fn         g_orig_FSYS_fread;
static FSYS_fseek_fn         g_orig_FSYS_fseek;
static FSYS_ftell_fn         g_orig_FSYS_ftell;
static FSYS_fsize_fn         g_orig_FSYS_fsize;
static FSYS_fload_fn         g_orig_FSYS_fload;

static int g_st_init, g_st_shut, g_st_fopen, g_st_norm, g_st_hash;
static int g_st_fclose, g_st_fread, g_st_fseek, g_st_ftell, g_st_fsize, g_st_fload;

/* Dedicated state + independent Win32 HANDLE (used in both active and shadow). */
static struct win32_fsys_ctx g_fsys_io_ctx = { INVALID_HANDLE_VALUE, 0, 0 };
static struct omk4_fsys_state g_fsys_state;

/* Mirror key fields back into CD MK4.EXE's globals in active mode so
 * diagnostic tools / observers reading those VAs see consistent state. */
static void mirror_state_to_game_globals(const struct omk4_fsys_state *st)
{
    memcpy((void *)(uintptr_t)OMK4_VA_FSYS_TABLE, st->entries, sizeof(st->entries));
    memcpy((void *)(uintptr_t)OMK4_VA_FSYS_SLOTS_FIRST, st->slots, sizeof(st->slots));
    *(uint32_t *)(uintptr_t)OMK4_VA_FSYS_COUNT = st->count;
    *(uint32_t *)(uintptr_t)OMK4_VA_FSYS_LAST_FH = st->last_fh;
    *(void **)(uintptr_t)OMK4_VA_FSYS_FILE_PTR = st->opened ? (void *)(uintptr_t)1u : NULL;
}

static void show_game_error(const char *msg)
{
    ((ShowErrorMessage_fn)(uintptr_t)OMK4_CD_SHOW_ERROR_MSG_VA)(msg);
}

static void __cdecl hook_FSYS_Init(void)
{
    struct omk4_fsys_io io;
    int err;

    io.ctx = &g_fsys_io_ctx;
    io.open_fn = win32_fsys_open;
    io.close_fn = win32_fsys_close;
    io.read_at_fn = win32_fsys_read_at;

    omk4_rep_record_call(g_st_init);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        const struct omk4_fsys_entry *game_tbl =
            (const struct omk4_fsys_entry *)(uintptr_t)OMK4_VA_FSYS_TABLE;
        uint32_t game_count;

        g_orig_FSYS_Init();
        err = omk4_core_fsys_init(&g_fsys_state,
                                  (const char *)(uintptr_t)OMK4_VA_STR_FILESYS_DAT, &io);
        game_count = *(const uint32_t *)(uintptr_t)OMK4_VA_FSYS_COUNT;
        if (err != OMK4_FSYS_OK || g_fsys_state.count != game_count ||
            memcmp(g_fsys_state.entries, game_tbl, OMK4_FSYS_HEADER_BYTES) != 0) {
            omk4_rep_record_mismatch(g_st_init,
                "err=%d ours_count=%u game_count=%u", err, g_fsys_state.count, game_count);
        }
        return;
    }

    err = omk4_core_fsys_init(&g_fsys_state,
                              (const char *)(uintptr_t)OMK4_VA_STR_FILESYS_DAT, &io);
    mirror_state_to_game_globals(&g_fsys_state);
    if (err == OMK4_FSYS_ERR_OPEN)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_FSYS_INIT_1);
    else if (err == OMK4_FSYS_ERR_READ_HDR)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_FSYS_INIT_2);
    else if (err == OMK4_FSYS_ERR_UNSORTED)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_FSYS_INIT_3);
}

static void __cdecl hook_FSYS_Shutdown(void)
{
    omk4_rep_record_call(g_st_shut);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_FSYS_Shutdown();
        omk4_core_fsys_shutdown(&g_fsys_state);
        if (*(void *const *)(uintptr_t)OMK4_VA_FSYS_FILE_PTR != NULL || g_fsys_state.opened) {
            omk4_rep_record_mismatch(g_st_shut, "opened=%d", g_fsys_state.opened);
        }
        return;
    }

    omk4_core_fsys_shutdown(&g_fsys_state);
    *(void **)(uintptr_t)OMK4_VA_FSYS_FILE_PTR = NULL;
}

/* OMK4_LOG_FOPEN=1: log every archive open/size/load with the frame counter
 * (g_frameCounter 0x007AD810), to see which assets a screen loads. */
static void log_fsys_open(const char *what, const char *path)
{
    static int enabled = -1;
    if (enabled < 0) {
        char v[8];
        DWORD n = GetEnvironmentVariableA("OMK4_LOG_FOPEN", v, sizeof(v));
        enabled = (n > 0 && n < sizeof(v) && v[0] == '1') ? 1 : 0;
    }
    if (enabled)
        omk4_log("openmk4-hook: FSYS_%s frame=%u %s", what,
                 *(const volatile uint32_t *)(uintptr_t)0x007AD810u,
                 path ? path : "<null>");
}

static uint32_t __cdecl hook_FSYS_fopen(const char *path, const char *mode)
{
    int err = OMK4_FSYS_OK;
    int bad_prefix = 0;
    uint32_t ours;

    omk4_rep_record_call(g_st_fopen);
    log_fsys_open("fopen", path);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t orig = g_orig_FSYS_fopen(path, mode);
        ours = omk4_core_fsys_fopen(&g_fsys_state, path, &err, &bad_prefix);
        if (ours != orig || err != OMK4_FSYS_OK) {
            omk4_rep_record_mismatch(g_st_fopen, "path=%s ours=%u orig=%u err=%d",
                                     path ? path : "<null>", ours, orig, err);
        }
        return orig;
    }

    ours = omk4_core_fsys_fopen(&g_fsys_state, path, &err, &bad_prefix);
    memcpy((void *)(uintptr_t)OMK4_VA_FSYS_NORM_BUF, g_fsys_state.norm_buf, 1024);
    if (bad_prefix)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_PARTIAL_FILENAME);
    if (err == OMK4_FSYS_ERR_NOT_FOUND) {
        char msg[1024];
        snprintf(msg, sizeof(msg), (const char *)(uintptr_t)OMK4_VA_STR_FSYS_FOPEN_FMT,
                 path ? path : "");
        show_game_error(msg);
    } else if (ours >= 1u && ours <= OMK4_FSYS_MAX_FH) {
        ((int32_t *)(uintptr_t)OMK4_VA_FSYS_SLOTS_BASE)[ours] = 0;
    }
    return ours;
}

static char *__cdecl hook_FSYS_NormalizePath(const char *path)
{
    char *game_buf = (char *)(uintptr_t)OMK4_VA_FSYS_NORM_BUF;
    char shadow_buf[1024];
    int bad_prefix = 0;
    char *ours;

    omk4_rep_record_call(g_st_norm);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        char *orig = g_orig_FSYS_NormalizePath(path);
        ours = omk4_core_fsys_normalize_path(path, shadow_buf, &bad_prefix);
        if ((orig == NULL) != (ours == NULL) ||
            (orig != NULL && strcmp(orig, shadow_buf) != 0)) {
            omk4_rep_record_mismatch(g_st_norm, "path=%s", path ? path : "<null>");
        }
        return orig;
    }

    ours = omk4_core_fsys_normalize_path(path, game_buf, &bad_prefix);
    if (ours && bad_prefix)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_PARTIAL_FILENAME);
    return ours;
}

static uint32_t __cdecl hook_FSYS_HashName(const char *s)
{
    uint32_t ours = omk4_core_fsys_hash_name(s);
    omk4_rep_record_call(g_st_hash);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t orig = g_orig_FSYS_HashName(s);
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_hash, "s=%s ours=%08x orig=%08x",
                                     s ? s : "<null>", ours, orig);
        }
    }
    return ours;
}

static int32_t __cdecl hook_FSYS_fclose(uint32_t fh)
{
    int32_t *slots = (int32_t *)(uintptr_t)OMK4_VA_FSYS_SLOTS_BASE;
    omk4_rep_record_call(g_st_fclose);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_FSYS_fclose(fh);
        int32_t ours = omk4_core_fsys_state_fclose(&g_fsys_state, fh);
        if (ours != orig ||
            (fh >= 1u && fh <= OMK4_FSYS_MAX_FH && g_fsys_state.slots[fh - 1u] != slots[fh])) {
            omk4_rep_record_mismatch(g_st_fclose, "fh=%u ours=%d orig=%d", fh, ours, orig);
        }
        return orig;
    }

    omk4_core_fsys_state_fclose(&g_fsys_state, fh);
    return omk4_core_fsys_fclose(fh, slots, OMK4_FSYS_MAX_FH);
}

static uint32_t __cdecl hook_FSYS_fread(void *dst, uint32_t elem_size,
                                        uint32_t count, uint32_t fh)
{
    int32_t *slots = (int32_t *)(uintptr_t)OMK4_VA_FSYS_SLOTS_BASE;
    uint32_t ours;

    omk4_rep_record_call(g_st_fread);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint8_t stack_buf[4096];
        uint8_t *shadow_buf = stack_buf;
        uint32_t orig = g_orig_FSYS_fread(dst, elem_size, count, fh);
        size_t need = (size_t)elem_size * (size_t)count;

        if (need > sizeof(stack_buf))
            shadow_buf = (uint8_t *)malloc(need);
        if (shadow_buf) {
            ours = omk4_core_fsys_fread(&g_fsys_state, shadow_buf, elem_size, count, fh);
            if (ours != orig ||
                (fh >= 1u && fh <= OMK4_FSYS_MAX_FH &&
                 g_fsys_state.slots[fh - 1u] != slots[fh]) ||
                (orig > 0u && elem_size > 0u &&
                 memcmp(dst, shadow_buf, (size_t)orig * (size_t)elem_size) != 0)) {
                omk4_rep_record_mismatch(g_st_fread, "fh=%u sz=%u cnt=%u ours=%u orig=%u",
                                         fh, elem_size, count, ours, orig);
            }
            if (shadow_buf != stack_buf)
                free(shadow_buf);
        }
        return orig;
    }

    ours = omk4_core_fsys_fread(&g_fsys_state, dst, elem_size, count, fh);
    if (fh >= 1u && fh <= OMK4_FSYS_MAX_FH) {
        slots[fh] = g_fsys_state.slots[fh - 1u];
        *(uint32_t *)(uintptr_t)OMK4_VA_FSYS_LAST_FH = g_fsys_state.last_fh;
    }
    return ours;
}

static int32_t __cdecl hook_FSYS_fseek(uint32_t fh, int32_t offset, int32_t origin)
{
    int32_t *slots = (int32_t *)(uintptr_t)OMK4_VA_FSYS_SLOTS_BASE;
    int32_t ours;

    omk4_rep_record_call(g_st_fseek);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_FSYS_fseek(fh, offset, origin);
        ours = omk4_core_fsys_fseek(&g_fsys_state, fh, offset, origin);
        if (ours != orig ||
            (fh >= 1u && fh <= OMK4_FSYS_MAX_FH && g_fsys_state.slots[fh - 1u] != slots[fh])) {
            omk4_rep_record_mismatch(g_st_fseek, "fh=%u off=%d org=%d ours=%d orig=%d",
                                     fh, offset, origin, ours, orig);
        }
        return orig;
    }

    ours = omk4_core_fsys_fseek(&g_fsys_state, fh, offset, origin);
    if (fh >= 1u && fh <= OMK4_FSYS_MAX_FH)
        slots[fh] = g_fsys_state.slots[fh - 1u];
    return ours;
}

static int32_t __cdecl hook_FSYS_ftell(uint32_t fh)
{
    const int32_t *slots = (const int32_t *)(uintptr_t)OMK4_VA_FSYS_SLOTS_BASE;
    omk4_rep_record_call(g_st_ftell);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_FSYS_ftell(fh);
        int32_t ours = omk4_core_fsys_state_ftell(&g_fsys_state, fh);
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_ftell, "fh=%u ours=%d orig=%d", fh, ours, orig);
        }
        return orig;
    }

    if (fh >= 1u && fh <= OMK4_FSYS_MAX_FH)
        return omk4_core_fsys_state_ftell(&g_fsys_state, fh);
    return omk4_core_fsys_ftell(fh, slots, OMK4_FSYS_MAX_FH);
}

static int32_t __cdecl hook_FSYS_fsize(const char *path)
{
    int err = OMK4_FSYS_OK;
    int bad_prefix = 0;
    int32_t ours;

    omk4_rep_record_call(g_st_fsize);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_FSYS_fsize(path);
        ours = omk4_core_fsys_fsize(&g_fsys_state, path, &err, &bad_prefix);
        if (ours != orig || err != OMK4_FSYS_OK) {
            omk4_rep_record_mismatch(g_st_fsize, "path=%s ours=%d orig=%d err=%d",
                                     path ? path : "<null>", ours, orig, err);
        }
        return orig;
    }

    ours = omk4_core_fsys_fsize(&g_fsys_state, path, &err, &bad_prefix);
    memcpy((void *)(uintptr_t)OMK4_VA_FSYS_NORM_BUF, g_fsys_state.norm_buf, 1024);
    if (bad_prefix)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_PARTIAL_FILENAME);
    if (err == OMK4_FSYS_ERR_NOT_FOUND) {
        char msg[1024];
        snprintf(msg, sizeof(msg), (const char *)(uintptr_t)OMK4_VA_STR_FSYS_FOPEN_FMT,
                 path ? path : "");
        show_game_error(msg);
    }
    return ours;
}

static void __cdecl hook_FSYS_fload(const char *path, void *dst, uint32_t size)
{
    int bad_prefix = 0;
    int err;

    omk4_rep_record_call(g_st_fload);
    log_fsys_open("fload", path);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint8_t *shadow_buf;
        g_orig_FSYS_fload(path, dst, size);
        shadow_buf = (size > 0u) ? (uint8_t *)malloc(size) : NULL;
        if (shadow_buf || size == 0u) {
            err = omk4_core_fsys_fload(&g_fsys_state, path, shadow_buf, size, &bad_prefix);
            if (err != OMK4_FSYS_OK || (size > 0u && memcmp(dst, shadow_buf, size) != 0)) {
                omk4_rep_record_mismatch(g_st_fload, "path=%s size=%u err=%d",
                                         path ? path : "<null>", size, err);
            }
            free(shadow_buf);
        }
        return;
    }

    err = omk4_core_fsys_fload(&g_fsys_state, path, dst, size, &bad_prefix);
    memcpy((void *)(uintptr_t)OMK4_VA_FSYS_NORM_BUF, g_fsys_state.norm_buf, 1024);
    if (bad_prefix)
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_PARTIAL_FILENAME);
    if (err == OMK4_FSYS_ERR_NOT_FOUND) {
        char msg[1024];
        snprintf(msg, sizeof(msg), (const char *)(uintptr_t)OMK4_VA_STR_FSYS_FOPEN_FMT,
                 path ? path : "");
        show_game_error(msg);
    } else if (err == OMK4_FSYS_ERR_FLOAD) {
        show_game_error((const char *)(uintptr_t)OMK4_VA_STR_FSYS_FLOAD_ERR);
    }
}

void omk4_install_fsys_replacements(void)
{
    g_st_init   = omk4_rep_register_stat("FSYS_Init",          OMK4_CD_FSYS_INIT_VA);
    g_st_shut   = omk4_rep_register_stat("FSYS_Shutdown",      OMK4_CD_FSYS_SHUTDOWN_VA);
    g_st_fopen  = omk4_rep_register_stat("FSYS_fopen",         OMK4_CD_FSYS_FOPEN_VA);
    g_st_norm   = omk4_rep_register_stat("FSYS_NormalizePath", OMK4_CD_FSYS_NORMALIZE_VA);
    g_st_hash   = omk4_rep_register_stat("FSYS_HashName",      OMK4_CD_FSYS_HASH_NAME_VA);
    g_st_fclose = omk4_rep_register_stat("FSYS_fclose",        OMK4_CD_FSYS_FCLOSE_VA);
    g_st_fread  = omk4_rep_register_stat("FSYS_fread",         OMK4_CD_FSYS_FREAD_VA);
    g_st_fseek  = omk4_rep_register_stat("FSYS_fseek",         OMK4_CD_FSYS_FSEEK_VA);
    g_st_ftell  = omk4_rep_register_stat("FSYS_ftell",         OMK4_CD_FSYS_FTELL_VA);
    g_st_fsize  = omk4_rep_register_stat("FSYS_fsize",         OMK4_CD_FSYS_FSIZE_VA);
    g_st_fload  = omk4_rep_register_stat("FSYS_fload",         OMK4_CD_FSYS_FLOAD_VA);

    /* Audited stolen prologue byte counts (zero internal branch targets):
     *   0x004B1260 FSYS_Init          : 9b (53 55 56 57 b9 00 0c 00 00)
     *   0x004B1350 FSYS_Shutdown      : 5b (a1 c8 d3 7a 00)
     *   0x004B1370 FSYS_fopen         : 6b (81 ec 00 04 00 00)
     *   0x004B1430 FSYS_NormalizePath : 5b (8b 4c 24 04 56)
     *   0x004B14C0 FSYS_HashName      : 6b (56 57 8b 7c 24 0c)
     *   0x004B1500 FSYS_fclose        : 9b (8b 44 24 04 3d 00 04 00 00)
     *   0x004B1520 FSYS_fread         : 5b (56 8b 74 24 14)
     *   0x004B15E0 FSYS_fseek         : 9b (8b 44 24 04 3d 00 04 00 00)
     *   0x004B1670 FSYS_ftell         : 9b (8b 44 24 04 3d 00 04 00 00)
     *   0x004B1690 FSYS_fsize         : 5b (8b 44 24 04 56)
     *   0x004B16D0 FSYS_fload         : 5b (8b 44 24 04 56) */
    g_orig_FSYS_Init = (FSYS_Init_fn)omk4_install_detour(
        OMK4_CD_FSYS_INIT_VA, "FSYS_Init", (void *)hook_FSYS_Init, 9);
    g_orig_FSYS_Shutdown = (FSYS_Shutdown_fn)omk4_install_detour(
        OMK4_CD_FSYS_SHUTDOWN_VA, "FSYS_Shutdown", (void *)hook_FSYS_Shutdown, 5);
    g_orig_FSYS_fopen = (FSYS_fopen_fn)omk4_install_detour(
        OMK4_CD_FSYS_FOPEN_VA, "FSYS_fopen", (void *)hook_FSYS_fopen, 6);
    g_orig_FSYS_NormalizePath = (FSYS_NormalizePath_fn)omk4_install_detour(
        OMK4_CD_FSYS_NORMALIZE_VA, "FSYS_NormalizePath", (void *)hook_FSYS_NormalizePath, 5);
    g_orig_FSYS_HashName = (FSYS_HashName_fn)omk4_install_detour(
        OMK4_CD_FSYS_HASH_NAME_VA, "FSYS_HashName", (void *)hook_FSYS_HashName, 6);
    g_orig_FSYS_fclose = (FSYS_fclose_fn)omk4_install_detour(
        OMK4_CD_FSYS_FCLOSE_VA, "FSYS_fclose", (void *)hook_FSYS_fclose, 9);
    g_orig_FSYS_fread = (FSYS_fread_fn)omk4_install_detour(
        OMK4_CD_FSYS_FREAD_VA, "FSYS_fread", (void *)hook_FSYS_fread, 5);
    g_orig_FSYS_fseek = (FSYS_fseek_fn)omk4_install_detour(
        OMK4_CD_FSYS_FSEEK_VA, "FSYS_fseek", (void *)hook_FSYS_fseek, 9);
    g_orig_FSYS_ftell = (FSYS_ftell_fn)omk4_install_detour(
        OMK4_CD_FSYS_FTELL_VA, "FSYS_ftell", (void *)hook_FSYS_ftell, 9);
    g_orig_FSYS_fsize = (FSYS_fsize_fn)omk4_install_detour(
        OMK4_CD_FSYS_FSIZE_VA, "FSYS_fsize", (void *)hook_FSYS_fsize, 5);
    g_orig_FSYS_fload = (FSYS_fload_fn)omk4_install_detour(
        OMK4_CD_FSYS_FLOAD_VA, "FSYS_fload", (void *)hook_FSYS_fload, 5);
}
