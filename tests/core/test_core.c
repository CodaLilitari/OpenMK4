/*
 * OpenMK4 - Comprehensive CTest unit & real-asset verification suite for omk4_core.
 *
 * Synthetic tests always run (safe for CI without game files).
 * Real CD/GOG tests run automatically when OPENMK4_DATA_DIR (or standard local
 * work path) contains FILESYS.DAT, and gracefully skip otherwise.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "omk4_assets.h"
#include "omk4_cdmusic.h"
#include "omk4_config.h"
#include "omk4_ecm.h"
#include "omk4_esf.h"
#include "omk4_fsys.h"
#include "omk4_importer.h"

#if defined(_WIN32)
#include <direct.h>
#define MKDIR_ONE(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR_ONE(p) mkdir((p), 0755)
#endif

static int g_failures = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (!(cond)) {                                                        \
            fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
            ++g_failures;                                                     \
        }                                                                     \
    } while (0)

static void write_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static void write_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static const char *get_tmp_dir(void)
{
    const char *t = getenv("TMPDIR");
    if (t != NULL && t[0] != '\0') return t;
    t = getenv("TEMP");
    if (t != NULL && t[0] != '\0') return t;
#if defined(_WIN32)
    return ".";
#else
    return "/tmp";
#endif
}

/* ---------------------------------------------------------------------------
 * 1. Synthetic FSYS tests (hash, normalize, archive, override, streaming)
 * --------------------------------------------------------------------------- */
static void test_fsys_synthetic(void)
{
    printf("[test] fsys_synthetic\n");
    char norm[64];
    omk4_fsys_normalize_path("c:\\source\\mk4\\win\\menu.tga", norm, sizeof(norm));
    CHECK(strcmp(norm, "C:\\SOURCE\\MK4\\WIN\\MENU.TGA") == 0, "normalize uppercase");

    /* Exact CD-build hashes verified against tools/fsys.py */
    CHECK(omk4_fsys_hash_name("c:\\source\\mk4\\win\\menu.tga") == 0xc4cf3b08u,
          "menu.tga exact CD hash");
    CHECK(omk4_fsys_hash_name("c:\\source\\mk4\\win\\geogfx\\sc_geo.geo") == 0x56c2c9b5u,
          "sc_geo.geo exact CD hash");
    CHECK(omk4_fsys_hash_name("C:\\SOURCE\\MK4\\WIN\\GEOGFX\\SC_GEO.GEO") == 0x56c2c9b5u,
          "hash case insensitivity");

    /* Build a synthetic FILESYS.DAT in temp dir */
    char dir[512];
    snprintf(dir, sizeof(dir), "%s/omk4_test_fsys", get_tmp_dir());
    (void)MKDIR_ONE(dir);

    char fsys_path[OMK4_MAX_PATH];
    snprintf(fsys_path, sizeof(fsys_path), "%s/FILESYS.DAT", dir);

    const char *p1 = "c:\\source\\mk4\\win\\alpha.bin";
    const char *p2 = "c:\\source\\mk4\\win\\beta.bin";
    uint32_t h1 = omk4_fsys_hash_name(p1);
    uint32_t h2 = omk4_fsys_hash_name(p2);
    const uint8_t d1[6] = { 'A', 'L', 'P', 'H', 'A', '!' };
    const uint8_t d2[5] = { 'B', 'E', 'T', 'A', '?' };

    /* Sort entries by hash */
    uint32_t ha = (h1 < h2) ? h1 : h2;
    uint32_t hb = (h1 < h2) ? h2 : h1;
    const uint8_t *da = (h1 < h2) ? d1 : d2;
    size_t sa = (h1 < h2) ? sizeof(d1) : sizeof(d2);
    const uint8_t *db = (h1 < h2) ? d2 : d1;
    size_t sb = (h1 < h2) ? sizeof(d2) : sizeof(d1);

    uint8_t header[OMK4_FSYS_HEADER_SIZE];
    memset(header, 0, sizeof(header));
    write_u32_le(header + 0u, ha);
    write_u32_le(header + 4u, OMK4_FSYS_HEADER_SIZE);
    write_u32_le(header + 8u, (uint32_t)sa);
    write_u32_le(header + 12u, hb);
    write_u32_le(header + 16u, OMK4_FSYS_HEADER_SIZE + (uint32_t)sa);
    write_u32_le(header + 20u, (uint32_t)sb);

    FILE *fp = fopen(fsys_path, "wb");
    CHECK(fp != NULL, "create synthetic FILESYS.DAT");
    if (fp != NULL) {
        fwrite(header, 1u, sizeof(header), fp);
        fwrite(da, 1u, sa, fp);
        fwrite(db, 1u, sb, fp);
        fclose(fp);
    }

    Omk4FsysArchive arc;
    CHECK(omk4_fsys_open(&arc, dir) == OMK4_OK, "open synthetic archive by dir");
    CHECK(omk4_fsys_entry_count(&arc) == 2u, "synthetic entry count == 2");

    uint8_t *buf = NULL;
    size_t sz = 0u;
    CHECK(omk4_fsys_read_path(&arc, p1, &buf, &sz) == OMK4_OK, "read p1");
    CHECK(sz == sizeof(d1) && memcmp(buf, d1, sizeof(d1)) == 0, "p1 bytes match");
    free(buf);

    /* Streaming seek/read */
    Omk4FsysStream st;
    CHECK(omk4_fsys_stream_open_path(&arc, p1, &st) == OMK4_OK, "stream open p1");
    CHECK(omk4_fsys_stream_size(&st) == sizeof(d1), "stream size");
    CHECK(omk4_fsys_stream_seek(&st, 2, SEEK_SET) == OMK4_OK, "stream seek");
    char sub[4] = { 0 };
    CHECK(omk4_fsys_stream_read(&st, sub, 3u) == 3u, "stream read 3");
    CHECK(memcmp(sub, "PHA", 3u) == 0, "stream read bytes");
    omk4_fsys_stream_close(&st);

    /* Loose override test */
    char ov_dir[640];
    snprintf(ov_dir, sizeof(ov_dir), "%s/override", dir);
    (void)MKDIR_ONE(ov_dir);
    char ov_file[OMK4_MAX_PATH];
    snprintf(ov_file, sizeof(ov_file), "%s/alpha.bin", ov_dir);
    FILE *ofp = fopen(ov_file, "wb");
    if (ofp != NULL) {
        fwrite("OVERRIDE", 1u, 8u, ofp);
        fclose(ofp);
    }
    omk4_fsys_set_override_dir(&arc, ov_dir);
    CHECK(omk4_fsys_read_path(&arc, p1, &buf, &sz) == OMK4_OK, "read overridden p1");
    CHECK(sz == 8u && memcmp(buf, "OVERRIDE", 8u) == 0, "override took precedence");
    free(buf);

    omk4_fsys_close(&arc);
}

