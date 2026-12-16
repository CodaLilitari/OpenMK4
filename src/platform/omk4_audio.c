/* OpenMK4 SDL3 multi-voice audio mixer:
 * 32 simultaneous SFX voices + ECM movie PCM stream + CD-DA music stream,
 * backed by SDL_OpenAudioDeviceStream with automatic headless/null fallback. */
#include "omk4_audio.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OMK4_MOVIE_RING_CAPACITY (44100u * 4u) /* 4 seconds @ 44.1 kHz */
#define OMK4_MUSIC_SCRATCH_FRAMES 2048u
#define OMK4_HANDLE_INDEX_MASK    0x0FFFu
#define OMK4_HANDLE_GEN_SHIFT     12u

typedef struct Omk4SoundSlot {
    bool     used;
    uint32_t gen;
    int16_t *samples;
    size_t   frames;
    int      sample_rate;
    int      channels;
} Omk4SoundSlot;

typedef struct Omk4Voice {
    bool            active;
    Omk4VoiceHandle handle;
    uint64_t        start_seq;
    uint32_t        tag;
    bool            loop;

    Omk4SoundHandle sound_handle; /* != 0 => reads from sound table */
    int16_t        *owned_samples; /* != NULL => one-shot copied PCM */
    size_t          owned_frames;
    int             owned_rate;
    int             owned_channels;

    double pos_frames;
    float  volume;
    float  pan;
    float  pitch;
} Omk4Voice;

struct Omk4Audio {
    SDL_AudioStream *stream;
    SDL_Mutex       *mutex;
    bool             audio_inited;
    bool             null_device;
    int              sample_rate;

    float master_volume;
    float sfx_volume;
    float music_volume;
    float movie_volume;
    bool  muted;

    Omk4SoundSlot sounds[OMK4_AUDIO_MAX_SOUNDS];
    Omk4Voice     voices[OMK4_AUDIO_MAX_VOICES];
    uint32_t      next_voice_gen;
    uint64_t      voice_seq;

    /* ECM movie ring buffer (stored as interleaved s16 mono or stereo) */
    int16_t *movie_ring;
    size_t   movie_capacity_frames;
    size_t   movie_read_idx;
    size_t   movie_write_idx;
    size_t   movie_queued;
    int      movie_rate;
    int      movie_channels;
    double   movie_frac_pos;
    bool     movie_active;

    /* CD-DA music stream state */
    Omk4MusicReadFn      music_read_fn;
    Omk4MusicSeekTrackFn music_seek_fn;
    void                *music_userdata;
    int                  music_rate;
    int                  music_track;
    bool                 music_playing;
    bool                 music_paused;
    bool                 music_loop;
    int16_t              music_scratch[OMK4_MUSIC_SCRATCH_FRAMES * 2];
    size_t               music_scratch_len;
    double               music_scratch_pos;
};

