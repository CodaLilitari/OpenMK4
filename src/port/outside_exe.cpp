/* outside.h, for when the port runs inside of MK4.EXE: the original's routines answer.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_APART
#include "outside.h"

#define THEIRS(result, address, ...) ((result (*)(__VA_ARGS__))(uintptr_t)(address))

int32_t outside_file_size(const char *name) { return THEIRS(int32_t, 0x004B1690u, const char *)(name); }
void outside_file_read(const char *name, void *to, int32_t bytes) { THEIRS(void, 0x004B16D0u, const char *, void *, int32_t)(name, to, bytes); }
uint32_t outside_memory(uint32_t bytes) { return THEIRS(uint32_t, 0x004C4140u, uint32_t)(bytes); }

void outside_sound(int32_t number) { THEIRS(void, 0x004BD7C0u, int32_t)(number); }
void outside_sound_ends(uint32_t number) { THEIRS(void, 0x004BD8C0u, uint32_t)(number); }
void outside_voice_ends(uint32_t voice) { THEIRS(void, 0x004C27E0u, int32_t, uint32_t)(-1, voice); }
void outside_sounds_end(void) { THEIRS(void, 0x004BD740u, void)(); }
void outside_banks(uint32_t a, uint32_t b, uint32_t c, uint32_t d) { THEIRS(void, 0x004BD920u, uint32_t, uint32_t, uint32_t, uint32_t)(a, b, c, d); }
int outside_film(uint32_t film, uint32_t may_end) { return THEIRS(int, 0x004BD380u, uint32_t, uint32_t)(film, may_end); }

int outside_key(uint32_t key) { return THEIRS(int, 0x004B4870u, uint32_t)(key); }
void outside_menu(uint32_t which) { THEIRS(void, 0x004B5740u, uint32_t)(which); }
void outside_ends(void) { THEIRS(void, 0x004C35C0u, void)(); }
void outside_fails(uint32_t text) {
    THEIRS(void, 0x004C35D0u, uint32_t)(text);
    for (;;) {}
}

void outside_words(char *to, uint32_t format, uint32_t a, uint32_t b) { THEIRS(int, 0x004C4210u, char *, uint32_t, ...)(to, format, a, b); }
#endif
