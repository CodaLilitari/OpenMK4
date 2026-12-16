/*
 * OpenMK4 - ESF sound bank parser & CD-verified 89-entry IMA-ADPCM decoder.
 */
#include "omk4_esf.h"

#include <stdlib.h>
#include <string.h>

/* Exact 89-entry step table from 1998 US CD MK4.EXE (0x004F2520).
 * Differs from canonical MS-IMA: carries an extra step 12 at index 5. */
const int32_t omk4_esf_adpcm_step_table[89] = {
        7,     8,     9,    10,    11,    12,    13,    14,
       16,    17,    19,    21,    23,    25,    28,    31,
       34,    37,    41,    45,    50,    55,    60,    66,
       73,    80,    88,    97,   107,   118,   130,   143,
      157,   173,   190,   209,   230,   253,   279,   307,
      337,   371,   408,   449,   494,   544,   598,   658,
      724,   796,   876,   963,  1060,  1166,  1282,  1411,
     1552,  1707,  1878,  2066,  2272,  2499,  2749,  3024,
     3327,  3660,  4026,  4428,  4871,  5358,  5894,  6484,
     7132,  7845,  8630,  9493, 10442, 11487, 12635, 13899,
    15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767
};

/* Canonical 16-entry index table (1998 US CD MK4.EXE 0x004F24E0). */
const int32_t omk4_esf_adpcm_index_table[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

void omk4_adpcm_decode(const uint8_t *src, size_t sample_count,
                       int16_t *dst, Omk4AdpcmState *state)
{
    if (src == NULL || dst == NULL || sample_count == 0u) {
        return;
    }
    int32_t pred = (state != NULL) ? state->predictor : 0;
    int32_t idx = (state != NULL) ? state->step_index : 0;
    if (idx < 0) {
        idx = 0;
    } else if (idx > 88) {
        idx = 88;
    }

    for (size_t n = 0u; n < sample_count; ++n) {
        uint8_t byte = src[n >> 1];
        uint8_t nib = ((n & 1u) == 0u) ? (uint8_t)(byte >> 4) : (uint8_t)(byte & 0x0Fu);
        int32_t step = omk4_esf_adpcm_step_table[idx];
        int32_t diff = step >> 3;
        if ((nib & 4u) != 0u) {
            diff += step;
        }
        if ((nib & 2u) != 0u) {
            diff += step >> 1;
        }
        if ((nib & 1u) != 0u) {
            diff += step >> 2;
        }
        if ((nib & 8u) != 0u) {
            diff = -diff;
        }
        pred += diff;
        if (pred < -32768) {
            pred = -32768;
        } else if (pred > 32767) {
            pred = 32767;
        }
        dst[n] = (int16_t)pred;

        idx += omk4_esf_adpcm_index_table[nib];
        if (idx < 0) {
            idx = 0;
        } else if (idx > 88) {
            idx = 88;
        }
    }

    if (state != NULL) {
        state->predictor = pred;
        state->step_index = idx;
    }
}

Omk4Result omk4_esf_parse_header(const uint8_t *data, size_t size,
                                 Omk4EsfHeader *out_hdr)
{
    if (data == NULL || out_hdr == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    if (size < 8u) {
        return OMK4_ERR_FORMAT;
    }
    uint32_t magic = omk4_read_u32_le(data);
    if (magic != OMK4_ESF_MAGIC) {
        return OMK4_ERR_FORMAT;
    }
    uint32_t word = omk4_read_u32_le(data + 4u);
    out_hdr->decoded_bytes = word & 0x1FFFFFFFu;
    out_hdr->is_adpcm = ((word & (1u << 29)) != 0u);
    out_hdr->sample_rate = ((word & (1u << 30)) != 0u) ? 22050u : 11025u;
    out_hdr->channels = ((word & (1u << 31)) != 0u) ? 2u : 1u;
    out_hdr->bits = out_hdr->is_adpcm ? 16u : 8u;
    return OMK4_OK;
}

Omk4Result omk4_esf_decode_raw(const uint8_t *data, size_t size,
                               Omk4EsfHeader *out_hdr,
                               uint8_t **out_bytes, size_t *out_len)
{
    if (data == NULL || out_bytes == NULL || out_len == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    *out_bytes = NULL;
    *out_len = 0u;

    Omk4EsfHeader hdr;
    Omk4Result r = omk4_esf_parse_header(data, size, &hdr);
    if (r != OMK4_OK) {
        return r;
    }

    const uint8_t *payload = data + 8u;
    size_t payload_size = size - 8u;

    if (!hdr.is_adpcm) {
        if (payload_size < hdr.decoded_bytes) {
            return OMK4_ERR_FORMAT;
        }
        size_t alloc_sz = (hdr.decoded_bytes > 0u) ? hdr.decoded_bytes : 1u;
        uint8_t *buf = (uint8_t *)malloc(alloc_sz);
        if (buf == NULL) {
            return OMK4_ERR_NO_MEM;
        }
        if (hdr.decoded_bytes > 0u) {
            memcpy(buf, payload, hdr.decoded_bytes);
        }
        if (out_hdr != NULL) {
            *out_hdr = hdr;
        }
        *out_bytes = buf;
        *out_len = hdr.decoded_bytes;
        return OMK4_OK;
    }

    size_t encoded_bytes = (size_t)(hdr.decoded_bytes >> 2);
    if (payload_size < encoded_bytes) {
        return OMK4_ERR_FORMAT;
    }
    size_t per_ch_encoded = encoded_bytes / hdr.channels;
    size_t per_ch_samples = per_ch_encoded * 2u;
    size_t total_samples = per_ch_samples * hdr.channels;
    size_t total_bytes = total_samples * 2u;

    int16_t *pcm = (int16_t *)malloc((total_bytes > 0u) ? total_bytes : 2u);
    if (pcm == NULL) {
        return OMK4_ERR_NO_MEM;
    }

    for (uint16_t ch = 0u; ch < hdr.channels; ++ch) {
        Omk4AdpcmState st = { 0, 0 };
        omk4_adpcm_decode(payload + (size_t)ch * per_ch_encoded,
                          per_ch_samples,
                          pcm + (size_t)ch * per_ch_samples,
                          &st);
    }

    /* Emit little-endian byte stream matching tools/ecm.py bit-for-bit. */
    uint8_t *out = (uint8_t *)malloc((total_bytes > 0u) ? total_bytes : 1u);
    if (out == NULL) {
        free(pcm);
        return OMK4_ERR_NO_MEM;
    }
    for (size_t i = 0u; i < total_samples; ++i) {
        uint16_t v = (uint16_t)pcm[i];
        out[i * 2u + 0u] = (uint8_t)(v & 0xFFu);
        out[i * 2u + 1u] = (uint8_t)((v >> 8) & 0xFFu);
    }
    free(pcm);

    if (out_hdr != NULL) {
        *out_hdr = hdr;
    }
    *out_bytes = out;
    *out_len = total_bytes;
    return OMK4_OK;
}

Omk4Result omk4_esf_decode_pcm16(const uint8_t *data, size_t size,
                                 Omk4PcmBuffer *out_pcm)
{
    if (data == NULL || out_pcm == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(out_pcm, 0, sizeof(*out_pcm));

    Omk4EsfHeader hdr;
    Omk4Result r = omk4_esf_parse_header(data, size, &hdr);
    if (r != OMK4_OK) {
        return r;
    }

    const uint8_t *payload = data + 8u;
    size_t payload_size = size - 8u;

    if (!hdr.is_adpcm) {
        if (payload_size < hdr.decoded_bytes) {
            return OMK4_ERR_FORMAT;
        }
        size_t total_samples = hdr.decoded_bytes;
        size_t frames = total_samples / hdr.channels;
        int16_t *samples = (int16_t *)malloc((total_samples > 0u) ? total_samples * sizeof(int16_t) : 2u);
        if (samples == NULL) {
            return OMK4_ERR_NO_MEM;
        }
        for (size_t i = 0u; i < total_samples; ++i) {
            int32_t s = ((int32_t)payload[i] - 128) << 8;
            samples[i] = (int16_t)s;
        }
        out_pcm->samples = samples;
        out_pcm->frame_count = (uint32_t)frames;
        out_pcm->sample_rate = hdr.sample_rate;
        out_pcm->channels = hdr.channels;
        out_pcm->orig_bits = 8u;
        return OMK4_OK;
    }

    size_t encoded_bytes = (size_t)(hdr.decoded_bytes >> 2);
    if (payload_size < encoded_bytes) {
        return OMK4_ERR_FORMAT;
    }
    size_t per_ch_encoded = encoded_bytes / hdr.channels;
    size_t per_ch_samples = per_ch_encoded * 2u;
    size_t total_samples = per_ch_samples * hdr.channels;

    int16_t *samples = (int16_t *)malloc((total_samples > 0u) ? total_samples * sizeof(int16_t) : 2u);
    if (samples == NULL) {
        return OMK4_ERR_NO_MEM;
    }

    if (hdr.channels == 1u) {
        Omk4AdpcmState st = { 0, 0 };
        omk4_adpcm_decode(payload, per_ch_samples, samples, &st);
    } else {
        int16_t *planar = (int16_t *)malloc((total_samples > 0u) ? total_samples * sizeof(int16_t) : 2u);
        if (planar == NULL) {
            free(samples);
            return OMK4_ERR_NO_MEM;
        }
        for (uint16_t ch = 0u; ch < hdr.channels; ++ch) {
            Omk4AdpcmState st = { 0, 0 };
            omk4_adpcm_decode(payload + (size_t)ch * per_ch_encoded,
                              per_ch_samples,
                              planar + (size_t)ch * per_ch_samples,
                              &st);
        }
        for (size_t i = 0u; i < per_ch_samples; ++i) {
            samples[i * 2u + 0u] = planar[i];
            samples[i * 2u + 1u] = planar[per_ch_samples + i];
        }
        free(planar);
    }

    out_pcm->samples = samples;
    out_pcm->frame_count = (uint32_t)per_ch_samples;
    out_pcm->sample_rate = hdr.sample_rate;
    out_pcm->channels = hdr.channels;
    out_pcm->orig_bits = 16u;
    return OMK4_OK;
}

Omk4Result omk4_esf_load_from_fsys(const Omk4FsysArchive *arc, uint32_t sound_id,
                                   Omk4PcmBuffer *out_pcm)
{
    if (arc == NULL || out_pcm == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    uint8_t *raw = NULL;
    size_t raw_size = 0u;
    Omk4Result r = omk4_fsys_read_sound(arc, sound_id, &raw, &raw_size);
    if (r != OMK4_OK) {
        return r;
    }
    r = omk4_esf_decode_pcm16(raw, raw_size, out_pcm);
    free(raw);
    return r;
}

void omk4_pcm_free(Omk4PcmBuffer *pcm)
{
    if (pcm == NULL) {
        return;
    }
    free(pcm->samples);
    memset(pcm, 0, sizeof(*pcm));
}