static float clampf_val(float v, float lo, float hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int16_t *copy_pcm_to_s16(const Omk4AudioPcmView *pcm) {
    if (!pcm || !pcm->data || pcm->sample_frames == 0 ||
        (pcm->channels != 1 && pcm->channels != 2) ||
        (pcm->bits_per_sample != 8 && pcm->bits_per_sample != 16)) {
        return NULL;
    }
    size_t   total_samples = pcm->sample_frames * (size_t)pcm->channels;
    int16_t *out           = (int16_t *)malloc(total_samples * sizeof(int16_t));
    if (!out) {
        return NULL;
    }
    if (pcm->bits_per_sample == 16) {
        memcpy(out, pcm->data, total_samples * sizeof(int16_t));
    } else {
        const uint8_t *src = (const uint8_t *)pcm->data;
        for (size_t i = 0; i < total_samples; ++i) {
            out[i] = (int16_t)(((int)src[i] - 128) << 8);
        }
    }
    return out;
}

static void release_voice_locked(Omk4Voice *v) {
    if (!v) {
        return;
    }
    if (v->owned_samples) {
        free(v->owned_samples);
        v->owned_samples = NULL;
    }
    v->active       = false;
    v->handle       = 0;
    v->sound_handle = 0;
    v->owned_frames = 0;
    v->pos_frames   = 0.0;
}

static const Omk4SoundSlot *resolve_sound_locked(const Omk4Audio *a,
                                                 Omk4SoundHandle h) {
    if (!a || h == 0) {
        return NULL;
    }
    uint32_t idx = (h - 1u) & OMK4_HANDLE_INDEX_MASK;
    uint32_t gen = (h - 1u) >> OMK4_HANDLE_GEN_SHIFT;
    if (idx >= OMK4_AUDIO_MAX_SOUNDS) {
        return NULL;
    }
    const Omk4SoundSlot *s = &a->sounds[idx];
    if (!s->used || s->gen != gen) {
        return NULL;
    }
    return s;
}

static void mix_locked(Omk4Audio *a, float *out, size_t frames) {
    memset(out, 0, frames * 2u * sizeof(float));
    if (!a || frames == 0 || a->muted || a->master_volume <= 0.0001f) {
        return;
    }

    const float master = a->master_volume;
    const float inv32768 = 1.0f / 32768.0f;

    /* 1. Mix active SFX voices (up to 32 simultaneous) */
    if (a->sfx_volume > 0.0001f) {
        const float sfx_gain = master * a->sfx_volume;
        for (int vi = 0; vi < OMK4_AUDIO_MAX_VOICES; ++vi) {
            Omk4Voice *v = &a->voices[vi];
            if (!v->active) {
                continue;
            }
            const int16_t *pcm    = NULL;
            size_t         pframes = 0;
            int            prate  = 0;
            int            pch    = 0;

            if (v->owned_samples) {
                pcm     = v->owned_samples;
                pframes = v->owned_frames;
                prate   = v->owned_rate;
                pch     = v->owned_channels;
            } else {
                const Omk4SoundSlot *s = resolve_sound_locked(a, v->sound_handle);
                if (!s || !s->samples || s->frames == 0) {
                    release_voice_locked(v);
                    continue;
                }
                pcm     = s->samples;
                pframes = s->frames;
                prate   = s->sample_rate;
                pch     = s->channels;
            }

            if (pframes == 0 || prate <= 0) {
                release_voice_locked(v);
                continue;
            }

            double step = ((double)prate / (double)a->sample_rate) * (double)v->pitch;
            if (step <= 0.0001) {
                step = 0.0001;
            }

            float pan    = clampf_val(v->pan, -1.0f, 1.0f);
            float gain_l = sfx_gain * v->volume * (pan <= 0.0f ? 1.0f : 1.0f - pan);
            float gain_r = sfx_gain * v->volume * (pan >= 0.0f ? 1.0f : 1.0f + pan);

            for (size_t f = 0; f < frames; ++f) {
                if (v->pos_frames >= (double)pframes) {
                    if (v->loop) {
                        v->pos_frames = fmod(v->pos_frames, (double)pframes);
                    } else {
                        release_voice_locked(v);
                        break;
                    }
                }
                size_t idx0 = (size_t)v->pos_frames;
                size_t idx1 = idx0 + 1u;
                if (idx1 >= pframes) {
                    idx1 = v->loop ? 0u : (pframes - 1u);
                }
                float frac = (float)(v->pos_frames - (double)idx0);

                float sl = 0.0f;
                float sr = 0.0f;
                if (pch == 1) {
                    float s0 = (float)pcm[idx0] * inv32768;
                    float s1 = (float)pcm[idx1] * inv32768;
                    sl = sr = s0 + (s1 - s0) * frac;
                } else {
                    float l0 = (float)pcm[idx0 * 2u] * inv32768;
                    float r0 = (float)pcm[idx0 * 2u + 1u] * inv32768;
                    float l1 = (float)pcm[idx1 * 2u] * inv32768;
                    float r1 = (float)pcm[idx1 * 2u + 1u] * inv32768;
                    sl = l0 + (l1 - l0) * frac;
                    sr = r0 + (r1 - r0) * frac;
                }

                out[f * 2u]      += sl * gain_l;
                out[f * 2u + 1u] += sr * gain_r;
                v->pos_frames += step;
            }
        }
    }

    /* 2. Mix ECM movie PCM stream */
    if (a->movie_active && a->movie_ring && a->movie_queued > 0 &&
        a->movie_volume > 0.0001f) {
        const float  mgain = master * a->movie_volume;
        const double step  = (double)a->movie_rate / (double)a->sample_rate;
        const size_t cap   = a->movie_capacity_frames;

        for (size_t f = 0; f < frames && a->movie_queued > 0; ++f) {
            size_t i0 = a->movie_read_idx;
            size_t i1 = (a->movie_queued > 1u) ? ((i0 + 1u) % cap) : i0;
            float  fr = (float)a->movie_frac_pos;

            float sl = 0.0f;
            float sr = 0.0f;
            if (a->movie_channels == 1) {
                float s0 = (float)a->movie_ring[i0] * inv32768;
                float s1 = (float)a->movie_ring[i1] * inv32768;
                sl = sr = s0 + (s1 - s0) * fr;
            } else {
                float l0 = (float)a->movie_ring[i0 * 2u] * inv32768;
                float r0 = (float)a->movie_ring[i0 * 2u + 1u] * inv32768;
                float l1 = (float)a->movie_ring[i1 * 2u] * inv32768;
                float r1 = (float)a->movie_ring[i1 * 2u + 1u] * inv32768;
                sl = l0 + (l1 - l0) * fr;
                sr = r0 + (r1 - r0) * fr;
            }

            out[f * 2u]      += sl * mgain;
            out[f * 2u + 1u] += sr * mgain;

            a->movie_frac_pos += step;
            while (a->movie_frac_pos >= 1.0 && a->movie_queued > 0) {
                a->movie_frac_pos -= 1.0;
                a->movie_read_idx = (a->movie_read_idx + 1u) % cap;
                a->movie_queued--;
            }
        }
    }

    /* 3. Mix CD-DA music stream */
    if (a->music_playing && !a->music_paused && a->music_read_fn &&
        a->music_volume > 0.0001f) {
        const float  bgain = master * a->music_volume;
        const double step  = (double)a->music_rate / (double)a->sample_rate;

        for (size_t f = 0; f < frames; ++f) {
            if (a->music_scratch_pos >= (double)a->music_scratch_len) {
                bool   eof  = false;
                size_t got  = a->music_read_fn(a->music_userdata,
                                               a->music_scratch,
                                               OMK4_MUSIC_SCRATCH_FRAMES,
                                               &eof);
                if (got == 0 && eof && a->music_loop && a->music_seek_fn) {
                    if (a->music_seek_fn(a->music_userdata, a->music_track, true)) {
                        eof = false;
                        got = a->music_read_fn(a->music_userdata,
                                               a->music_scratch,
                                               OMK4_MUSIC_SCRATCH_FRAMES,
                                               &eof);
                    }
                }
                if (got == 0) {
                    a->music_playing     = false;
                    a->music_scratch_len = 0;
                    a->music_scratch_pos = 0.0;
                    break;
                }
                a->music_scratch_len = got;
                a->music_scratch_pos = 0.0;
            }

            size_t i0 = (size_t)a->music_scratch_pos;
            size_t i1 = (i0 + 1u < a->music_scratch_len) ? (i0 + 1u) : i0;
            float  fr = (float)(a->music_scratch_pos - (double)i0);

            float l0 = (float)a->music_scratch[i0 * 2u] * inv32768;
            float r0 = (float)a->music_scratch[i0 * 2u + 1u] * inv32768;
            float l1 = (float)a->music_scratch[i1 * 2u] * inv32768;
            float r1 = (float)a->music_scratch[i1 * 2u + 1u] * inv32768;

            out[f * 2u]      += (l0 + (l1 - l0) * fr) * bgain;
            out[f * 2u + 1u] += (r0 + (r1 - r0) * fr) * bgain;

            a->music_scratch_pos += step;
        }
    }

    /* Soft clip to [-1.0, +1.0] so simultaneous loud voices never wrap/crack. */
    for (size_t i = 0; i < frames * 2u; ++i) {
        float s = out[i];
        if (s > 0.95f || s < -0.95f) {
            s = tanhf(s);
        }
        out[i] = clampf_val(s, -1.0f, 1.0f);
    }
}

static void SDLCALL sdl_audio_callback(void *userdata,
                                       SDL_AudioStream *stream,
                                       int additional_amount,
                                       int total_amount) {
    (void)total_amount;
    Omk4Audio *a = (Omk4Audio *)userdata;
    if (!a || !stream || additional_amount <= 0) {
        return;
    }

    const size_t bytes_per_frame = sizeof(float) * 2u;
    size_t       frames_needed =
        ((size_t)additional_amount + bytes_per_frame - 1u) / bytes_per_frame;
    float chunk[512 * 2];

    while (frames_needed > 0) {
        size_t n = frames_needed > 512u ? 512u : frames_needed;
        SDL_LockMutex(a->mutex);
        mix_locked(a, chunk, n);
        SDL_UnlockMutex(a->mutex);
        SDL_PutAudioStreamData(stream, chunk, (int)(n * bytes_per_frame));
        frames_needed -= n;
    }
}

Omk4AudioInitConfig omk4_audio_default_init_config(void) {
    Omk4AudioInitConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.headless      = false;
    cfg.sample_rate   = OMK4_AUDIO_DEFAULT_SAMPLE_RATE;
    cfg.master_volume = 1.0f;
    cfg.sfx_volume    = 0.85f;
    cfg.music_volume  = 0.70f;
    cfg.movie_volume  = 0.90f;
    cfg.muted         = false;
    return cfg;
}

Omk4AudioInitConfig omk4_audio_init_config_from_core(const Omk4Config *cfg,
                                                     bool headless) {
    Omk4AudioInitConfig init = omk4_audio_default_init_config();
    init.headless = headless;
    if (cfg) {
        init.master_volume = clampf_val((float)cfg->audio.master_volume / 100.0f, 0.0f, 1.0f);
        init.sfx_volume    = clampf_val((float)cfg->audio.sfx_volume / 100.0f, 0.0f, 1.0f);
        init.music_volume  = clampf_val((float)cfg->audio.music_volume / 100.0f, 0.0f, 1.0f);
        init.movie_volume  = clampf_val((float)cfg->audio.voice_volume / 100.0f, 0.0f, 1.0f);
        init.muted         = cfg->audio.muted;
    }
    return init;
}

Omk4AudioPlayParams omk4_audio_default_play_params(void) {
    Omk4AudioPlayParams p;
    p.volume = 1.0f;
    p.pan    = 0.0f;
    p.pitch  = 1.0f;
    p.loop   = false;
    p.tag    = 0;
    return p;
}

Omk4Audio *omk4_audio_create(const Omk4AudioInitConfig *cfg_in) {
    Omk4AudioInitConfig cfg =
        cfg_in ? *cfg_in : omk4_audio_default_init_config();
    if (cfg.sample_rate <= 0) {
        cfg.sample_rate = OMK4_AUDIO_DEFAULT_SAMPLE_RATE;
    }

    Omk4Audio *a = (Omk4Audio *)calloc(1, sizeof(*a));
    if (!a) {
        return NULL;
    }

    a->mutex = SDL_CreateMutex();
    if (!a->mutex) {
        free(a);
        return NULL;
    }

    a->sample_rate    = cfg.sample_rate;
    a->master_volume  = clampf_val(cfg.master_volume, 0.0f, 1.0f);
    a->sfx_volume     = clampf_val(cfg.sfx_volume, 0.0f, 1.0f);
    a->music_volume   = clampf_val(cfg.music_volume, 0.0f, 1.0f);
    a->movie_volume   = clampf_val(cfg.movie_volume, 0.0f, 1.0f);
    a->muted          = cfg.muted;
    a->next_voice_gen = 1;
    a->music_rate     = 44100;
    a->movie_rate     = 22050;
    a->movie_channels = 1;
    a->null_device    = true;

    if (!cfg.headless) {
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) {
            a->audio_inited = true;
            SDL_AudioSpec spec;
            spec.format   = SDL_AUDIO_F32;
            spec.channels = 2;
            spec.freq     = a->sample_rate;

            a->stream = SDL_OpenAudioDeviceStream(
                SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
                &spec,
                sdl_audio_callback,
                a);
            if (a->stream) {
                if (SDL_ResumeAudioStreamDevice(a->stream)) {
                    a->null_device = false;
                } else {
                    SDL_DestroyAudioStream(a->stream);
                    a->stream = NULL;
                }
            }
        }
    }

    return a;
}

