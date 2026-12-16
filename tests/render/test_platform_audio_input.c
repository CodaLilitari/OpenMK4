/* Unit & integration tests for omk4_png, omk4_input, and omk4_audio (headless
 * software mixer + real CD ESF, ECM, and Red Book CUE/BIN streaming when data
 * files are available). */
#include "omk4_assets.h"
#include "omk4_audio.h"
#include "omk4_cdmusic.h"
#include "omk4_config.h"
#include "omk4_ecm.h"
#include "omk4_esf.h"
#include "omk4_fsys.h"
#include "omk4_input.h"
#include "omk4_png.h"

#include <SDL3/SDL.h>

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, msg);   \
            g_failures++;                                                     \
        }                                                                     \
    } while (0)

static bool synthetic_input_cb(int player,
                               uint32_t frame,
                               uint32_t *out_mask,
                               void *userdata) {
    int *hits = (int *)userdata;
    if (hits) (*hits)++;
    if (player == 0 && frame == 10u) {
        *out_mask = OMK4_BTN_RIGHT | OMK4_BTN_HP | OMK4_BTN_LEFT; /* Tests SOCD too */
        return true;
    }
    if (player == 1 && frame == 10u) {
        *out_mask = OMK4_BTN_DOWN | OMK4_BTN_HK;
        return true;
    }
    return false;
}

static void test_png_codec_and_hash(void) {
    printf("[test] PNG codec round-trip & 64-bit texture hash...\n");
    const uint32_t W = 37u;
    const uint32_t H = 29u;
    uint8_t *src = (uint8_t *)malloc((size_t)W * H * 4u);
    CHECK(src != NULL, "alloc test image");
    if (!src) return;

    for (uint32_t y = 0; y < H; ++y) {
        for (uint32_t x = 0; x < W; ++x) {
            size_t off = ((size_t)y * W + x) * 4u;
            src[off + 0] = (uint8_t)((x * 7u + y * 3u) & 0xFFu);
            src[off + 1] = (uint8_t)((x * 11u ^ y * 5u) & 0xFFu);
            src[off + 2] = (uint8_t)((y * 9u + 42u) & 0xFFu);
            src[off + 3] = (uint8_t)(((x + y) % 3u == 0u) ? 128u : 255u);
        }
    }

    uint64_t h_png  = omk4_tex_hash_rgba(src, W, H);
    uint64_t h_core = omk4_texture_compute_hash(W, H, src);
    CHECK(h_png == h_core && h_png != 0u,
          "omk4_tex_hash_rgba matches omk4_texture_compute_hash");

    char hex[17];
    omk4_tex_hash_to_hex(h_png, hex);
    CHECK(strlen(hex) == 16u, "hex hash length == 16");

    uint8_t *encoded = NULL;
    size_t   enc_sz  = 0;
    CHECK(omk4_png_encode_rgba(src, W, H, 0, &encoded, &enc_sz),
          "omk4_png_encode_rgba succeeds");
    CHECK(encoded != NULL && enc_sz > 64u, "encoded PNG non-empty");

    uint8_t *decoded = NULL;
    uint32_t dw = 0, dh = 0;
    CHECK(omk4_png_decode_rgba(encoded, enc_sz, &decoded, &dw, &dh),
          "omk4_png_decode_rgba succeeds");
    CHECK(dw == W && dh == H, "decoded PNG dimensions match");
    if (decoded && dw == W && dh == H) {
        CHECK(memcmp(src, decoded, (size_t)W * H * 4u) == 0,
              "PNG round-trip pixels bit-identical");
    }

    free(decoded);
    free(encoded);
    free(src);
}

