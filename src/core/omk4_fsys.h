/*
 * OpenMK4 - FILESYS.DAT archive reader, path discovery, and loose overrides.
 *
 * Verified against 1998 US CD MK4.EXE (FSYS_Init 0x004B1260, FSYS_fopen
 * 0x004B1370, FSYS_NormalizePath 0x004B1430, FSYS_HashName 0x004B14C0)
 * and tools/fsys.py.
 */
#ifndef OMK4_FSYS_H
#define OMK4_FSYS_H

#include <stdio.h>
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_FSYS_HEADER_SIZE 0x3000u
#define OMK4_FSYS_MAX_ENTRIES 1024u
#define OMK4_FSYS_MAX_PATH    0x3FFu

/* Known dev-machine path prefixes inside MK4's FILESYS.DAT. */
#define OMK4_FSYS_PREFIX_ROOT   "c:\\source\\mk4\\win\\"
#define OMK4_FSYS_PREFIX_GEOGFX "c:\\source\\mk4\\win\\geogfx\\"
#define OMK4_FSYS_PREFIX_SOUND  "c:\\source\\mk4\\win\\sound\\"
#define OMK4_FSYS_PREFIX_ANIM   "c:\\source\\mk4\\win\\anim\\"

typedef struct Omk4FsysEntry {
    uint32_t hash;
    uint32_t offset;
    uint32_t size;
} Omk4FsysEntry;

typedef struct Omk4FsysArchive {
    FILE         *fp;
    uint64_t      file_size;
    uint32_t      entry_count;
    Omk4FsysEntry entries[OMK4_FSYS_MAX_ENTRIES];
    char          archive_path[OMK4_MAX_PATH];
    char          data_dir[OMK4_MAX_PATH];
    char          override_dir[OMK4_MAX_PATH];
    bool          has_override_dir;
} Omk4FsysArchive;

typedef struct Omk4FsysStream {
    FILE    *fp;
    bool     owns_fp;
    uint64_t base_offset;
    uint64_t size;
    uint64_t pos;
} Omk4FsysStream;

/* Exact CD-build path normalization (ASCII a-z -> A-Z, truncated at 0x3FF). */
void omk4_fsys_normalize_path(const char *path, char *out, size_t out_cap);

/* Exact CD-build FSYS_HashName (0x004B14C0). */
uint32_t omk4_fsys_hash_name(const char *path);

/* Case-insensitive file lookup inside a directory (handles CD vs GOG casing). */
Omk4Result omk4_fsys_find_file_ci(const char *dir, const char *filename,
                                  char *out_path, size_t out_cap);

/* Auto-discover MK4 data dir (CLI --data-dir, OPENMK4_DATA_DIR, cwd, DATA/). */
Omk4Result omk4_fsys_discover_data_dir(const char *cli_data_dir,
                                       char *out_dir, size_t out_cap);

/* Open FILESYS.DAT from either a data directory or a direct file path. */
Omk4Result omk4_fsys_open(Omk4FsysArchive *arc, const char *data_dir_or_file);
void omk4_fsys_close(Omk4FsysArchive *arc);

/* Optional loose-file override directory checked before FILESYS.DAT. */
void omk4_fsys_set_override_dir(Omk4FsysArchive *arc, const char *override_dir);

/* Table inspection & lookup. */
uint32_t omk4_fsys_entry_count(const Omk4FsysArchive *arc);
const Omk4FsysEntry *omk4_fsys_entry_at(const Omk4FsysArchive *arc, uint32_t index);
int32_t omk4_fsys_find_hash(const Omk4FsysArchive *arc, uint32_t hash);
int32_t omk4_fsys_find_path(const Omk4FsysArchive *arc, const char *dev_path);

/* Full-payload reads (caller owns *out_data and must free() it). */
Omk4Result omk4_fsys_read_index(const Omk4FsysArchive *arc, uint32_t index,
                                uint8_t **out_data, size_t *out_size);
Omk4Result omk4_fsys_read_hash(const Omk4FsysArchive *arc, uint32_t hash,
                               uint8_t **out_data, size_t *out_size);
Omk4Result omk4_fsys_read_path(const Omk4FsysArchive *arc, const char *dev_path,
                               uint8_t **out_data, size_t *out_size);

/* Convenience asset helpers. */
Omk4Result omk4_fsys_read_geo(const Omk4FsysArchive *arc, const char *geo_filename,
                              uint8_t **out_data, size_t *out_size);
Omk4Result omk4_fsys_read_sound(const Omk4FsysArchive *arc, uint32_t sound_id,
                                uint8_t **out_data, size_t *out_size);

/* Streaming reader over an archive entry or loose override file. */
Omk4Result omk4_fsys_stream_open_index(const Omk4FsysArchive *arc, uint32_t index,
                                       Omk4FsysStream *st);
Omk4Result omk4_fsys_stream_open_path(const Omk4FsysArchive *arc, const char *dev_path,
                                      Omk4FsysStream *st);
size_t omk4_fsys_stream_read(Omk4FsysStream *st, void *dst, size_t bytes);
Omk4Result omk4_fsys_stream_seek(Omk4FsysStream *st, int64_t offset, int whence);
uint64_t omk4_fsys_stream_tell(const Omk4FsysStream *st);
uint64_t omk4_fsys_stream_size(const Omk4FsysStream *st);
void omk4_fsys_stream_close(Omk4FsysStream *st);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_FSYS_H */