void omk4_audio_destroy(Omk4Audio *a) {
    if (!a) {
        return;
    }
    if (a->stream) {
        SDL_DestroyAudioStream(a->stream);
        a->stream = NULL;
    }
    if (a->mutex) {
        SDL_LockMutex(a->mutex);
        for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
            release_voice_locked(&a->voices[i]);
        }
        for (int i = 0; i < OMK4_AUDIO_MAX_SOUNDS; ++i) {
            if (a->sounds[i].samples) {
                free(a->sounds[i].samples);
                a->sounds[i].samples = NULL;
            }
        }
        free(a->movie_ring);
        a->movie_ring = NULL;
        SDL_UnlockMutex(a->mutex);
        SDL_DestroyMutex(a->mutex);
        a->mutex = NULL;
    }
    if (a->audio_inited) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        a->audio_inited = false;
    }
    free(a);
}

void omk4_audio_apply_config(Omk4Audio *a, const Omk4Config *cfg) {
    if (!a || !cfg) {
        return;
    }
    SDL_LockMutex(a->mutex);
    a->master_volume = clampf_val((float)cfg->audio.master_volume / 100.0f, 0.0f, 1.0f);
    a->sfx_volume    = clampf_val((float)cfg->audio.sfx_volume / 100.0f, 0.0f, 1.0f);
    a->music_volume  = clampf_val((float)cfg->audio.music_volume / 100.0f, 0.0f, 1.0f);
    a->movie_volume  = clampf_val((float)cfg->audio.voice_volume / 100.0f, 0.0f, 1.0f);
    a->muted         = cfg->audio.muted;
    SDL_UnlockMutex(a->mutex);
}

