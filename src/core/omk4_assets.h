/*
 * OpenMK4 - MK4 visual, 3D geometry, skeletal animation, and manifest decoders.
 *
 * Decodes real assets from the player's FILESYS.DAT:
 *   - .TGA textures (uncompressed/RLE, 8/16/24/32-bit -> RGBA8888 + FNV-1a hash)
 *   - .GEO Eurocom geometry+texture containers (RLE-555 atlases + triangle-strip
 *     submeshes with fixed-point vertices, normals, per-triangle UVs & tex pages)
 *   - .AP0/.AP1 animation pack (uncompressed & 11/11/10 bit-packed skeletal clips)
 *   - Authoritative fighter, stage, and UI manifest tables
 *
 * Format notes cross-checked against 1998 US CD FILESYS.DAT / MK4.EXE and
 * MIT mk4decomp (see NOTICE).
 */
#ifndef OMK4_ASSETS_H
#define OMK4_ASSETS_H

#include "omk4_fsys.h"
#include "omk4_types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_GEO_MAGIC      UINT32_C(0x76312E30) /* "0.1v" */
#define OMK4_ANIM_MAX_BONES 24u
#define OMK4_ANIM_AP0_HDR   0x200u

/* ---------------------------------------------------------------------------
 * Decoded RGBA8888 texture with deterministic 64-bit hash for texture packs
 * --------------------------------------------------------------------------- */
typedef struct Omk4Texture {
    uint32_t width;
    uint32_t height;
    uint8_t *rgba;          /* width * height * 4 bytes, top-to-bottom RGBA8888 */
    uint64_t content_hash;  /* FNV-1a 64-bit hash of (w, h, rgba) */
    char     debug_name[64];
} Omk4Texture;

/* Compute deterministic texture content hash (matches texture pack filenames). */
uint64_t omk4_texture_compute_hash(uint32_t width, uint32_t height, const uint8_t *rgba);

/* Decode a TGA image buffer (16/24/32-bit raw or RLE, 8-bit paletted/grayscale). */
Omk4Result omk4_tga_decode(const uint8_t *data, size_t size,
                           const char *debug_name, bool colorkey_black,
                           Omk4Texture *out_tex);

Omk4Result omk4_tga_load_from_fsys(const Omk4FsysArchive *arc, const char *dev_path,
                                   bool colorkey_black, Omk4Texture *out_tex);

void omk4_texture_free(Omk4Texture *tex);

/* ---------------------------------------------------------------------------
 * Decoded .GEO 3D geometry + RLE-555 texture atlas container
 * --------------------------------------------------------------------------- */
typedef struct Omk4GeoVertex {
    float    px, py, pz;    /* Model-space position (from int16 fixed-point) */
    float    nx, ny, nz;    /* Unit normal (from int16 normal) */
    float    u, v;          /* Normalized UV in [0..1] */
    uint8_t  r, g, b, a;    /* Vertex color (default opaque white) */
    uint16_t tex_index;     /* Raw per-triangle texture/material index from .geo */
    uint16_t tex_page;      /* Resolved texture index within Omk4GeoAsset.textures */
} Omk4GeoVertex;

typedef struct Omk4GeoSubmesh {
    uint16_t       block_index;
    uint16_t       block_type;        /* 1 = primary mesh, 0 = secondary/variant */
    uint32_t       triangle_count;
    uint32_t       vertex_count;      /* Expanded triangle list: triangle_count * 3 */
    Omk4GeoVertex *vertices;
    Omk4Vec3       bbox_min;
    Omk4Vec3       bbox_max;
    uint16_t       primary_tex_page;
} Omk4GeoSubmesh;

/* 2D sprite block (block type bit 0x0080): a textured quad, drawn in screen /
 * node space by MK4.EXE's BillboardSheetDualEmit (mk4decomp
 * src/engine/billboard_sheet_dual_emit.c). 16-byte record:
 *   +0 u16 type (0x0080 sprite; bit 0x0001 = left half of a two-part sheet,
 *                the next record is its right half; 0x0100/0x0200 = blend)
 *   +2 u8 texture page   +3 u8 group/glyph id
 *   +4 s16 width  +6 s16 height
 *   +8 s16 x0     +10 s16 y0     (top-left offset from the node origin)
 *   Full-screen sheets (eurocom_.geo, opt_geo.geo) are two 200x256 halves at
 *   (-200,-128) and (0,-128): screen sprites live in a 400x256 space centred
 *   on the screen, i.e. x*1.6 and y*1.875 at 640x480 - the same factors as
 *   ProjectVertex's focal lengths (819.2 = 512*1.6, 960 = 512*1.875).
 *   +12 u8 u0 +13 u8 v0 +14 u8 du +15 u8 dv  (texels in the 256x256 page) */
