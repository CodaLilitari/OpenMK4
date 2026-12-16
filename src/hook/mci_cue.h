/* Read-only CUE/BIN CD-DA TOC provider for the CD build's MCI queries.
 * Activated only when the user sets OMK4_CD_CUE to their own .cue file
 * beside its extracted .bin tracks. Parses the real CUE and queries the
 * real .bin file sizes on disk (never hardcodes a disc layout). */
#ifndef OMK4_MCI_CUE_H
#define OMK4_MCI_CUE_H

#include <windows.h>

#define OMK4_MAX_CD_TRACKS 99

struct omk4_cd_track {
    int number;         /* 1-based track number */
    int is_audio;       /* 1 = AUDIO, 0 = data (MODE1/2352 etc.) */
    DWORD seconds;      /* track length in whole seconds (bytes / (2352*75)) */
    DWORD frames;       /* remainder CD frames (0..74) */
};

struct omk4_cd_toc {
    int count;
    struct omk4_cd_track tracks[OMK4_MAX_CD_TRACKS];
};

/* Parse a Redump-style CUE file and read each referenced BIN file's
 * byte size read-only. Returns TRUE iff at least one track loaded. */
BOOL omk4_cue_load(const char *cue_path, struct omk4_cd_toc *out);

/* Install the mciSendCommandA IAT hook if OMK4_CD_CUE is set and loads
 * a valid TOC. Safe to call after omk4_gate_check() succeeds. */
void omk4_install_mci_cue_if_configured(void);

#endif