bool omk4_audio_is_null_device(const Omk4Audio *a) {
    return a ? a->null_device : true;
}

int omk4_audio_get_sample_rate(const Omk4Audio *a) {
    return a ? a->sample_rate : OMK4_AUDIO_DEFAULT_SAMPLE_RATE;
}

Omk4SoundHandle omk4_audio_register_pcm(Omk4Audio *a,
                                        const Omk4AudioPcmView *pcm) {
    if (!a || !pcm || pcm->sample_rate <= 0) {
        return 0;
    }
    int16_t *copy = copy_pcm_to_s16(pcm);
    if (!copy) {
        return 0;
    }

    Omk4SoundHandle handle = 0;
    SDL_LockMutex(a->mutex);
    for (uint32_t i = 0; i < OMK4_AUDIO_MAX_SOUNDS; ++i) {
        if (!a->sounds[i].used) {
            a->sounds[i].used        = true;
            a->sounds[i].gen         = (a->sounds[i].gen + 1u) & 0xFFFFFu;
            a->sounds[i].samples     = copy;
            a->sounds[i].frames      = pcm->sample_frames;
            a->sounds[i].sample_rate = pcm->sample_rate;
            a->sounds[i].channels    = pcm->channels;
            handle = ((a->sounds[i].gen << OMK4_HANDLE_GEN_SHIFT) | i) + 1u;
            break;
        }
    }
    SDL_UnlockMutex(a->mutex);

    if (handle == 0) {
        free(copy);
    }
    return handle;
}