static void test_input_subsystem(void) {
    printf("[test] Input rebinding, config persistence, and synthetic injection...\n");
    Omk4Input *in = omk4_input_create();
    CHECK(in != NULL, "omk4_input_create succeeds");
    if (!in) return;

    /* Default bindings & rebind round-trip */
    Omk4ActionBinding b;
    CHECK(omk4_input_get_binding(in, 0, OMK4_ACTION_HP, &b),
          "get default P1 HP binding");
    CHECK(b.key_primary == SDL_SCANCODE_U, "P1 HP defaults to U");

    CHECK(omk4_input_bind_key(in, 0, OMK4_ACTION_HP, SDL_SCANCODE_F, false),
          "rebind P1 HP key -> F");
    CHECK(omk4_input_bind_mouse(in, 0, OMK4_ACTION_HP, 1u),
          "rebind P1 HP mouse -> LMB");
    CHECK(omk4_input_bind_gamepad(in, 0, OMK4_ACTION_HP, SDL_GAMEPAD_BUTTON_NORTH),
          "rebind P1 HP gamepad -> NORTH");

    CHECK(omk4_input_get_binding(in, 0, OMK4_ACTION_HP, &b), "get rebound HP");
    char formatted[256];
    omk4_input_format_binding(&b, formatted, sizeof(formatted));
    Omk4ActionBinding parsed;
    CHECK(omk4_input_parse_binding(formatted, &parsed), "parse formatted binding");
    CHECK(parsed.key_primary == SDL_SCANCODE_F &&
              parsed.mouse_button == 1u &&
              parsed.gamepad_button == SDL_GAMEPAD_BUTTON_NORTH,
          "binding format/parse round-trip exact");

    /* Omk4Config sync round-trip */
    Omk4Config cfg;
    omk4_config_set_defaults(&cfg);
    omk4_input_write_config(in, &cfg);
    CHECK(cfg.bindings[0].key_scancode[OMK4_ACT_HP] == SDL_SCANCODE_F,
          "write_config persists rebound key");
    omk4_input_reset_defaults(in);
    omk4_input_apply_config(in, &cfg);
    CHECK(omk4_input_get_binding(in, 0, OMK4_ACTION_HP, &b) &&
              b.key_primary == SDL_SCANCODE_F,
          "apply_config restores rebound key");

    /* Interactive rebind capture via synthetic SDL event */
    omk4_input_begin_rebind(in, 1, OMK4_ACTION_BLK);
    int            rp = -1;
    Omk4ActionSlot rs = OMK4_ACTION_UP;
    CHECK(omk4_input_is_rebinding(in, &rp, &rs) && rp == 1 && rs == OMK4_ACTION_BLK,
          "interactive rebind active");
    SDL_Event fake_key;
    memset(&fake_key, 0, sizeof(fake_key));
    fake_key.type         = SDL_EVENT_KEY_DOWN;
    fake_key.key.scancode = SDL_SCANCODE_P;
    omk4_input_handle_sdl_event(in, &fake_key);
    CHECK(!omk4_input_is_rebinding(in, NULL, NULL), "rebind ended on key press");
    CHECK(omk4_input_rebind_just_completed(in), "rebind completion flagged");
    CHECK(omk4_input_get_binding(in, 1, OMK4_ACTION_BLK, &b) &&
              b.key_primary == SDL_SCANCODE_P,
          "interactive rebind saved key P");

    /* Synthetic override + rising/falling edges + SOCD */
    omk4_input_set_override(in, 0, OMK4_BTN_UP | OMK4_BTN_LP, true);
    omk4_input_update(in, 1u);
    CHECK(omk4_input_get_mask(in, 0) == (OMK4_BTN_UP | OMK4_BTN_LP),
          "direct override mask applied");
    CHECK(omk4_input_get_pressed(in, 0) == (OMK4_BTN_UP | OMK4_BTN_LP),
          "rising edges match initial press");

    omk4_input_set_override(in, 0, OMK4_BTN_UP, true);
    omk4_input_update(in, 2u);
    CHECK(omk4_input_get_released(in, 0) == OMK4_BTN_LP,
          "falling edge detected for LP");

    omk4_input_clear_overrides(in);
    int cb_hits = 0;
    omk4_input_set_callback(in, synthetic_input_cb, &cb_hits);
    omk4_input_update(in, 10u);
    CHECK(cb_hits == 2, "override callback invoked for both players");
    CHECK(omk4_input_get_mask(in, 0) == OMK4_BTN_HP,
          "SOCD cleaned opposing LEFT|RIGHT while keeping HP");
    CHECK(omk4_input_get_mask(in, 1) == (OMK4_BTN_DOWN | OMK4_BTN_HK),
          "callback injected P2 DOWN|HK");

    /* Win32 M6 trace VK mapping */
    int      vp = -1;
    uint32_t vb = 0;
    CHECK(omk4_input_vk_to_player_btn(0x54, &vp, &vb) && vp == 0 && vb == OMK4_BTN_HP,
          "VK 'T' maps to P1 HP");
    CHECK(omk4_input_vk_to_player_btn(0x67, &vp, &vb) && vp == 1 && vb == OMK4_BTN_HP,
          "VK NUMPAD7 maps to P2 HP");

    omk4_input_destroy(in);
}