/* ---------------------------------------------------------------------------
 * 2. Synthetic ESF & IMA-ADPCM tests
 * --------------------------------------------------------------------------- */
static void test_esf_synthetic(void)
{
    printf("[test] esf_synthetic\n");
    CHECK(omk4_esf_adpcm_step_table[0] == 7, "step[0] == 7");
    CHECK(omk4_esf_adpcm_step_table[5] == 12, "CD non-canonical step[5] == 12");
    CHECK(omk4_esf_adpcm_step_table[88] == 32767, "step[88] == 32767");

    /* Raw 8-bit mono 11025 Hz ESF */
    uint8_t raw_esf[12] = { 'E', 'S', 'F', 6, 4, 0, 0, 0, 0x00, 0x80, 0xFF, 0x40 };
    Omk4PcmBuffer pcm;
    CHECK(omk4_esf_decode_pcm16(raw_esf, sizeof(raw_esf), &pcm) == OMK4_OK, "decode raw ESF");
    CHECK(pcm.sample_rate == 11025u && pcm.channels == 1u && pcm.frame_count == 4u, "raw ESF meta");
    CHECK(pcm.samples[0] == -32768 && pcm.samples[1] == 0 && pcm.samples[2] == 32512, "raw u8->s16");
    omk4_pcm_free(&pcm);

    /* ADPCM mono 22050 Hz ESF: 4 encoded bytes = 8 samples = 16 decoded bytes */
    uint8_t adpcm_esf[12] = { 'E', 'S', 'F', 6, 0, 0, 0, 0, 0x70, 0xF8, 0x35, 0xA2 };
    uint32_t word = 16u | (1u << 29) | (1u << 30);
    write_u32_le(adpcm_esf + 4u, word);
    CHECK(omk4_esf_decode_pcm16(adpcm_esf, sizeof(adpcm_esf), &pcm) == OMK4_OK, "decode ADPCM ESF");
    CHECK(pcm.sample_rate == 22050u && pcm.channels == 1u && pcm.frame_count == 8u, "ADPCM meta");
    /* First nibble is 0x7: step=7, diff=0+7+3+1=11 -> pred=11; idx=0+8=8 (step=16).
     * Second nibble is 0x0: step=16, diff=2 -> pred=13. */
    CHECK(pcm.samples[0] == 11 && pcm.samples[1] == 13, "ADPCM exact first 2 samples");
    omk4_pcm_free(&pcm);
}

/* ---------------------------------------------------------------------------
 * 3. Synthetic EDL + MPC video decoder test
 * --------------------------------------------------------------------------- */
static void test_ecm_synthetic(void)
{
    printf("[test] ecm_synthetic\n");
    /* Mode 0 raw EDL */
    uint8_t raw_edl[16] = { 'E', 'D', 'L', 0, 16, 0, 0, 0, 4, 0, 0, 0, 'T', 'E', 'S', 'T' };
    uint8_t out[16];
    size_t dec_sz = 0u;
    uint8_t mode = 99u, flag = 99u;
    CHECK(omk4_ecm_decode_edl(raw_edl, sizeof(raw_edl), out, sizeof(out),
                              &dec_sz, &mode, &flag) == OMK4_OK, "EDL mode 0");
    CHECK(dec_sz == 4u && mode == 0u && flag == 0u && memcmp(out, "TEST", 4u) == 0, "EDL mode 0 payload");

    /* Mode 1 literal block: bit 0 = 0 (literal), next 15 bits = 3 (count),
     * then 3 literal bytes 'M','K','4', then 1 bit = 1 (end of stream). */
    uint64_t bits = 0u;
    int pos = 0;
    bits |= ((uint64_t)0u) << pos; pos += 1;      /* literal block */
    bits |= ((uint64_t)3u) << pos; pos += 15;     /* count = 3 */
    bits |= ((uint64_t)'M') << pos; pos += 8;
    bits |= ((uint64_t)'K') << pos; pos += 8;
    bits |= ((uint64_t)'4') << pos; pos += 8;
    bits |= ((uint64_t)1u) << pos; pos += 1;      /* end */

    uint8_t lit_edl[20];
    memset(lit_edl, 0, sizeof(lit_edl));
    lit_edl[0] = 'E'; lit_edl[1] = 'D'; lit_edl[2] = 'L'; lit_edl[3] = 1u;
    write_u32_le(lit_edl + 4u, 20u);
    write_u32_le(lit_edl + 8u, 3u);
    for (int i = 0; i < 8; ++i) {
        lit_edl[12 + i] = (uint8_t)((bits >> (i * 8)) & 0xFFu);
    }
    CHECK(omk4_ecm_decode_edl(lit_edl, sizeof(lit_edl), out, sizeof(out),
                              &dec_sz, &mode, &flag) == OMK4_OK, "EDL mode 1 literal");
    CHECK(dec_sz == 3u && memcmp(out, "MK4", 3u) == 0, "EDL mode 1 literal payload");

    /* Synthetic MPC frame: palette[1] = pure red (0x7C00), palette[2] = pure blue (0x001F),
     * frame 0 block(0,0) solid palette[1], block(1,0) codebook[0] filled with palette[2]. */
    uint8_t *mpc = (uint8_t *)calloc(1u, OMK4_ECM_MPC_BLOB_SIZE);
    CHECK(mpc != NULL, "alloc synthetic MPC");
    if (mpc != NULL) {
        mpc[0] = 'M'; mpc[1] = 'P'; mpc[2] = 'C'; mpc[3] = 2u;
        write_u16_le(mpc + 4u + 1u * 2u, 0x7C00u); /* red */
        write_u16_le(mpc + 4u + 2u * 2u, 0x001Fu); /* blue */
        /* Fill all 4800 blocks with solid 0 (black), then set block 0 & block 1 */
        for (uint32_t b = 0u; b < 4800u; ++b) {
            write_u16_le(mpc + 0x204u + b * 2u, 0xFDE8u);
        }
        write_u16_le(mpc + 0x204u + 0u, (uint16_t)(0xFDE8u + 1u));
        write_u16_le(mpc + 0x204u + 2u, 0u); /* codebook entry 0 */
        memset(mpc + 0x23484u, 2, 16u);

        uint8_t *rgba = (uint8_t *)malloc(OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT * 4u);
        CHECK(rgba != NULL, "alloc RGBA frame");
        if (rgba != NULL) {
            CHECK(omk4_ecm_decode_mpc_frame_rgba(mpc, OMK4_ECM_MPC_BLOB_SIZE, 0u, false, rgba) == OMK4_OK,
                  "decode synthetic MPC frame");
            /* Pixel (0,0) = red (255,0,0,255) */
            CHECK(rgba[0] == 255u && rgba[1] == 0u && rgba[2] == 0u && rgba[3] == 255u, "MPC solid red");
            /* Pixel (4,0) = blue (0,0,255,255) */
            CHECK(rgba[4 * 4 + 0] == 0u && rgba[4 * 4 + 1] == 0u && rgba[4 * 4 + 2] == 255u, "MPC codebook blue");
            free(rgba);
        }
        free(mpc);
    }
}

