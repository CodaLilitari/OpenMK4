/*
 * OpenMK4 - CD-DA music resolver & streaming reader.
 *
 * Supports direct Red Book PCM streaming from .cue/.bin CD images AND
 * loose .wav / .ogg tracks (libvorbisfile when OMK4_HAVE_VORBISFILE=1).
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#endif

#include "omk4_cdmusic.h"
#include "omk4_fsys.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#if defined(OMK4_HAVE_VORBISFILE)
#include <vorbis/vorbisfile.h>
#endif

static int cd_fseek64(FILE *fp, int64_t off, int whence)
{
#if defined(_WIN32)
    return _fseeki64(fp, off, whence);
#else
    return fseeko(fp, (off_t)off, whence);
#endif
}

static int64_t cd_ftell64(FILE *fp)
{
#if defined(_WIN32)
    return (int64_t)_ftelli64(fp);
#else
    return (int64_t)ftello(fp);
#endif
}

static void cd_copy_str(char *dst, size_t cap, const char *src)
{
    if (dst == NULL || cap == 0u) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void cd_parent_dir(const char *path, char *out_dir, size_t out_cap)
{
    cd_copy_str(out_dir, out_cap, path);
    size_t len = strlen(out_dir);
    while (len > 0u && (out_dir[len - 1u] == '/' || out_dir[len - 1u] == '\\')) {
        out_dir[--len] = '\0';
    }
    while (len > 0u && out_dir[len - 1u] != '/' && out_dir[len - 1u] != '\\') {
        --len;
    }
    if (len == 0u) {
        cd_copy_str(out_dir, out_cap, ".");
    } else {
        while (len > 1u && (out_dir[len - 1u] == '/' || out_dir[len - 1u] == '\\')) {
            --len;
        }
        out_dir[len] = '\0';
    }
}

static bool cd_file_size(const char *path, uint64_t *out_size)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return false;
    }
    if (cd_fseek64(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return false;
    }
    int64_t sz = cd_ftell64(fp);
    fclose(fp);
    if (sz < 0) {
        return false;
    }
    *out_size = (uint64_t)sz;
    return true;
}

static bool cd_ends_with_ci(const char *str, const char *suffix)
{
    size_t slen = strlen(str);
    size_t suflen = strlen(suffix);
    if (slen < suflen) {
        return false;
    }
    const char *p = str + (slen - suflen);
    for (size_t i = 0u; i < suflen; ++i) {
        int a = tolower((unsigned char)p[i]);
        int b = tolower((unsigned char)suffix[i]);
        if (a != b) {
            return false;
        }
    }
    return true;
}

static bool cd_find_first_cue_in_dir(const char *dir, char *out_path, size_t out_cap)
{
    if (dir == NULL || dir[0] == '\0') {
        return false;
    }
#if defined(_WIN32)
    char pattern[OMK4_MAX_PATH];
    int pn = snprintf(pattern, sizeof(pattern), "%s\\*.cue", dir);
    if (pn <= 0 || (size_t)pn >= sizeof(pattern)) {
        return false;
    }
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }
    bool found = false;
    do {
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0) {
            int wn = snprintf(out_path, out_cap, "%s\\%s", dir, fd.cFileName);
            found = (wn > 0 && (size_t)wn < out_cap);
            break;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return found;
#else
    DIR *dp = opendir(dir);
    if (dp == NULL) {
        return false;
    }
    bool found = false;
    struct dirent *de;
    while ((de = readdir(dp)) != NULL) {
        if (cd_ends_with_ci(de->d_name, ".cue")) {
            int wn = snprintf(out_path, out_cap, "%s/%s", dir, de->d_name);
            if (wn > 0 && (size_t)wn < out_cap) {
                found = true;
                break;
            }
        }
    }
    closedir(dp);
    return found;
#endif
}

static Omk4CdTrackInfo *cd_upsert_track(Omk4CdMusic *cd, uint32_t track_number)
{
    for (uint32_t i = 0u; i < cd->track_count; ++i) {
        if (cd->tracks[i].track_number == track_number) {
            return &cd->tracks[i];
        }
    }
    if (cd->track_count >= OMK4_CD_MAX_TRACKS) {
        return NULL;
    }
    Omk4CdTrackInfo *t = &cd->tracks[cd->track_count++];
    memset(t, 0, sizeof(*t));
    t->track_number = track_number;
    return t;
}

static bool cd_parse_wav_header(const char *path, Omk4CdTrackInfo *t)
{
    FILE *fp = fopen(path, "rb");
    if (fp == NULL) {
        return false;
    }
    uint8_t riff[12];
    if (fread(riff, 1u, 12u, fp) != 12u) {
        fclose(fp);
        return false;
    }
    if (memcmp(riff, "RIFF", 4u) != 0 || memcmp(riff + 8u, "WAVE", 4u) != 0) {
        fclose(fp);
        return false;
    }

    bool have_fmt = false;
    bool have_data = false;
    uint16_t audio_fmt = 0u;
    uint16_t channels = 0u;
    uint32_t sample_rate = 0u;
    uint16_t bits = 0u;
    uint64_t data_off = 0u;
    uint64_t data_len = 0u;

    uint8_t chdr[8];
    while (fread(chdr, 1u, 8u, fp) == 8u) {
        uint32_t csize = omk4_read_u32_le(chdr + 4u);
        int64_t cpos = cd_ftell64(fp);
        if (cpos < 0) {
            break;
        }
        if (memcmp(chdr, "fmt ", 4u) == 0 && csize >= 16u) {
            uint8_t fmt[16];
            if (fread(fmt, 1u, 16u, fp) != 16u) {
                break;
            }
            audio_fmt = omk4_read_u16_le(fmt + 0u);
            channels = omk4_read_u16_le(fmt + 2u);
            sample_rate = omk4_read_u32_le(fmt + 4u);
            bits = omk4_read_u16_le(fmt + 14u);
            have_fmt = true;
        } else if (memcmp(chdr, "data", 4u) == 0) {
            data_off = (uint64_t)cpos;
            data_len = (uint64_t)csize;
            have_data = true;
        }
        int64_t next_pos = cpos + (int64_t)csize + (int64_t)(csize & 1u);
        if (cd_fseek64(fp, next_pos, SEEK_SET) != 0) {
            break;
        }
        if (have_fmt && have_data) {
            break;
        }
    }
    fclose(fp);

    if (!have_fmt || !have_data || audio_fmt != 1u) {
        return false;
    }
    if ((channels != 1u && channels != 2u) || (bits != 8u && bits != 16u) || sample_rate == 0u) {
        return false;
    }

    t->source_kind = OMK4_CD_SRC_WAV;
    t->is_audio = true;
    t->byte_offset = data_off;
    t->byte_length = data_len;
    t->sample_rate = sample_rate;
    t->channels = channels;
    t->bits_per_sample = bits;
    t->total_frames = data_len / ((uint64_t)channels * (uint64_t)(bits / 8u));
    cd_copy_str(t->source_path, sizeof(t->source_path), path);
    return true;
}

static bool cd_parse_ogg_info(const char *path, Omk4CdTrackInfo *t)
{
    uint64_t fsz = 0u;
    if (!cd_file_size(path, &fsz) || fsz < 32u) {
        return false;
    }
    t->source_kind = OMK4_CD_SRC_OGG;
    t->is_audio = true;
    t->byte_offset = 0u;
    t->byte_length = fsz;
    t->sample_rate = OMK4_CD_SAMPLE_RATE;
    t->channels = OMK4_CD_CHANNELS;
    t->bits_per_sample = 16u;
    t->total_frames = 0u;
#if defined(OMK4_HAVE_VORBISFILE)
    OggVorbis_File vf;
    if (ov_fopen(path, &vf) == 0) {
        vorbis_info *vi = ov_info(&vf, -1);
        if (vi != NULL && vi->rate > 0 && vi->channels > 0) {
            t->sample_rate = (uint32_t)vi->rate;
            t->channels = (uint16_t)vi->channels;
        }
        ogg_int64_t pcm_tot = ov_pcm_total(&vf, -1);
        if (pcm_tot > 0) {
            t->total_frames = (uint64_t)pcm_tot;
        }
        ov_clear(&vf);
    }
#endif
    cd_copy_str(t->source_path, sizeof(t->source_path), path);
    return true;
}

static void cd_scan_loose_dir(Omk4CdMusic *cd, const char *dir)
{
    if (dir == NULL || dir[0] == '\0') {
        return;
    }
    const char *patterns[] = {
        "Track%02u.wav",
        "Track%02u.ogg",
        "%02u.wav",
        "%02u.ogg",
        "track%u.wav",
        "track%u.ogg"
    };
    for (uint32_t trk = 2u; trk <= 30u; ++trk) {
        char fname[64];
        char found_path[OMK4_MAX_PATH];
        for (size_t pi = 0u; pi < sizeof(patterns) / sizeof(patterns[0]); ++pi) {
            snprintf(fname, sizeof(fname), patterns[pi], trk);
            if (omk4_fsys_find_file_ci(dir, fname, found_path, sizeof(found_path)) == OMK4_OK) {
                Omk4CdTrackInfo tmp;
                memset(&tmp, 0, sizeof(tmp));
                tmp.track_number = trk;
                bool ok = cd_ends_with_ci(found_path, ".wav")
                              ? cd_parse_wav_header(found_path, &tmp)
                              : cd_parse_ogg_info(found_path, &tmp);
                if (ok) {
                    Omk4CdTrackInfo *slot = cd_upsert_track(cd, trk);
                    if (slot != NULL) {
                        *slot = tmp;
                    }
                    break;
                }
            }
        }
    }
}

Omk4Result omk4_cdmusic_load_cue(Omk4CdMusic *cd, const char *cue_path)
{
    if (cd == NULL || cue_path == NULL || cue_path[0] == '\0') {
        return OMK4_ERR_INVALID_ARG;
    }
    FILE *fp = fopen(cue_path, "rb");
    if (fp == NULL) {
        return OMK4_ERR_NOT_FOUND;
    }

    char cue_dir[OMK4_MAX_PATH];
    cd_parent_dir(cue_path, cue_dir, sizeof(cue_dir));

    typedef struct ParsedCueTrack {
        uint32_t track_num;
        bool     is_audio;
        uint64_t index00_off;
        uint64_t index01_off;
        bool     has_index00;
        bool     has_index01;
        char     bin_path[OMK4_MAX_PATH];
    } ParsedCueTrack;

    ParsedCueTrack parsed[OMK4_CD_MAX_TRACKS];
    uint32_t pcount = 0u;
    char cur_bin[OMK4_MAX_PATH] = "";
    char line[1024];

    while (fgets(line, (int)sizeof(line), fp) != NULL) {
        char *s = line;
        while (*s != '\0' && isspace((unsigned char)*s)) {
            ++s;
        }
        if (strncmp(s, "FILE ", 5u) == 0) {
            char *q1 = strchr(s + 5u, '"');
            char rel[OMK4_MAX_PATH];
            if (q1 != NULL) {
                char *q2 = strchr(q1 + 1, '"');
                if (q2 != NULL) {
                    size_t n = (size_t)(q2 - (q1 + 1));
                    if (n >= sizeof(rel)) n = sizeof(rel) - 1u;
                    memcpy(rel, q1 + 1, n);
                    rel[n] = '\0';
                } else {
                    continue;
                }
            } else {
                char *tok = s + 5u;
                while (*tok != '\0' && isspace((unsigned char)*tok)) ++tok;
                char *end = tok;
                while (*end != '\0' && !isspace((unsigned char)*end)) ++end;
                size_t n = (size_t)(end - tok);
                if (n >= sizeof(rel)) n = sizeof(rel) - 1u;
                memcpy(rel, tok, n);
                rel[n] = '\0';
            }

            if (omk4_fsys_find_file_ci(cue_dir, rel, cur_bin, sizeof(cur_bin)) != OMK4_OK) {
                int wn = snprintf(cur_bin, sizeof(cur_bin), "%s/%s", cue_dir, rel);
                if (wn <= 0 || (size_t)wn >= sizeof(cur_bin)) {
                    cur_bin[0] = '\0';
                }
            }
        } else if (strncmp(s, "TRACK ", 6u) == 0) {
            unsigned int tnum = 0u;
            char tmode[64] = "";
            if (sscanf(s + 6u, "%u %63s", &tnum, tmode) == 2 && pcount < OMK4_CD_MAX_TRACKS) {
                ParsedCueTrack *pt = &parsed[pcount++];
                memset(pt, 0, sizeof(*pt));
                pt->track_num = (uint32_t)tnum;
                pt->is_audio = (strcmp(tmode, "AUDIO") == 0);
                cd_copy_str(pt->bin_path, sizeof(pt->bin_path), cur_bin);
            }
        } else if (strncmp(s, "INDEX ", 6u) == 0 && pcount > 0u) {
            unsigned int idx_num = 0u, mm = 0u, ss = 0u, ff = 0u;
            if (sscanf(s + 6u, "%u %u:%u:%u", &idx_num, &mm, &ss, &ff) == 4) {
                uint64_t sectors = ((uint64_t)mm * 60u + (uint64_t)ss) * OMK4_CD_FRAMES_PER_SEC
                                 + (uint64_t)ff;
                uint64_t byte_off = sectors * OMK4_CD_SECTOR_BYTES;
                ParsedCueTrack *pt = &parsed[pcount - 1u];
                if (idx_num == 0u) {
                    pt->index00_off = byte_off;
                    pt->has_index00 = true;
                } else if (idx_num == 1u) {
                    pt->index01_off = byte_off;
                    pt->has_index01 = true;
                }
            }
        }
    }
    fclose(fp);

    if (pcount == 0u) {
        return OMK4_ERR_FORMAT;
    }

    uint32_t added = 0u;
    for (uint32_t i = 0u; i < pcount; ++i) {
        const ParsedCueTrack *pt = &parsed[i];
        if (!pt->is_audio || pt->bin_path[0] == '\0') {
            continue;
        }
        uint64_t bsize = 0u;
        if (!cd_file_size(pt->bin_path, &bsize)) {
            continue;
        }
        uint64_t start_off = pt->has_index01 ? pt->index01_off : 0u;
        uint64_t end_off = bsize;
        /* If next track shares the same .bin file, stop at next track's start. */
        if (i + 1u < pcount && strcmp(parsed[i + 1u].bin_path, pt->bin_path) == 0) {
            uint64_t next_start = parsed[i + 1u].has_index00
                                      ? parsed[i + 1u].index00_off
                                      : parsed[i + 1u].index01_off;
            if (next_start > start_off && next_start <= bsize) {
                end_off = next_start;
            }
        }
        if (start_off >= end_off) {
            continue;
        }
        uint64_t len = (end_off - start_off) & ~(uint64_t)3u;
        Omk4CdTrackInfo *slot = cd_upsert_track(cd, pt->track_num);
        if (slot == NULL) {
            continue;
        }
        slot->source_kind = OMK4_CD_SRC_CUE_BIN;
        slot->is_audio = true;
        slot->byte_offset = start_off;
        slot->byte_length = len;
        slot->sample_rate = OMK4_CD_SAMPLE_RATE;
        slot->channels = OMK4_CD_CHANNELS;
        slot->bits_per_sample = 16u;
        slot->total_frames = len / 4u;
        cd_copy_str(slot->source_path, sizeof(slot->source_path), pt->bin_path);
        ++added;
    }

    if (added == 0u) {
        return OMK4_ERR_NOT_FOUND;
    }
    cd_copy_str(cd->cue_path, sizeof(cd->cue_path), cue_path);
    return OMK4_OK;
}

