#include "rep_audio.h"
#include "hook.h"
#include "replacements.h"

#include <mmsystem.h>
#include <stdlib.h>
#include <string.h>

/* CD build (45791cdf...40f5) verified ESF / Audio / CD-DA VAs. */
#define OMK4_CD_ESF_DECODE_ADPCM_VA     0x004AC190u
#define OMK4_CD_CD_IS_READY_VA          0x004AC2B0u
#define OMK4_CD_AUDIO_TIMER_TICK_VA     0x004AC440u
#define OMK4_CD_CD_PAUSE_VA             0x004AC4B0u
#define OMK4_CD_CD_MUTE_VA              0x004AC500u
#define OMK4_CD_AUDIO_TIMER_TEARDOWN_VA 0x004AC580u
#define OMK4_CD_AUDIO_TIMER_SET_VA      0x004AC5E0u
#define OMK4_CD_ESF_OPEN_VA             0x004B0600u
#define OMK4_CD_ESF_READ_DATA_VA        0x004B06C0u
#define OMK4_CD_ESF_CLOSE_VA            0x004B0770u
#define OMK4_CD_DSOUND_GET_CONTEXT_VA   0x004C24F0u
#define OMK4_CD_AUDIO_UPDATE_CHANS_VA   0x004C2500u
#define OMK4_CD_AUDIO_VOICE_MASK_VA     0x004C25E0u
#define OMK4_CD_AUDIO_ALLOC_SLOT_VA     0x004C2610u
#define OMK4_CD_AUDIO_PLAY_SOUND_ID_VA  0x004C2670u

/* Internal game callees used by ESF / Audio_UpdateChannels. */
#define OMK4_CD_FSYS_FOPEN_VA           0x004B1370u
#define OMK4_CD_FSYS_FCLOSE_VA          0x004B1500u
#define OMK4_CD_FSYS_FREAD_VA           0x004B1520u
#define OMK4_CD_FSYS_FSEEK_VA           0x004B15E0u
#define OMK4_CD_SHOW_ERROR_MSG_VA       0x004C35D0u
#define OMK4_CD_DSOUND_LOAD_SOUND_VA    0x004C21A0u
#define OMK4_CD_DSOUND_UNLOAD_SOUND_VA  0x004C2420u

/* IAT slots (calling MCI via IAT ensures mci_cue.c intercepts it cleanly!). */
#define OMK4_CD_IAT_TIMEGETTIME_VA      0x004D0240u

/* CD build Audio / ESF / CD-DA globals. */
#define OMK4_VA_CD_MCI_DEV_ID           0x00541860u
#define OMK4_VA_CD_TRACK                0x00541864u
#define OMK4_VA_CD_START_SEC            0x00541868u
#define OMK4_VA_CD_END_SEC              0x0054186Cu
#define OMK4_VA_CD_LOOP_PARAM           0x00541870u
#define OMK4_VA_CD_PLAY_START_MS        0x00541874u
#define OMK4_VA_CD_PAUSE_START_MS       0x00541878u
#define OMK4_VA_CD_PLAYING              0x0054187Cu
#define OMK4_VA_CD_OPENED               0x00541880u
#define OMK4_VA_CD_MUTED                0x00541884u

#define OMK4_VA_ESF_MAGIC               0x007A8F70u
#define OMK4_VA_ESF_FORMAT              0x007A8F74u
#define OMK4_VA_ESF_HANDLE              0x007A8F78u
#define OMK4_VA_STR_ESF_OPEN_ERR        0x004F27A8u /* "ESF_Open()" */
#define OMK4_VA_STR_CDAUDIO             0x004F2684u /* "cdaudio" */
#define OMK4_VA_STR_RB                  0x004D305Cu /* "rb" */

#define OMK4_VA_VOL_PAN_LUT             0x00F83A28u /* 101*101 * 4 bytes */
#define OMK4_VA_SOUND_BANK              0x00F8D990u /* 0x898 * 28 bytes */
#define OMK4_VA_VOICE_SLOTS             0x00F9CA48u /* 16 * 4 bytes */
#define OMK4_VA_DSOUND_CONTEXT          0x00F9CE90u /* IDirectSound* */
#define OMK4_VA_AUDIO_PAUSED            0x00F9CE9Cu /* uint8_t */
#define OMK4_VA_LAST_VOICE_SLOT         0x00F9CEA4u /* int8_t */

/* Exact CD MK4.EXE IMA-ADPCM tables (verified from 0x004F24E0 and 0x004F2520).
 * Note: step_table[5] == 12 (non-canonical extra step shifting entries 6..88). */
static const int32_t k_adpcm_index_table[16] = {
    -1, -1, -1, -1, 2, 4, 6, 8,
    -1, -1, -1, -1, 2, 4, 6, 8
};