Omk4SoundHandle omk4_audio_register_pcm_buffer(Omk4Audio *a,
                                               const Omk4PcmBuffer *pcm) {
    if (!a || !pcm || !pcm->samples || pcm->frame_count == 0) {
        return 0;
    }
    Omk4AudioPcmView view;
    view.data            = pcm->samples;
    view.sample_frames   = pcm->frame_count;
    view.sample_rate     = (int)pcm->sample_rate;
    view.channels        = (int)pcm->channels;
    view.bits_per_sample = 16;
    return omk4_audio_register_pcm(a, &view);
}

void omk4_audio_unregister_sound(Omk4Audio *a, Omk4SoundHandle sound) {
    if (!a || sound == 0) {
        return;
    }
    SDL_LockMutex(a->mutex);
    const Omk4SoundSlot *cs = resolve_sound_locked(a, sound);
    if (cs) {
        uint32_t idx = (sound - 1u) & OMK4_HANDLE_INDEX_MASK;
        for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
            if (a->voices[i].active && a->voices[i].sound_handle == sound) {
                release_voice_locked(&a->voices[i]);
            }
        }
        free(a->sounds[idx].samples);
        a->sounds[idx].samples = NULL;
        a->sounds[idx].frames  = 0;
        a->sounds[idx].used    = false;
    }
    SDL_UnlockMutex(a->mutex);
}

static Omk4Voice *alloc_voice_locked(Omk4Audio *a) {
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (!a->voices[i].active) {
            return &a->voices[i];
        }
    }
    /* Steal oldest non-looping voice, else oldest voice overall. */
    Omk4Voice *victim = NULL;
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (!a->voices[i].loop &&
            (!victim || a->voices[i].start_seq < victim->start_seq)) {
            victim = &a->voices[i];
        }
    }
    if (!victim) {
        victim = &a->voices[0];
        for (int i = 1; i < OMK4_AUDIO_MAX_VOICES; ++i) {
            if (a->voices[i].start_seq < victim->start_seq) {
                victim = &a->voices[i];
            }
        }
    }
    release_voice_locked(victim);
    return victim;
}

