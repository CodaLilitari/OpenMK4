/*
 * OpenMK4 - CD-DA music resolver & streaming reader.
 *
 * Supports:
 *   1. Direct Red Book 44.1 kHz 16-bit stereo PCM streaming from .cue/.bin
 *      CD images (both multi-file Redump and single-file .bin sheets).
 *   2. Loose .wav (native PCM reader) and .ogg (via libvorbisfile when enabled)
 *      tracks from Music/ or data directories (e.g. GOG Track02.ogg..Track15.ogg).
 */
#ifndef OMK4_CDMUSIC_H
#define OMK4_CDMUSIC_H

#include <stdio.h>
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_CD_MAX_TRACKS     99u
#define OMK4_CD_SECTOR_BYTES   2352u
#define OMK4_CD_FRAMES_PER_SEC 75u
#define OMK4_CD_SAMPLE_RATE    44100u
#define OMK4_CD_CHANNELS       2u

typedef enum Omk4CdSourceKind {
    OMK4_CD_SRC_NONE = 0,
    OMK4_CD_SRC_CUE_BIN,
    OMK4_CD_SRC_WAV,
    OMK4_CD_SRC_OGG
} Omk4CdSourceKind;

typedef struct Omk4CdTrackInfo {
    uint32_t         track_number; /* 1-based (audio tracks are 2..15 on MK4 CD) */
    Omk4CdSourceKind source_kind;
    bool             is_audio;
    uint64_t         byte_offset;  /* Start byte within bin/wav file (after INDEX 01 pregap) */
    uint64_t         byte_length;  /* PCM byte length (or file size for OGG) */
    uint64_t         total_frames; /* Total PCM sample frames (0 if unknown until open) */
    uint32_t         sample_rate;
    uint16_t         channels;
    uint16_t         bits_per_sample;
    char             source_path[OMK4_MAX_PATH];
} Omk4CdTrackInfo;

typedef struct Omk4CdMusic {
    uint32_t        track_count;
    Omk4CdTrackInfo tracks[OMK4_CD_MAX_TRACKS];
    char            data_dir[OMK4_MAX_PATH];
    char            cue_path[OMK4_MAX_PATH];

    /* Active stream state. */
    int32_t         active_track_index; /* Index into tracks[], -1 if none */
    bool            loop;
    FILE           *fp;
    void           *ogg_handle;         /* Opaque OggVorbis_File* when OGG active */
    uint64_t        pcm_byte_pos;       /* Current byte offset in PCM payload */
    uint32_t        active_sample_rate;
    uint16_t        active_channels;
    uint16_t        active_bits;
} Omk4CdMusic;

/* Initialize music resolver. Auto-discovers loose tracks and/or .cue sheets. */
Omk4Result omk4_cdmusic_init(Omk4CdMusic *cd, const char *data_dir,
                             const char *cue_path_opt);

/* Parse a specific .cue file and register its audio tracks (overwriting CUE tracks). */
Omk4Result omk4_cdmusic_load_cue(Omk4CdMusic *cd, const char *cue_path);

void omk4_cdmusic_shutdown(Omk4CdMusic *cd);

uint32_t omk4_cdmusic_track_count(const Omk4CdMusic *cd);
Omk4Result omk4_cdmusic_get_track_info(const Omk4CdMusic *cd, uint32_t track_number,
                                       Omk4CdTrackInfo *out_info);

/* Open a 1-based CD track (2..15 for MK4) for PCM streaming. */
Omk4Result omk4_cdmusic_open_track(Omk4CdMusic *cd, uint32_t track_number, bool loop);
void omk4_cdmusic_close_track(Omk4CdMusic *cd);

/* Stream up to max_frames stereo signed 16-bit PCM frames (2 * max_frames int16s).
 * Mono WAV/OGG tracks are automatically upmixed to stereo for mixer uniformity.
 * Returns number of frames written (0 on EOF when loop == false). */
size_t omk4_cdmusic_read_pcm(Omk4CdMusic *cd, int16_t *out_stereo_pcm, size_t max_frames);

Omk4Result omk4_cdmusic_seek_frame(Omk4CdMusic *cd, uint64_t pcm_frame);
uint32_t omk4_cdmusic_current_sample_rate(const Omk4CdMusic *cd);
uint16_t omk4_cdmusic_current_channels(const Omk4CdMusic *cd);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_CDMUSIC_H */