static const int32_t k_adpcm_step_table[89] = {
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

/* ---- Portable, OS-free C cores ------------------------------------------- */

void omk4_core_esf_decode_adpcm(const uint8_t *src, int16_t *dst,
                                int32_t out_bytes, uint32_t *state_inout)
{
    uint32_t packed = *state_inout;
    int32_t step_index = (int32_t)(packed & 0xFFu);
    int32_t predictor = (int32_t)packed >> 8;
    int32_t step = k_adpcm_step_table[step_index];
    int32_t samples = out_bytes >> 1;
    int32_t i;
    int low_nibble = 0;
    int32_t cur_byte = 0;

    for (i = 0; i < samples; i++) {
        int32_t nibble;
        int32_t sign;
        int32_t delta;
        int32_t diff;

        if (!low_nibble) {
            cur_byte = (int32_t)(int8_t)(*src++);
            nibble = (cur_byte >> 4) & 0x0F;
            low_nibble = 1;
        } else {
            nibble = cur_byte & 0x0F;
            low_nibble = 0;
        }

        step_index += k_adpcm_index_table[nibble];
        if (step_index < 0)
            step_index = 0;
        else if (step_index > 88)
            step_index = 88;

        sign = nibble & 8;
        delta = nibble & 7;
        diff = step >> 3;
        if (delta & 4)
            diff += step;
        if (delta & 2)
            diff += (step >> 1);
        if (delta & 1)
            diff += (step >> 2);

        if (sign)
            predictor -= diff;
        else
            predictor += diff;

        if (predictor > 32767)
            predictor = 32767;
        else if (predictor < -32768)
            predictor = -32768;

        step = k_adpcm_step_table[step_index];
        dst[i] = (int16_t)predictor;
    }

    *state_inout = (((uint32_t)predictor) << 8) | ((uint32_t)step_index & 0xFFu);
}

int omk4_core_esf_parse_header(uint32_t magic, uint32_t fmt_word,
                               struct omk4_esf_info *out)
{
    if (!out)
        return 0;
    out->decoded_bytes   = fmt_word & 0x1FFFFFFFu;
    out->is_adpcm        = (fmt_word >> 29) & 1u;
    out->bits_per_sample = out->is_adpcm ? 16u : 8u;
    out->sample_rate     = ((fmt_word >> 30) & 1u) ? 22050u : 11025u;
    out->is_stereo       = (fmt_word >> 31) & 1u;
    out->encoded_bytes   = out->is_adpcm ? ((fmt_word >> 2) & 0x07FFFFFFu) : out->decoded_bytes;
    return magic == OMK4_ESF_MAGIC ? 1 : 0;
}

uint32_t omk4_core_pack_tmsf(uint32_t track, int32_t total_seconds)
{
    int32_t mins = total_seconds / 60;
    int32_t secs = total_seconds % 60;
    uint32_t packed = ((uint32_t)mins & 0xFFFFu) | (((uint32_t)(uint8_t)secs) << 8);
    return (packed << 8) | (track & 0xFFu);
}

int omk4_core_audio_timer_should_loop(uint32_t track, uint32_t now_ms,
                                      uint32_t start_ms,
                                      int32_t start_sec, int32_t end_sec)
{
    uint32_t elapsed;
    uint32_t duration;
    if (track == 0u)
        return 0;
    elapsed = now_ms - start_ms;
    duration = (uint32_t)(end_sec * 1000) - (uint32_t)(start_sec * 1000);
    return elapsed >= duration ? 1 : 0;
}

uint32_t omk4_core_audio_active_voice_mask(const struct omk4_voice_slot slots[OMK4_AUDIO_VOICE_SLOTS])
{
    uint32_t mask = 0;
    uint32_t i;
    for (i = 0; i < OMK4_AUDIO_VOICE_SLOTS; i++) {
        if (slots[i].sound_id != -1)
            mask |= (1u << i);
    }
    return mask;
}

int8_t omk4_core_audio_alloc_voice_slot(const struct omk4_voice_slot slots[OMK4_AUDIO_VOICE_SLOTS],
                                        int8_t *last_slot_inout)
{
    int8_t start = *last_slot_inout;
    int32_t next = ((int32_t)start + 1) % 16;
    int8_t cur = (int8_t)next;

    while (slots[(int32_t)cur].sound_id != -1) {
        if (cur == start)
            return (int8_t)-1;
        cur = (int8_t)(((int32_t)cur + 1) % 16);
    }
    *last_slot_inout = cur;
    return cur;
}

uint32_t omk4_core_vol_pan_index(uint8_t vol_l, uint8_t vol_r)
{
    return (uint32_t)vol_l * 101u + (uint32_t)vol_r;
}

/* ---- Live hook adapters & shadow verifier -------------------------------- */

typedef void      (__cdecl *ESF_DecodeADPCM_fn)(const uint8_t *, int16_t *, int32_t, uint32_t *);
typedef int32_t   (__cdecl *CD_IsReady_fn)(void);
typedef void      (__cdecl *Audio_TimerTick_fn)(void);
typedef void      (__cdecl *CD_Pause_fn)(void);
typedef void      (__cdecl *CD_Mute_fn)(void);
typedef void      (__cdecl *Audio_TimerTeardown_fn)(void);
typedef void      (__cdecl *Audio_TimerSet_fn)(uint32_t, int32_t, int32_t, uint32_t);
typedef uint32_t  (__cdecl *ESF_Open_fn)(const char *, uint32_t *, uint32_t *, uint32_t *);
typedef void      (__cdecl *ESF_ReadData_fn)(void *);
typedef void      (__cdecl *ESF_Close_fn)(void);
typedef void     *(__cdecl *DSound_GetContext_fn)(void);
typedef void      (__cdecl *Audio_UpdateChannels_fn)(void);
typedef uint32_t  (__cdecl *Audio_GetActiveVoiceMask_fn)(void);
typedef int8_t    (__cdecl *Audio_AllocVoiceSlot_fn)(void);
typedef int8_t    (__cdecl *Audio_PlaySoundId_fn)(uint16_t, uint8_t, uint8_t);

typedef uint32_t  (__cdecl *FSYS_fopen_call_fn)(const char *, const char *);
typedef int32_t   (__cdecl *FSYS_fclose_call_fn)(uint32_t);
typedef uint32_t  (__cdecl *FSYS_fread_call_fn)(void *, uint32_t, uint32_t, uint32_t);
typedef int32_t   (__cdecl *FSYS_fseek_call_fn)(uint32_t, int32_t, int32_t);
typedef void      (__cdecl *ShowErrorMessage_fn)(const char *);
typedef void      (__cdecl *DSound_SoundId_fn)(int32_t);
typedef MCIERROR  (WINAPI  *mciSendCommandA_call_fn)(MCIDEVICEID, UINT, DWORD_PTR, DWORD_PTR);
typedef DWORD     (WINAPI  *timeGetTime_call_fn)(void);

/* IDirectSoundBuffer COM vtable slots used by MK4.EXE. */
typedef HRESULT (__stdcall *DSB_GetStatus_fn)(void *, DWORD *);
typedef HRESULT (__stdcall *DSB_Play_fn)(void *, DWORD, DWORD, DWORD);
typedef HRESULT (__stdcall *DSB_SetVolume_fn)(void *, LONG);
typedef HRESULT (__stdcall *DSB_SetPan_fn)(void *, LONG);

static ESF_DecodeADPCM_fn          g_orig_ESF_DecodeADPCM;
static CD_IsReady_fn               g_orig_CD_IsReady;
static Audio_TimerTick_fn          g_orig_Audio_TimerTick;
static CD_Pause_fn                 g_orig_CD_Pause;
static CD_Mute_fn                  g_orig_CD_Mute;
static Audio_TimerTeardown_fn      g_orig_Audio_TimerTeardown;
static Audio_TimerSet_fn           g_orig_Audio_TimerSet;
static ESF_Open_fn                 g_orig_ESF_Open;
static ESF_ReadData_fn             g_orig_ESF_ReadData;
static ESF_Close_fn                g_orig_ESF_Close;
static DSound_GetContext_fn        g_orig_DSound_GetContext;
static Audio_UpdateChannels_fn     g_orig_Audio_UpdateChannels;
static Audio_GetActiveVoiceMask_fn g_orig_Audio_GetActiveVoiceMask;
static Audio_AllocVoiceSlot_fn     g_orig_Audio_AllocVoiceSlot;
static Audio_PlaySoundId_fn        g_orig_Audio_PlaySoundId;

static int g_st_adpcm, g_st_cd_ready, g_st_timer_tick, g_st_cd_pause, g_st_cd_mute;
static int g_st_timer_td, g_st_timer_set, g_st_esf_open, g_st_esf_read, g_st_esf_close;
static int g_st_ds_ctx, g_st_upd_chans, g_st_voice_mask, g_st_alloc_slot, g_st_play_snd;

static MCIERROR call_game_mci(MCIDEVICEID dev, UINT msg, DWORD_PTR flags, DWORD_PTR param)
{
    mciSendCommandA_call_fn fn = *(mciSendCommandA_call_fn *)(uintptr_t)OMK4_CD_IAT_MCISEND_VA;
    return fn(dev, msg, flags, param);
}

static DWORD call_game_timeGetTime(void)
{
    timeGetTime_call_fn fn = *(timeGetTime_call_fn *)(uintptr_t)OMK4_CD_IAT_TIMEGETTIME_VA;
    return fn();
}

static void __cdecl hook_ESF_DecodeADPCM(const uint8_t *src, int16_t *dst,
                                         int32_t out_bytes, uint32_t *state_inout)
{
    omk4_rep_record_call(g_st_adpcm);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t init_state = *state_inout;
        uint32_t ours_state = init_state;
        int32_t samples = out_bytes >> 1;
        int32_t nbytes = (samples > 0) ? (samples * 2) : 0;
        uint8_t *shadow_src = NULL;
        int16_t *shadow_dst = NULL;
        int32_t enc_bytes = (samples > 0) ? ((samples + 1) / 2) : 0;

        /* Note: ESF_ReadData decodes in-place (src lies inside dst tail!),
         * so copy src BEFORE running the original! */
        if (nbytes > 0) {
            shadow_src = (uint8_t *)malloc((size_t)enc_bytes);
            shadow_dst = (int16_t *)malloc((size_t)nbytes);
            if (shadow_src)
                memcpy(shadow_src, src, (size_t)enc_bytes);
        }
        g_orig_ESF_DecodeADPCM(src, dst, out_bytes, state_inout);
        if (nbytes == 0) {
            omk4_core_esf_decode_adpcm(src, dst, out_bytes, &ours_state);
            if (ours_state != *state_inout) {
                omk4_rep_record_mismatch(g_st_adpcm, "empty state ours=%08x orig=%08x",
                                         ours_state, *state_inout);
            }
        } else if (shadow_src && shadow_dst) {
            omk4_core_esf_decode_adpcm(shadow_src, shadow_dst, out_bytes, &ours_state);
            if (ours_state != *state_inout || memcmp(dst, shadow_dst, (size_t)nbytes) != 0) {
                omk4_rep_record_mismatch(g_st_adpcm, "out_bytes=%d state ours=%08x orig=%08x",
                                         out_bytes, ours_state, *state_inout);
            }
        }
        free(shadow_src);
        free(shadow_dst);
        return;
    }

    omk4_core_esf_decode_adpcm(src, dst, out_bytes, state_inout);
}