typedef struct Omk4GeoSprite {
    uint16_t block_index;   /* Index in the .GEO block table (shared with meshes) */
    uint16_t type;
    uint8_t  tex_page;
    uint8_t  group;
    int16_t  width;
    int16_t  height;
    int16_t  x0;
    int16_t  y0;
    uint8_t  u0;
    uint8_t  v0;
    uint8_t  du;
    uint8_t  dv;
} Omk4GeoSprite;

typedef struct Omk4GeoAsset {
    char            name[64];
    uint32_t        tex_count;
    Omk4Texture    *textures;
    uint32_t        submesh_count;
    uint32_t        primary_submesh_count; /* Count of submeshes with block_type == 1 */
    Omk4GeoSubmesh *submeshes;
    uint32_t        sprite_count;
    Omk4GeoSprite  *sprites;       /* 2D sprite blocks, in block-table order */
    Omk4Vec3        bbox_min;
    Omk4Vec3        bbox_max;
    bool            has_mesh;
} Omk4GeoAsset;

/* Decode a .GEO asset buffer (textures + all valid mesh blocks). */
Omk4Result omk4_geo_decode(const uint8_t *data, size_t size,
                           const char *debug_name, Omk4GeoAsset *out_geo);

Omk4Result omk4_geo_load_from_fsys(const Omk4FsysArchive *arc, const char *geo_filename,
                                   Omk4GeoAsset *out_geo);

void omk4_geo_free(Omk4GeoAsset *geo);

/* ---------------------------------------------------------------------------
 * .AP0/.AP1 skeletal animation pack (FILESYS.DAT entries 0 & 1)
 * --------------------------------------------------------------------------- */
typedef struct Omk4AnimClipInfo {
    uint16_t id;
    bool     compressed;
    uint16_t size_bytes;
    uint32_t ap1_offset;
    uint16_t frame_count;   /* Exact frame count from CD descriptor table */
    uint16_t node_count;    /* Dword count per frame (usually 18 -> 3 root + 15 bones) */
} Omk4AnimClipInfo;

typedef struct Omk4AnimPack {
    uint32_t          clip_count;
    Omk4AnimClipInfo *clips;
    uint8_t           ap0_header[OMK4_ANIM_AP0_HDR];
    uint8_t          *ap1_data;
    size_t            ap1_size;
} Omk4AnimPack;

typedef struct Omk4AnimPose {
    Omk4Vec3 root_translation;                   /* 3 decoded root scalars */
    Omk4Vec3 bone_euler_rad[OMK4_ANIM_MAX_BONES];/* Per-bone Euler angles (radians) */
    int16_t  bone_bam[OMK4_ANIM_MAX_BONES][3];   /* Per-bone 12-bit BAM angles */
    uint32_t packed_words[OMK4_ANIM_MAX_BONES];  /* Raw 11/11/10 packed bone words */
    uint32_t bone_count;
} Omk4AnimPose;

typedef struct Omk4SkelBoneDef {
    const char *name;
    int8_t      parent;       /* -1 for root pelvis */
    int8_t      submesh_hint; /* Typical fighter .geo primary block index */
    Omk4Vec3    rest_offset;  /* Default rest-pose offset in model units */
} Omk4SkelBoneDef;

Omk4Result omk4_anim_pack_load(const Omk4FsysArchive *arc, Omk4AnimPack *out_pack);
Omk4Result omk4_anim_pack_load_mem(const uint8_t *ap0, size_t ap0_size,
                                   const uint8_t *ap1, size_t ap1_size,
                                   Omk4AnimPack *out_pack);
void omk4_anim_pack_free(Omk4AnimPack *pack);

const Omk4AnimClipInfo *omk4_anim_clip_info(const Omk4AnimPack *pack, uint16_t clip_id);
Omk4Result omk4_anim_decode_frame(const Omk4AnimPack *pack, uint16_t clip_id,
                                  uint32_t frame_index, Omk4AnimPose *out_pose);

/* Standard 15-bone MK4 humanoid fighter hierarchy reference. */
const Omk4SkelBoneDef *omk4_fighter_skeleton_defs(uint32_t *out_count);

