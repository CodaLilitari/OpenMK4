#include "replacements.h"
#include "hook.h"

#include <string.h>

/* CD build (45791cdf...40f5) verified VAs (docs/replacements.md). */
#define OMK4_CD_COMPUTE_CONFIG_HASH_VA 0x004ACFB0u
#define OMK4_CD_FSYS_NORMALIZE_VA      0x004B1430u
#define OMK4_CD_FSYS_HASH_NAME_VA      0x004B14C0u
#define OMK4_CD_FSYS_FCLOSE_VA         0x004B1500u
#define OMK4_CD_FSYS_FTELL_VA          0x004B1670u
#define OMK4_CD_RENDERER_GET_MODE_VA   0x004B32B0u
#define OMK4_CD_SHOW_ERROR_MSG_VA      0x004C35D0u

#define OMK4_VA_CONFIG_BUFFER          0x00541890u /* 588 bytes */
#define OMK4_VA_FSYS_NORM_BUF          0x007ACFC8u /* 1024 bytes */
#define OMK4_VA_FSYS_FILES             0x007ABFC4u /* 0x401 dwords */
#define OMK4_VA_RENDERER_MODE          0x004F2B24u /* int32_t */
#define OMK4_VA_STR_PARTIAL_FILENAME   0x004F2A8Cu /* "Partial filename" */
#define OMK4_FSYS_MAX_FH               0x00000400u

/* ---- Portable C cores ---------------------------------------------------- */

int32_t omk4_core_compute_config_hash(const uint8_t config_buf[588])
{
    uint32_t hash = 0x43464729u;
    uint32_t i;
    for (i = 4u; i < 0x248u; i++) {
        int32_t sb = (int32_t)(int8_t)config_buf[i];
        hash += ((uint32_t)sb) << (i % 23u);
    }
    return (int32_t)hash;
}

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

int32_t omk4_core_renderer_get_mode(const int32_t *mode_ptr)
{
    return *mode_ptr;
}

/* ---- Live hook adapters & shadow checker --------------------------------- */

enum {
    REP_OFF    = 0,
    REP_SHADOW = 1,
    REP_ACTIVE = 2
};

struct rep_stats {
    const char *name;
    DWORD va;
    volatile LONG calls;
    volatile LONG mismatches;
};

static int g_rep_mode = REP_ACTIVE;

static struct rep_stats g_stats[6] = {
    { "ComputeConfigHash",  OMK4_CD_COMPUTE_CONFIG_HASH_VA, 0, 0 },
    { "FSYS_NormalizePath", OMK4_CD_FSYS_NORMALIZE_VA,      0, 0 },
    { "FSYS_HashName",      OMK4_CD_FSYS_HASH_NAME_VA,      0, 0 },
    { "FSYS_fclose",        OMK4_CD_FSYS_FCLOSE_VA,         0, 0 },
    { "FSYS_ftell",         OMK4_CD_FSYS_FTELL_VA,          0, 0 },
    { "Renderer_GetMode",   OMK4_CD_RENDERER_GET_MODE_VA,   0, 0 },
};

typedef int32_t  (__cdecl *ComputeConfigHash_fn)(void);
typedef char    *(__cdecl *FSYS_NormalizePath_fn)(const char *);
typedef uint32_t (__cdecl *FSYS_HashName_fn)(const char *);
typedef int32_t  (__cdecl *FSYS_fclose_fn)(uint32_t);
typedef int32_t  (__cdecl *FSYS_ftell_fn)(uint32_t);
typedef int32_t  (__cdecl *Renderer_GetMode_fn)(void);
typedef void     (__cdecl *ShowErrorMessage_fn)(const char *);

static ComputeConfigHash_fn  g_orig_ComputeConfigHash;
static FSYS_NormalizePath_fn g_orig_FSYS_NormalizePath;
static FSYS_HashName_fn      g_orig_FSYS_HashName;
static FSYS_fclose_fn        g_orig_FSYS_fclose;
static FSYS_ftell_fn         g_orig_FSYS_ftell;
static Renderer_GetMode_fn   g_orig_Renderer_GetMode;

