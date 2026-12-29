/* What the port asks of the program it runs in. In OpenMK4's engine the engine answers. When it runs inside of MK4.EXE, for the
 * comparison or on Windows, outside_exe.cpp hands it on to the original's own routines.
 *
 * A text or a place that is a number is an address in the game's memory.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_OUTSIDE_H
#define OMK4_PORT_OUTSIDE_H

#include <stdint.h>

/* Files, by the names that the game has for them. */
int32_t outside_file_size(const char *name);       /* 0 if there is none */
void outside_file_read(const char *name, void *to, int32_t bytes);
uint32_t outside_memory(uint32_t bytes);           /* never given back */

/* Sounds have numbers, music too. -1 and 0 end all of them, -2 only what speaks (guess). */
void outside_sound(int32_t number);
void outside_sound_ends(uint32_t number);
void outside_voice_ends(uint32_t voice);           /* one that is playing */
void outside_sounds_end(void);
void outside_banks(uint32_t a, uint32_t b, uint32_t c, uint32_t d);                      /* these four are needed now, or -1 */
int  outside_film(uint32_t film, uint32_t may_end);                                       /* comes back when it is over */

/* The window. */
int  outside_key(uint32_t key);                    /* is it down? By Windows' numbers */
enum { PAUSED = 3 };
void outside_menu(uint32_t which);
void outside_ends(void);                           /* the player wants to leave */
[[noreturn]] void outside_fails(uint32_t text);

void outside_words(char *to, uint32_t format, uint32_t a, uint32_t b);                   /* sprintf */
#endif
