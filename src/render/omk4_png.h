/* Self-contained clean-room C11 PNG encoder/decoder, PPM writer, and
 * deterministic 64-bit FNV-1a texture content hashing for OpenMK4 screenshots
 * and hash-based texture packs. Zero external library dependencies (works on
 * Linux, Windows MinGW/MSVC, and macOS). */
#ifndef OMK4_PNG_H
#define OMK4_PNG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Compute deterministic 64-bit FNV-1a content hash over (width, height, rgba). */
uint64_t omk4_tex_hash_rgba(const uint8_t *rgba,
                            uint32_t width,
                            uint32_t height);

/* Format a 64-bit hash as lowercase 16-char hex + NUL terminator. */
void omk4_tex_hash_to_hex(uint64_t hash, char out_hex[17]);

/* Encode tightly-packed or strided RGBA8888 pixels to a standard PNG buffer
 * (caller must free *out_buf with free()). stride_bytes==0 implies width*4. */
bool omk4_png_encode_rgba(const uint8_t *rgba,
                          uint32_t width,
                          uint32_t height,
                          uint32_t stride_bytes,
                          uint8_t **out_buf,
                          size_t *out_size);

/* Write RGBA8888 image to a PNG file on disk. */
bool omk4_png_write_rgba(const char *path,
                         const uint8_t *rgba,
                         uint32_t width,
                         uint32_t height,
                         uint32_t stride_bytes);

/* Decode PNG bytes (color types 0/2/3/4/6, bit depths 1/2/4/8/16, standard and
 * Adam7 interlaced, RFC 1950/1951 stored/fixed/dynamic DEFLATE) into newly
 * allocated tightly-packed RGBA8888 (*out_rgba, freed with free()). */
bool omk4_png_decode_rgba(const uint8_t *png_data,
                          size_t png_size,
                          uint8_t **out_rgba,
                          uint32_t *out_width,
                          uint32_t *out_height);

/* Read and decode a PNG file from disk into tightly-packed RGBA8888. */
bool omk4_png_read_rgba(const char *path,
                        uint8_t **out_rgba,
                        uint32_t *out_width,
                        uint32_t *out_height);

/* Write binary P6 PPM image from RGBA8888 pixels (drops alpha). */
bool omk4_ppm_write_rgba(const char *path,
                         const uint8_t *rgba,
                         uint32_t width,
                         uint32_t height,
                         uint32_t stride_bytes);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_PNG_H */
