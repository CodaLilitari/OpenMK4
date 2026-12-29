/* Plays the game with the port alone, as OpenMK4's engine does: in 64 bits, with a memory of its own and nothing of MK4.EXE but its
 * data. It takes the same keys as the lab and writes the same trace, so the two can be compared (docs/port.md).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../src/core/omk4_fsys.h"
#include "../../../src/port/engine.h"
#include "../../../src/port/extras.h"

static void fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    fprintf(stderr, "alone: ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
    exit(1);
}

/* ---- keys: 350-360:31 holds the key 0x31 from frame 350 to 360 --------------------------------------------------------- */

static struct { uint32_t from, to, key; } presses[256];
static int press_count;
static void read_keys(const char *script) {
    while (*script && press_count < 256) {
        int read = 0;
        if (sscanf(script, "%u-%u:%x%n", &presses[press_count].from, &presses[press_count].to, &presses[press_count].key, &read) != 3) fail("what is %s?", script);
        press_count++;
        script += read;
        if (*script == ',') script++;
    }
}
/* The keys the 1998 game comes with, by Windows' numbers. */
static const struct { uint16_t button; uint8_t key[2]; } keys[] = {
    {OMK4_PORT_UP, {0x57, 0x26}}, {OMK4_PORT_DOWN, {0x5A, 0x28}}, {OMK4_PORT_LEFT, {0x41, 0x25}}, {OMK4_PORT_RIGHT, {0x53, 0x27}},
    {OMK4_PORT_HIGH_KICK, {0x55, 0x69}}, {OMK4_PORT_LOW_KICK, {0x4A, 0x66}}, {OMK4_PORT_HIGH_PUNCH, {0x54, 0x67}}, {OMK4_PORT_LOW_PUNCH, {0x47, 0x64}},
    {OMK4_PORT_BLOCK, {0x20, 0x60}}, {OMK4_PORT_KEY_9, {0x42, 0x61}}, {OMK4_PORT_KEY_10, {0x4D, 0x63}}, {OMK4_PORT_RUN, {0x48, 0x65}},
    {OMK4_PORT_START, {0x31, 0x32}}};
static int is_down(uint32_t key, uint32_t frame) {
    for (int i = 0; i < press_count; i++) if (presses[i].key == key && frame >= presses[i].from && frame <= presses[i].to) return 1;
    return 0;
}

/* Words of the game's memory that are kept as they should be: 200-350:53849C=9, as the engine's --port-pokes. */
static void poke(const char *script, uint32_t frame) {
    unsigned from, to, address, value;
    int read = 0;
    for (; script && *script; script += read, script += *script == ',') {
        if (sscanf(script, "%u-%u:%x=%x%n", &from, &to, &address, &value, &read) != 4) fail("what is %s?", script);
        if (frame >= from && frame <= to) omk4_port_set_word(address, value);
    }
}

/* Somebody who presses whatever he likes, for hours: does the game ever ask for something that is not there? */
static uint32_t dice_state;
static uint32_t dice(void) {
    dice_state ^= dice_state << 13;
    dice_state ^= dice_state >> 17;
    return dice_state ^= dice_state << 5;
}
static void press_anything(uint16_t held[2], bool *enter) {
    static uint16_t kept[2];
    static uint32_t left;
    if (!left--) {
        left = dice() % 12;
        for (int player = 0; player < 2; player++) {
            kept[player] = (uint16_t)(dice() & dice() & 0x677F);
            if (dice() % 40 == 0) kept[player] |= OMK4_PORT_START;
            if (dice() % 3 == 0) kept[player] = 0;
        }
    }
    held[0] = kept[0];
    held[1] = kept[1];
    *enter = dice() % 200 == 0;
}

/* ---- what the game asks for ---------------------------------------------------------------------------------------------- */

