/*
 * OpenMK4 - Core shared types, result codes, hashes, and math helpers.
 * Clean-room portable 64-bit C11.
 */
#ifndef OMK4_TYPES_H
#define OMK4_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_MAX_PATH 1024u
#define OMK4_PI       3.14159265358979323846f
#define OMK4_BAM_FULL 4096

typedef enum Omk4Result {
    OMK4_OK              =  0,
    OMK4_ERR_INVALID_ARG = -1,
    OMK4_ERR_IO          = -2,
    OMK4_ERR_NOT_FOUND   = -3,
    OMK4_ERR_FORMAT      = -4,
    OMK4_ERR_NO_MEM      = -5,
    OMK4_ERR_UNSUPPORTED = -6,
    OMK4_ERR_EOF         = -7,
    OMK4_ERR_BOUNDS      = -8
} Omk4Result;

static inline const char *omk4_result_str(Omk4Result r)
{
    switch (r) {
    case OMK4_OK:              return "OK";
    case OMK4_ERR_INVALID_ARG: return "INVALID_ARG";
    case OMK4_ERR_IO:          return "IO_ERROR";
    case OMK4_ERR_NOT_FOUND:   return "NOT_FOUND";
    case OMK4_ERR_FORMAT:      return "FORMAT_ERROR";
    case OMK4_ERR_NO_MEM:      return "OUT_OF_MEMORY";
    case OMK4_ERR_UNSUPPORTED: return "UNSUPPORTED";
    case OMK4_ERR_EOF:         return "EOF";
    case OMK4_ERR_BOUNDS:      return "OUT_OF_BOUNDS";
    default:                   return "UNKNOWN_ERROR";
    }
}

/* 64-bit FNV-1a content hashing (texture packs, deterministic sim hashes). */
#define OMK4_FNV1A_64_OFFSET_BASIS UINT64_C(0xcbf29ce484222325)
#define OMK4_FNV1A_64_PRIME        UINT64_C(0x100000001b3)

static inline uint64_t omk4_fnv1a64_update(uint64_t hash, const void *data, size_t size)
{
    const uint8_t *p = (const uint8_t *)data;
    for (size_t i = 0; i < size; ++i) {
        hash ^= (uint64_t)p[i];
        hash *= OMK4_FNV1A_64_PRIME;
    }
    return hash;
}

static inline uint64_t omk4_fnv1a64(const void *data, size_t size)
{
    return omk4_fnv1a64_update(OMK4_FNV1A_64_OFFSET_BASIS, data, size);
}

/* Portable little-endian unaligned readers. */
static inline uint16_t omk4_read_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static inline int16_t omk4_read_s16_le(const uint8_t *p)
{
    return (int16_t)omk4_read_u16_le(p);
}

static inline uint32_t omk4_read_u32_le(const uint8_t *p)
{
    return ((uint32_t)p[0])
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

static inline int32_t omk4_read_s32_le(const uint8_t *p)
{
    return (int32_t)omk4_read_u32_le(p);
}

/* Basic vector/matrix types shared between core, renderer, and game sim. */
typedef struct Omk4Vec2 {
    float x;
    float y;
} Omk4Vec2;

typedef struct Omk4Vec3 {
    float x;
    float y;
    float z;
} Omk4Vec3;

typedef struct Omk4Vec4 {
    float x;
    float y;
    float z;
    float w;
} Omk4Vec4;

/* Column-major 4x4 matrix (OpenGL convention: m[col * 4 + row]). */
typedef struct Omk4Mat4 {
    float m[16];
} Omk4Mat4;

static inline float omk4_bam_to_rad(int32_t bam)
{
    return ((float)bam) * (2.0f * OMK4_PI / (float)OMK4_BAM_FULL);
}

/* Convert 5-bit channel to 8-bit full range [0..255]. */
static inline uint8_t omk4_5bit_to_8bit(uint32_t v5)
{
    v5 &= 0x1Fu;
    return (uint8_t)((v5 << 3) | (v5 >> 2));
}

#ifdef __cplusplus
}
#endif

#endif /* OMK4_TYPES_H */