/* ---------------------------------------------------------------------------
 * 4. Synthetic TGA, Config, and CDMusic tests
 * --------------------------------------------------------------------------- */
static void test_tga_config_cdmusic_synthetic(void)
{
    printf("[test] tga_config_cdmusic_synthetic\n");
    /* 2x2 16-bit RGB555 TGA (bottom-up): row0=[black, red], row1=[green, blue] */
    uint8_t tga[18 + 8];
    memset(tga, 0, sizeof(tga));
    tga[2] = 2u; /* uncompressed true-color */
    write_u16_le(tga + 12u, 2u);
    write_u16_le(tga + 14u, 2u);
    tga[16] = 16u;
    tga[17] = 0x00u; /* bottom-up */
    write_u16_le(tga + 18u + 0u, 0x0000u); /* bottom-left: black */
    write_u16_le(tga + 18u + 2u, 0x7C00u); /* bottom-right: red */
    write_u16_le(tga + 18u + 4u, 0x03E0u); /* top-left: green */
    write_u16_le(tga + 18u + 6u, 0x001Fu); /* top-right: blue */

    Omk4Texture tex;
    CHECK(omk4_tga_decode(tga, sizeof(tga), "syn.tga", true, &tex) == OMK4_OK, "decode synthetic TGA");
    CHECK(tex.width == 2u && tex.height == 2u, "TGA 2x2");
    CHECK(tex.rgba[0] == 0u && tex.rgba[1] == 255u && tex.rgba[2] == 0u && tex.rgba[3] == 255u, "TGA top-left green");
    CHECK(tex.rgba[8 + 3] == 0u, "TGA bottom-left black colorkey alpha=0");
    CHECK(tex.content_hash == omk4_texture_compute_hash(2u, 2u, tex.rgba), "TGA hash matches");
    omk4_texture_free(&tex);

    /* Config round-trip */
    Omk4Config c1, c2;
    omk4_config_set_defaults(&c1);
    const Omk4PlayConfig usual = c1.play;
    CHECK(usual.original && !usual.arcade_effects && !usual.lost_arenas && !usual.gold_graphics && !usual.gold_fighters && !usual.gold_arenas && !usual.gold_disc[0] &&
          !usual.prototype_graphics && !usual.prototype[0],
          "cfg: nothing new unless somebody asks for it");
    Omk4PlayConfig *play = &c1.play;
    bool *switches[] = {&play->original, &play->versus_screen, &play->blood, &play->easy_fatalities, &play->light_sourcing, &play->wide_screen,
                        &play->arcade_effects, &play->lost_arenas, &play->gold_graphics, &play->gold_fighters, &play->gold_arenas,
                        &play->cyborg_oil, &play->prototype_graphics};
    for (size_t i = 0; i < sizeof switches / sizeof *switches; i++) *switches[i] = !*switches[i];
    play->continues = 7u;
    snprintf(play->gold_disc, sizeof(play->gold_disc), "/tmp/my disc.gdi");
    snprintf(play->prototype, sizeof(play->prototype), "/tmp/my prototype/MK4S4FL.elf");
    c1.video.mode = OMK4_VIDEO_CLASSIC_4_3;
    c1.video.width = 2560u;
    c1.video.height = 1440u;
    c1.video.integer_scale = true;
    c1.video.vsync_mode = OMK4_VSYNC_ADAPTIVE;
    c1.video.msaa_samples = 8u;
    c1.video.fxaa = false;
    c1.video.anisotropy = 16u;
    c1.video.render_scale_pct = 150u;
    c1.video.bloom = false;
    c1.video.sharpen_pct = 65u;
    c1.video.enhanced_lighting = false;
    c1.video.texture_upscale = false;
    c1.video.low_latency_sync = false;
    c1.video.dump_textures = true;
    snprintf(c1.video.texture_pack_dir, sizeof(c1.video.texture_pack_dir), "/tmp/my_texpack");
    c1.audio.music_volume = 42u;
    c1.bindings[0].key_scancode[OMK4_ACT_HP] = 99;
    c1.net.input_delay = 3u;
    c1.net.max_rollback = 10u;

    char cfg_path[OMK4_MAX_PATH];
    snprintf(cfg_path, sizeof(cfg_path), "%s/omk4_test_config.cfg", get_tmp_dir());
    CHECK(omk4_config_save(&c1, cfg_path) == OMK4_OK, "config save");
    CHECK(omk4_config_load(&c2, cfg_path) == OMK4_OK, "config load");
    CHECK(c2.video.mode == OMK4_VIDEO_CLASSIC_4_3, "cfg mode");
    CHECK(c2.video.width == 2560u && c2.video.height == 1440u, "cfg dims");
    CHECK(c2.video.integer_scale && c2.video.dump_textures, "cfg flags");
    CHECK(c2.video.vsync_mode == OMK4_VSYNC_ADAPTIVE && c2.video.msaa_samples == 8u &&
          !c2.video.fxaa && c2.video.anisotropy == 16u && c2.video.render_scale_pct == 150u &&
          !c2.video.bloom && c2.video.sharpen_pct == 65u && !c2.video.enhanced_lighting &&
          !c2.video.texture_upscale && !c2.video.low_latency_sync,
          "cfg RTX/graphics settings round-trip");
    CHECK(strcmp(c2.video.texture_pack_dir, "/tmp/my_texpack") == 0, "cfg texpack");
    CHECK(c2.audio.music_volume == 42u, "cfg music vol");
    CHECK(c2.bindings[0].key_scancode[OMK4_ACT_HP] == 99, "cfg p1 key");
    CHECK(c2.net.input_delay == 3u && c2.net.max_rollback == 10u, "cfg net");
    CHECK(c2.play.original != usual.original && c2.play.versus_screen != usual.versus_screen && c2.play.blood != usual.blood &&
          c2.play.easy_fatalities != usual.easy_fatalities && c2.play.light_sourcing != usual.light_sourcing &&
          c2.play.wide_screen != usual.wide_screen && c2.play.arcade_effects != usual.arcade_effects && c2.play.lost_arenas != usual.lost_arenas &&
          c2.play.gold_graphics != usual.gold_graphics && c2.play.gold_fighters != usual.gold_fighters &&
          c2.play.gold_arenas != usual.gold_arenas && c2.play.cyborg_oil != usual.cyborg_oil &&
          c2.play.prototype_graphics != usual.prototype_graphics,
          "cfg switches of the 1998 game");
    CHECK(c2.play.continues == 7u && strcmp(c2.play.gold_disc, "/tmp/my disc.gdi") == 0 &&
          strcmp(c2.play.prototype, "/tmp/my prototype/MK4S4FL.elf") == 0, "cfg of the 1998 game");

    /* Synthetic CUE/BIN Red Book PCM streaming + loop test */
    char cd_dir[512];
    snprintf(cd_dir, sizeof(cd_dir), "%s/omk4_test_cd", get_tmp_dir());
    (void)MKDIR_ONE(cd_dir);
    char bin_path[OMK4_MAX_PATH], cue_path[OMK4_MAX_PATH];
    snprintf(bin_path, sizeof(bin_path), "%s/track02.bin", cd_dir);
    snprintf(cue_path, sizeof(cue_path), "%s/disc.cue", cd_dir);

    /* 2 sectors pregap (00:00:02 = 4704 B) + 1 sector audio (2352 B = 588 stereo frames) */
    FILE *bfp = fopen(bin_path, "wb");
    if (bfp != NULL) {
        uint8_t zero[OMK4_CD_SECTOR_BYTES];
        memset(zero, 0, sizeof(zero));
        fwrite(zero, 1u, sizeof(zero), bfp);
        fwrite(zero, 1u, sizeof(zero), bfp);
        uint8_t sec[OMK4_CD_SECTOR_BYTES];
        for (uint32_t i = 0u; i < 588u; ++i) {
            write_u16_le(sec + i * 4u + 0u, (uint16_t)(int16_t)(1000 + (int)i));
            write_u16_le(sec + i * 4u + 2u, (uint16_t)(int16_t)(-1000 - (int)i));
        }
        fwrite(sec, 1u, sizeof(sec), bfp);
        fclose(bfp);
    }
    FILE *cfp = fopen(cue_path, "wb");
    if (cfp != NULL) {
        fprintf(cfp, "FILE \"track02.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 00 00:00:00\n    INDEX 01 00:00:02\n");
        fclose(cfp);
    }

    Omk4CdMusic cd;
    CHECK(omk4_cdmusic_init(&cd, cd_dir, cue_path) == OMK4_OK, "cdmusic init synthetic CUE");
    CHECK(omk4_cdmusic_track_count(&cd) == 1u, "synthetic CUE track count");
    CHECK(omk4_cdmusic_open_track(&cd, 2u, true) == OMK4_OK, "open synthetic track 2");
    int16_t pcm_buf[700 * 2];
    size_t got = omk4_cdmusic_read_pcm(&cd, pcm_buf, 700u);
    CHECK(got == 700u, "looping read wrapped past 588 frames");
    CHECK(pcm_buf[0] == 1000 && pcm_buf[1] == -1000, "first frame after INDEX 01 pregap");
    CHECK(pcm_buf[588 * 2] == 1000 && pcm_buf[588 * 2 + 1] == -1000, "wrapped frame 588 == frame 0");
    omk4_cdmusic_shutdown(&cd);
}