static Omk4FsysArchive archive;
static uint32_t frame;
static FILE *heard;
static uint8_t *file(void *user, const char *name, size_t *bytes) {
    (void)user;
    uint8_t *data = NULL;
    *bytes = 0;
    return omk4_fsys_read_path(&archive, name, &data, bytes) == OMK4_OK ? data : NULL;
}
static void sound(void *user, uint32_t number, float loud, uint32_t voice) {
    (void)user;
    if (heard) fprintf(heard, "%u\tsound %u\t%.2f\tvoice %u\n", frame, number, loud, voice);
}
static void sound_ends(void *user, uint32_t number) {
    (void)user;
    if (heard && number < 2000) fprintf(heard, "%u\tsound %u ends\n", frame, number);
}
static void voice_ends(void *user, uint32_t voice) {
    (void)user;
    if (heard) fprintf(heard, "%u\tvoice %u ends\n", frame, voice);
}
static void sounds_end(void *user) {
    (void)user;
    if (heard) fprintf(heard, "%u\tall sounds end\n", frame);
}
static void music(void *user, uint32_t track, uint32_t seconds) {
    (void)user;
    if (heard && track) fprintf(heard, "%u\ttrack %u\t%u seconds\n", frame, track, seconds);
}
static bool film(void *user, const char *name, uint32_t first, uint32_t last, bool may_end) {
    (void)user;
    if (heard) fprintf(heard, "%u\tfilm %s\t%u to %u%s\n", frame, name, first, last, may_end ? "" : ", to its end");
    return false;
}
static bool plays_at_random;
static uint32_t pauses;
static void paused(void *user) {
    (void)user;
    pauses++;
    if (plays_at_random) omk4_port_go_on((Omk4PortGoOn)(dice() % 4));
}
static void leaves(void *user) {
    (void)user;
    if (plays_at_random) return;
    fail("the game has ended itself in frame %u", frame);
}
static void fails(void *user, const char *why) {
    (void)user;
    fail("frame %u: %s", frame, why);
}

/* ---- what comes out ------------------------------------------------------------------------------------------------------- */

static FILE *trace;
static void write_fighter(uint32_t object, uint32_t process, uint32_t health) {
    uint32_t o = omk4_port_word(object) << 2, p = omk4_port_word(process) << 2;
    fprintf(trace, "\t%d", (int)omk4_port_word(health));
    if (o) fprintf(trace, "\t%d\t%d\t%d\t%u", (int)omk4_port_word(o + 0x54), (int)omk4_port_word(o + 0x58), (int)omk4_port_word(o + 0x5C), omk4_port_word(o + 0x28));
    else fprintf(trace, "\t0\t0\t0\t0");
    fprintf(trace, "\t%08x", p ? omk4_port_word(p + 8) : 0);
}
static void write_frame(void) {                    /* as tools/port/lab/play.c */
    fprintf(trace, "%u\t%u\t%u\t%u\t%u", omk4_port_word(0x7AD810), omk4_port_word(0x538418), omk4_port_word(0x538698), omk4_port_word(0xAB226C), omk4_port_word(0x541780));
    fprintf(trace, "\t%08x\t%08x\t%08x", omk4_port_word(0x4D30A4), omk4_port_word(0x4D30A8), omk4_port_word(0x4D30B0));
    write_fighter(0x5360D8, 0x535FBC, 0x53865C);
    write_fighter(0x5360DC, 0x535FB8, 0x535EAC);
    fprintf(trace, "\n");
}
static void dump(const char *path) {               /* as the lab's --dump, without its heap */
    FILE *f = fopen(path, "wb");
    if (!f) fail("cannot write %s", path);
    for (uint32_t a = 0x4D3000; a < 0xF9EE00; a += 4) {
        uint32_t word = omk4_port_word(a);
        fwrite(&word, 4, 1, f);
    }
    fclose(f);
}
static uint8_t *whole(const char *path, size_t *bytes) {
    FILE *f = fopen(path, "rb");
    if (!f) fail("cannot read %s", path);
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    rewind(f);
    uint8_t *data = malloc((size_t)size);
    *bytes = fread(data, 1, (size_t)size, f);
    fclose(f);
    return data;
}

