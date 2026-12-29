/*
 * OpenMK4 - Films on the player's disc of Mortal Kombat Gold.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_GOLD_FILM_H
#define OMK4_GOLD_FILM_H

#include "omk4_gold.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { OMK4_GOLD_FILM_WIDTH = 320, OMK4_GOLD_FILM_HEIGHT = 240, OMK4_GOLD_FILM_FPS = 30, OMK4_GOLD_FILM_RATE = 44100,
       OMK4_GOLD_FILM_SAMPLES = OMK4_GOLD_FILM_RATE / OMK4_GOLD_FILM_FPS };
typedef struct Omk4GoldFilm Omk4GoldFilm;

/* The disc has to stay open as long as the film. NULL: there is no such film. */
Omk4GoldFilm *omk4_gold_film_open(Omk4GoldDisc *disc, const char *name);
/* The next picture, 4 bytes a pixel. False: that was all. */
bool omk4_gold_film_picture(Omk4GoldFilm *film, uint8_t *rgba);
/* What is heard during the next one: so many samples for each side, left and right by turns. It may be asked for long before the picture.
 * Behind the end there is silence. */
void omk4_gold_film_sound(Omk4GoldFilm *film, int16_t heard[2 * OMK4_GOLD_FILM_SAMPLES]);
void omk4_gold_film_close(Omk4GoldFilm *film);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_GOLD_FILM_H */
