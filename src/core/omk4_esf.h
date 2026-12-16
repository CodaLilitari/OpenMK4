/*
 * OpenMK4 - ESF sound bank parser & CD-verified 89-entry IMA-ADPCM decoder.
 *
 * Verified against 1998 US CD MK4.EXE (ESF_Open 0x004B0600, ESF_DecodeADPCM
 * 0x004AC190, step table 0x004F2520, index table 0x004F24E0) and tools/ecm.py.
 */
#ifndef OMK4_ESF_H
#define OMK4_ESF_H

#include "omk4_fsys.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_ESF_MAGIC UINT32_C(0x06465345) /* "ESF\x06" */

/* Exact CD-build 89-entry step table (carries extra step 12 at index 5)
 * and 16-entry index delta table. */
extern const int32_t omk4_esf_adpcm_step_table[89];
extern const int32_t omk4_esf_adpcm_index_table[16];

typedef struct Omk4AdpcmState {
    int32_t predictor;
    int32_t step_index;
} Omk4AdpcmState;

typedef struct Omk4EsfHeader {
    uint32_t decoded_bytes;
    uint32_t sample_rate; /* 11025 or 22050 */
    uint16_t channels;    /* 1 or 2 */
    uint16_t bits;        /* 8 (raw u8) or 16 (IMA-ADPCM) */
    bool     is_adpcm;
} Omk4EsfHeader;

/* Normalized 16-bit signed PCM buffer suitable for audio mixing. */
typedef struct Omk4PcmBuffer {
    int16_t *samples;     /* frame_count * channels samples (interleaved if stereo) */
    uint32_t frame_count;
    uint32_t sample_rate;
    uint16_t channels;
    uint16_t orig_bits;
} Omk4PcmBuffer;

/* Decode MS-IMA ADPCM (high nibble first) using MK4 CD step table. */
void omk4_adpcm_decode(const uint8_t *src, size_t sample_count,
                       int16_t *dst, Omk4AdpcmState *state);

/* Parse 8-byte ESF header. */
Omk4Result omk4_esf_parse_header(const uint8_t *data, size_t size,
                                 Omk4EsfHeader *out_hdr);

/* Decode ESF to exact native format (u8 PCM for raw, s16-LE for ADPCM),
 * matching tools/ecm.py bit-for-bit. Caller frees *out_bytes. */
Omk4Result omk4_esf_decode_raw(const uint8_t *data, size_t size,
                               Omk4EsfHeader *out_hdr,
                               uint8_t **out_bytes, size_t *out_len);

/* Decode ESF to normalized signed 16-bit PCM (interleaved if stereo). */
Omk4Result omk4_esf_decode_pcm16(const uint8_t *data, size_t size,
                                 Omk4PcmBuffer *out_pcm);

/* Convenience loader: read pcmkNNNN.esf from FILESYS.DAT and decode to PCM16. */
Omk4Result omk4_esf_load_from_fsys(const Omk4FsysArchive *arc, uint32_t sound_id,
                                   Omk4PcmBuffer *out_pcm);

void omk4_pcm_free(Omk4PcmBuffer *pcm);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_ESF_H */
