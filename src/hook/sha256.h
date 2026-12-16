/* Minimal SHA-256 (FIPS 180-4), written for OpenMK4's hook gate.
 * One-shot: hash a whole file from disk, streaming in chunks. */
#ifndef OMK4_SHA256_H
#define OMK4_SHA256_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t state[8];
    uint64_t total_len;
    uint8_t block[64];
    size_t block_len;
} omk4_sha256_ctx;

void omk4_sha256_init(omk4_sha256_ctx *ctx);
void omk4_sha256_update(omk4_sha256_ctx *ctx, const uint8_t *data, size_t len);
void omk4_sha256_final(omk4_sha256_ctx *ctx, uint8_t digest[32]);

/* Hash a file by path. Returns 1 on success, 0 on any I/O error. */
int omk4_sha256_file(const char *path, uint8_t digest[32]);

/* Lowercase hex, writes 64 chars + NUL. */
void omk4_sha256_hex(const uint8_t digest[32], char out[65]);

#endif
