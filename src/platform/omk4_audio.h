/* OpenMK4 SDL3 multi-voice audio mixer:
 * - Up to 32 simultaneous SFX voices (ESF decoded PCM: 8-bit/16-bit, mono/stereo,
 *   11025/22050/44100 Hz) with per-voice volume, stereo pan, pitch, and looping
 * - Dedicated ECM movie PCM audio ring-buffer stream
 * - CD-DA music track streaming (loose WAV/OGG or direct CUE/BIN via provider)
 * - Clean headless / null-audio fallback + deterministic software mix pull API */
#ifndef OMK4_AUDIO_H
#define OMK4_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "omk4_cdmusic.h"
#include "omk4_config.h"
#include "omk4_esf.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_AUDIO_DEFAULT_SAMPLE_RATE 44100
#define OMK4_AUDIO_MAX_VOICES          32
#define OMK4_AUDIO_MAX_SOUNDS          1024

typedef struct Omk4Audio Omk4Audio;
typedef uint32_t         Omk4SoundHandle; /* 0 = invalid */
typedef uint32_t         Omk4VoiceHandle; /* 0 = invalid */

typedef struct Omk4AudioInitConfig {
    bool  headless;      /* Force null device (no OS audio open) */
    int   sample_rate;   /* Output mix sample rate (default: 44100) */
    float master_volume; /* 0.0 .. 1.0 */
    float sfx_volume;    /* 0.0 .. 1.0 */
    float music_volume;  /* 0.0 .. 1.0 */
    float movie_volume;  /* 0.0 .. 1.0 */
    bool  muted;
} Omk4AudioInitConfig;

typedef struct Omk4AudioPcmView {
    const void *data;            /* u8 unsigned or s16 signed interleaved PCM */
    size_t      sample_frames;   /* Number of sample frames (not bytes) */
    int         sample_rate;     /* e.g. 11025, 22050, 44100 */
    int         channels;        /* 1 (mono) or 2 (stereo) */
    int         bits_per_sample; /* 8 (unsigned u8) or 16 (signed s16) */
} Omk4AudioPcmView;

typedef struct Omk4AudioPlayParams {
    float    volume; /* 0.0 .. 2.0 (default 1.0) */
    float    pan;    /* -1.0 (left) .. 0.0 (center) .. +1.0 (right) */
    float    pitch;  /* Playback rate multiplier, 0.25 .. 4.0 (default 1.0) */
    bool     loop;
    uint32_t tag;    /* Optional group/owner tag for bulk stop */
} Omk4AudioPlayParams;

/* Music stream provider callbacks (bridges omk4_cdmusic or custom decoder).
 * read_fn writes up to `frames` stereo s16 frames and returns frames written. */
typedef size_t (*Omk4MusicReadFn)(void *userdata,
                                  int16_t *out_stereo_s16,
                                  size_t frames,
                                  bool *out_eof);
typedef bool (*Omk4MusicSeekTrackFn)(void *userdata, int track_number, bool loop);

Omk4AudioInitConfig omk4_audio_default_init_config(void);
Omk4AudioInitConfig omk4_audio_init_config_from_core(const Omk4Config *cfg,
                                                     bool headless);
Omk4AudioPlayParams omk4_audio_default_play_params(void);

/* Create mixer and open SDL3 audio stream. Falls back cleanly to null-device
 * mode (returns non-NULL) when headless=true or no OS audio device exists. */
Omk4Audio *omk4_audio_create(const Omk4AudioInitConfig *cfg);
void       omk4_audio_destroy(Omk4Audio *audio);

/* Apply volume & mute settings from Omk4Config at runtime. */
void omk4_audio_apply_config(Omk4Audio *audio, const Omk4Config *cfg);

/* True if running without an active OS audio device (headless / CI fallback). */
bool omk4_audio_is_null_device(const Omk4Audio *audio);
int  omk4_audio_get_sample_rate(const Omk4Audio *audio);

/* Register a reusable sound buffer (copied & normalized internally to s16). */
Omk4SoundHandle omk4_audio_register_pcm(Omk4Audio *audio,
                                        const Omk4AudioPcmView *pcm);