static int32_t run_native_cd_is_ready(void)
{
    uint32_t *opened = (uint32_t *)(uintptr_t)OMK4_VA_CD_OPENED;
    uint32_t *dev_id = (uint32_t *)(uintptr_t)OMK4_VA_CD_MCI_DEV_ID;
    MCI_OPEN_PARMSA openp;
    MCI_STATUS_PARMS statp;

    if (*opened == 0u) {
        memset(&openp, 0, sizeof(openp));
        openp.lpstrDeviceType = (LPCSTR)(uintptr_t)OMK4_VA_STR_CDAUDIO;
        if (call_game_mci(0, MCI_OPEN, MCI_OPEN_TYPE | MCI_OPEN_SHAREABLE,
                          (DWORD_PTR)&openp) != 0) {
            *opened = 0u;
            return 0;
        }
        *opened = 1u;
        *dev_id = openp.wDeviceID;
    }

    memset(&statp, 0, sizeof(statp));
    statp.dwItem = MCI_STATUS_MEDIA_PRESENT; /* 5 */
    if (call_game_mci(*dev_id, MCI_STATUS, MCI_STATUS_ITEM, (DWORD_PTR)&statp) != 0)
        return 0;
    return statp.dwReturn != 0 ? 1 : 0;
}

static int32_t __cdecl hook_CD_IsReady(void)
{
    omk4_rep_record_call(g_st_cd_ready);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_CD_IsReady();
        /* Re-query via MCI_STATUS (read-only) to verify ready status matches. */
        int32_t ours = run_native_cd_is_ready();
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_cd_ready, "ours=%d orig=%d", ours, orig);
        }
        return orig;
    }
    return run_native_cd_is_ready();
}

