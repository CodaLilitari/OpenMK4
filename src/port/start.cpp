/* What the program gets ready before the first frame, as far as the game needs it. This is the PC version's own.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "start.h"
#include "drawing.h"
#include "memory.h"
#include "outside.h"
#include "turns.h"
#include <math.h>
#include <stdlib.h>

/* ---- tables ------------------------------------------------------------------------------------------------------- */

static void cosines_make(void) {
    for (int i = 0; i < 4096; i++) GLOBAL(int32_t, COSINES + 4 * (uint32_t)i) = cut_to_whole(cos(i * 0.001533980786376953) * (1 << 28) + 0.5);
}
PORT(004b4e10) { cosines_make(); }

/* The farther away something is, the fewer depths are told apart. */
static void depths_make(void) {
    for (int z = 0; z < 65536; z++) GLOBAL(uint16_t, DEPTH_ORDER + 2 * (uint32_t)z) = (uint16_t)cut_to_whole(z / (z * 31.0 / 65536 + 1));
}

/* ---- the page of the program's own ---------------------------------------------------------------------------------- */

/* The last page is a picture with the letters of the window's menus and a few plain colours. Lines from one colour to another are
 * drawn into it. */
struct shade { double red, green, blue; };         /* up to 31 */
#define own_pixel(x, y) GLOBAL(uint16_t, UNPACKED_PAGE + 2 * (((uint32_t)(y) & 255) << 8 | ((uint32_t)(x) & 255)))
static uint16_t rounded(const struct shade &s) {
    return (uint16_t)((cut_to_whole(s.red + 0.5) & 31) << 10 | (cut_to_whole(s.green + 0.5) & 31) << 5 | (cut_to_whole(s.blue + 0.5) & 31));
}
static void line(uint32_t x, uint32_t y, int32_t wide, int32_t high, struct shade from, struct shade to) {
    uint32_t end_x = x + (uint32_t)wide, end_y = y + (uint32_t)high;
    for (uint32_t row = 0; row < 3; row++) {       /* around both ends, where there is nothing yet */
        for (uint32_t i = 0; i < 3; i++) if (!own_pixel(x + i - 1, y + row - 1)) own_pixel(x + i - 1, y + row - 1) = rounded(from);
        for (uint32_t i = 0; i < 3; i++) if (!own_pixel(end_x + i - 1, end_y + row - 1)) own_pixel(end_x + i - 1, end_y + row - 1) = rounded(to);
    }
    bool down = wide < 1;
    int32_t length = down ? high : wide;
    const float step[3] = {(float)((to.red - from.red) / length), (float)((to.green - from.green) / length), (float)((to.blue - from.blue) / length)};
    for (; length > 0; length--) {
        uint16_t colour = rounded(from);
        own_pixel(x, y) = colour;
        if (down) own_pixel(x - 1, y) = own_pixel(x + 1, y) = colour;
        else own_pixel(x, y - 1) = own_pixel(x, y + 1) = colour;
        from = {from.red + step[0], from.green + step[1], from.blue + step[2]};
        if (down) y++;
        else x++;
    }
}
static void own_page_make(void) {
    enum { NAME = 0x004F40D0, HEAD = 18, ROW = 512 };
    static uint8_t file[HEAD + 256 * ROW];
    outside_file_read(&GLOBAL(char, NAME), file, sizeof file);
    for (uint32_t row = 0; row < 256; row++) memcpy(&own_pixel(0, 255 - row), file + HEAD + ROW * row, ROW);
    page_put(15, 0, 0, 256, 256);
    for (uint32_t i = 0; i < 32; i++) {            /* from red to a grey, and on to blue */
        double grey = (float)((double)(int32_t)i * 5.0f * 0.2f);
        line(3 * i + 1, 80, 0, 5, {0, 0, 1}, {30, grey, grey});
        line(3 * i + 1, 85, 0, 5, {30, grey, grey}, {0, 0, 1});
    }
    page_put(15, 0, 0, 256, 256);
}

/* ---- animations ------------------------------------------------------------------------------------------------------------ */

/* All of them are in one block, the second of two files. The first one has the codes for unpacking, and says where in the block
 * each animation is: a word with its number and PACKED, and two bytes to go on. */
enum : uint32_t { ANIMATION_BLOCK = 0x005222D8, ANIMATIONS = 0x004FDD6C, STEP_CODES = 0x005220D8, CODE_BYTES = 0x200 };
#define animations_are_here GLOBAL(uint8_t, 0x005222DCu)
static void animations_forget(void) {
    for (uint32_t a = ANIMATIONS; GLOBAL(int32_t, a) != -1; a += 12) GLOBAL(uint32_t, a) = 0;
}
PORT(00401310) { animations_forget(); }
#ifdef OMK4_APART                                  /* or else the original does this, and has another order for its files */
static void animations_read(uint32_t called) {
    enum { FOLDER = 0x004D306C, INDEX_NAME = 0x004D3040, DATA_NAME = 0x004D3060 };
    char name[256];
    outside_words(name, DATA_NAME, FOLDER, called);
    int32_t bytes = outside_file_size(name);
    if (!bytes) return;
    uint32_t data = GLOBAL(uint32_t, ANIMATION_BLOCK) = outside_memory((uint32_t)bytes);
    outside_file_read(name, PLACE(data), bytes);
    outside_words(name, INDEX_NAME, FOLDER, called);
    bytes = outside_file_size(name);
    uint8_t *index = (uint8_t *)malloc((size_t)bytes);
    if (!index || bytes < (int32_t)CODE_BYTES) return;
    outside_file_read(name, index, bytes);
    memcpy(PLACE(STEP_CODES), index, CODE_BYTES);
    animations_forget();
    uint16_t word[2];
    for (const uint8_t *at = index + CODE_BYTES; at + sizeof word <= index + bytes; at += sizeof word) {
        memcpy(word, at, sizeof word);
        if (word[0] == 0xFFFF) break;
        uint32_t *a = &GLOBAL(uint32_t, ANIMATIONS + 12 * (word[0] & 0x7FFFu));
        a[0] = data;
        a[2] = (a[2] & 0xFFFF7FFF) | (word[0] & 0x8000);
        data += word[1];
    }
    free(index);
}
static void animations_wanted(void) {
    if (animations_are_here) return;
    animations_are_here = 1;
    animations_read(0x004D3084u);
    frames_forget();
}

PORT(00401340) { animations_wanted(); }
#endif

/* ---- the start ----------------------------------------------------------------------------------------------------------------- */

void program_starts(void) {
    enum { PAGES = 0x00B40000 };
    the_pages = PAGES;
    six_bits_green = 0;
    cosines_make();
    depths_make();
    own_page_make();
    memory_begin();
    models_forget();
    port_call(0x004049C0u);
    port_call(0x0041FD10u);
    port_call(0x00464820u);
}

/* One frame, which takes a 60th of a second. The players' buttons are in the arcade's words by now. */
void program_goes_on(bool drawn) {
    nothing_drawn = !drawn;
    GLOBAL(uint32_t, 0x007AD810u)++;               /* frames so far */
    if (drawn) triangle_count = 0;
    leftovers_give();
    port_call_with(0x0041FD70u, 0);
    GLOBAL(uint32_t, 0x0054179Cu) = 0;
}
