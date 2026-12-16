/* Phase 2 complete FSYS_* archive & file I/O subsystem replacement
 * for 1998 CD MK4.EXE (SHA-256 45791cdf...40f5, base 0x00400000).
 *
 * Replaces all 11 functions in the FSYS compilation unit (0x004B1260..0x004B171A):
 *   1. FSYS_Init          (0x004B1260, CSV: AppInit_PreInstall)
 *   2. FSYS_Shutdown      (0x004B1350, CSV: TestCallZero)
 *   3. FSYS_fopen         (0x004B1370)
 *   4. FSYS_NormalizePath (0x004B1430)
 *   5. FSYS_HashName      (0x004B14C0)
 *   6. FSYS_fclose        (0x004B1500)
 *   7. FSYS_fread         (0x004B1520)
 *   8. FSYS_fseek         (0x004B15E0)
 *   9. FSYS_ftell         (0x004B1670)
 *  10. FSYS_fsize         (0x004B1690)
 *  11. FSYS_fload         (0x004B16D0)
 */
#ifndef OMK4_REP_FSYS_H
#define OMK4_REP_FSYS_H

#include <stddef.h>
#include <stdint.h>

#define OMK4_FSYS_MAX_ENTRIES   1024u
#define OMK4_FSYS_HEADER_BYTES  (OMK4_FSYS_MAX_ENTRIES * 12u) /* 0x3000 */
#define OMK4_FSYS_MAX_FH        0x00000400u

/* Error codes reported by portable FSYS cores (matching CD error strings). */
enum omk4_fsys_error {
    OMK4_FSYS_OK = 0,
    OMK4_FSYS_ERR_OPEN       = 1, /* "FSYS_Init(1)" */
    OMK4_FSYS_ERR_READ_HDR   = 2, /* "FSYS_Init(2)" */
    OMK4_FSYS_ERR_UNSORTED   = 3, /* "FSYS_Init(3)" */
    OMK4_FSYS_ERR_NOT_FOUND  = 4, /* "FSYS_fopen(\"%s\")" */
    OMK4_FSYS_ERR_PARTIAL    = 5, /* "Partial filename" */
    OMK4_FSYS_ERR_FLOAD      = 6  /* "FSYS_fload()" */
};

struct omk4_fsys_entry {
    uint32_t hash;
    uint32_t offset;
    uint32_t size;
};

/* Abstract I/O backend so portable cores run both on in-memory buffers
 * (test_harness.exe) and on Win32 read-only file handles (live MK4.EXE). */
struct omk4_fsys_io {
    void *ctx;
    int (*open_fn)(void *ctx, const char *filename);
    void (*close_fn)(void *ctx);
    size_t (*read_at_fn)(void *ctx, uint32_t abs_offset, void *dst, size_t nbytes);
};

struct omk4_fsys_state {
    struct omk4_fsys_entry entries[OMK4_FSYS_MAX_ENTRIES];
    int32_t slots[OMK4_FSYS_MAX_ENTRIES]; /* 1-based fh -> slots[fh - 1] */
    uint32_t count;
    uint32_t last_fh;
    char norm_buf[1024];
    struct omk4_fsys_io io;
    int opened;
};

/* ---- Portable, OS-free C cores (tested offline in test_harness.exe) ---- */

/* Low-level stateless helpers (kept for direct unit tests). */
char    *omk4_core_fsys_normalize_path(const char *path, char dst[1024], int *bad_prefix_out);
uint32_t omk4_core_fsys_hash_name(const char *s);
int32_t  omk4_core_fsys_fclose(uint32_t fh, int32_t *slots, uint32_t max_fh);
int32_t  omk4_core_fsys_ftell(uint32_t fh, const int32_t *slots, uint32_t max_fh);

/* Full stateful FSYS archive cores. */
int      omk4_core_fsys_init(struct omk4_fsys_state *st, const char *archive_name,
                             const struct omk4_fsys_io *io);
void     omk4_core_fsys_shutdown(struct omk4_fsys_state *st);
uint32_t omk4_core_fsys_fopen(struct omk4_fsys_state *st, const char *path,
                              int *err_out, int *bad_prefix_out);
int32_t  omk4_core_fsys_state_fclose(struct omk4_fsys_state *st, uint32_t fh);
uint32_t omk4_core_fsys_fread(struct omk4_fsys_state *st, void *dst,
                              uint32_t elem_size, uint32_t count, uint32_t fh);
int32_t  omk4_core_fsys_fseek(struct omk4_fsys_state *st, uint32_t fh,
                              int32_t offset, int32_t origin);
int32_t  omk4_core_fsys_state_ftell(const struct omk4_fsys_state *st, uint32_t fh);
int32_t  omk4_core_fsys_fsize(struct omk4_fsys_state *st, const char *path,
                              int *err_out, int *bad_prefix_out);
int      omk4_core_fsys_fload(struct omk4_fsys_state *st, const char *path,
                              void *dst, uint32_t size, int *bad_prefix_out);

/* Install all 11 FSYS detours (respects current replacement mode). */
void omk4_install_fsys_replacements(void);

#endif