/* ---------------------------------------------------------------------------
 * Authoritative MK4 Fighter, Stage, and UI Manifest Tables
 * --------------------------------------------------------------------------- */
typedef enum Omk4FighterId {
    OMK4_FIGHTER_KAI = 0,
    OMK4_FIGHTER_RAIDEN,
    OMK4_FIGHTER_SHINNOK,
    OMK4_FIGHTER_LIU_KANG,
    OMK4_FIGHTER_REPTILE,
    OMK4_FIGHTER_SCORPION,
    OMK4_FIGHTER_JAX,
    OMK4_FIGHTER_REIKO,
    OMK4_FIGHTER_JOHNNY_CAGE,
    OMK4_FIGHTER_JAREK,
    OMK4_FIGHTER_TANYA,
    OMK4_FIGHTER_FUJIN,
    OMK4_FIGHTER_SUB_ZERO,
    OMK4_FIGHTER_QUAN_CHI,
    OMK4_FIGHTER_SONYA,
    OMK4_FIGHTER_GORO,
    OMK4_FIGHTER_NOOB_SAIBOT,
    OMK4_FIGHTER_MEAT,
    OMK4_FIGHTER_COUNT
} Omk4FighterId;

typedef struct Omk4FighterInfo {
    Omk4FighterId id;
    const char   *code;            /* 2-3 char prefix e.g. "sc", "sz", "lk" */
    const char   *display_name;
    const char   *geo_base;        /* Primary character model .geo */
    const char   *geo_alt;         /* Alternate costume .geo (may be NULL) */
    const char   *geo_third;       /* Third/special skin .geo (may be NULL) */
    const char   *geo_movelist;    /* Move list overlay .geo (may be NULL) */
    const char   *geo_vs_portrait; /* Versus portrait .geo (may be NULL) */
    const char   *geo_fatality;    /* Extra fatality mesh .geo (may be NULL) */
    const char   *bio_ecm;         /* Character bio .ECM (may be NULL) */
    const char   *ending_ecm;      /* Character ending .ECM (may be NULL) */
    uint32_t      name_sfx_id;     /* Announcer ESF sound ID (0 if unknown) */
    bool          playable_default;
    bool          is_boss_or_secret;
} Omk4FighterInfo;

typedef enum Omk4StageId {
    OMK4_STAGE_TOMB = 0,
    OMK4_STAGE_PRISON,
    OMK4_STAGE_LIVING_FOREST,
    OMK4_STAGE_WELL_OF_SOULS,
    OMK4_STAGE_ELDER_GODS,
    OMK4_STAGE_GOROS_LAIR,
    OMK4_STAGE_ICE_PIT,
    OMK4_STAGE_SHAOLIN,
    OMK4_STAGE_SNAKE_LAIR,
    OMK4_STAGE_WIND_WORLD,
    OMK4_STAGE_REPTILE_LAIR,
    OMK4_STAGE_SHINNOKS_SPIRE,
    OMK4_STAGE_COUNT
} Omk4StageId;

typedef struct Omk4StageInfo {
    Omk4StageId id;
    const char *code;
    const char *display_name;
    const char *geo_file;
    uint32_t    cd_track;         /* Red Book CD-DA track number (2..15) */
    float       arena_half_width; /* Safe camera/fighter horizontal half-extent */
    float       arena_half_depth; /* Sidestep depth half-extent */
    bool        has_stage_fatality;
} Omk4StageInfo;

typedef struct Omk4UiManifest {
    const char *menu_tga;
    const char *mk_logo_geo;
    const char *midway_logo_geo;
    const char *eurocom_logo_geo;
    const char *font3d_geo;
    const char *mk4font_geo;
    const char *select_geo;
    const char *mode_sel_geo;
    const char *options_geo;
    const char *vs_bg_geo;
    const char *ladder_geo;
    const char *shared_geo;
    const char *share2_geo;
    const char *attract_geo;
    const char *buyin_geo;
    const char *endings_geo;
    const char *midway_ecm;
    const char *euro_ecm;
    const char *intro_ecm;
    const char *komerc_ecm;
} Omk4UiManifest;

const Omk4FighterInfo *omk4_fighter_table(uint32_t *out_count);
const Omk4FighterInfo *omk4_fighter_by_id(Omk4FighterId id);
const Omk4StageInfo   *omk4_stage_table(uint32_t *out_count);
const Omk4StageInfo   *omk4_stage_by_id(Omk4StageId id);
const Omk4UiManifest  *omk4_ui_manifest(void);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_ASSETS_H */