int main(int argc, char **argv) {
    const char *game = NULL, *trace_path = NULL, *dump_path = NULL, *pokes = NULL;
    uint32_t stop = 1200, dump_frame = 0, watched = 0, was = 0;
    for (int i = 1; i < argc; i++) {
        const char *value = i + 1 < argc ? argv[i + 1] : NULL;
        if (!value) fail("%s needs something behind it", argv[i]);
        if (!strcmp(argv[i], "--game")) game = value;
        else if (!strcmp(argv[i], "--keys")) read_keys(value);
        else if (!strcmp(argv[i], "--stop")) stop = (uint32_t)strtoul(value, NULL, 10);
        else if (!strcmp(argv[i], "--trace")) trace_path = value;
        else if (!strcmp(argv[i], "--heard")) heard = fopen(value, "w");
        else if (!strcmp(argv[i], "--dump-frame")) dump_frame = (uint32_t)strtoul(value, NULL, 10);
        else if (!strcmp(argv[i], "--dump")) dump_path = value;
        else if (!strcmp(argv[i], "--poke")) pokes = value;
        else if (!strcmp(argv[i], "--with") && !strcmp(value, "arcade")) extras.arcade = 1;
        else if (!strcmp(argv[i], "--with") && !strcmp(value, "skull")) extras.skull = 1;
        else if (!strcmp(argv[i], "--watch")) watched = (uint32_t)strtoul(value, NULL, 16);
        else if (!strcmp(argv[i], "--random")) plays_at_random = true, dice_state = (uint32_t)strtoul(value, NULL, 10) * 2654435761u | 1;
        else fail("what is %s?", argv[i]);
        i++;
    }
    if (!game) fail("--game FOLDER [--keys SCRIPT] [--stop FRAME] [--trace FILE] [--heard FILE] [--dump-frame N --dump FILE] [--poke SCRIPT]"
                    " [--random SEED] [--with arcade] [--with skull]");
    char path[1024];
    snprintf(path, sizeof path, "%s/MK4.EXE", game);
    size_t bytes;
    uint8_t *exe = whole(path, &bytes);
    const char *why;
    if (!omk4_port_load(exe, bytes, &why)) fail("%s", why);
    free(exe);
    if (omk4_fsys_open(&archive, game) != OMK4_OK) fail("cannot open FILESYS.DAT in %s", game);
    if (trace_path) {
        trace = fopen(trace_path, "w");
        fprintf(trace, "frame\tfight_tick\ttimer\tgame_state\tgame_mode\tin_a4\tin_a8\tin_b0\tp1_hp\tp1_x\tp1_y\tp1_z\tp1_anim\tp1_move_fn"
                       "\tp2_hp\tp2_x\tp2_y\tp2_z\tp2_anim\tp2_move_fn\n");
    }
    omk4_port_start(&(Omk4PortHost){.file = file, .sound = sound, .sound_ends = sound_ends, .voice_ends = voice_ends, .sounds_end = sounds_end,
                                    .music = music, .film = film, .pause = paused, .leave = leaves, .fails = fails});
    for (frame = 1; frame <= stop; frame++) {
        uint16_t held[2] = {0, 0};
        for (size_t k = 0; k < sizeof keys / sizeof *keys; k++)
            for (int player = 0; player < 2; player++) if (is_down(keys[k].key[player], frame)) held[player] |= keys[k].button;
        bool enter = is_down(0x0D, frame);
        if (plays_at_random) press_anything(held, &enter);
        poke(pokes, frame);
        omk4_port_frame(held, enter, true);
        if (trace) write_frame();
        if (watched && omk4_port_word(watched) != was) printf("%u: %x\n", frame, was = omk4_port_word(watched));
        if (dump_path && frame == dump_frame) dump(dump_path);
    }
    if (plays_at_random) printf("%u frames, %u pauses\n", stop, pauses);
    if (trace) fclose(trace);
    if (heard) fclose(heard);
    omk4_fsys_close(&archive);
    return 0;
}