static void run_native_audio_timer_teardown(void)
{
    uint32_t *playing = (uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING;
    if (*playing != 0u && run_native_cd_is_ready()) {
        uint32_t dev_id = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_MCI_DEV_ID;
        call_game_mci(dev_id, MCI_STOP, MCI_WAIT, 0);
    }
    *playing = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_LOOP_PARAM    = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_END_SEC       = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_START_SEC     = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_PAUSE_START_MS = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS = 0u;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK         = 0u;
}

static void run_native_audio_timer_set(uint32_t track, int32_t start_sec,
                                       int32_t end_sec, uint32_t loop_param)
{
    run_native_audio_timer_teardown();
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK      = track;
    *(int32_t  *)(uintptr_t)OMK4_VA_CD_START_SEC  = start_sec;
    *(int32_t  *)(uintptr_t)OMK4_VA_CD_END_SEC    = end_sec;
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_LOOP_PARAM = loop_param;

    if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_MUTED == 0u &&
        run_native_cd_is_ready() &&
        *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING == 0u) {
        uint32_t dev_id = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_MCI_DEV_ID;
        MCI_SET_PARMS setp;
        MCI_PLAY_PARMS playp;
        MCIERROR rc;

        memset(&setp, 0, sizeof(setp));
        setp.dwTimeFormat = MCI_FORMAT_TMSF; /* 0x0A */
        call_game_mci(dev_id, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&setp);

        memset(&playp, 0, sizeof(playp));
        playp.dwFrom = omk4_core_pack_tmsf(track, start_sec);
        playp.dwTo   = omk4_core_pack_tmsf(track, end_sec);
        rc = call_game_mci(dev_id, MCI_PLAY, MCI_FROM | MCI_TO, (DWORD_PTR)&playp);
        *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING = (rc == 0) ? 1u : 0u;
    }

    *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS = call_game_timeGetTime();
}

static void __cdecl hook_Audio_TimerTick(void)
{
    omk4_rep_record_call(g_st_timer_tick);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t track = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK;
        int32_t ssec   = *(const int32_t  *)(uintptr_t)OMK4_VA_CD_START_SEC;
        int32_t esec   = *(const int32_t  *)(uintptr_t)OMK4_VA_CD_END_SEC;
        uint32_t pms   = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS;
        uint32_t now_before = call_game_timeGetTime();
        int pred_before = omk4_core_audio_timer_should_loop(track, now_before, pms, ssec, esec);
        uint32_t now_after;
        int pred_after;
        int did_loop;

        g_orig_Audio_TimerTick();
        now_after = call_game_timeGetTime();
        pred_after = omk4_core_audio_timer_should_loop(track, now_after, pms, ssec, esec);
        did_loop = (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS != pms) ? 1 : 0;

        /* Only flag if both pre- and post-timestamps agree and disagree with original. */
        if (pred_before == pred_after && pred_before != did_loop) {
            omk4_rep_record_mismatch(g_st_timer_tick,
                "track=%u pred=%d did_loop=%d", track, pred_before, did_loop);
        }
        return;
    }

    {
        uint32_t track = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK;
        if (track != 0u) {
            uint32_t now_ms = call_game_timeGetTime();
            uint32_t pms    = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS;
            int32_t ssec    = *(const int32_t  *)(uintptr_t)OMK4_VA_CD_START_SEC;
            int32_t esec    = *(const int32_t  *)(uintptr_t)OMK4_VA_CD_END_SEC;
            if (omk4_core_audio_timer_should_loop(track, now_ms, pms, ssec, esec)) {
                uint32_t loop_p = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_LOOP_PARAM;
                *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING = 0u;
                run_native_audio_timer_set(track, (int32_t)loop_p, esec, loop_p);
            }
        }
    }
}

static void __cdecl hook_CD_Pause(void)
{
    omk4_rep_record_call(g_st_cd_pause);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_CD_Pause();
        if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING != 0u) {
            omk4_rep_record_mismatch(g_st_cd_pause, "playing flag not cleared");
        }
        return;
    }
    if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING != 0u && run_native_cd_is_ready()) {
        uint32_t dev_id = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_MCI_DEV_ID;
        call_game_mci(dev_id, MCI_STOP, MCI_WAIT, 0);
    }
    if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_PAUSE_START_MS == 0u)
        *(uint32_t *)(uintptr_t)OMK4_VA_CD_PAUSE_START_MS = call_game_timeGetTime();
    *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING = 0u;
}