/* ---------------------------------------------------------------------------
 * 5. Real MK4 CD / GOG Asset Verification Tests (skipped cleanly if absent)
 * --------------------------------------------------------------------------- */
static bool locate_real_data_dir(char *out_dir, size_t cap)
{
    if (omk4_fsys_discover_data_dir(NULL, out_dir, cap) == OMK4_OK) {
        return true;
    }
    const char *local_fallback = "/mnt/e/OpenMK4-work/install";
    if (omk4_fsys_discover_data_dir(local_fallback, out_dir, cap) == OMK4_OK) {
        return true;
    }
    return false;
}

static void test_real_cd_assets(void)
{
    char data_dir[OMK4_MAX_PATH];
    if (!locate_real_data_dir(data_dir, sizeof(data_dir))) {
        printf("[skip] real MK4 data dir not present; skipping game-file tests\n");
        return;
    }
    printf("[test] real_cd_assets (%s)\n", data_dir);

    /* A. FILESYS.DAT */
    Omk4FsysArchive arc;
    CHECK(omk4_fsys_open(&arc, data_dir) == OMK4_OK, "open real FILESYS.DAT");
    CHECK(omk4_fsys_entry_count(&arc) == 799u, "CD FILESYS.DAT has 799 entries");
    CHECK(omk4_fsys_entry_at(&arc, 0u)->hash == 0x2da2df95u, "entry 0 AP0 hash");
    CHECK(omk4_fsys_entry_at(&arc, 1u)->hash == 0x2da3df95u, "entry 1 AP1 hash");

    /* B. menu.tga */
    Omk4Texture menu_tex;
    const Omk4UiManifest *ui = omk4_ui_manifest();
    CHECK(omk4_tga_load_from_fsys(&arc, ui->menu_tga, true, &menu_tex) == OMK4_OK, "load real menu.tga");
    CHECK(menu_tex.width == 256u && menu_tex.height == 256u, "menu.tga is 256x256");
    CHECK(menu_tex.content_hash != 0u, "menu.tga content hash non-zero");
    omk4_texture_free(&menu_tex);

    /* C. All 674 ESF sounds inside FILESYS.DAT + bit-for-bit cross-check vs tools/ecm.py */
    static const struct {
        uint32_t sid;
        uint16_t bits;
        uint32_t rate;
        uint16_t ch;
        size_t   len;
        uint64_t fnv64;
    } k_esf_refs[5] = {
        {   21u,  8u, 11025u, 1u,   4719u, UINT64_C(0xfa2bc4bc4a225e98) },
        {  101u,  8u, 11025u, 2u,  22589u, UINT64_C(0x6d1941c9fe037564) },
        {  159u, 16u, 22050u, 1u, 112440u, UINT64_C(0x68724a322cd01ad0) },
        { 2003u, 16u, 22050u, 2u,  92224u, UINT64_C(0xd2d0543902647cfe) },
        { 2072u, 16u, 11025u, 1u,  86272u, UINT64_C(0xd3af1d2662412347) }
    };
    for (size_t i = 0u; i < 5u; ++i) {
        uint8_t *raw = NULL;
        size_t raw_sz = 0u;
        CHECK(omk4_fsys_read_sound(&arc, k_esf_refs[i].sid, &raw, &raw_sz) == OMK4_OK, "read ref ESF");
        if (raw != NULL) {
            Omk4EsfHeader eh;
            uint8_t *dec = NULL;
            size_t dec_sz = 0u;
            CHECK(omk4_esf_decode_raw(raw, raw_sz, &eh, &dec, &dec_sz) == OMK4_OK, "decode ref ESF raw");
            if (dec != NULL) {
                CHECK(eh.bits == k_esf_refs[i].bits && eh.sample_rate == k_esf_refs[i].rate
                      && eh.channels == k_esf_refs[i].ch && dec_sz == k_esf_refs[i].len,
                      "ref ESF metadata matches tools/ecm.py");
                CHECK(omk4_fnv1a64(dec, dec_sz) == k_esf_refs[i].fnv64,
                      "ref ESF PCM matches tools/ecm.py bit-for-bit");
                free(dec);
            }
            free(raw);
        }
    }

    uint32_t esf_ok = 0u;
    uint32_t esf_fail = 0u;
    for (uint32_t sid = 0u; sid <= 3000u; ++sid) {
        char path[128];
        snprintf(path, sizeof(path), "%spcmk%04u.esf", OMK4_FSYS_PREFIX_SOUND, sid);
        if (omk4_fsys_find_path(&arc, path) < 0) {
            continue;
        }
        Omk4PcmBuffer pcm;
        if (omk4_esf_load_from_fsys(&arc, sid, &pcm) == OMK4_OK && pcm.frame_count > 0u) {
            ++esf_ok;
            omk4_pcm_free(&pcm);
        } else {
            ++esf_fail;
        }
    }
    printf("  ESF decoded: %u ok, %u failed\n", esf_ok, esf_fail);
    CHECK(esf_ok == 674u && esf_fail == 0u, "all 674 CD ESF sounds decode cleanly");

    /* D. Fighter, Stage, and UI Manifests -> Real .GEO decoding */
    uint32_t fcount = 0u;
    const Omk4FighterInfo *fighters = omk4_fighter_table(&fcount);
    CHECK(fcount == OMK4_FIGHTER_COUNT, "fighter table count");
    for (uint32_t i = 0u; i < fcount; ++i) {
        Omk4GeoAsset geo;
        Omk4Result r = omk4_geo_load_from_fsys(&arc, fighters[i].geo_base, &geo);
        CHECK(r == OMK4_OK, "load fighter base .geo");
        CHECK(geo.tex_count >= 1u && geo.has_mesh && geo.submesh_count >= 10u,
              "fighter .geo has textures & skeleton submeshes");
        omk4_geo_free(&geo);

        if (fighters[i].geo_alt != NULL) {
            CHECK(omk4_geo_load_from_fsys(&arc, fighters[i].geo_alt, &geo) == OMK4_OK, "load fighter alt .geo");
            omk4_geo_free(&geo);
        }
        if (fighters[i].geo_third != NULL) {
            CHECK(omk4_geo_load_from_fsys(&arc, fighters[i].geo_third, &geo) == OMK4_OK, "load fighter third .geo");
            omk4_geo_free(&geo);
        }
        if (fighters[i].geo_movelist != NULL) {
            CHECK(omk4_geo_load_from_fsys(&arc, fighters[i].geo_movelist, &geo) == OMK4_OK, "load fighter movelist .geo");
            CHECK(geo.tex_count >= 1u, "movelist has texture");
            omk4_geo_free(&geo);
        }
        if (fighters[i].geo_vs_portrait != NULL) {
            CHECK(omk4_geo_load_from_fsys(&arc, fighters[i].geo_vs_portrait, &geo) == OMK4_OK, "load fighter VS .geo");
            CHECK(geo.tex_count >= 1u, "VS portrait has texture");
            omk4_geo_free(&geo);
        }
    }

    uint32_t scount = 0u;
    const Omk4StageInfo *stages = omk4_stage_table(&scount);
    for (uint32_t i = 0u; i < scount; ++i) {
        Omk4GeoAsset geo;
        CHECK(omk4_geo_load_from_fsys(&arc, stages[i].geo_file, &geo) == OMK4_OK, "load stage .geo");
        CHECK(geo.tex_count >= 1u && geo.has_mesh && geo.submesh_count >= 1u,
              "stage .geo has textures & 3D mesh");
        if (stages[i].id == OMK4_STAGE_TOMB) {
            bool has_floor_64 = false;
            bool has_flame_256 = false;
            for (uint32_t s = 0u; s < geo.submesh_count; ++s) {
                if ((geo.submeshes[s].block_type & 0x0040u) != 0u) has_floor_64 = true;
                if ((geo.submeshes[s].block_type & 0x0100u) != 0u) has_flame_256 = true;
            }
            CHECK(geo.submesh_count >= 40u && has_floor_64 && has_flame_256,
                  "tomb_geo.geo recovers native floor (0x40), pillars & flames (0x100)");
        } else if (stages[i].id == OMK4_STAGE_THE_SKULL) {
            CHECK(geo.submesh_count >= 25u,
                  "skull_ge.geo recovers full 3D giant skull cavern & portals");
        }
        omk4_geo_free(&geo);
    }

    /* UI .GEO sprite blocks (type bit 0x0080), counted from the CD archive. */
    {
        static const struct { const char *name; uint32_t meshes; uint32_t sprites; } k_ui[] = {
            { "mk4font_.geo", 0u, 143u },
            { "eurocom_.geo", 0u, 10u },
            { "opt_geo.geo", 0u, 2u },
            { "mode_sel.geo", 2u, 4u },
            { "select_g.geo", 51u, 11u },
            { "MKlogo_g.geo", 19u, 21u },
        };
        for (size_t u = 0u; u < sizeof(k_ui) / sizeof(k_ui[0]); ++u) {
            Omk4GeoAsset geo;
            if (omk4_geo_load_from_fsys(&arc, k_ui[u].name, &geo) != OMK4_OK) {
                CHECK(false, "load UI .geo");
                continue;
            }
            char msg[96];
            snprintf(msg, sizeof(msg), "%s: %u meshes + %u sprites", k_ui[u].name,
                     k_ui[u].meshes, k_ui[u].sprites);
            CHECK(geo.submesh_count == k_ui[u].meshes && geo.sprite_count == k_ui[u].sprites, msg);
            omk4_geo_free(&geo);
        }
    }

    const char *ui_geos[] = {
        ui->mk_logo_geo, ui->midway_logo_geo, ui->eurocom_logo_geo,
        ui->font3d_geo, ui->mk4font_geo, ui->select_geo, ui->mode_sel_geo,
        ui->options_geo, ui->vs_bg_geo, ui->ladder_geo, ui->shared_geo,
        ui->share2_geo, ui->attract_geo, ui->buyin_geo, ui->endings_geo
    };
    for (size_t i = 0u; i < sizeof(ui_geos) / sizeof(ui_geos[0]); ++i) {
        Omk4GeoAsset geo;
        CHECK(omk4_geo_load_from_fsys(&arc, ui_geos[i], &geo) == OMK4_OK, "load UI .geo");
        CHECK(geo.tex_count >= 1u, "UI .geo has >= 1 texture");
        omk4_geo_free(&geo);
    }


    /* E. Real .AP0/.AP1 animation pack (612 clips) */
    Omk4AnimPack anim;
    CHECK(omk4_anim_pack_load(&arc, &anim) == OMK4_OK, "load real AP0/AP1 anim pack");
    CHECK(anim.clip_count == 612u, "612 animation clips");
    uint32_t decoded_frames = 0u;
    for (uint32_t c = 0u; c < anim.clip_count; ++c) {
        const Omk4AnimClipInfo *ci = &anim.clips[c];
        Omk4AnimPose pose;
        CHECK(omk4_anim_decode_frame(&anim, ci->id, 0u, &pose) == OMK4_OK, "decode clip frame 0");
        if (ci->frame_count > 1u) {
            CHECK(omk4_anim_decode_frame(&anim, ci->id, ci->frame_count - 1u, &pose) == OMK4_OK,
                  "decode clip last frame");
        }
        CHECK(isfinite(pose.root_translation.x) && isfinite(pose.root_translation.y),
              "anim root finite");
        decoded_frames += (ci->frame_count > 1u) ? 2u : 1u;
    }
    printf("  AP0/AP1 verified: %u clips, %u boundary frames decoded\n", anim.clip_count, decoded_frames);
    omk4_anim_pack_free(&anim);

    /* F. Real ECM movies (M_MIDWAY.ECM & B_FUJIN.ECM) */
    Omk4EcmMovie mov;
    if (omk4_ecm_open_in_dir(&mov, data_dir, "M_MIDWAY.ECM") == OMK4_OK) {
        CHECK(omk4_ecm_frame_count(&mov) == 152u, "M_MIDWAY 152 frames");
        CHECK(omk4_ecm_group_count(&mov) == 11u, "M_MIDWAY 11 groups");

        uint8_t *edl_blob = NULL;
        size_t edl_sz = 0u;
        CHECK(omk4_ecm_decode_group_edl(&mov, 0u, &edl_blob, &edl_sz) == OMK4_OK, "M_MIDWAY group 0 EDL");
        CHECK(edl_sz == OMK4_ECM_MPC_BLOB_SIZE && memcmp(edl_blob, "MPC", 3u) == 0, "M_MIDWAY MPC blob");
        CHECK(omk4_fnv1a64(edl_blob, edl_sz) == UINT64_C(0x6bdf9cdeb5e32893),
              "M_MIDWAY group 0 EDL matches tools/ecm.py bit-for-bit");
        free(edl_blob);

        int16_t aud0[OMK4_ECM_AUDIO_SAMPLES_PER_GROUP];
        CHECK(omk4_ecm_decode_group_audio(&mov, 0u, aud0) == OMK4_OK, "M_MIDWAY group 0 audio");
        CHECK(omk4_fnv1a64(aud0, sizeof(aud0)) == UINT64_C(0xd27654ebf58bb63e),
              "M_MIDWAY group 0 ADPCM matches tools/ecm.py bit-for-bit");

        uint8_t *frame = (uint8_t *)malloc(OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT * 4u);
        CHECK(frame != NULL, "alloc frame");
        if (frame != NULL) {
            CHECK(omk4_ecm_get_frame_rgba(&mov, 45u, frame) == OMK4_OK, "decode M_MIDWAY frame 45");
            uint64_t luma_sum = 0u;
            for (size_t i = 0u; i < OMK4_ECM_VIDEO_WIDTH * OMK4_ECM_VIDEO_HEIGHT; ++i) {
                luma_sum += frame[i * 4u] + frame[i * 4u + 1u] + frame[i * 4u + 2u];
            }
            printf("  M_MIDWAY frame 45 luma_sum=%llu\n", (unsigned long long)luma_sum);
            CHECK(luma_sum > 100000u, "M_MIDWAY frame 45 has visible non-black imagery");
            free(frame);
        }

        Omk4PcmBuffer apcm;
        CHECK(omk4_ecm_extract_all_audio(&mov, &apcm) == OMK4_OK, "extract M_MIDWAY audio");
        CHECK(apcm.frame_count == 11u * OMK4_ECM_AUDIO_SAMPLES_PER_GROUP, "M_MIDWAY audio frames");
        omk4_pcm_free(&apcm);
        omk4_ecm_close(&mov);
    }

    /* G. Real CD CUE/BIN Red Book audio streaming */
    Omk4CdMusic cd;
    CHECK(omk4_cdmusic_init(&cd, data_dir, NULL) == OMK4_OK, "cdmusic init with auto-cue discovery");
    if (omk4_cdmusic_track_count(&cd) >= 14u) {
        printf("  CD-DA auto-discovered %u tracks (%s)\n", omk4_cdmusic_track_count(&cd), cd.cue_path);
        Omk4CdTrackInfo ti;
        CHECK(omk4_cdmusic_get_track_info(&cd, 2u, &ti) == OMK4_OK, "track 02 exists");
        CHECK(ti.sample_rate == 44100u && ti.channels == 2u, "track 02 is 44.1kHz stereo");
        CHECK(omk4_cdmusic_open_track(&cd, 2u, true) == OMK4_OK, "open real CD track 02");
        CHECK(omk4_cdmusic_seek_frame(&cd, 44100u * 5u) == OMK4_OK, "seek to 5s in track 02");
        int16_t buf[2048 * 2];
        size_t got = omk4_cdmusic_read_pcm(&cd, buf, 2048u);
        CHECK(got == 2048u, "read 2048 Red Book PCM frames");
        int64_t energy = 0;
        for (size_t i = 0u; i < got * 2u; ++i) {
            energy += (buf[i] < 0) ? -(int64_t)buf[i] : (int64_t)buf[i];
        }
        printf("  CD track 02 @5s energy=%lld\n", (long long)energy);
        CHECK(energy > 10000, "CD track 02 has real non-silent audio");
        omk4_cdmusic_close_track(&cd);
    }
    omk4_cdmusic_shutdown(&cd);

    /* H. Real GOG OGG Music streaming (if GOG dir & vorbisfile present) */
    {
        Omk4CdMusic gog_cd;
        if (omk4_cdmusic_init(&gog_cd, "/mnt/e/OpenMK4-work/gog", NULL) == OMK4_OK
            && omk4_cdmusic_track_count(&gog_cd) >= 14u) {
            Omk4Result or_res = omk4_cdmusic_open_track(&gog_cd, 2u, true);
            if (or_res == OMK4_OK) {
                int16_t obuf[1024 * 2];
                size_t ogot = omk4_cdmusic_read_pcm(&gog_cd, obuf, 1024u);
                CHECK(ogot == 1024u, "read 1024 GOG OGG PCM frames");
                printf("  GOG Music/Track02.ogg streamed %lu stereo frames @ %u Hz\n",
                       (unsigned long)ogot, omk4_cdmusic_current_sample_rate(&gog_cd));
                omk4_cdmusic_close_track(&gog_cd);
            }
        }
        omk4_cdmusic_shutdown(&gog_cd);
    }

    /* I. Real-media asset importer probes (CD install, GOG install, CD CUE/BIN) */
    {
        Omk4ImportProbe ip;
        CHECK(omk4_importer_probe(data_dir, &ip) == OMK4_OK && ip.valid,
              "importer probe on active data_dir");
        CHECK(ip.fsys_entry_count > 500u && ip.ecm_count >= 30u,
              "importer probe verified FILESYS entries and ECM count");

        if (omk4_importer_probe("/mnt/e/OpenMK4-work/cd/image/Mortal Kombat 4 (USA).cue", &ip) == OMK4_OK) {
            CHECK(ip.valid && ip.kind == OMK4_SRC_CUE_BIN_IMAGE,
                  "importer probe on real MK4 CD CUE/BIN");
            CHECK(ip.fsys_size == 24099408u && ip.ecm_count == 35u && ip.music_track_count == 14u,
                  "real MK4 CUE/BIN probe exact FILESYS size, 35 ECMs, 14 CD audio tracks");
            printf("  Importer real CD CUE/BIN: %s\n", ip.summary);
        }
        if (omk4_importer_probe("/mnt/e/OpenMK4-work/gog", &ip) == OMK4_OK) {
            CHECK(ip.valid && ip.kind == OMK4_SRC_GOG_INSTALL,
                  "importer probe on real GOG install");
            printf("  Importer real GOG install: %s\n", ip.summary);
        }
    }

    omk4_fsys_close(&arc);
}

