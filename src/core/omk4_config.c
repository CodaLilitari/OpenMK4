/*
 * OpenMK4 - Portable INI configuration (openmk4.cfg).
 */
#include "omk4_config.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_action_names[OMK4_ACTION_COUNT] = {
    "up",
    "down",
    "left",
    "right",
    "hp",
    "lp",
    "hk",
    "lk",
    "blk",
    "run",
    "start",
    "select",
    "sidestep_up",
    "sidestep_down"
};

const char *omk4_action_name(Omk4Action action)
{
    if ((int)action < 0 || action >= OMK4_ACTION_COUNT) {
        return "unknown";
    }
    return k_action_names[action];
}

static uint32_t clamp_u32(uint32_t v, uint32_t lo, uint32_t hi)
{
    if (v < lo) {
        return lo;
    }
    if (v > hi) {
        return hi;
    }
    return v;
}

static void copy_str(char *dst, size_t dst_cap, const char *src)
{
    if (dst == NULL || dst_cap == 0u) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= dst_cap) {
        n = dst_cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static char *trim_inplace(char *s)
{
    while (*s != '\0' && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0u && isspace((unsigned char)s[len - 1u])) {
        s[--len] = '\0';
    }
    return s;
}

static bool parse_bool(const char *val)
{
    if (val == NULL) {
        return false;
    }
    if (strcmp(val, "1") == 0 || strcmp(val, "true") == 0 || strcmp(val, "TRUE") == 0
        || strcmp(val, "yes") == 0 || strcmp(val, "on") == 0) {
        return true;
    }
    return false;
}

void omk4_config_set_defaults(Omk4Config *cfg)
{
    if (cfg == NULL) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));

    cfg->video.mode = OMK4_VIDEO_ENHANCED_16_9;
    cfg->video.width = 1920u;
    cfg->video.height = 1080u;
    cfg->video.classic_internal_width = 640u;
    cfg->video.classic_internal_height = 480u;
    cfg->video.fullscreen = false;
    cfg->video.vsync = true;
    cfg->video.vsync_mode = OMK4_VSYNC_ADAPTIVE;
    cfg->video.low_latency_sync = true;
    cfg->video.integer_scale = false;
    cfg->video.scanlines = false;
    cfg->video.filter_mode = OMK4_FILTER_BILINEAR;
    cfg->video.msaa_samples = 4u;
    cfg->video.fxaa = true;
    cfg->video.anisotropy = 16u;
    cfg->video.render_scale_pct = 100u;
    cfg->video.bloom = true;
    cfg->video.sharpen_pct = 35u;
    cfg->video.enhanced_lighting = true;
    cfg->video.texture_upscale = true;
    cfg->video.dump_textures = false;

    cfg->audio.master_volume = 100u;
    cfg->audio.sfx_volume = 90u;
    cfg->audio.music_volume = 80u;
    cfg->audio.voice_volume = 100u;
    cfg->audio.muted = false;

    /* The same as omk4_input_reset_defaults(), by SDL3's scancodes and gamepad buttons.
     * P1: WASD, U(HP) J(LP) I(HK) K(LK) O(BLK) L(RUN) Return(START) Backspace(SELECT) Q/E(step in and out).
     * P2: arrow keys and the number pad, as the 1998 game has them: 7(HP) 4(LP) 9(HK) 6(LK) 8(BLK) 5(RUN) 1/3(step in and out), 2(START).
     * Pad: West(HP) South(LP) North(HK) East(LK), RShoulder(BLK) LShoulder(RUN). */
    static const int32_t keys[2][OMK4_ACTION_COUNT] = {
        { 26, 22, 4, 7, 24, 13, 12, 14, 18, 15, 40, 42, 20, 8 },
        { 82, 81, 80, 79, 95, 92, 97, 94, 96, 93, 31, 98, 89, 91 }
    };
    static const int32_t pad[OMK4_ACTION_COUNT] = { 11, 12, 13, 14, 2, 0, 3, 1, 10, 9, 6, 4, -1, -1 };
    for (int p = 0; p < 2; ++p) {
        cfg->bindings[p].gamepad_index = p;
        for (int i = 0; i < OMK4_ACTION_COUNT; ++i) {
            cfg->bindings[p].key_scancode[i] = keys[p][i];
            cfg->bindings[p].pad_button[i] = pad[i];
        }
    }

    cfg->net.input_delay = 2u;
    cfg->net.max_rollback = 8u;
    cfg->net.port = 19980u;
    cfg->net.relay_port = 19981u;
    cfg->net.desync_check_interval = 30u;

    cfg->difficulty = 2u;
    cfg->round_time_sec = 99u;
    cfg->rounds_to_win = 2u;

    /* As the 1998 version has them, and nothing that it had not. */
    cfg->play.original = true;
    cfg->play.continues = 3u;
    cfg->play.versus_screen = true;
    cfg->play.blood = true;
    cfg->play.easy_fatalities = false;
    cfg->play.light_sourcing = true;
    cfg->play.wide_screen = true;
    cfg->play.arcade_effects = false;
    cfg->play.lost_arenas = false;
    cfg->play.gold_graphics = false;
    cfg->play.gold_fighters = false;
    cfg->play.gold_arenas = false;
    cfg->play.prototype_graphics = false;
    cfg->play.cyborg_oil = true; /* there are none without them */
}

