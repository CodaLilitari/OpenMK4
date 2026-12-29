/*
 * OpenMK4 - Install folder & disk image (.cue / .iso / .bin) asset importer.
 *
 * Allows users to point OpenMK4 at:
 *   - An original 1998 PC CD install directory (FILESYS.DAT + *.ECM)
 *   - A GOG Mortal Kombat 4 install directory (filesys.dat + *.ecm + Music/)
 *   - A mounted or extracted MK4 CD-ROM directory (DATA/FILESYS.DAT)
 *   - A Redump/CD-ROM .cue + .bin image (MODE1/2352, MODE2/2352, or MODE1/2048)
 *   - A standalone .iso or raw Track 01 .bin disk image
 *   - A direct path to FILESYS.DAT
 *
 * Pure clean-room 64-bit C11 with zero external dependencies.
 *
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef OMK4_IMPORTER_H
#define OMK4_IMPORTER_H

#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum Omk4ImportSourceKind {
    OMK4_SRC_NONE = 0,
    OMK4_SRC_CD_INSTALL,
    OMK4_SRC_GOG_INSTALL,
    OMK4_SRC_CD_FOLDER,
    OMK4_SRC_ISO_IMAGE,
    OMK4_SRC_CUE_BIN_IMAGE
} Omk4ImportSourceKind;

typedef struct Omk4ImportProbe {
    bool                 valid;
    Omk4ImportSourceKind kind;
    char                 input_path[OMK4_MAX_PATH];
    char                 resolved_data_dir[OMK4_MAX_PATH];
    char                 resolved_cue_path[OMK4_MAX_PATH];
    char                 iso_track_path[OMK4_MAX_PATH];
    uint64_t             iso_base_offset;
    uint32_t             sector_size;        /* 2048 or 2352 */
    uint32_t             sector_data_offset; /* 0, 16 (MODE1/2352), or 24 (MODE2/2352) */
    uint64_t             fsys_size;
    uint32_t             fsys_entry_count;
    uint32_t             ecm_count;
    uint32_t             music_track_count;
    uint64_t             total_extract_bytes;
    char                 summary[256];
    char                 error_msg[256];
} Omk4ImportProbe;

/* Progress callback invoked during disk-image asset extraction.
 * Return false to cancel extraction cleanly. */
typedef bool (*Omk4ImportProgressFn)(uint32_t files_done,
                                     uint32_t files_total,
                                     uint64_t bytes_done,
                                     uint64_t bytes_total,
                                     const char *current_file,
                                     void *userdata);

const char *omk4_import_source_kind_name(Omk4ImportSourceKind kind);

/* Probe any directory, .cue, .iso, .bin, or FILESYS.DAT path and validate it. */
Omk4Result omk4_importer_probe(const char *path, Omk4ImportProbe *out_probe);

/* Prepare a usable data directory (and optional .cue path) from source_path.
 * - For install/CD folders: validates in-place without copying files.
 * - For .cue/.iso/.bin disk images: extracts FILESYS.DAT, MK4.EXE and *.ECM into
 *   extract_dest_dir (skipping files already extracted with matching size)
 *   and sets out_cue_path when Red Book audio tracks are present. */
Omk4Result omk4_importer_import(const char *source_path,
                                const char *extract_dest_dir,
                                Omk4ImportProgressFn progress_cb,
                                void *userdata,
                                char *out_data_dir,
                                size_t out_data_cap,
                                char *out_cue_path,
                                size_t out_cue_cap,
                                Omk4ImportProbe *out_probe);

/* Scan standard environment, portable, user-pref, and common GOG/CD paths. */
Omk4Result omk4_importer_autodetect(const char *pref_dir, Omk4ImportProbe *out_probe);

/* Create directory hierarchy (mkdir -p semantics) cross-platform. */
Omk4Result omk4_importer_mkdir_p(const char *dir_path);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_IMPORTER_H */