static void __cdecl hook_CD_Mute(void)
{
    omk4_rep_record_call(g_st_cd_mute);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_CD_Mute();
        if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_MUTED != 1u) {
            omk4_rep_record_mismatch(g_st_cd_mute, "muted flag not set");
        }
        return;
    }
    if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_MUTED == 0u) {
        uint32_t was_playing = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING;
        uint32_t pause_ms;
        *(uint32_t *)(uintptr_t)OMK4_VA_CD_MUTED = 1u;
        if (was_playing != 0u && run_native_cd_is_ready()) {
            uint32_t dev_id = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_MCI_DEV_ID;
            call_game_mci(dev_id, MCI_STOP, MCI_WAIT, 0);
        }
        pause_ms = *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PAUSE_START_MS;
        if (pause_ms != 0u) {
            uint32_t delta = call_game_timeGetTime() - pause_ms;
            *(uint32_t *)(uintptr_t)OMK4_VA_CD_PAUSE_START_MS = 0u;
            *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAY_START_MS += delta;
        }
        *(uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING = 0u;
    }
}

static void __cdecl hook_Audio_TimerTeardown(void)
{
    omk4_rep_record_call(g_st_timer_td);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_Audio_TimerTeardown();
        if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK != 0u ||
            *(const uint32_t *)(uintptr_t)OMK4_VA_CD_PLAYING != 0u) {
            omk4_rep_record_mismatch(g_st_timer_td, "state not zeroed");
        }
        return;
    }
    run_native_audio_timer_teardown();
}

static void __cdecl hook_Audio_TimerSet(uint32_t track, int32_t start_sec,
                                        int32_t end_sec, uint32_t loop_param)
{
    omk4_rep_record_call(g_st_timer_set);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_Audio_TimerSet(track, start_sec, end_sec, loop_param);
        if (*(const uint32_t *)(uintptr_t)OMK4_VA_CD_TRACK != track ||
            *(const int32_t  *)(uintptr_t)OMK4_VA_CD_START_SEC != start_sec ||
            *(const int32_t  *)(uintptr_t)OMK4_VA_CD_END_SEC != end_sec ||
            *(const uint32_t *)(uintptr_t)OMK4_VA_CD_LOOP_PARAM != loop_param) {
            omk4_rep_record_mismatch(g_st_timer_set, "track=%u state mismatch", track);
        }
        return;
    }
    run_native_audio_timer_set(track, start_sec, end_sec, loop_param);
}

static void run_native_esf_close(void)
{
    uint32_t *fh = (uint32_t *)(uintptr_t)OMK4_VA_ESF_HANDLE;
    if (*fh != 0u) {
        ((FSYS_fclose_call_fn)(uintptr_t)OMK4_CD_FSYS_FCLOSE_VA)(*fh);
        *fh = 0u;
    }
}

static void __cdecl hook_ESF_Close(void)
{
    omk4_rep_record_call(g_st_esf_close);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_ESF_Close();
        if (*(const uint32_t *)(uintptr_t)OMK4_VA_ESF_HANDLE != 0u) {
            omk4_rep_record_mismatch(g_st_esf_close, "handle not cleared");
        }
        return;
    }
    run_native_esf_close();
}

static uint32_t __cdecl hook_ESF_Open(const char *path, uint32_t *bits_out,
                                      uint32_t *rate_out, uint32_t *stereo_out)
{
    omk4_rep_record_call(g_st_esf_open);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t orig = g_orig_ESF_Open(path, bits_out, rate_out, stereo_out);
        struct omk4_esf_info info;
        uint32_t magic = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_MAGIC;
        uint32_t fmt   = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_FORMAT;
        omk4_core_esf_parse_header(magic, fmt, &info);
        if (info.decoded_bytes != orig ||
            (bits_out && *bits_out != info.bits_per_sample) ||
            (rate_out && *rate_out != info.sample_rate) ||
            (stereo_out && *stereo_out != info.is_stereo)) {
            omk4_rep_record_mismatch(g_st_esf_open, "path=%s ours=%u orig=%u",
                                     path ? path : "<null>", info.decoded_bytes, orig);
        }
        return orig;
    }

    {
        uint32_t hdr[2];
        uint32_t fh;
        struct omk4_esf_info info;

        run_native_esf_close();
        *(uint32_t *)(uintptr_t)OMK4_VA_ESF_MAGIC  = 0u;
        *(uint32_t *)(uintptr_t)OMK4_VA_ESF_FORMAT = 0u;

        fh = ((FSYS_fopen_call_fn)(uintptr_t)OMK4_CD_FSYS_FOPEN_VA)(
            path, (const char *)(uintptr_t)OMK4_VA_STR_RB);
        *(uint32_t *)(uintptr_t)OMK4_VA_ESF_HANDLE = fh;

        hdr[0] = hdr[1] = 0u;
        ((FSYS_fread_call_fn)(uintptr_t)OMK4_CD_FSYS_FREAD_VA)(hdr, 8u, 1u, fh);
        *(uint32_t *)(uintptr_t)OMK4_VA_ESF_MAGIC  = hdr[0];
        *(uint32_t *)(uintptr_t)OMK4_VA_ESF_FORMAT = hdr[1];

        if (!omk4_core_esf_parse_header(hdr[0], hdr[1], &info)) {
            ((ShowErrorMessage_fn)(uintptr_t)OMK4_CD_SHOW_ERROR_MSG_VA)(
                (const char *)(uintptr_t)OMK4_VA_STR_ESF_OPEN_ERR);
        }
        if (bits_out)
            *bits_out = info.bits_per_sample;
        if (rate_out)
            *rate_out = info.sample_rate;
        if (stereo_out)
            *stereo_out = info.is_stereo;
        return info.decoded_bytes;
    }
}

