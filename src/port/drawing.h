/* What the PC version makes of a scene: a list of triangles on the screen, which are drawn from the farthest to the nearest.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_DRAWING_H
#define OMK4_PORT_DRAWING_H

#include "game.h"

enum { SCREEN_WIDTH = 640, SCREEN_HEIGHT = 480, MOST_TRIANGLES = 3000 };
struct point { int16_t x, y; };
struct triangle {
    struct point corner[3];
    uint8_t texture[3][2];
    uint16_t depth;
    uint16_t colour[3];                            /* five bits each for red, green and blue; all have the first one if not SHADED */
    uint16_t how;
};
static_assert(sizeof(struct triangle) == 28);
/* PAGE: which of sixteen pages of textures, and with MORE_PAGE the one that is sixteen farther on (the original has none).
 * UPRIGHT: a rectangle, from its first corner to its last. FLASHED: how many flashes of the whole picture fall on it (nor has the
 * original these). */
enum { PAGE = 15, SHADED = 0x10, UPRIGHT = 0x20, MIXING = 0x180, WINDING = 0x400, MORE_PAGE = 0x800, FLASHED = 0x3000, FLASHED_ONCE = 0x1000 };

#define the_triangles  (&GLOBAL(struct triangle, 0x00F6F1E0u))
#define triangle_count GLOBAL(int32_t, 0x00F83A08u)
#define nothing_drawn  GLOBAL(uint32_t, 0x007AD80Cu)       /* the game goes on, but this picture will not be seen */
#define DEPTH_ORDER    0x00B0AED0u

/* The corners once more, for screens with more points than 640 by 480: they are not rounded. `away` is how far that is. A texel begins
 * at `u` and `v`, and its middle is half of one farther on. `behind` is how far, too, but always with 256 to each of the game's units. 0 is
 * in front of everything else, and less than that is behind it. */
struct fine { float x, y, away, u, v, behind; };
extern struct fine fine_corners[MOST_TRIANGLES][3];
extern int32_t screen_wider;                       /* points to be seen on each side of the 640, on a wider screen */
#endif