Omk4Result omk4_cdmusic_init(Omk4CdMusic *cd, const char *data_dir,
                             const char *cue_path_opt)
{
    if (cd == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    memset(cd, 0, sizeof(*cd));
    cd->active_track_index = -1;

    if (data_dir != NULL && data_dir[0] != '\0') {
        cd_copy_str(cd->data_dir, sizeof(cd->data_dir), data_dir);

        /* Scan loose Music/ tracks first (GOG Music/TrackNN.ogg or ripped .wav). */
        char music_sub[OMK4_MAX_PATH];
        const char *subs[2] = { "Music", "music" };
        for (size_t i = 0u; i < 2u; ++i) {
            int n = snprintf(music_sub, sizeof(music_sub), "%s/%s", data_dir, subs[i]);
            if (n > 0 && (size_t)n < sizeof(music_sub)) {
                cd_scan_loose_dir(cd, music_sub);
            }
        }
        cd_scan_loose_dir(cd, data_dir);
    }

    if (cue_path_opt != NULL && cue_path_opt[0] != '\0') {
        Omk4Result r = omk4_cdmusic_load_cue(cd, cue_path_opt);
        if (r != OMK4_OK && cd->track_count == 0u) {
            return r;
        }
    } else if (cd->track_count == 0u && data_dir != NULL && data_dir[0] != '\0') {
        /* Auto-discover a .cue sheet in data_dir or its parent directory. */
        char auto_cue[OMK4_MAX_PATH];
        if (cd_find_first_cue_in_dir(data_dir, auto_cue, sizeof(auto_cue))) {
            (void)omk4_cdmusic_load_cue(cd, auto_cue);
        } else {
            char parent[OMK4_MAX_PATH];
            cd_parent_dir(data_dir, parent, sizeof(parent));
            if (cd_find_first_cue_in_dir(parent, auto_cue, sizeof(auto_cue))) {
                (void)omk4_cdmusic_load_cue(cd, auto_cue);
            }
            if (cd->track_count == 0u) {
                char cd_img_dir[OMK4_MAX_PATH];
                int n = snprintf(cd_img_dir, sizeof(cd_img_dir), "%s/cd/image", parent);
                if (n > 0 && (size_t)n < sizeof(cd_img_dir)
                    && cd_find_first_cue_in_dir(cd_img_dir, auto_cue, sizeof(auto_cue))) {
                    (void)omk4_cdmusic_load_cue(cd, auto_cue);
                }
            }
        }
    }

    return OMK4_OK;
}

void omk4_cdmusic_close_track(Omk4CdMusic *cd)
{
    if (cd == NULL) {
        return;
    }
    if (cd->fp != NULL) {
        fclose(cd->fp);
        cd->fp = NULL;
    }
#if defined(OMK4_HAVE_VORBISFILE)
    if (cd->ogg_handle != NULL) {
        OggVorbis_File *vf = (OggVorbis_File *)cd->ogg_handle;
        ov_clear(vf);
        free(vf);
        cd->ogg_handle = NULL;
    }
#endif
    cd->active_track_index = -1;
    cd->pcm_byte_pos = 0u;
    cd->active_sample_rate = 0u;
    cd->active_channels = 0u;
    cd->active_bits = 0u;
}

void omk4_cdmusic_shutdown(Omk4CdMusic *cd)
{
    if (cd == NULL) {
        return;
    }
    omk4_cdmusic_close_track(cd);
    memset(cd, 0, sizeof(*cd));
    cd->active_track_index = -1;
}

uint32_t omk4_cdmusic_track_count(const Omk4CdMusic *cd)
{
    return (cd != NULL) ? cd->track_count : 0u;
}

Omk4Result omk4_cdmusic_get_track_info(const Omk4CdMusic *cd, uint32_t track_number,
                                       Omk4CdTrackInfo *out_info)
{
    if (cd == NULL || out_info == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    for (uint32_t i = 0u; i < cd->track_count; ++i) {
        if (cd->tracks[i].track_number == track_number) {
            *out_info = cd->tracks[i];
            return OMK4_OK;
        }
    }
    return OMK4_ERR_NOT_FOUND;
}

Omk4Result omk4_cdmusic_open_track(Omk4CdMusic *cd, uint32_t track_number, bool loop)
{
    if (cd == NULL) {
        return OMK4_ERR_INVALID_ARG;
    }
    omk4_cdmusic_close_track(cd);

    int32_t found = -1;
    for (uint32_t i = 0u; i < cd->track_count; ++i) {
        if (cd->tracks[i].track_number == track_number) {
            found = (int32_t)i;
            break;
        }
    }
    if (found < 0) {
        return OMK4_ERR_NOT_FOUND;
    }
    const Omk4CdTrackInfo *t = &cd->tracks[found];

    if (t->source_kind == OMK4_CD_SRC_CUE_BIN || t->source_kind == OMK4_CD_SRC_WAV) {
        FILE *fp = fopen(t->source_path, "rb");
        if (fp == NULL) {
            return OMK4_ERR_IO;
        }
        if (cd_fseek64(fp, (int64_t)t->byte_offset, SEEK_SET) != 0) {
            fclose(fp);
            return OMK4_ERR_IO;
        }
        cd->fp = fp;
        cd->active_track_index = found;
        cd->loop = loop;
        cd->pcm_byte_pos = 0u;
        cd->active_sample_rate = t->sample_rate;
        cd->active_channels = t->channels;
        cd->active_bits = t->bits_per_sample;
        return OMK4_OK;
    }

    if (t->source_kind == OMK4_CD_SRC_OGG) {
#if defined(OMK4_HAVE_VORBISFILE)
        OggVorbis_File *vf = (OggVorbis_File *)calloc(1u, sizeof(OggVorbis_File));
        if (vf == NULL) {
            return OMK4_ERR_NO_MEM;
        }
        if (ov_fopen(t->source_path, vf) != 0) {
            free(vf);
            return OMK4_ERR_IO;
        }
        vorbis_info *vi = ov_info(vf, -1);
        cd->ogg_handle = vf;
        cd->active_track_index = found;
        cd->loop = loop;
        cd->pcm_byte_pos = 0u;
        cd->active_sample_rate = (vi != NULL && vi->rate > 0) ? (uint32_t)vi->rate : OMK4_CD_SAMPLE_RATE;
        cd->active_channels = (vi != NULL && vi->channels > 0) ? (uint16_t)vi->channels : OMK4_CD_CHANNELS;
        cd->active_bits = 16u;
        return OMK4_OK;
#else
        return OMK4_ERR_UNSUPPORTED;
#endif
    }

    return OMK4_ERR_UNSUPPORTED;
}

Omk4Result omk4_cdmusic_seek_frame(Omk4CdMusic *cd, uint64_t pcm_frame)
{
    if (cd == NULL || cd->active_track_index < 0) {
        return OMK4_ERR_INVALID_ARG;
    }
    const Omk4CdTrackInfo *t = &cd->tracks[cd->active_track_index];
    if (t->source_kind == OMK4_CD_SRC_CUE_BIN || t->source_kind == OMK4_CD_SRC_WAV) {
        uint64_t frame_bytes = (uint64_t)cd->active_channels * (uint64_t)(cd->active_bits / 8u);
        uint64_t byte_pos = pcm_frame * frame_bytes;
        if (byte_pos > t->byte_length) {
            byte_pos = t->byte_length;
        }
        if (cd_fseek64(cd->fp, (int64_t)(t->byte_offset + byte_pos), SEEK_SET) != 0) {
            return OMK4_ERR_IO;
        }
        cd->pcm_byte_pos = byte_pos;
        return OMK4_OK;
    }
#if defined(OMK4_HAVE_VORBISFILE)
    if (t->source_kind == OMK4_CD_SRC_OGG && cd->ogg_handle != NULL) {
        OggVorbis_File *vf = (OggVorbis_File *)cd->ogg_handle;
        if (ov_pcm_seek(vf, (ogg_int64_t)pcm_frame) != 0) {
            return OMK4_ERR_IO;
        }
        return OMK4_OK;
    }
#endif
    return OMK4_ERR_UNSUPPORTED;
}

size_t omk4_cdmusic_read_pcm(Omk4CdMusic *cd, int16_t *out_stereo_pcm, size_t max_frames)
{
    if (cd == NULL || out_stereo_pcm == NULL || max_frames == 0u || cd->active_track_index < 0) {
        return 0u;
    }
    const Omk4CdTrackInfo *t = &cd->tracks[cd->active_track_index];
    size_t produced = 0u;

    if (t->source_kind == OMK4_CD_SRC_CUE_BIN || t->source_kind == OMK4_CD_SRC_WAV) {
        uint32_t frame_bytes = (uint32_t)cd->active_channels * (uint32_t)(cd->active_bits / 8u);
        if (frame_bytes == 0u || cd->fp == NULL) {
            return 0u;
        }
        uint8_t raw_buf[4096];
        while (produced < max_frames) {
            if (cd->pcm_byte_pos >= t->byte_length) {
                if (!cd->loop || t->byte_length == 0u) {
                    break;
                }
                if (cd_fseek64(cd->fp, (int64_t)t->byte_offset, SEEK_SET) != 0) {
                    break;
                }
                cd->pcm_byte_pos = 0u;
            }
            uint64_t rem_bytes = t->byte_length - cd->pcm_byte_pos;
            size_t want_frames = max_frames - produced;
            size_t chunk_cap_frames = sizeof(raw_buf) / frame_bytes;
            if (want_frames > chunk_cap_frames) {
                want_frames = chunk_cap_frames;
            }
            uint64_t avail_frames = rem_bytes / frame_bytes;
            if ((uint64_t)want_frames > avail_frames) {
                want_frames = (size_t)avail_frames;
            }
            if (want_frames == 0u) {
                cd->pcm_byte_pos = t->byte_length;
                continue;
            }
            size_t want_bytes = want_frames * frame_bytes;
            size_t got_bytes = fread(raw_buf, 1u, want_bytes, cd->fp);
            size_t got_frames = got_bytes / frame_bytes;
            if (got_frames == 0u) {
                break;
            }
            cd->pcm_byte_pos += (uint64_t)(got_frames * frame_bytes);

            int16_t *dst = out_stereo_pcm + produced * 2u;
            if (cd->active_bits == 16u && cd->active_channels == 2u) {
                for (size_t i = 0u; i < got_frames; ++i) {
                    dst[i * 2u + 0u] = omk4_read_s16_le(raw_buf + i * 4u + 0u);
                    dst[i * 2u + 1u] = omk4_read_s16_le(raw_buf + i * 4u + 2u);
                }
            } else if (cd->active_bits == 16u && cd->active_channels == 1u) {
                for (size_t i = 0u; i < got_frames; ++i) {
                    int16_t s = omk4_read_s16_le(raw_buf + i * 2u);
                    dst[i * 2u + 0u] = s;
                    dst[i * 2u + 1u] = s;
                }
            } else if (cd->active_bits == 8u && cd->active_channels == 2u) {
                for (size_t i = 0u; i < got_frames; ++i) {
                    dst[i * 2u + 0u] = (int16_t)(((int32_t)raw_buf[i * 2u + 0u] - 128) << 8);
                    dst[i * 2u + 1u] = (int16_t)(((int32_t)raw_buf[i * 2u + 1u] - 128) << 8);
                }
            } else {
                for (size_t i = 0u; i < got_frames; ++i) {
                    int16_t s = (int16_t)(((int32_t)raw_buf[i] - 128) << 8);
                    dst[i * 2u + 0u] = s;
                    dst[i * 2u + 1u] = s;
                }
            }
            produced += got_frames;
        }
        return produced;
    }

#if defined(OMK4_HAVE_VORBISFILE)
    if (t->source_kind == OMK4_CD_SRC_OGG && cd->ogg_handle != NULL) {
        OggVorbis_File *vf = (OggVorbis_File *)cd->ogg_handle;
        uint32_t ch = (cd->active_channels > 0u) ? cd->active_channels : 2u;
        uint32_t frame_bytes = ch * 2u;
        char raw_buf[4096];
        int bitstream = 0;

        while (produced < max_frames) {
            size_t want_frames = max_frames - produced;
            size_t max_chunk = sizeof(raw_buf) / frame_bytes;
            if (want_frames > max_chunk) {
                want_frames = max_chunk;
            }
            long got = ov_read(vf, raw_buf, (int)(want_frames * frame_bytes), 0, 2, 1, &bitstream);
            if (got == 0) {
                if (!cd->loop) {
                    break;
                }
                if (ov_pcm_seek(vf, 0) != 0) {
                    break;
                }
                continue;
            }
            if (got < 0) {
                continue;
            }
            size_t got_frames = (size_t)got / frame_bytes;
            int16_t *dst = out_stereo_pcm + produced * 2u;
            const uint8_t *src = (const uint8_t *)raw_buf;
            if (ch == 2u) {
                for (size_t i = 0u; i < got_frames; ++i) {
                    dst[i * 2u + 0u] = omk4_read_s16_le(src + i * 4u + 0u);
                    dst[i * 2u + 1u] = omk4_read_s16_le(src + i * 4u + 2u);
                }
            } else {
                for (size_t i = 0u; i < got_frames; ++i) {
                    int16_t s = omk4_read_s16_le(src + i * 2u);
                    dst[i * 2u + 0u] = s;
                    dst[i * 2u + 1u] = s;
                }
            }
            produced += got_frames;
        }
        return produced;
    }
#endif

    return 0u;
}

uint32_t omk4_cdmusic_current_sample_rate(const Omk4CdMusic *cd)
{
    return (cd != NULL) ? cd->active_sample_rate : 0u;
}

uint16_t omk4_cdmusic_current_channels(const Omk4CdMusic *cd)
{
    return (cd != NULL) ? cd->active_channels : 0u;
}