static void run_native_esf_read_data(void *dst)
{
    uint32_t fh = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_HANDLE;
    uint32_t fmt;
    struct omk4_esf_info info;

    if (fh == 0u)
        return;

    ((FSYS_fseek_call_fn)(uintptr_t)OMK4_CD_FSYS_FSEEK_VA)(fh, 8, 0 /* SEEK_SET */);
    fmt = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_FORMAT;
    omk4_core_esf_parse_header(OMK4_ESF_MAGIC, fmt, &info);

    if (info.is_adpcm) {
        uint8_t *tail_src = (uint8_t *)dst + info.decoded_bytes - info.encoded_bytes - 1u;
        uint32_t adpcm_state = 0u;
        ((FSYS_fread_call_fn)(uintptr_t)OMK4_CD_FSYS_FREAD_VA)(
            tail_src, info.encoded_bytes, 1u, fh);
        omk4_core_esf_decode_adpcm(tail_src, (int16_t *)dst,
                                   (int32_t)info.decoded_bytes, &adpcm_state);
    } else {
        ((FSYS_fread_call_fn)(uintptr_t)OMK4_CD_FSYS_FREAD_VA)(
            dst, info.decoded_bytes, 1u, fh);
    }
}

static void __cdecl hook_ESF_ReadData(void *dst)
{
    omk4_rep_record_call(g_st_esf_read);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t fh = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_HANDLE;
        uint32_t fmt = *(const uint32_t *)(uintptr_t)OMK4_VA_ESF_FORMAT;
        struct omk4_esf_info info;
        uint8_t *shadow_dst = NULL;
        uint8_t orig_last_byte = 0u;

        omk4_core_esf_parse_header(OMK4_ESF_MAGIC, fmt, &info);
        /* For odd-sample ADPCM (decoded_bytes % 4 == 2), CD ESF_ReadData reads
         * (decoded_bytes >> 2) bytes at dst + decoded_bytes - enc - 1, so the
         * final nibble consumes dst[decoded_bytes - 1] from before the call. */
        if (fh != 0u && info.decoded_bytes > 0u)
            orig_last_byte = ((const uint8_t *)dst)[info.decoded_bytes - 1u];
        g_orig_ESF_ReadData(dst);
        if (fh != 0u && info.decoded_bytes > 0u) {
            shadow_dst = (uint8_t *)malloc(info.decoded_bytes);
            if (shadow_dst) {
                shadow_dst[info.decoded_bytes - 1u] = orig_last_byte;
                run_native_esf_read_data(shadow_dst);
                if (memcmp(dst, shadow_dst, info.decoded_bytes) != 0) {
                    omk4_rep_record_mismatch(g_st_esf_read, "decoded_bytes=%u adpcm=%u",
                                             info.decoded_bytes, info.is_adpcm);
                }
                free(shadow_dst);
            }
        }
        return;
    }
    run_native_esf_read_data(dst);
}

static void *__cdecl hook_DSound_GetContext(void)
{
    void *ours = *(void *const *)(uintptr_t)OMK4_VA_DSOUND_CONTEXT;
    omk4_rep_record_call(g_st_ds_ctx);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        void *orig = g_orig_DSound_GetContext();
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_ds_ctx, "ours=%p orig=%p", ours, orig);
        }
    }
    return ours;
}

static void __cdecl hook_Audio_UpdateChannels(void)
{
    struct omk4_voice_slot *voices = (struct omk4_voice_slot *)(uintptr_t)OMK4_VA_VOICE_SLOTS;
    struct omk4_sound_entry *bank  = (struct omk4_sound_entry *)(uintptr_t)OMK4_VA_SOUND_BANK;
    uint32_t i;

    omk4_rep_record_call(g_st_upd_chans);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_Audio_UpdateChannels();
        return;
    }

    for (i = 0; i < OMK4_AUDIO_VOICE_SLOTS; i++) {
        int16_t sid = voices[i].sound_id;
        struct omk4_sound_entry *e;
        int16_t bidx;
        void *dsb;
        void **vt;
        DWORD status = 0;
        uint8_t paused;

        if (sid == -1)
            continue;
        e = &bank[(int32_t)sid];
        if (e->bufs[0] == NULL) {
            voices[i].sound_id = -1;
            continue;
        }
        bidx = voices[i].buf_idx;
        dsb = e->bufs[(int32_t)bidx];
        vt = *(void ***)dsb;
        ((DSB_GetStatus_fn)vt[9])(dsb, &status);

        if ((e->flags & 2u) != 0u) {
            paused = *(const uint8_t *)(uintptr_t)OMK4_VA_AUDIO_PAUSED;
            if ((status & 1u) == 0u || paused != 0u)
                ((DSound_SoundId_fn)(uintptr_t)OMK4_CD_DSOUND_UNLOAD_SOUND_VA)((int32_t)sid);
        }

        if (*(const uint8_t *)(uintptr_t)OMK4_VA_AUDIO_PAUSED != 0u)
            continue;

        if ((status & 1u) == 0u || (status & 2u) != 0u) {
            e->playing[(int32_t)bidx] = 0u;
            voices[i].sound_id = -1;
            if ((status & 2u) != 0u) {
                ((DSound_SoundId_fn)(uintptr_t)OMK4_CD_DSOUND_UNLOAD_SOUND_VA)((int32_t)sid);
                if ((e->flags & 2u) == 0u)
                    ((DSound_SoundId_fn)(uintptr_t)OMK4_CD_DSOUND_LOAD_SOUND_VA)((int32_t)sid);
            }
        }
    }
}

static uint32_t __cdecl hook_Audio_GetActiveVoiceMask(void)
{
    const struct omk4_voice_slot *voices =
        (const struct omk4_voice_slot *)(uintptr_t)OMK4_VA_VOICE_SLOTS;
    uint32_t ours = omk4_core_audio_active_voice_mask(voices);
    omk4_rep_record_call(g_st_voice_mask);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t orig = g_orig_Audio_GetActiveVoiceMask();
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_voice_mask, "ours=0x%04x orig=0x%04x", ours, orig);
        }
    }
    return ours;
}

