/*
 * OpenMK4 - ECM 15fps movie container demuxer, EDL LZ+Huffman decompressor,
 *           MPC 320x240 video frame decoder, and 22050 Hz IMA-ADPCM audio.
 *
 * Verified against 1998 US CD *.ECM files, MK4.EXE (ECM_Open 0x004AFC60,
 * ECM_DecodeFrame_Huffman 0x004B07E0, EcmFrameDecode), and tools/ecm.py.
 */
#ifndef OMK4_ECM_H
#define OMK4_ECM_H

#include <stdio.h>
#include "omk4_esf.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_ECM_MAGIC                   UINT32_C(0x024D4345) /* "ECM\x02" */
#define OMK4_ECM_SEC_MAGIC               UINT32_C(0x00434553) /* "SEC\0" */
#define OMK4_ECM_HEADER_SIZE             0x0E18u
#define OMK4_ECM_MAX_GROUPS              900u
#define OMK4_ECM_FPS                     15u
#define OMK4_ECM_FRAMES_PER_GROUP        15u
#define OMK4_ECM_AUDIO_RATE              22050u
#define OMK4_ECM_AUDIO_ADPCM_BYTES       11025u
#define OMK4_ECM_AUDIO_SAMPLES_PER_GROUP 22050u
#define OMK4_ECM_GROUP_VIDEO_OFFSET      (4u + OMK4_ECM_AUDIO_ADPCM_BYTES + 3u)
#define OMK4_ECM_VIDEO_WIDTH             320u
#define OMK4_ECM_VIDEO_HEIGHT            240u
#define OMK4_ECM_MPC_BLOB_SIZE           0x58044u /* 360516 bytes */

typedef struct Omk4EcmMovie {
    FILE    *fp;
    uint64_t file_size;
    uint32_t frame_count;
    uint32_t group_count;
    uint32_t group_sizes[OMK4_ECM_MAX_GROUPS];
    uint64_t group_offsets[OMK4_ECM_MAX_GROUPS];

    /* Cached decoded group (1 second = 15 frames) for fast sequential playback. */
    int32_t  cached_group;
    uint8_t *cached_mpc;
    size_t   cached_mpc_size;
    size_t   cached_mpc_cap;
    bool     dither_enabled;
    char     path[OMK4_MAX_PATH];
} Omk4EcmMovie;

/* Low-level EDL record decoder (mode 0 raw, mode 1 LZ+Huffman). */
Omk4Result omk4_ecm_decode_edl(const uint8_t *edl_record, size_t record_size,
                               uint8_t *out_buf, size_t out_cap,
                               size_t *out_decoded_size,
                               uint8_t *out_mode, uint8_t *out_flag);

/* Decode one 320x240 frame (frame_in_group in 0..14) from an MPC blob to RGBA8888.
 * out_rgba must have room for 320 * 240 * 4 = 307,200 bytes. */
Omk4Result omk4_ecm_decode_mpc_frame_rgba(const uint8_t *mpc_blob, size_t mpc_size,
                                          uint32_t frame_in_group,
                                          bool enable_dither,
                                          uint8_t *out_rgba);

/* Open/close an ECM movie file. */
Omk4Result omk4_ecm_open(Omk4EcmMovie *movie, const char *path);
Omk4Result omk4_ecm_open_in_dir(Omk4EcmMovie *movie, const char *data_dir,
                                const char *filename);
void omk4_ecm_close(Omk4EcmMovie *movie);

/* Metadata queries. */
uint32_t omk4_ecm_frame_count(const Omk4EcmMovie *movie);
uint32_t omk4_ecm_group_count(const Omk4EcmMovie *movie);

/* Decode one group's 1-second mono audio (22,050 int16 samples @ 22050 Hz). */
Omk4Result omk4_ecm_decode_group_audio(Omk4EcmMovie *movie, uint32_t group_index,
                                       int16_t *out_samples_22050);

/* Decode one group's raw EDL video blob (caller frees *out_blob). */
Omk4Result omk4_ecm_decode_group_edl(Omk4EcmMovie *movie, uint32_t group_index,
                                     uint8_t **out_blob, size_t *out_size);

/* Decode a single movie frame (0..frame_count-1) into 320x240 RGBA8888. */
Omk4Result omk4_ecm_get_frame_rgba(Omk4EcmMovie *movie, uint32_t frame_index,
                                   uint8_t *out_rgba);

/* Decode all audio groups concatenated into a single 22050 Hz mono PCM buffer. */
Omk4Result omk4_ecm_extract_all_audio(Omk4EcmMovie *movie, Omk4PcmBuffer *out_pcm);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_ECM_H */