static void write_iso_dir_rec(uint8_t *dst, uint32_t *pos,
                              uint32_t lba, uint32_t size,
                              uint8_t flags, const char *name, size_t name_len)
{
    uint32_t rec_len = (uint32_t)(33u + name_len);
    if (rec_len & 1u) rec_len++;
    uint8_t *r = dst + *pos;
    memset(r, 0, rec_len);
    r[0] = (uint8_t)rec_len;
    write_u32_le(r + 2, lba);
    write_u32_le(r + 10, size);
    r[25] = flags;
    r[32] = (uint8_t)name_len;
    memcpy(r + 33, name, name_len);
    *pos += rec_len;
}

static bool test_import_progress_cb(uint32_t done, uint32_t total,
                                    uint64_t bdone, uint64_t btotal,
                                    const char *cur, void *ud)
{
    (void)done;
    (void)total;
    (void)bdone;
    (void)btotal;
    (void)cur;
    uint32_t *calls = (uint32_t *)ud;
    if (calls) (*calls)++;
    return true;
}

static void test_importer_synthetic(void)
{
    printf("[test] importer synthetic (ISO-9660 2048 + CUE/MODE1-2352)\n");

    const char *tmp_base = getenv("TMPDIR");
#if defined(_WIN32)
    if (!tmp_base || !tmp_base[0]) tmp_base = getenv("TEMP");
    if (!tmp_base || !tmp_base[0]) tmp_base = ".";
#else
    if (!tmp_base || !tmp_base[0]) tmp_base = "/tmp";
#endif
    char work_dir[512];
    int wn = snprintf(work_dir, sizeof(work_dir), "%s/omk4_imp_test", tmp_base);
    CHECK(wn > 0 && (size_t)wn < sizeof(work_dir), "format importer work_dir");
    CHECK(omk4_importer_mkdir_p(work_dir) == OMK4_OK, "mkdir importer work_dir");

    /* Build a minimal valid FILESYS.DAT payload (0x3000 header + 16-byte entry) */
    uint8_t fsys_buf[OMK4_FSYS_HEADER_SIZE + 16u];
    memset(fsys_buf, 0, sizeof(fsys_buf));
    write_u32_le(fsys_buf + 0u, omk4_fsys_hash_name("TEST.BIN"));
    write_u32_le(fsys_buf + 4u, OMK4_FSYS_HEADER_SIZE);
    write_u32_le(fsys_buf + 8u, 16u);
    memcpy(fsys_buf + OMK4_FSYS_HEADER_SIZE, "OPENMK4_ISO_TEST", 16u);

    const uint8_t ecm_buf[32] = "MOCK_ECM_MOVIE_PAYLOAD_01234567";

    /* Build 30-sector ISO-9660 image in memory:
     * LBA 16: PVD (root at LBA 18)
     * LBA 18: Root directory containing an MK4.EXE;1 that is not the game's (LBA 29) & DATA/ at LBA 19
     * LBA 19: DATA/ directory containing FILESYS.DAT;1 (LBA 20..26), M_MIDWAY.ECM;1 (LBA 27) & MK4.EXE;1 (LBA 28) */
    const uint8_t exe_buf[16] = "THE GAME'S EXE.";
    const uint32_t total_sectors = 30u;
    uint8_t *iso_mem = (uint8_t *)calloc(total_sectors, 2048u);
    CHECK(iso_mem != NULL, "alloc synthetic ISO");
    if (!iso_mem) return;

    uint8_t *pvd = iso_mem + 16u * 2048u;
    pvd[0] = 1u;
    memcpy(pvd + 1, "CD001\x01", 6u);
    /* Root dir record at PVD+156 */
    pvd[156] = 34u;
    write_u32_le(pvd + 156 + 2, 18u);
    write_u32_le(pvd + 156 + 10, 2048u);
    pvd[156 + 25] = 0x02u;
    pvd[156 + 32] = 1u;
    pvd[156 + 33] = 0u;

    uint8_t *root = iso_mem + 18u * 2048u;
    uint32_t rpos = 0u;
    write_iso_dir_rec(root, &rpos, 18u, 2048u, 0x02u, "\0", 1u);
    write_iso_dir_rec(root, &rpos, 18u, 2048u, 0x02u, "\x01", 1u);
    write_iso_dir_rec(root, &rpos, 29u, (uint32_t)sizeof(exe_buf), 0x00u, "MK4.EXE;1", 9u);
    write_iso_dir_rec(root, &rpos, 19u, 2048u, 0x02u, "DATA", 4u);

    uint8_t *data_dir = iso_mem + 19u * 2048u;
    uint32_t dpos = 0u;
    write_iso_dir_rec(data_dir, &dpos, 19u, 2048u, 0x02u, "\0", 1u);
    write_iso_dir_rec(data_dir, &dpos, 18u, 2048u, 0x02u, "\x01", 1u);
    write_iso_dir_rec(data_dir, &dpos, 20u, (uint32_t)sizeof(fsys_buf), 0x00u, "FILESYS.DAT;1", 13u);
    write_iso_dir_rec(data_dir, &dpos, 27u, (uint32_t)sizeof(ecm_buf), 0x00u, "M_MIDWAY.ECM;1", 14u);
    write_iso_dir_rec(data_dir, &dpos, 28u, (uint32_t)sizeof(exe_buf), 0x00u, "MK4.EXE;1", 9u);

    memcpy(iso_mem + 20u * 2048u, fsys_buf, sizeof(fsys_buf));
    memcpy(iso_mem + 27u * 2048u, ecm_buf, sizeof(ecm_buf));
    memcpy(iso_mem + 28u * 2048u, exe_buf, sizeof(exe_buf));

    /* 1. Write 2048-byte .iso and test probe + import */
    char iso_path[OMK4_MAX_PATH];
    snprintf(iso_path, sizeof(iso_path), "%s/mk4_test.iso", work_dir);
    FILE *fp = fopen(iso_path, "wb");
    CHECK(fp != NULL, "create synthetic .iso");
    if (fp) {
        fwrite(iso_mem, 2048u, total_sectors, fp);
        fclose(fp);
    }

    Omk4ImportProbe pr;
    CHECK(omk4_importer_probe(iso_path, &pr) == OMK4_OK && pr.valid, "probe synthetic .iso");
    CHECK(pr.kind == OMK4_SRC_ISO_IMAGE && pr.sector_size == 2048u && pr.sector_data_offset == 0u,
          "synthetic .iso geometry 2048/0");
    CHECK(pr.fsys_size == sizeof(fsys_buf) && pr.fsys_entry_count == 1u && pr.ecm_count == 1u,
          "synthetic .iso file counts");

    char out_dir1[OMK4_MAX_PATH], got_dir[OMK4_MAX_PATH], got_cue[OMK4_MAX_PATH];
    snprintf(out_dir1, sizeof(out_dir1), "%s/extracted_iso", work_dir);
    uint32_t cb_calls = 0u;
    CHECK(omk4_importer_import(iso_path, out_dir1, test_import_progress_cb, &cb_calls,
                               got_dir, sizeof(got_dir), got_cue, sizeof(got_cue), &pr) == OMK4_OK,
          "import synthetic .iso");
    CHECK(cb_calls >= 2u && strcmp(got_dir, out_dir1) == 0, "iso import progress & output dir");

    Omk4FsysArchive extracted_arc;
    CHECK(omk4_fsys_open(&extracted_arc, got_dir) == OMK4_OK, "open extracted FILESYS.DAT");
    uint8_t *payload = NULL;
    size_t payload_sz = 0u;
    CHECK(omk4_fsys_read_path(&extracted_arc, "TEST.BIN", &payload, &payload_sz) == OMK4_OK,
          "read entry from extracted FILESYS.DAT");
    CHECK(payload != NULL && payload_sz == 16u && memcmp(payload, "OPENMK4_ISO_TEST", 16u) == 0,
          "extracted FILESYS.DAT payload bit-identical");
    free(payload);
    omk4_fsys_close(&extracted_arc);

    char exe_path[OMK4_MAX_PATH];
    uint8_t exe_got[sizeof(exe_buf)] = {0};
    CHECK(omk4_fsys_find_file_ci(got_dir, "MK4.EXE", exe_path, sizeof(exe_path)) == OMK4_OK, "MK4.EXE came along");
    fp = fopen(exe_path, "rb");
    if (fp) {
        CHECK(fread(exe_got, 1u, sizeof(exe_got), fp) == sizeof(exe_got) && memcmp(exe_got, exe_buf, sizeof(exe_buf)) == 0,
              "and it is the one beside FILESYS.DAT");
        fclose(fp);
    }

    /* 2. Write MODE1/2352 Track 01 .bin + dummy Track 02 audio .bin + .cue */
    char bin1_path[OMK4_MAX_PATH], bin2_path[OMK4_MAX_PATH], cue_path[OMK4_MAX_PATH];
    snprintf(bin1_path, sizeof(bin1_path), "%s/mk4_t01.bin", work_dir);
    snprintf(bin2_path, sizeof(bin2_path), "%s/mk4_t02.bin", work_dir);
    snprintf(cue_path, sizeof(cue_path), "%s/mk4_test.cue", work_dir);

    fp = fopen(bin1_path, "wb");
    CHECK(fp != NULL, "create synthetic MODE1/2352 .bin");
    if (fp) {
        uint8_t raw_sec[2352];
        for (uint32_t s = 0u; s < total_sectors; ++s) {
            memset(raw_sec, 0, sizeof(raw_sec));
            raw_sec[15] = 1u; /* MODE 1 */
            memcpy(raw_sec + 16, iso_mem + (size_t)s * 2048u, 2048u);
            fwrite(raw_sec, 1u, sizeof(raw_sec), fp);
        }
        fclose(fp);
    }
    fp = fopen(bin2_path, "wb");
    if (fp) {
        uint8_t dummy_aud[2352 * 4];
        memset(dummy_aud, 0, sizeof(dummy_aud));
        fwrite(dummy_aud, 1u, sizeof(dummy_aud), fp);
        fclose(fp);
    }
    fp = fopen(cue_path, "wb");
    if (fp) {
        fprintf(fp,
                "FILE \"mk4_t01.bin\" BINARY\n"
                "  TRACK 01 MODE1/2352\n"
                "    INDEX 01 00:00:00\n"
                "FILE \"mk4_t02.bin\" BINARY\n"
                "  TRACK 02 AUDIO\n"
                "    INDEX 01 00:00:00\n");
        fclose(fp);
    }

    CHECK(omk4_importer_probe(cue_path, &pr) == OMK4_OK && pr.valid, "probe synthetic .cue");
    CHECK(pr.kind == OMK4_SRC_CUE_BIN_IMAGE && pr.sector_size == 2352u &&
          pr.sector_data_offset == 16u && pr.music_track_count == 1u,
          "synthetic .cue MODE1/2352 + audio track count");

    char out_dir2[OMK4_MAX_PATH];
    snprintf(out_dir2, sizeof(out_dir2), "%s/extracted_cue", work_dir);
    CHECK(omk4_importer_import(cue_path, out_dir2, NULL, NULL,
                               got_dir, sizeof(got_dir), got_cue, sizeof(got_cue), &pr) == OMK4_OK,
          "import synthetic .cue/.bin");
    CHECK(strcmp(got_dir, out_dir2) == 0 && strcmp(got_cue, cue_path) == 0,
          "cue import preserves cue_path for CD-DA audio");

    /* 3. Invalid path returns clean error */
    CHECK(omk4_importer_probe("/nonexistent_openmk4_path_xyz", &pr) != OMK4_OK && !pr.valid,
          "nonexistent path cleanly rejected");

    free(iso_mem);
}

int main(void)
{
    test_fsys_synthetic();
    test_esf_synthetic();
    test_ecm_synthetic();
    test_tga_config_cdmusic_synthetic();
    test_importer_synthetic();
    test_real_cd_assets();

    if (g_failures > 0) {
        fprintf(stderr, "TOTAL FAILURES: %d\n", g_failures);
        return 1;
    }
    printf("ALL OMK4_CORE TESTS PASSED!\n");
    return 0;
}