static int8_t __cdecl hook_Audio_AllocVoiceSlot(void)
{
    const struct omk4_voice_slot *voices =
        (const struct omk4_voice_slot *)(uintptr_t)OMK4_VA_VOICE_SLOTS;
    int8_t *last_ptr = (int8_t *)(uintptr_t)OMK4_VA_LAST_VOICE_SLOT;

    omk4_rep_record_call(g_st_alloc_slot);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int8_t before_last = *last_ptr;
        int8_t ours_last = before_last;
        int8_t ours = omk4_core_audio_alloc_voice_slot(voices, &ours_last);
        int8_t orig = g_orig_Audio_AllocVoiceSlot();
        if (ours != orig || ours_last != *last_ptr) {
            omk4_rep_record_mismatch(g_st_alloc_slot,
                "ours=%d(last=%d) orig=%d(last=%d)",
                (int)ours, (int)ours_last, (int)orig, (int)*last_ptr);
        }
        return orig;
    }

    return omk4_core_audio_alloc_voice_slot(voices, last_ptr);
}

static int8_t __cdecl hook_Audio_PlaySoundId(uint16_t sound_id, uint8_t vol_l, uint8_t vol_r)
{
    struct omk4_sound_entry *bank  = (struct omk4_sound_entry *)(uintptr_t)OMK4_VA_SOUND_BANK;
    struct omk4_voice_slot *voices = (struct omk4_voice_slot *)(uintptr_t)OMK4_VA_VOICE_SLOTS;
    const struct omk4_vol_pan_entry *lut =
        (const struct omk4_vol_pan_entry *)(uintptr_t)OMK4_VA_VOL_PAN_LUT;
    int8_t *last_ptr = (int8_t *)(uintptr_t)OMK4_VA_LAST_VOICE_SLOT;

    omk4_rep_record_call(g_st_play_snd);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        /* Predict slot & next_buf transition without issuing duplicate COM Play! */
        int8_t pred_slot = (int8_t)-1;
        int16_t pred_next = 0;
        int8_t orig_slot;
        int can_play = 0;
        int8_t sim_last = *last_ptr;

        if (sound_id < OMK4_AUDIO_MAX_SOUNDS) {
            const struct omk4_sound_entry *e = &bank[(int32_t)(int16_t)sound_id];
            uint8_t paused = *(const uint8_t *)(uintptr_t)OMK4_VA_AUDIO_PAUSED;
            if (e->bufs[0] != NULL &&
                (paused == 0u || (e->flags & 1u) != 0u) &&
                e->playing[(int32_t)e->next_buf] == 0u) {
                pred_slot = omk4_core_audio_alloc_voice_slot(voices, &sim_last);
                if (pred_slot != -1) {
                    can_play = 1;
                    pred_next = (int16_t)(((int32_t)e->next_buf + 1) % 4);
                }
            }
        }
        orig_slot = g_orig_Audio_PlaySoundId(sound_id, vol_l, vol_r);
        if (pred_slot != orig_slot ||
            (can_play && bank[(int32_t)(int16_t)sound_id].next_buf != pred_next)) {
            omk4_rep_record_mismatch(g_st_play_snd,
                "id=%u pred_slot=%d orig_slot=%d",
                (unsigned)sound_id, (int)pred_slot, (int)orig_slot);
        }
        return orig_slot;
    }

    {
        struct omk4_sound_entry *e;
        uint8_t paused;
        int8_t slot;
        int16_t bidx;
        void *dsb;
        void **vt;

        if (sound_id >= OMK4_AUDIO_MAX_SOUNDS)
            return (int8_t)-1;
        e = &bank[(int32_t)(int16_t)sound_id];
        if (e->bufs[0] == NULL)
            return (int8_t)-1;
        paused = *(const uint8_t *)(uintptr_t)OMK4_VA_AUDIO_PAUSED;
        if (paused != 0u && (e->flags & 1u) == 0u)
            return (int8_t)-1;
        bidx = e->next_buf;
        if (e->playing[(int32_t)bidx] != 0u)
            return (int8_t)-1;

        slot = omk4_core_audio_alloc_voice_slot(voices, last_ptr);
        if (slot == -1)
            return (int8_t)-1;

        voices[(int32_t)slot].sound_id = (int16_t)sound_id;
        voices[(int32_t)slot].buf_idx  = bidx;

        if (vol_l <= 100u && vol_r <= 100u) {
            uint32_t lidx = omk4_core_vol_pan_index(vol_l, vol_r);
            dsb = e->bufs[(int32_t)bidx];
            vt = *(void ***)dsb;
            ((DSB_SetVolume_fn)vt[15])(dsb, (LONG)lut[lidx].ds_volume);
            ((DSB_SetPan_fn)vt[16])(dsb, (LONG)lut[lidx].ds_pan);
        }

        if (*(const uint8_t *)(uintptr_t)OMK4_VA_AUDIO_PAUSED == 0u) {
            dsb = e->bufs[(int32_t)bidx];
            vt = *(void ***)dsb;
            ((DSB_Play_fn)vt[12])(dsb, 0u, 0u, (DWORD)(e->flags & 1u));
        }

        e->playing[(int32_t)bidx] = 1u;
        e->next_buf = (int16_t)(((int32_t)bidx + 1) % 4);
        return slot;
    }
}