static void apply_binding_kv(Omk4PlayerBindings *b, const char *key, const char *val)
{
    if (strcmp(key, "gamepad_index") == 0) {
        b->gamepad_index = (int32_t)strtol(val, NULL, 10);
        return;
    }
    if (strncmp(key, "key_", 4u) == 0) {
        const char *act = key + 4u;
        for (int i = 0; i < OMK4_ACTION_COUNT; ++i) {
            if (strcmp(act, k_action_names[i]) == 0) {
                b->key_scancode[i] = (int32_t)strtol(val, NULL, 10);
                return;
            }
        }
    }
    if (strncmp(key, "pad_", 4u) == 0) {
        const char *act = key + 4u;
        for (int i = 0; i < OMK4_ACTION_COUNT; ++i) {
            if (strcmp(act, k_action_names[i]) == 0) {
                b->pad_button[i] = (int32_t)strtol(val, NULL, 10);
                return;
            }
        }
    }
}

Omk4Result omk4_config_load(Omk4Config *cfg, const char *path)
{
    if (cfg == NULL || path == NULL || path[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    omk4_config_set_defaults(cfg);

    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_NOT_FOUND;
    }

    char section[64] = "";
    char line[2048];
    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *s = trim_inplace(line);
        if (s[0] == '\0' || s[0] == '#' || s[0] == ';') {
            continue;
        }
        if (s[0] == '[') {
            char *end = strchr(s + 1, ']');
            if (end != NULL) {
                *end = '\0';
                copy_str(section, sizeof(section), trim_inplace(s + 1));
            }
            continue;
        }
        char *eq = strchr(s, '=');
        if (eq == NULL) {
            continue;
        }
        *eq = '\0';
        char *key = trim_inplace(s);
        char *val = trim_inplace(eq + 1);

        if (strcmp(section, "general") == 0) {
            if (strcmp(key, "data_dir") == 0) {
                copy_str(cfg->data_dir, sizeof(cfg->data_dir), val);
            } else if (strcmp(key, "cd_cue_path") == 0) {
                copy_str(cfg->cd_cue_path, sizeof(cfg->cd_cue_path), val);
            } else if (strcmp(key, "override_dir") == 0) {
                copy_str(cfg->override_dir, sizeof(cfg->override_dir), val);
            } else if (strcmp(key, "difficulty") == 0) {
                cfg->difficulty = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 5u);
            } else if (strcmp(key, "round_time_sec") == 0) {
                cfg->round_time_sec = clamp_u32((uint32_t)strtoul(val, NULL, 10), 10u, 99u);
            } else if (strcmp(key, "rounds_to_win") == 0) {
                cfg->rounds_to_win = clamp_u32((uint32_t)strtoul(val, NULL, 10), 1u, 9u);
            }
        } else if (strcmp(section, "play") == 0) {
            Omk4PlayConfig *play = &cfg->play;
            if (strcmp(key, "original") == 0) {
                play->original = parse_bool(val);
            } else if (strcmp(key, "continues") == 0) {
                play->continues = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 9u);
            } else if (strcmp(key, "versus_screen") == 0) {
                play->versus_screen = parse_bool(val);
            } else if (strcmp(key, "blood") == 0) {
                play->blood = parse_bool(val);
            } else if (strcmp(key, "easy_fatalities") == 0) {
                play->easy_fatalities = parse_bool(val);
            } else if (strcmp(key, "light_sourcing") == 0) {
                play->light_sourcing = parse_bool(val);
            } else if (strcmp(key, "wide_screen") == 0) {
                play->wide_screen = parse_bool(val);
            } else if (strcmp(key, "arcade_effects") == 0) {
                play->arcade_effects = parse_bool(val);
            } else if (strcmp(key, "lost_arenas") == 0 || strcmp(key, "skull") == 0) { /* its old name, from when it was only one */
                play->lost_arenas = parse_bool(val);
            } else if (strcmp(key, "gold_graphics") == 0) {
                play->gold_graphics = parse_bool(val);
            } else if (strcmp(key, "gold_fighters") == 0) {
                play->gold_fighters = parse_bool(val);
            } else if (strcmp(key, "gold_arenas") == 0) {
                play->gold_arenas = parse_bool(val);
            } else if (strcmp(key, "cyborg_oil") == 0) {
                play->cyborg_oil = parse_bool(val);
            } else if (strcmp(key, "gold_disc") == 0) {
                copy_str(play->gold_disc, sizeof(play->gold_disc), val);
            } else if (strcmp(key, "prototype_graphics") == 0) {
                play->prototype_graphics = parse_bool(val);
            } else if (strcmp(key, "prototype") == 0) {
                copy_str(play->prototype, sizeof(play->prototype), val);
            }
        } else if (strcmp(section, "video") == 0) {
            if (strcmp(key, "mode") == 0) {
                if (strcmp(val, "classic") == 0 || strcmp(val, "0") == 0) {
                    cfg->video.mode = OMK4_VIDEO_CLASSIC_4_3;
                } else {
                    cfg->video.mode = OMK4_VIDEO_ENHANCED_16_9;
                }
            } else if (strcmp(key, "width") == 0) {
                cfg->video.width = clamp_u32((uint32_t)strtoul(val, NULL, 10), 320u, 7680u);
            } else if (strcmp(key, "height") == 0) {
                cfg->video.height = clamp_u32((uint32_t)strtoul(val, NULL, 10), 240u, 4320u);
            } else if (strcmp(key, "classic_internal_width") == 0) {
                cfg->video.classic_internal_width = clamp_u32((uint32_t)strtoul(val, NULL, 10), 320u, 1280u);
            } else if (strcmp(key, "classic_internal_height") == 0) {
                cfg->video.classic_internal_height = clamp_u32((uint32_t)strtoul(val, NULL, 10), 240u, 960u);
            } else if (strcmp(key, "fullscreen") == 0) {
                cfg->video.fullscreen = parse_bool(val);
            } else if (strcmp(key, "vsync") == 0) {
                cfg->video.vsync = parse_bool(val);
                cfg->video.vsync_mode = cfg->video.vsync ? OMK4_VSYNC_ON : OMK4_VSYNC_OFF;
            } else if (strcmp(key, "vsync_mode") == 0) {
                if (strcmp(val, "off") == 0 || strcmp(val, "0") == 0) {
                    cfg->video.vsync_mode = OMK4_VSYNC_OFF;
                    cfg->video.vsync = false;
                } else if (strcmp(val, "adaptive") == 0 || strcmp(val, "2") == 0) {
                    cfg->video.vsync_mode = OMK4_VSYNC_ADAPTIVE;
                    cfg->video.vsync = true;
                } else {
                    cfg->video.vsync_mode = OMK4_VSYNC_ON;
                    cfg->video.vsync = true;
                }
            } else if (strcmp(key, "low_latency_sync") == 0) {
                cfg->video.low_latency_sync = parse_bool(val);
            } else if (strcmp(key, "integer_scale") == 0) {
                cfg->video.integer_scale = parse_bool(val);
            } else if (strcmp(key, "scanlines") == 0) {
                cfg->video.scanlines = parse_bool(val);
            } else if (strcmp(key, "filter_mode") == 0) {
                cfg->video.filter_mode = (strcmp(val, "nearest") == 0 || strcmp(val, "0") == 0)
                                             ? OMK4_FILTER_NEAREST
                                             : OMK4_FILTER_BILINEAR;
            } else if (strcmp(key, "msaa_samples") == 0) {
                uint32_t ms = (uint32_t)strtoul(val, NULL, 10);
                if (ms >= 8u) ms = 8u;
                else if (ms >= 4u) ms = 4u;
                else if (ms >= 2u) ms = 2u;
                else ms = 0u;
                cfg->video.msaa_samples = ms;
            } else if (strcmp(key, "fxaa") == 0) {
                cfg->video.fxaa = parse_bool(val);
            } else if (strcmp(key, "anisotropy") == 0) {
                uint32_t af = (uint32_t)strtoul(val, NULL, 10);
                if (af >= 16u) af = 16u;
                else if (af >= 8u) af = 8u;
                else if (af >= 4u) af = 4u;
                else if (af >= 2u) af = 2u;
                else af = 1u;
                cfg->video.anisotropy = af;
            } else if (strcmp(key, "render_scale_pct") == 0) {
                cfg->video.render_scale_pct = clamp_u32((uint32_t)strtoul(val, NULL, 10), 50u, 200u);
            } else if (strcmp(key, "bloom") == 0) {
                cfg->video.bloom = parse_bool(val);
            } else if (strcmp(key, "sharpen_pct") == 0) {
                cfg->video.sharpen_pct = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 100u);
            } else if (strcmp(key, "enhanced_lighting") == 0) {
                cfg->video.enhanced_lighting = parse_bool(val);
            } else if (strcmp(key, "texture_upscale") == 0) {
                cfg->video.texture_upscale = parse_bool(val);
            } else if (strcmp(key, "dump_textures") == 0) {
                cfg->video.dump_textures = parse_bool(val);
            } else if (strcmp(key, "texture_pack_dir") == 0) {
                copy_str(cfg->video.texture_pack_dir, sizeof(cfg->video.texture_pack_dir), val);
            } else if (strcmp(key, "dump_textures_dir") == 0) {
                copy_str(cfg->video.dump_textures_dir, sizeof(cfg->video.dump_textures_dir), val);
            }
        } else if (strcmp(section, "audio") == 0) {
            if (strcmp(key, "master_volume") == 0) {
                cfg->audio.master_volume = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 100u);
            } else if (strcmp(key, "sfx_volume") == 0) {
                cfg->audio.sfx_volume = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 100u);
            } else if (strcmp(key, "music_volume") == 0) {
                cfg->audio.music_volume = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 100u);
            } else if (strcmp(key, "voice_volume") == 0) {
                cfg->audio.voice_volume = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 100u);
            } else if (strcmp(key, "muted") == 0) {
                cfg->audio.muted = parse_bool(val);
            }
        } else if (strcmp(section, "p1_controls") == 0) {
            apply_binding_kv(&cfg->bindings[0], key, val);
        } else if (strcmp(section, "p2_controls") == 0) {
            apply_binding_kv(&cfg->bindings[1], key, val);
        } else if (strcmp(section, "net") == 0) {
            if (strcmp(key, "input_delay") == 0) {
                cfg->net.input_delay = clamp_u32((uint32_t)strtoul(val, NULL, 10), 0u, 6u);
            } else if (strcmp(key, "max_rollback") == 0) {
                cfg->net.max_rollback = clamp_u32((uint32_t)strtoul(val, NULL, 10), 1u, 12u);
            } else if (strcmp(key, "port") == 0) {
                cfg->net.port = (uint16_t)clamp_u32((uint32_t)strtoul(val, NULL, 10), 1u, 65535u);
            } else if (strcmp(key, "relay_port") == 0) {
                cfg->net.relay_port = (uint16_t)clamp_u32((uint32_t)strtoul(val, NULL, 10), 1u, 65535u);
            } else if (strcmp(key, "desync_check_interval") == 0) {
                cfg->net.desync_check_interval = clamp_u32((uint32_t)strtoul(val, NULL, 10), 1u, 600u);
            } else if (strcmp(key, "relay_host") == 0) {
                copy_str(cfg->net.relay_host, sizeof(cfg->net.relay_host), val);
            }
        }
    }

    fclose(fp);
    return OMK4_OK;
}