Omk4SoundHandle omk4_audio_register_pcm_buffer(Omk4Audio *audio,
                                               const Omk4PcmBuffer *pcm);
void            omk4_audio_unregister_sound(Omk4Audio *audio,
                                            Omk4SoundHandle sound);

/* Play a registered sound or a one-shot copied PCM clip on one of the 32 voices. */
Omk4VoiceHandle omk4_audio_play_sound(Omk4Audio *audio,
                                      Omk4SoundHandle sound,
                                      const Omk4AudioPlayParams *params);
Omk4VoiceHandle omk4_audio_play_pcm_copy(Omk4Audio *audio,
                                         const Omk4AudioPcmView *pcm,
                                         const Omk4AudioPlayParams *params);
Omk4VoiceHandle omk4_audio_play_pcm_buffer(Omk4Audio *audio,
                                           const Omk4PcmBuffer *pcm,
                                           const Omk4AudioPlayParams *params);

/* Live voice control. */
bool omk4_audio_voice_is_playing(const Omk4Audio *audio, Omk4VoiceHandle voice);
void omk4_audio_voice_set_params(Omk4Audio *audio,
                                 Omk4VoiceHandle voice,
                                 float volume,
                                 float pan,
                                 float pitch);
void omk4_audio_stop_voice(Omk4Audio *audio, Omk4VoiceHandle voice);
void omk4_audio_stop_tag(Omk4Audio *audio, uint32_t tag);
void omk4_audio_stop_all_sfx(Omk4Audio *audio);
int  omk4_audio_active_voice_count(const Omk4Audio *audio);

/* Dedicated ECM movie audio stream (mono or stereo s16 PCM, e.g. 22050 Hz). */
void   omk4_audio_movie_begin(Omk4Audio *audio, int sample_rate, int channels);
bool   omk4_audio_movie_push_s16(Omk4Audio *audio,
                                 const int16_t *samples,
                                 size_t frames);
void   omk4_audio_movie_stop(Omk4Audio *audio);
size_t omk4_audio_movie_queued_frames(const Omk4Audio *audio);

/* CD-DA music track streaming via attached provider (e.g. omk4_cdmusic). */
void omk4_audio_music_set_provider(Omk4Audio *audio,
                                   Omk4MusicReadFn read_fn,
                                   Omk4MusicSeekTrackFn seek_fn,
                                   int source_sample_rate,
                                   void *userdata);
/* Convenience bridge attaching an initialized Omk4CdMusic directly as provider. */
void omk4_audio_attach_cdmusic(Omk4Audio *audio, Omk4CdMusic *cd);
bool omk4_audio_music_play_track(Omk4Audio *audio, int track_number, bool loop);
void omk4_audio_music_stop(Omk4Audio *audio);
void omk4_audio_music_set_paused(Omk4Audio *audio, bool paused);
bool omk4_audio_music_is_playing(const Omk4Audio *audio);
int  omk4_audio_music_current_track(const Omk4Audio *audio);

/* Master & channel volumes and mute control. */
void  omk4_audio_set_master_volume(Omk4Audio *audio, float volume);
void  omk4_audio_set_sfx_volume(Omk4Audio *audio, float volume);
void  omk4_audio_set_music_volume(Omk4Audio *audio, float volume);
void  omk4_audio_set_movie_volume(Omk4Audio *audio, float volume);
void  omk4_audio_set_muted(Omk4Audio *audio, bool muted);
float omk4_audio_get_master_volume(const Omk4Audio *audio);
float omk4_audio_get_sfx_volume(const Omk4Audio *audio);
float omk4_audio_get_music_volume(const Omk4Audio *audio);
float omk4_audio_get_movie_volume(const Omk4Audio *audio);
bool  omk4_audio_is_muted(const Omk4Audio *audio);

/* Render `frames` interleaved stereo float32 samples directly (used internally
 * by the SDL3 callback and exposed for headless verification / unit tests). */
void omk4_audio_mix_f32(Omk4Audio *audio,
                        float *out_interleaved_stereo,
                        size_t frames);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_AUDIO_H */