static Omk4VoiceHandle start_voice_locked(Omk4Audio *a,
                                          Omk4SoundHandle sound,
                                          int16_t *owned_pcm,
                                          size_t owned_frames,
                                          int owned_rate,
                                          int owned_channels,
                                          const Omk4AudioPlayParams *params_in) {
    Omk4AudioPlayParams p =
        params_in ? *params_in : omk4_audio_default_play_params();
    Omk4Voice *v = alloc_voice_locked(a);
    if (!v) {
        return 0;
    }
    a->next_voice_gen++;
    if (a->next_voice_gen == 0) {
        a->next_voice_gen = 1;
    }
    v->active         = true;
    v->handle         = a->next_voice_gen;
    v->start_seq      = ++a->voice_seq;
    v->tag            = p.tag;
    v->loop           = p.loop;
    v->sound_handle   = sound;
    v->owned_samples  = owned_pcm;
    v->owned_frames   = owned_frames;
    v->owned_rate     = owned_rate;
    v->owned_channels = owned_channels;
    v->pos_frames     = 0.0;
    v->volume         = clampf_val(p.volume, 0.0f, 2.0f);
    v->pan            = clampf_val(p.pan, -1.0f, 1.0f);
    v->pitch          = clampf_val(p.pitch, 0.25f, 4.0f);
    return v->handle;
}

Omk4VoiceHandle omk4_audio_play_sound(Omk4Audio *a,
                                      Omk4SoundHandle sound,
                                      const Omk4AudioPlayParams *params) {
    if (!a || sound == 0) {
        return 0;
    }
    Omk4VoiceHandle vh = 0;
    SDL_LockMutex(a->mutex);
    if (resolve_sound_locked(a, sound) != NULL) {
        vh = start_voice_locked(a, sound, NULL, 0, 0, 0, params);
    }
    SDL_UnlockMutex(a->mutex);
    return vh;
}

Omk4VoiceHandle omk4_audio_play_pcm_copy(Omk4Audio *a,
                                         const Omk4AudioPcmView *pcm,
                                         const Omk4AudioPlayParams *params) {
    if (!a || !pcm || pcm->sample_rate <= 0) {
        return 0;
    }
    int16_t *copy = copy_pcm_to_s16(pcm);
    if (!copy) {
        return 0;
    }
    SDL_LockMutex(a->mutex);
    Omk4VoiceHandle vh = start_voice_locked(a,
                                            0,
                                            copy,
                                            pcm->sample_frames,
                                            pcm->sample_rate,
                                            pcm->channels,
                                            params);
    SDL_UnlockMutex(a->mutex);
    if (vh == 0) {
        free(copy);
    }
    return vh;
}

Omk4VoiceHandle omk4_audio_play_pcm_buffer(Omk4Audio *a,
                                           const Omk4PcmBuffer *pcm,
                                           const Omk4AudioPlayParams *params) {
    if (!a || !pcm || !pcm->samples || pcm->frame_count == 0) {
        return 0;
    }
    Omk4AudioPcmView view;
    view.data            = pcm->samples;
    view.sample_frames   = pcm->frame_count;
    view.sample_rate     = (int)pcm->sample_rate;
    view.channels        = (int)pcm->channels;
    view.bits_per_sample = 16;
    return omk4_audio_play_pcm_copy(a, &view, params);
}

bool omk4_audio_voice_is_playing(const Omk4Audio *a, Omk4VoiceHandle voice) {
    if (!a || voice == 0) {
        return false;
    }
    bool playing = false;
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active && a->voices[i].handle == voice) {
            playing = true;
            break;
        }
    }
    SDL_UnlockMutex(a->mutex);
    return playing;
}

void omk4_audio_voice_set_params(Omk4Audio *a,
                                 Omk4VoiceHandle voice,
                                 float volume,
                                 float pan,
                                 float pitch) {
    if (!a || voice == 0) {
        return;
    }
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active && a->voices[i].handle == voice) {
            a->voices[i].volume = clampf_val(volume, 0.0f, 2.0f);
            a->voices[i].pan    = clampf_val(pan, -1.0f, 1.0f);
            a->voices[i].pitch  = clampf_val(pitch, 0.25f, 4.0f);
            break;
        }
    }
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_stop_voice(Omk4Audio *a, Omk4VoiceHandle voice) {
    if (!a || voice == 0) {
        return;
    }
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active && a->voices[i].handle == voice) {
            release_voice_locked(&a->voices[i]);
            break;
        }
    }
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_stop_tag(Omk4Audio *a, uint32_t tag) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active && a->voices[i].tag == tag) {
            release_voice_locked(&a->voices[i]);
        }
    }
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_stop_all_sfx(Omk4Audio *a) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active) {
            release_voice_locked(&a->voices[i]);
        }
    }
    SDL_UnlockMutex(a->mutex);
}

int omk4_audio_active_voice_count(const Omk4Audio *a) {
    if (!a) {
        return 0;
    }
    int count = 0;
    SDL_LockMutex(a->mutex);
    for (int i = 0; i < OMK4_AUDIO_MAX_VOICES; ++i) {
        if (a->voices[i].active) {
            count++;
        }
    }
    SDL_UnlockMutex(a->mutex);
    return count;
}

