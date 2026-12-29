/* The lab: MK4.EXE (the 1998 CD build) running inside a 32-bit Linux process, so that our C++ can be compared with it.
 * docs/port.md says how it is used.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_LAB_H
#define OMK4_LAB_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define WINAPI __attribute__((stdcall))

#define IMAGE_BASE 0x00400000u
#define IMAGE_END  0x00FA0000u
#define TEXT_START 0x00401000u
#define TEXT_END   0x004CFEB4u
#define DATA_START 0x004D3000u
#define DATA_END   0x00F9EE00u
#define DATA_PAGES_END 0x00F9F000u
#define MIRROR     0x10000000u                     /* the program's code once more, this far on, without our jumps */
#define HEAP_START 0x20000000u
#define HEAP_END   0x24000000u
#define PC_STACK   0x50000000u                     /* of the lab, and so of the game */
#define PC_STACK_SIZE (8u << 20)
#define WORD(address) (*(volatile uint32_t *)(uintptr_t)(address))

void fail(const char *format, ...) __attribute__((noreturn, format(printf, 1, 2)));

/* load.c */
extern const char *data_folder;
void load_exe(const char *path);
void run_exe(void) __attribute__((noreturn));
void find_way_out_of_mirror(FILE *calls);          /* from now on the mirror calls the routines at their own addresses */
void hook(uint32_t address, void *function);       /* calls to it go to our function; the mirror has the original */
void code_is_final(void);
void change_mirror(uint32_t address, uint8_t to);  /* one byte of the code in it */

/* win32.c */
void *win32_find(const char *name);
void *windows_state(size_t *bytes);                /* what the stand-ins keep outside of the game's memory */
extern uint64_t clock_us;                          /* the game's time: it only passes when the game asks or sleeps */
extern int (*key_is_down)(int key);
extern void (*picture_shown)(int width, int height, int bits, const void *pixels, const void *header);
void *heap_take(uint32_t bytes);

#ifdef __cplusplus
}
#endif
#endif