void omk4_install_audio_replacements(void)
{
    static const uint8_t p_esf_open[5] = { 0xE8, 0x6B, 0x01, 0x00, 0x00 };

    g_st_adpcm      = omk4_rep_register_stat("ESF_DecodeADPCM",          OMK4_CD_ESF_DECODE_ADPCM_VA);
    g_st_cd_ready   = omk4_rep_register_stat("CD_IsReady",               OMK4_CD_CD_IS_READY_VA);
    g_st_timer_tick = omk4_rep_register_stat("Audio_TimerTick",          OMK4_CD_AUDIO_TIMER_TICK_VA);
    g_st_cd_pause   = omk4_rep_register_stat("CD_Pause",                 OMK4_CD_CD_PAUSE_VA);
    g_st_cd_mute    = omk4_rep_register_stat("CD_Mute",                  OMK4_CD_CD_MUTE_VA);
    g_st_timer_td   = omk4_rep_register_stat("Audio_TimerTeardown",      OMK4_CD_AUDIO_TIMER_TEARDOWN_VA);
    g_st_timer_set  = omk4_rep_register_stat("Audio_TimerSet",           OMK4_CD_AUDIO_TIMER_SET_VA);
    g_st_esf_open   = omk4_rep_register_stat("ESF_Open",                 OMK4_CD_ESF_OPEN_VA);
    g_st_esf_read   = omk4_rep_register_stat("ESF_ReadData",             OMK4_CD_ESF_READ_DATA_VA);
    g_st_esf_close  = omk4_rep_register_stat("ESF_Close",                OMK4_CD_ESF_CLOSE_VA);
    g_st_ds_ctx     = omk4_rep_register_stat("DSound_GetContext",        OMK4_CD_DSOUND_GET_CONTEXT_VA);
    g_st_upd_chans  = omk4_rep_register_stat("Audio_UpdateChannels",     OMK4_CD_AUDIO_UPDATE_CHANS_VA);
    g_st_voice_mask = omk4_rep_register_stat("Audio_GetActiveVoiceMask", OMK4_CD_AUDIO_VOICE_MASK_VA);
    g_st_alloc_slot = omk4_rep_register_stat("Audio_AllocVoiceSlot",     OMK4_CD_AUDIO_ALLOC_SLOT_VA);
    g_st_play_snd   = omk4_rep_register_stat("Audio_PlaySoundId",        OMK4_CD_AUDIO_PLAY_SOUND_ID_VA);

    g_orig_ESF_DecodeADPCM = (ESF_DecodeADPCM_fn)omk4_install_detour(
        OMK4_CD_ESF_DECODE_ADPCM_VA, "ESF_DecodeADPCM",
        (void *)hook_ESF_DecodeADPCM, 7);
    g_orig_CD_IsReady = (CD_IsReady_fn)omk4_install_detour(
        OMK4_CD_CD_IS_READY_VA, "CD_IsReady",
        (void *)hook_CD_IsReady, 5);
    g_orig_Audio_TimerTick = (Audio_TimerTick_fn)omk4_install_detour(
        OMK4_CD_AUDIO_TIMER_TICK_VA, "Audio_TimerTick",
        (void *)hook_Audio_TimerTick, 5);
    g_orig_CD_Pause = (CD_Pause_fn)omk4_install_detour(
        OMK4_CD_CD_PAUSE_VA, "CD_Pause",
        (void *)hook_CD_Pause, 5);
    g_orig_CD_Mute = (CD_Mute_fn)omk4_install_detour(
        OMK4_CD_CD_MUTE_VA, "CD_Mute",
        (void *)hook_CD_Mute, 5);
    g_orig_Audio_TimerTeardown = (Audio_TimerTeardown_fn)omk4_install_detour(
        OMK4_CD_AUDIO_TIMER_TEARDOWN_VA, "Audio_TimerTeardown",
        (void *)hook_Audio_TimerTeardown, 5);
    g_orig_Audio_TimerSet = (Audio_TimerSet_fn)omk4_install_detour(
        OMK4_CD_AUDIO_TIMER_SET_VA, "Audio_TimerSet",
        (void *)hook_Audio_TimerSet, 6);
    /* ESF_Open starts with 5-byte rel CALL 0x4B0770 (relocated in trampoline). */
    g_orig_ESF_Open = (ESF_Open_fn)omk4_install_detour_checked(
        OMK4_CD_ESF_OPEN_VA, "ESF_Open",
        (void *)hook_ESF_Open, 5, p_esf_open, sizeof(p_esf_open));
    g_orig_ESF_ReadData = (ESF_ReadData_fn)omk4_install_detour(
        OMK4_CD_ESF_READ_DATA_VA, "ESF_ReadData",
        (void *)hook_ESF_ReadData, 6);
    g_orig_ESF_Close = (ESF_Close_fn)omk4_install_detour(
        OMK4_CD_ESF_CLOSE_VA, "ESF_Close",
        (void *)hook_ESF_Close, 5);
    g_orig_DSound_GetContext = (DSound_GetContext_fn)omk4_install_detour(
        OMK4_CD_DSOUND_GET_CONTEXT_VA, "DSound_GetContext",
        (void *)hook_DSound_GetContext, 5);
    g_orig_Audio_UpdateChannels = (Audio_UpdateChannels_fn)omk4_install_detour(
        OMK4_CD_AUDIO_UPDATE_CHANS_VA, "Audio_UpdateChannels",
        (void *)hook_Audio_UpdateChannels, 5);
    g_orig_Audio_GetActiveVoiceMask = (Audio_GetActiveVoiceMask_fn)omk4_install_detour(
        OMK4_CD_AUDIO_VOICE_MASK_VA, "Audio_GetActiveVoiceMask",
        (void *)hook_Audio_GetActiveVoiceMask, 5);
    g_orig_Audio_AllocVoiceSlot = (Audio_AllocVoiceSlot_fn)omk4_install_detour(
        OMK4_CD_AUDIO_ALLOC_SLOT_VA, "Audio_AllocVoiceSlot",
        (void *)hook_Audio_AllocVoiceSlot, 7);
    g_orig_Audio_PlaySoundId = (Audio_PlaySoundId_fn)omk4_install_detour(
        OMK4_CD_AUDIO_PLAY_SOUND_ID_VA, "Audio_PlaySoundId",
        (void *)hook_Audio_PlaySoundId, 8);
}