void omk4_audio_movie_begin(Omk4Audio *a, int sample_rate, int channels) {
    if (!a || sample_rate <= 0 || (channels != 1 && channels != 2)) {
        return;
    }
    SDL_LockMutex(a->mutex);
    if (!a->movie_ring || a->movie_channels != channels) {
        free(a->movie_ring);
        a->movie_capacity_frames = OMK4_MOVIE_RING_CAPACITY;
        a->movie_ring = (int16_t *)calloc(
            a->movie_capacity_frames * (size_t)channels, sizeof(int16_t));
    }
    a->movie_rate     = sample_rate;
    a->movie_channels = channels;
    a->movie_read_idx = 0;
    a->movie_write_idx = 0;
    a->movie_queued   = 0;
    a->movie_frac_pos = 0.0;
    a->movie_active   = (a->movie_ring != NULL);
    SDL_UnlockMutex(a->mutex);
}

bool omk4_audio_movie_push_s16(Omk4Audio *a,
                               const int16_t *samples,
                               size_t frames) {
    if (!a || !samples || frames == 0) {
        return false;
    }
    bool ok = false;
    SDL_LockMutex(a->mutex);
    if (a->movie_active && a->movie_ring && a->movie_capacity_frames > 0) {
        size_t cap   = a->movie_capacity_frames;
        size_t ch    = (size_t)a->movie_channels;
        size_t avail = cap - a->movie_queued;
        size_t n     = frames <= avail ? frames : avail;
        for (size_t i = 0; i < n; ++i) {
            for (size_t c = 0; c < ch; ++c) {
                a->movie_ring[a->movie_write_idx * ch + c] = samples[i * ch + c];
            }
            a->movie_write_idx = (a->movie_write_idx + 1u) % cap;
        }
        a->movie_queued += n;
        ok = (n == frames);
    }
    SDL_UnlockMutex(a->mutex);
    return ok;
}

void omk4_audio_movie_stop(Omk4Audio *a) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    a->movie_active   = false;
    a->movie_read_idx = 0;
    a->movie_write_idx = 0;
    a->movie_queued   = 0;
    a->movie_frac_pos = 0.0;
    SDL_UnlockMutex(a->mutex);
}

size_t omk4_audio_movie_queued_frames(const Omk4Audio *a) {
    if (!a) {
        return 0;
    }
    SDL_LockMutex(a->mutex);
    size_t q = a->movie_queued;
    SDL_UnlockMutex(a->mutex);
    return q;
}

void omk4_audio_music_set_provider(Omk4Audio *a,
                                   Omk4MusicReadFn read_fn,
                                   Omk4MusicSeekTrackFn seek_fn,
                                   int source_sample_rate,
                                   void *userdata) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    a->music_read_fn     = read_fn;
    a->music_seek_fn     = seek_fn;
    a->music_userdata    = userdata;
    a->music_rate        = source_sample_rate > 0 ? source_sample_rate : 44100;
    a->music_playing     = false;
    a->music_scratch_len = 0;
    a->music_scratch_pos = 0.0;
    SDL_UnlockMutex(a->mutex);
}

static size_t cdmusic_read_adapter(void *userdata,
                                   int16_t *out_stereo_s16,
                                   size_t frames,
                                   bool *out_eof) {
    Omk4CdMusic *cd = (Omk4CdMusic *)userdata;
    if (!cd) {
        if (out_eof) *out_eof = true;
        return 0;
    }
    size_t got = omk4_cdmusic_read_pcm(cd, out_stereo_s16, frames);
    if (out_eof) {
        *out_eof = (got == 0);
    }
    return got;
}

static bool cdmusic_seek_adapter(void *userdata, int track_number, bool loop) {
    Omk4CdMusic *cd = (Omk4CdMusic *)userdata;
    if (!cd || track_number <= 0) {
        return false;
    }
    return omk4_cdmusic_open_track(cd, (uint32_t)track_number, loop) == OMK4_OK;
}

void omk4_audio_attach_cdmusic(Omk4Audio *a, Omk4CdMusic *cd) {
    if (!a) {
        return;
    }
    if (!cd) {
        omk4_audio_music_set_provider(a, NULL, NULL, 44100, NULL);
        return;
    }
    uint32_t rate = omk4_cdmusic_current_sample_rate(cd);
    if (rate == 0) {
        rate = OMK4_CD_SAMPLE_RATE;
    }
    omk4_audio_music_set_provider(a,
                                  cdmusic_read_adapter,
                                  cdmusic_seek_adapter,
                                  (int)rate,
                                  cd);
}