static double rms_energy(const float *stereo, size_t frames, int ch) {
    double acc = 0.0;
    for (size_t i = 0; i < frames; ++i) {
        double v = stereo[i * 2u + (size_t)ch];
        acc += v * v;
    }
    return sqrt(acc / (double)(frames > 0 ? frames : 1u));
}

static void test_audio_mixer(void) {
    printf("[test] Multi-voice headless audio mixer (32 voices, pan, ESF, ECM, CD-DA)...\n");
    Omk4AudioInitConfig acfg = omk4_audio_default_init_config();
    acfg.headless = true;

    Omk4Audio *audio = omk4_audio_create(&acfg);
    CHECK(audio != NULL, "omk4_audio_create(headless) succeeds");
    if (!audio) return;
    CHECK(omk4_audio_is_null_device(audio), "headless uses null device");

    /* Generate a 440 Hz 16-bit mono sine tone @ 22050 Hz (0.5 sec) */
    const size_t tone_frames = 11025u;
    int16_t *tone = (int16_t *)malloc(tone_frames * sizeof(int16_t));
    CHECK(tone != NULL, "alloc sine tone");
    for (size_t i = 0; i < tone_frames; ++i) {
        double s = sin(2.0 * 3.14159265358979323846 * 440.0 * (double)i / 22050.0);
        tone[i]  = (int16_t)(s * 20000.0);
    }

    Omk4AudioPcmView view;
    view.data            = tone;
    view.sample_frames   = tone_frames;
    view.sample_rate     = 22050;
    view.channels        = 1;
    view.bits_per_sample = 16;

    Omk4SoundHandle snd = omk4_audio_register_pcm(audio, &view);
    CHECK(snd != 0, "register sine PCM sound");

    /* Pan hard-left test */
    Omk4AudioPlayParams pp = omk4_audio_default_play_params();
    pp.pan = -1.0f;
    Omk4VoiceHandle vh = omk4_audio_play_sound(audio, snd, &pp);
    CHECK(vh != 0 && omk4_audio_voice_is_playing(audio, vh), "voice playing");

    float mix[1024 * 2];
    omk4_audio_mix_f32(audio, mix, 1024u);
    double rms_l = rms_energy(mix, 1024u, 0);
    double rms_r = rms_energy(mix, 1024u, 1);
    CHECK(rms_l > 0.1 && rms_r < 0.0001, "hard-left pan isolates left channel");

    /* 32 simultaneous voices + voice stealing on 33rd */
    omk4_audio_stop_all_sfx(audio);
    for (int i = 0; i < 36; ++i) {
        Omk4AudioPlayParams vp = omk4_audio_default_play_params();
        vp.pan   = ((i % 2) == 0) ? -0.5f : 0.5f;
        vp.pitch = 0.8f + 0.02f * (float)i;
        vp.tag   = 77u;
        CHECK(omk4_audio_play_sound(audio, snd, &vp) != 0, "play voice");
    }
    CHECK(omk4_audio_active_voice_count(audio) == OMK4_AUDIO_MAX_VOICES,
          "active voices capped cleanly at 32 via voice stealing");
    omk4_audio_mix_f32(audio, mix, 1024u);
    CHECK(rms_energy(mix, 1024u, 0) > 0.2 && rms_energy(mix, 1024u, 1) > 0.2,
          "32-voice stereo mix non-silent");
    omk4_audio_stop_tag(audio, 77u);
    CHECK(omk4_audio_active_voice_count(audio) == 0, "stop_tag stops all 32 voices");

    /* Real MK4 CD install assets (gracefully skipped if absent in CI) */
    char data_dir[OMK4_MAX_PATH];
#if defined(_WIN32)
    const char *default_data_dir = "E:\\OpenMK4-work\\install";
    const char *default_cue_path = "E:\\OpenMK4-work\\Mortal Kombat 4 (USA).cue";
#else
    const char *default_data_dir = "/mnt/e/OpenMK4-work/install";
    const char *default_cue_path = "/mnt/e/OpenMK4-work/Mortal Kombat 4 (USA).cue";
#endif
    if (omk4_fsys_discover_data_dir(default_data_dir,
                                    data_dir, sizeof(data_dir)) == OMK4_OK) {
        Omk4FsysArchive arc;
        if (omk4_fsys_open(&arc, data_dir) == OMK4_OK) {
            Omk4PcmBuffer esf_pcm;
            if (omk4_esf_load_from_fsys(&arc, 21u, &esf_pcm) == OMK4_OK) {
                Omk4VoiceHandle ev =
                    omk4_audio_play_pcm_buffer(audio, &esf_pcm, NULL);
                CHECK(ev != 0, "play real CD ESF pcmk0021.esf");
                omk4_audio_mix_f32(audio, mix, 1024u);
                CHECK(rms_energy(mix, 1024u, 0) > 0.001,
                      "real ESF mixes audible waveform");
                omk4_audio_stop_all_sfx(audio);
                omk4_pcm_free(&esf_pcm);
            }
            omk4_fsys_close(&arc);
        }

        /* Real ECM movie audio stream */
        Omk4EcmMovie mov;
        const char  *ecm_name = omk4_ui_manifest()->midway_ecm;
        if (!ecm_name) ecm_name = "M_MIDWAY.ECM";
        if (omk4_ecm_open_in_dir(&mov, data_dir, ecm_name) == OMK4_OK) {
            int16_t grp_pcm[OMK4_ECM_AUDIO_SAMPLES_PER_GROUP];
            if (omk4_ecm_decode_group_audio(&mov, 1u, grp_pcm) == OMK4_OK) {
                omk4_audio_movie_begin(audio, OMK4_ECM_AUDIO_RATE, 1);
                CHECK(omk4_audio_movie_push_s16(audio, grp_pcm,
                                                OMK4_ECM_AUDIO_SAMPLES_PER_GROUP),
                      "push real M_MIDWAY.ECM group audio");
                omk4_audio_mix_f32(audio, mix, 1024u);
                CHECK(omk4_audio_movie_queued_frames(audio) <
                          OMK4_ECM_AUDIO_SAMPLES_PER_GROUP,
                      "ECM movie ring consumed during mix");
                omk4_audio_movie_stop(audio);
            }
            omk4_ecm_close(&mov);
        }

        /* Real Red Book CD-DA track streaming from .cue/.bin */
        Omk4CdMusic cd;
        if (omk4_cdmusic_init(&cd, data_dir, default_cue_path) == OMK4_OK &&
            omk4_cdmusic_track_count(&cd) > 0u) {
            omk4_audio_attach_cdmusic(audio, &cd);
            CHECK(omk4_audio_music_play_track(audio, 2, true),
                  "play real CD-DA track 2 from CUE/BIN");
            /* Skip initial silence/pregap by mixing a few blocks */
            double peak_rms = 0.0;
            for (int b = 0; b < 40; ++b) {
                omk4_audio_mix_f32(audio, mix, 1024u);
                double e = rms_energy(mix, 1024u, 0);
                if (e > peak_rms) peak_rms = e;
            }
            CHECK(peak_rms > 0.001, "real Red Book CD-DA track 2 produces audio");
            omk4_audio_music_stop(audio);
            omk4_audio_attach_cdmusic(audio, NULL);
            omk4_cdmusic_shutdown(&cd);
        }
    }

    free(tone);
    omk4_audio_destroy(audio);
}

int main(void) {
    test_png_codec_and_hash();
    test_input_subsystem();
    test_audio_mixer();

    if (g_failures > 0) {
        fprintf(stderr, "FAILED: %d check(s) failed.\n", g_failures);
        return 1;
    }
    printf("PASS: all platform/input/audio/PNG tests passed.\n");
    return 0;
}
