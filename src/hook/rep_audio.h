/* Phase 2 ESF audio decoding, sound-bank & CD-DA dispatch replacements
 * for 1998 CD MK4.EXE (SHA-256 45791cdf...40f5, base 0x00400000).
 *
 * Replaces 15 functions across ESF decoding, MCI CD-DA music dispatch,
 * and DirectSound voice-table/sound-bank management:
 *   1.  ESF_DecodeADPCM          (0x004AC190) - 89-entry CD IMA-ADPCM decoder
 *   2.  CD_IsReady               (0x004AC2B0) - MCI cdaudio open & media check
 *   3.  Audio_TimerTick          (0x004AC440) - CD-DA track loop timer tick
 *   4.  CD_Pause                 (0x004AC4B0) - CD-DA pause & timestamp
 *   5.  CD_Mute                  (0x004AC500) - CD-DA mute & elapsed adjust
 *   6.  Audio_TimerTeardown      (0x004AC580) - CD-DA stop & state reset
 *   7.  Audio_TimerSet           (0x004AC5E0) - CD-DA TMSF track play/loop set
 *   8.  ESF_Open                 (0x004B0600) - ESF header open/parse (E8 reloc)
 *   9.  ESF_ReadData             (0x004B06C0) - ESF PCM/ADPCM read & decode
 *  10.  ESF_Close                (0x004B0770) - ESF FSYS handle close
 *  11.  DSound_GetContext        (0x004C24F0) - IDirectSound* getter
 *  12.  Audio_UpdateChannels     (0x004C2500) - 16-voice DirectSound sweeper
 *  13.  Audio_GetActiveVoiceMask (0x004C25E0) - 16-bit active voice bitmask
 *  14.  Audio_AllocVoiceSlot     (0x004C2610) - circular 16-slot voice alloc
 *  15.  Audio_PlaySoundId        (0x004C2670) - 2200-entry sound bank play
 */
#ifndef OMK4_REP_AUDIO_H
#define OMK4_REP_AUDIO_H

#include <stddef.h>
#include <stdint.h>

#define OMK4_ESF_MAGIC           0x06465345u /* "ESF\x06" */
#define OMK4_AUDIO_MAX_SOUNDS    0x0898u     /* 2,200 sound bank entries */
#define OMK4_AUDIO_VOICE_SLOTS   16u
#define OMK4_AUDIO_POLYPHONY     4u

/* Voice slot entry at 0x00F9CA48 (16 entries x 4 bytes). */
struct omk4_voice_slot {
    int16_t sound_id; /* -1 when free */
    int16_t buf_idx;  /* 0..3 polyphony duplicate index */
};

/* Sound bank entry at 0x00F8D990 (2,200 entries x 28 bytes). */
struct omk4_sound_entry {
    void    *bufs[OMK4_AUDIO_POLYPHONY]; /* IDirectSoundBuffer*[4] */
    uint32_t size_bytes;                 /* +0x10 */
    int16_t  next_buf;                   /* +0x14 (0..3 round-robin) */
    uint8_t  flags;                      /* +0x16 (bit0=loop, bit1=pending unload) */
    uint8_t  playing[OMK4_AUDIO_POLYPHONY]; /* +0x17..+0x1A */
    uint8_t  pad;                        /* +0x1B */
};

/* Volume/pan LUT entry at 0x00F83A28 (101 x 101 entries x 4 bytes). */
struct omk4_vol_pan_entry {
    int16_t ds_volume;
    int16_t ds_pan;
};

/* Parsed ESF 8-byte header fields. */
struct omk4_esf_info {
    uint32_t decoded_bytes;
    uint32_t bits_per_sample; /* 8 or 16 */
    uint32_t sample_rate;     /* 11025 or 22050 */
    uint32_t is_stereo;       /* 0 or 1 */
    uint32_t is_adpcm;        /* 0 or 1 */
    uint32_t encoded_bytes;   /* ADPCM payload bytes when is_adpcm==1 */
};

/* ---- Portable, OS-free C cores (tested offline in test_harness.exe) ---- */

/* Exact CD MK4.EXE 89-entry IMA-ADPCM decoder (matches 0x004AC190 bit-for-bit). */
void     omk4_core_esf_decode_adpcm(const uint8_t *src, int16_t *dst,
                                    int32_t out_bytes, uint32_t *state_inout);

/* Parse 8-byte ESF header (magic + format word). Returns 1 on valid magic. */
int      omk4_core_esf_parse_header(uint32_t magic, uint32_t fmt_word,
                                    struct omk4_esf_info *out);

/* CD-DA helpers: TMSF packing and loop-duration threshold check. */
uint32_t omk4_core_pack_tmsf(uint32_t track, int32_t total_seconds);
int      omk4_core_audio_timer_should_loop(uint32_t track, uint32_t now_ms,
                                           uint32_t start_ms,
                                           int32_t start_sec, int32_t end_sec);

/* Voice-table & sound-bank pure helpers. */
uint32_t omk4_core_audio_active_voice_mask(const struct omk4_voice_slot slots[OMK4_AUDIO_VOICE_SLOTS]);
int8_t   omk4_core_audio_alloc_voice_slot(const struct omk4_voice_slot slots[OMK4_AUDIO_VOICE_SLOTS],
                                          int8_t *last_slot_inout);
uint32_t omk4_core_vol_pan_index(uint8_t vol_l, uint8_t vol_r);

/* Install all 15 ESF / sound-bank / CD-DA detours. */
void omk4_install_audio_replacements(void);

#endif