static int32_t __cdecl hook_ComputeConfigHash(void)
{
    const uint8_t *buf = (const uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    int32_t ours = omk4_core_compute_config_hash(buf);
    InterlockedIncrement(&g_stats[0].calls);
    if (g_rep_mode == REP_SHADOW) {
        int32_t orig = g_orig_ComputeConfigHash();
        if (ours != orig) {
            LONG m = InterlockedIncrement(&g_stats[0].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH ComputeConfigHash ours=0x%08x orig=0x%08x",
                         (unsigned)ours, (unsigned)orig);
        }
    }
    return ours;
}

static char *__cdecl hook_FSYS_NormalizePath(const char *path)
{
    char *game_buf = (char *)(uintptr_t)OMK4_VA_FSYS_NORM_BUF;
    char shadow_buf[1024];
    int bad_prefix = 0;
    char *ours;

    InterlockedIncrement(&g_stats[1].calls);
    if (g_rep_mode == REP_SHADOW) {
        char *orig = g_orig_FSYS_NormalizePath(path);
        ours = omk4_core_fsys_normalize_path(path, shadow_buf, &bad_prefix);
        if ((orig == NULL) != (ours == NULL) ||
            (orig != NULL && strcmp(orig, shadow_buf) != 0)) {
            LONG m = InterlockedIncrement(&g_stats[1].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH FSYS_NormalizePath(%s)", path ? path : "<null>");
        }
        return orig;
    }

    ours = omk4_core_fsys_normalize_path(path, game_buf, &bad_prefix);
    if (ours && bad_prefix) {
        ((ShowErrorMessage_fn)(uintptr_t)OMK4_CD_SHOW_ERROR_MSG_VA)(
            (const char *)(uintptr_t)OMK4_VA_STR_PARTIAL_FILENAME);
    }
    return ours;
}

static uint32_t __cdecl hook_FSYS_HashName(const char *s)
{
    uint32_t ours = omk4_core_fsys_hash_name(s);
    InterlockedIncrement(&g_stats[2].calls);
    if (g_rep_mode == REP_SHADOW) {
        uint32_t orig = g_orig_FSYS_HashName(s);
        if (ours != orig) {
            LONG m = InterlockedIncrement(&g_stats[2].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH FSYS_HashName(%s) ours=%08x orig=%08x",
                         s ? s : "<null>", ours, orig);
        }
    }
    return ours;
}

static int32_t __cdecl hook_FSYS_fclose(uint32_t fh)
{
    int32_t *slots = (int32_t *)(uintptr_t)OMK4_VA_FSYS_FILES;
    InterlockedIncrement(&g_stats[3].calls);
    if (g_rep_mode == REP_SHADOW) {
        int32_t prev = (fh <= OMK4_FSYS_MAX_FH) ? slots[fh] : -1;
        int32_t orig = g_orig_FSYS_fclose(fh);
        int32_t orig_slot = (fh <= OMK4_FSYS_MAX_FH) ? slots[fh] : -1;
        int32_t ours;
        if (fh <= OMK4_FSYS_MAX_FH)
            slots[fh] = prev;
        ours = omk4_core_fsys_fclose(fh, slots, OMK4_FSYS_MAX_FH);
        if (ours != orig || (fh <= OMK4_FSYS_MAX_FH && slots[fh] != orig_slot)) {
            LONG m = InterlockedIncrement(&g_stats[3].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH FSYS_fclose(%u)", fh);
        }
        return ours;
    }
    return omk4_core_fsys_fclose(fh, slots, OMK4_FSYS_MAX_FH);
}

static int32_t __cdecl hook_FSYS_ftell(uint32_t fh)
{
    const int32_t *slots = (const int32_t *)(uintptr_t)OMK4_VA_FSYS_FILES;
    int32_t ours = omk4_core_fsys_ftell(fh, slots, OMK4_FSYS_MAX_FH);
    InterlockedIncrement(&g_stats[4].calls);
    if (g_rep_mode == REP_SHADOW) {
        int32_t orig = g_orig_FSYS_ftell(fh);
        if (ours != orig) {
            LONG m = InterlockedIncrement(&g_stats[4].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH FSYS_ftell(%u) ours=%d orig=%d",
                         fh, ours, orig);
        }
    }
    return ours;
}

static int32_t __cdecl hook_Renderer_GetMode(void)
{
    const int32_t *mode_ptr = (const int32_t *)(uintptr_t)OMK4_VA_RENDERER_MODE;
    int32_t ours = omk4_core_renderer_get_mode(mode_ptr);
    InterlockedIncrement(&g_stats[5].calls);
    if (g_rep_mode == REP_SHADOW) {
        int32_t orig = g_orig_Renderer_GetMode();
        if (ours != orig) {
            LONG m = InterlockedIncrement(&g_stats[5].mismatches);
            if (m <= 3)
                omk4_log("openmk4-hook: MISMATCH Renderer_GetMode ours=%d orig=%d",
                         ours, orig);
        }
    }
    return ours;
}

void omk4_install_replacements(void)
{
    char mode_buf[32];
    DWORD n = GetEnvironmentVariableA("OMK4_REPLACE", mode_buf, sizeof(mode_buf));

    g_rep_mode = REP_ACTIVE;
    if (n > 0 && n < sizeof(mode_buf)) {
        if (_stricmp(mode_buf, "off") == 0 || strcmp(mode_buf, "0") == 0)
            g_rep_mode = REP_OFF;
        else if (_stricmp(mode_buf, "shadow") == 0)
            g_rep_mode = REP_SHADOW;
        else
            g_rep_mode = REP_ACTIVE;
    }

    if (g_rep_mode == REP_OFF) {
        omk4_log("openmk4-hook: M7 replacements disabled (OMK4_REPLACE=off)");
        return;
    }

    omk4_log("openmk4-hook: installing 6 M7 replacements (mode=%s)",
             g_rep_mode == REP_SHADOW ? "shadow" : "active");

    /* Stolen lengths verified byte-by-byte against CD MK4.EXE disassembly:
     *   0x004ACFB0 ComputeConfigHash  : 8b (53 56 57 BF 29 47 46 43)
     *   0x004B1430 FSYS_NormalizePath : 5b (8B 4C 24 04 56)
     *   0x004B14C0 FSYS_HashName      : 6b (56 57 8B 7C 24 0C)
     *   0x004B1500 FSYS_fclose        : 9b (8B 44 24 04 3D 00 04 00 00)
     *   0x004B1670 FSYS_ftell         : 9b (8B 44 24 04 3D 00 04 00 00)
     *   0x004B32B0 Renderer_GetMode   : 5b (A1 24 2B 4F 00) */
    g_orig_ComputeConfigHash = (ComputeConfigHash_fn)omk4_install_detour(
        OMK4_CD_COMPUTE_CONFIG_HASH_VA, "ComputeConfigHash",
        (void *)hook_ComputeConfigHash, 8);
    g_orig_FSYS_NormalizePath = (FSYS_NormalizePath_fn)omk4_install_detour(
        OMK4_CD_FSYS_NORMALIZE_VA, "FSYS_NormalizePath",
        (void *)hook_FSYS_NormalizePath, 5);
    g_orig_FSYS_HashName = (FSYS_HashName_fn)omk4_install_detour(
        OMK4_CD_FSYS_HASH_NAME_VA, "FSYS_HashName",
        (void *)hook_FSYS_HashName, 6);
    g_orig_FSYS_fclose = (FSYS_fclose_fn)omk4_install_detour(
        OMK4_CD_FSYS_FCLOSE_VA, "FSYS_fclose",
        (void *)hook_FSYS_fclose, 9);
    g_orig_FSYS_ftell = (FSYS_ftell_fn)omk4_install_detour(
        OMK4_CD_FSYS_FTELL_VA, "FSYS_ftell",
        (void *)hook_FSYS_ftell, 9);
    g_orig_Renderer_GetMode = (Renderer_GetMode_fn)omk4_install_detour(
        OMK4_CD_RENDERER_GET_MODE_VA, "Renderer_GetMode",
        (void *)hook_Renderer_GetMode, 5);
}

void omk4_log_replacement_summary(void)
{
    size_t i;
    if (g_rep_mode == REP_OFF)
        return;
    omk4_log("openmk4-hook: M7 replacement summary (mode=%s):",
             g_rep_mode == REP_SHADOW ? "shadow" : "active");
    for (i = 0; i < sizeof(g_stats) / sizeof(g_stats[0]); i++) {
        omk4_log("openmk4-hook:   %-20s @ 0x%08lx : calls=%ld mismatches=%ld",
                 g_stats[i].name, (unsigned long)g_stats[i].va,
                 (long)g_stats[i].calls, (long)g_stats[i].mismatches);
    }
}