bool omk4_audio_music_play_track(Omk4Audio *a, int track_number, bool loop) {
    if (!a) {
        return false;
    }
    bool ok = false;
    SDL_LockMutex(a->mutex);
    if (a->music_read_fn) {
        if (!a->music_seek_fn ||
            a->music_seek_fn(a->music_userdata, track_number, loop)) {
            a->music_track       = track_number;
            a->music_loop        = loop;
            a->music_playing     = true;
            a->music_paused      = false;
            a->music_scratch_len = 0;
            a->music_scratch_pos = 0.0;
            ok                   = true;
        }
    }
    SDL_UnlockMutex(a->mutex);
    return ok;
}

void omk4_audio_music_stop(Omk4Audio *a) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    a->music_playing     = false;
    a->music_paused      = false;
    a->music_scratch_len = 0;
    a->music_scratch_pos = 0.0;
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_music_set_paused(Omk4Audio *a, bool paused) {
    if (!a) {
        return;
    }
    SDL_LockMutex(a->mutex);
    a->music_paused = paused;
    SDL_UnlockMutex(a->mutex);
}

bool omk4_audio_music_is_playing(const Omk4Audio *a) {
    if (!a) {
        return false;
    }
    SDL_LockMutex(a->mutex);
    bool p = a->music_playing && !a->music_paused;
    SDL_UnlockMutex(a->mutex);
    return p;
}

int omk4_audio_music_current_track(const Omk4Audio *a) {
    if (!a) {
        return 0;
    }
    SDL_LockMutex(a->mutex);
    int t = a->music_playing ? a->music_track : 0;
    SDL_UnlockMutex(a->mutex);
    return t;
}

void omk4_audio_set_master_volume(Omk4Audio *a, float volume) {
    if (!a) return;
    SDL_LockMutex(a->mutex);
    a->master_volume = clampf_val(volume, 0.0f, 1.0f);
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_set_sfx_volume(Omk4Audio *a, float volume) {
    if (!a) return;
    SDL_LockMutex(a->mutex);
    a->sfx_volume = clampf_val(volume, 0.0f, 1.0f);
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_set_music_volume(Omk4Audio *a, float volume) {
    if (!a) return;
    SDL_LockMutex(a->mutex);
    a->music_volume = clampf_val(volume, 0.0f, 1.0f);
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_set_movie_volume(Omk4Audio *a, float volume) {
    if (!a) return;
    SDL_LockMutex(a->mutex);
    a->movie_volume = clampf_val(volume, 0.0f, 1.0f);
    SDL_UnlockMutex(a->mutex);
}

void omk4_audio_set_muted(Omk4Audio *a, bool muted) {
    if (!a) return;
    SDL_LockMutex(a->mutex);
    a->muted = muted;
    SDL_UnlockMutex(a->mutex);
}

float omk4_audio_get_master_volume(const Omk4Audio *a) {
    if (!a) return 0.0f;
    SDL_LockMutex(a->mutex);
    float v = a->master_volume;
    SDL_UnlockMutex(a->mutex);
    return v;
}

float omk4_audio_get_sfx_volume(const Omk4Audio *a) {
    if (!a) return 0.0f;
    SDL_LockMutex(a->mutex);
    float v = a->sfx_volume;
    SDL_UnlockMutex(a->mutex);
    return v;
}

float omk4_audio_get_music_volume(const Omk4Audio *a) {
    if (!a) return 0.0f;
    SDL_LockMutex(a->mutex);
    float v = a->music_volume;
    SDL_UnlockMutex(a->mutex);
    return v;
}

float omk4_audio_get_movie_volume(const Omk4Audio *a) {
    if (!a) return 0.0f;
    SDL_LockMutex(a->mutex);
    float v = a->movie_volume;
    SDL_UnlockMutex(a->mutex);
    return v;
}

bool omk4_audio_is_muted(const Omk4Audio *a) {
    if (!a) return true;
    SDL_LockMutex(a->mutex);
    bool m = a->muted;
    SDL_UnlockMutex(a->mutex);
    return m;
}

void omk4_audio_mix_f32(Omk4Audio *a,
                        float *out_interleaved_stereo,
                        size_t frames) {
    if (!a || !out_interleaved_stereo || frames == 0) {
        return;
    }
    SDL_LockMutex(a->mutex);
    mix_locked(a, out_interleaved_stereo, frames);
    SDL_UnlockMutex(a->mutex);
}