Omk4Result omk4_config_save(const Omk4Config *cfg, const char *path)
{
    if (cfg == NULL || path == NULL || path[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    FILE *fp = fopen(path, "wb");
    if (fp == NULL) {
        return OMK4_ERR_IO;
    }

    fprintf(fp, "# OpenMK4 configuration file\n\n");
    fprintf(fp, "[general]\n");
    fprintf(fp, "data_dir = %s\n", cfg->data_dir);
    fprintf(fp, "cd_cue_path = %s\n", cfg->cd_cue_path);
    fprintf(fp, "override_dir = %s\n", cfg->override_dir);
    fprintf(fp, "difficulty = %u\n", cfg->difficulty);
    fprintf(fp, "round_time_sec = %u\n", cfg->round_time_sec);
    fprintf(fp, "rounds_to_win = %u\n\n", cfg->rounds_to_win);

    fprintf(fp, "[play]\n");
    fprintf(fp, "original = %d\n", cfg->play.original ? 1 : 0);
    fprintf(fp, "continues = %u\n", cfg->play.continues);
    fprintf(fp, "versus_screen = %d\n", cfg->play.versus_screen ? 1 : 0);
    fprintf(fp, "blood = %d\n", cfg->play.blood ? 1 : 0);
    fprintf(fp, "easy_fatalities = %d\n", cfg->play.easy_fatalities ? 1 : 0);
    fprintf(fp, "light_sourcing = %d\n", cfg->play.light_sourcing ? 1 : 0);
    fprintf(fp, "wide_screen = %d\n", cfg->play.wide_screen ? 1 : 0);
    fprintf(fp, "arcade_effects = %d\n", cfg->play.arcade_effects ? 1 : 0);
    fprintf(fp, "lost_arenas = %d\n", cfg->play.lost_arenas ? 1 : 0);
    fprintf(fp, "gold_graphics = %d\n", cfg->play.gold_graphics ? 1 : 0);
    fprintf(fp, "gold_fighters = %d\n", cfg->play.gold_fighters ? 1 : 0);
    fprintf(fp, "gold_arenas = %d\n", cfg->play.gold_arenas ? 1 : 0);
    fprintf(fp, "cyborg_oil = %d\n", cfg->play.cyborg_oil ? 1 : 0);
    fprintf(fp, "gold_disc = %s\n", cfg->play.gold_disc);
    fprintf(fp, "prototype_graphics = %d\n", cfg->play.prototype_graphics ? 1 : 0);
    fprintf(fp, "prototype = %s\n\n", cfg->play.prototype);

    fprintf(fp, "[video]\n");
    fprintf(fp, "mode = %s\n",
            (cfg->video.mode == OMK4_VIDEO_CLASSIC_4_3) ? "classic" : "enhanced");
    fprintf(fp, "width = %u\n", cfg->video.width);
    fprintf(fp, "height = %u\n", cfg->video.height);
    fprintf(fp, "classic_internal_width = %u\n", cfg->video.classic_internal_width);
    fprintf(fp, "classic_internal_height = %u\n", cfg->video.classic_internal_height);
    fprintf(fp, "fullscreen = %d\n", cfg->video.fullscreen ? 1 : 0);
    fprintf(fp, "vsync = %d\n", cfg->video.vsync ? 1 : 0);
    fprintf(fp, "vsync_mode = %s\n",
            (cfg->video.vsync_mode == OMK4_VSYNC_OFF)
                ? "off"
                : ((cfg->video.vsync_mode == OMK4_VSYNC_ADAPTIVE) ? "adaptive" : "on"));
    fprintf(fp, "low_latency_sync = %d\n", cfg->video.low_latency_sync ? 1 : 0);
    fprintf(fp, "integer_scale = %d\n", cfg->video.integer_scale ? 1 : 0);
    fprintf(fp, "scanlines = %d\n", cfg->video.scanlines ? 1 : 0);
    fprintf(fp, "filter_mode = %s\n",
            (cfg->video.filter_mode == OMK4_FILTER_NEAREST) ? "nearest" : "bilinear");
    fprintf(fp, "msaa_samples = %u\n", cfg->video.msaa_samples);
    fprintf(fp, "fxaa = %d\n", cfg->video.fxaa ? 1 : 0);
    fprintf(fp, "anisotropy = %u\n", cfg->video.anisotropy);
    fprintf(fp, "render_scale_pct = %u\n", cfg->video.render_scale_pct);
    fprintf(fp, "bloom = %d\n", cfg->video.bloom ? 1 : 0);
    fprintf(fp, "sharpen_pct = %u\n", cfg->video.sharpen_pct);
    fprintf(fp, "enhanced_lighting = %d\n", cfg->video.enhanced_lighting ? 1 : 0);
    fprintf(fp, "texture_upscale = %d\n", cfg->video.texture_upscale ? 1 : 0);
    fprintf(fp, "dump_textures = %d\n", cfg->video.dump_textures ? 1 : 0);
    fprintf(fp, "texture_pack_dir = %s\n", cfg->video.texture_pack_dir);
    fprintf(fp, "dump_textures_dir = %s\n\n", cfg->video.dump_textures_dir);

    fprintf(fp, "[audio]\n");
    fprintf(fp, "master_volume = %u\n", cfg->audio.master_volume);
    fprintf(fp, "sfx_volume = %u\n", cfg->audio.sfx_volume);
    fprintf(fp, "music_volume = %u\n", cfg->audio.music_volume);
    fprintf(fp, "voice_volume = %u\n", cfg->audio.voice_volume);
    fprintf(fp, "muted = %d\n\n", cfg->audio.muted ? 1 : 0);

    for (int p = 0; p < 2; ++p) {
        fprintf(fp, "[p%d_controls]\n", p + 1);
        fprintf(fp, "gamepad_index = %d\n", cfg->bindings[p].gamepad_index);
        for (int i = 0; i < OMK4_ACTION_COUNT; ++i) {
            fprintf(fp, "key_%s = %d\n", k_action_names[i], cfg->bindings[p].key_scancode[i]);
        }
        for (int i = 0; i < OMK4_ACTION_COUNT; ++i) {
            fprintf(fp, "pad_%s = %d\n", k_action_names[i], cfg->bindings[p].pad_button[i]);
        }
        fprintf(fp, "\n");
    }

    fprintf(fp, "[net]\n");
    fprintf(fp, "input_delay = %u\n", cfg->net.input_delay);
    fprintf(fp, "max_rollback = %u\n", cfg->net.max_rollback);
    fprintf(fp, "port = %u\n", (unsigned)cfg->net.port);
    fprintf(fp, "relay_host = %s\n", cfg->net.relay_host);
    fprintf(fp, "relay_port = %u\n", (unsigned)cfg->net.relay_port);
    fprintf(fp, "desync_check_interval = %u\n", cfg->net.desync_check_interval);

    if (ferror(fp) != 0) {
        fclose(fp);
        return OMK4_ERR_IO;
    }
    if (fclose(fp) != 0) {
        return OMK4_ERR_IO;
    }
    return OMK4_OK;
}
