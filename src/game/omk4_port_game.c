/*
 * OpenMK4 - The 1998 game itself (src/port) on this engine's screen, speakers and buttons, with a menu in its style.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "omk4_port_game.h"

#include "omk4_ecm.h"
#include "omk4_gold.h"
#include "omk4_gold_film.h"
#include "omk4_gold_ours.h"
#include "omk4_lost.h"
#include "omk4_proto.h"
#include "port/engine.h"
#include "port/extras.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { TICKS = 60, SOUND_FILES = 2200, VOICES = 32, MOST_CORNERS = 3000 * 6, MENU_CORNERS = 400 * 6, MOST_LINES = 24, LINE_LENGTH = 48 };
enum { GOLD_FILES = 160, MOST_PIECES = 1400 };
enum { SCREEN_W = 640, SCREEN_H = 480 };
enum { FILM_W = 320, FILM_H = 240 };
_Static_assert(FILM_W == OMK4_ECM_VIDEO_WIDTH && FILM_H == OMK4_ECM_VIDEO_HEIGHT, "a film of the 1998 game");
_Static_assert((int)FILM_W == OMK4_GOLD_FILM_WIDTH && (int)FILM_H == OMK4_GOLD_FILM_HEIGHT, "one of Mortal Kombat Gold's");

typedef enum Menu {
    MENU_NONE, MENU_PAUSED, MENU_OPTIONS, MENU_CONTROLS_1, MENU_CONTROLS_2, MENU_GRAPHICS, MENU_SOUND, MENU_PLAY, MENU_ADDED
} Menu;

typedef struct MenuLine {
    char words[LINE_LENGTH];
    int  item; /* 0: only to be read */
} MenuLine;

/* One of Mortal Kombat Gold's models: its corners and textures are the renderer's, and this says what is where. */
typedef struct GoldModel {
    bool             tried;
    Omk4ScreenModel *shown;
    uint32_t         meshes;
    Omk4GoldMesh    *mesh;
    Omk4GoldRun     *run;
} GoldModel;

struct Omk4PortGame {
    Omk4PortGameParts parts;

    struct { uint32_t file, voice; Omk4VoiceHandle plays; } voice[VOICES];
    uint32_t        next_voice;
    Omk4SoundHandle sound[SOUND_FILES];
    bool            sound_tried[SOUND_FILES];
    uint32_t        track, track_ticks, track_ticks_left;

    Omk4EcmMovie      film;
    Omk4TextureHandle film_picture;
    uint8_t          *film_pixels;

    uint8_t kept[OMK4_PORT_KEPT_BYTES];
    uint32_t ticks;

    Menu     menu, menu_before;
    int      selected;
    int      risen;       /* the menu comes up from below: percent of the way */
    int      glow, glow_step;
    bool     wants_menu;  /* somebody has pressed Esc, and there may be a fight to pause */
    MenuLine line[MOST_LINES];
    int      lines;

    Omk4ScreenVertex corner[MOST_CORNERS + MENU_CORNERS];
    uint32_t         corners;

    Omk4GoldDisc    *gold_disc;
    char             gold_path[OMK4_MAX_PATH]; /* where that is, or where there is none */
    const char      *gold_why;                 /* a sentence, if there is none */
    int              gold_for;                 /* the line of the menu that asked for it */
    GoldModel        gold[GOLD_FILES];
    bool             gold_bank_tried[OMK4_GOLD_BANKS + 1]; /* the last one is that of omk4_gold_ours.h */
    Omk4Proto       *proto;                    /* and the same for the prototype */
    char             proto_path[OMK4_MAX_PATH];
    const char      *proto_why;
    Omk4ScreenPiece  piece[MOST_PIECES];
    uint32_t         pieces;
};

/* ---- sounds and music ---------------------------------------------------------------------------------------------------- */

static void sound_starts(Omk4PortGame *g, uint32_t file, float loud, uint32_t voice)
{
    if (!g->parts.audio || file >= SOUND_FILES) return;
    if (!g->sound_tried[file]) {
        Omk4PcmBuffer pcm;
        memset(&pcm, 0, sizeof pcm);
        g->sound_tried[file] = true;
        if (omk4_esf_load_from_fsys(g->parts.fsys, file, &pcm) == OMK4_OK) {
            g->sound[file] = omk4_audio_register_pcm_buffer(g->parts.audio, &pcm);
            omk4_pcm_free(&pcm);
        }
    }
    if (!g->sound[file]) return;
    Omk4AudioPlayParams how = omk4_audio_default_play_params();
    how.volume = loud;
    uint32_t v = g->next_voice++ % VOICES;
    g->voice[v].file = file;
    g->voice[v].voice = voice;
    g->voice[v].plays = omk4_audio_play_sound(g->parts.audio, g->sound[file], &how);
}
static void voices_stop(Omk4PortGame *g, bool all, uint32_t file, uint32_t voice)
{
    for (int v = 0; v < VOICES; v++) {
        if (!g->voice[v].plays || (!all && g->voice[v].file != file && g->voice[v].voice != voice)) continue;
        omk4_audio_stop_voice(g->parts.audio, g->voice[v].plays);
        g->voice[v].plays = 0;
    }
}
static void on_sound(void *user, uint32_t file, float loud, uint32_t voice) { sound_starts(user, file, loud, voice); }
static void on_sound_ends(void *user, uint32_t file) { voices_stop(user, false, file, 0); }
static void on_voice_ends(void *user, uint32_t voice) { voices_stop(user, false, SOUND_FILES, voice); }
static void on_sounds_end(void *user) { voices_stop(user, true, 0, 0); }

static void on_music(void *user, uint32_t track, uint32_t seconds)
{
    Omk4PortGame *g = user;
    if (!g->parts.audio || (!track && !g->track)) return;
    g->track = track;
    g->track_ticks = g->track_ticks_left = seconds * TICKS;
    if (track) (void)omk4_audio_music_play_track(g->parts.audio, (int)track, true);
    else omk4_audio_music_stop(g->parts.audio);
}
static void music_goes_on(Omk4PortGame *g)
{
    if (!g->track || !g->track_ticks || --g->track_ticks_left) return;
    on_music(g, g->track, g->track_ticks / TICKS);
}

/* ---- files and films -------------------------------------------------------------------------------------------------------- */

static uint8_t *on_file(void *user, const char *name, size_t *bytes) { return omk4_lost_file(((const Omk4PortGame *)user)->parts.fsys, name, bytes); }

static bool somebody_presses(const Omk4PortGame *g)
{
    const uint32_t moves = OMK4_BTN_UP | OMK4_BTN_DOWN | OMK4_BTN_LEFT | OMK4_BTN_RIGHT;
    uint32_t pressed = omk4_input_get_pressed(g->parts.input, 0) | omk4_input_get_pressed(g->parts.input, 1);
    return (pressed & ~moves) || (omk4_input_get_menu_pressed(g->parts.input) & (OMK4_MENU_CONFIRM | OMK4_MENU_CANCEL));
}

/* ---- the Dreamcast game's models --------------------------------------------------------------------------------------------- */

/* A file whose name begins with a star is the prototype's, and all others are on the disc. */
static bool is_protos(const char *name) { return name && *name == '*'; }
static void models_forget(Omk4PortGame *g, bool protos)
{
    for (uint32_t i = 0; i < GOLD_FILES; i++) {
        if (is_protos(omk4_port_gold_file(i)) != protos) continue;
        omk4_renderer_screen_model_free(g->parts.renderer, g->gold[i].shown);
        free(g->gold[i].mesh);
        free(g->gold[i].run);
        memset(&g->gold[i], 0, sizeof g->gold[i]);
    }
}
static void gold_forget(Omk4PortGame *g)
{
    models_forget(g, false);
    memset(g->gold_bank_tried, 0, sizeof g->gold_bank_tried);
    omk4_port_gold(NULL, 0);
    omk4_gold_close(g->gold_disc);
    g->gold_disc = NULL;
}
static int on_gold_mesh(void *user, uint32_t file, uint32_t mesh)
{
    const Omk4PortGame *g = user;
    const GoldModel *model = file < GOLD_FILES ? &g->gold[file] : NULL;
    return model && model->shown && mesh < model->meshes ? model->mesh[mesh].kind : -1;
}
static bool on_gold(void *user, uint32_t file)
{
    Omk4PortGame *g = user;
    const char *name = omk4_port_gold_file(file);
    if (!name || file >= GOLD_FILES || !(is_protos(name) ? g->proto != NULL : g->gold_disc != NULL)) return false;
    GoldModel *to = &g->gold[file];
    if (to->tried) return to->shown != NULL;
    to->tried = true;
    Omk4GoldModel m;
    if (!(is_protos(name) ? omk4_proto_model_read(g->proto, name + 1, &m) : omk4_gold_ours_read(g->gold_disc, name, &m))) return false;
    _Static_assert(sizeof(Omk4GoldCorner) == sizeof(Omk4ScreenCorner), "the disc's corners are the renderer's");
    to->shown = omk4_renderer_screen_model(g->parts.renderer, (const Omk4ScreenCorner *)m.corner, m.corners, m.index, m.indices);
    if (to->shown) {
        for (uint32_t i = 0; i < m.pages; i++)
            omk4_renderer_screen_model_page(g->parts.renderer, to->shown, (int)i, m.page[i].width, m.page[i].height, m.page[i].rgba);
        to->meshes = m.meshes;
        to->mesh = m.mesh;
        to->run = m.run;
        m.mesh = NULL;
        m.run = NULL;
    }
    omk4_gold_model_free(&m);
    return to->shown != NULL;
}
/* What FILESYS.DAT has is played from there. */
static void gold_sound(void *user, uint32_t number, const Omk4PcmBuffer *sound)
{
    enum { ONLY_THERE = 1420 };
    Omk4PortGame *g = user;
    if (number < ONLY_THERE || number >= SOUND_FILES || g->sound[number]) return;
    g->sound_tried[number] = true;
    g->sound[number] = omk4_audio_register_pcm_buffer(g->parts.audio, sound);
}
static void on_gold_bank(void *user, uint32_t bank)
{
    Omk4PortGame *g = user;
    if (!g->parts.audio || !g->gold_disc || bank > OMK4_GOLD_BANKS || g->gold_bank_tried[bank]) return;
    g->gold_bank_tried[bank] = true;
    if (bank == OMK4_GOLD_BANKS) (void)omk4_gold_ours_speech(g->gold_disc, gold_sound, g);
    else (void)omk4_gold_bank_read(g->gold_disc, bank, gold_sound, g);
}
/* The disc that the settings name is opened as soon as its graphics are wanted. */
static void gold_open(Omk4PortGame *g)
{
    const Omk4PlayConfig *play = &g->parts.cfg->play;
    const char *path = play->gold_disc;
    if (!(play->gold_graphics || play->gold_fighters || play->gold_arenas) || !strcmp(path, g->gold_path)) return;
    gold_forget(g);
    snprintf(g->gold_path, sizeof g->gold_path, "%s", path);
    g->gold_disc = omk4_gold_open(path, &g->gold_why);
    if (!g->gold_disc) return;
    size_t bytes;
    const uint8_t *program = omk4_gold_program(g->gold_disc, &bytes);
    omk4_port_gold(program, bytes);
}
bool omk4_port_game_is_gold(const char *path)
{
    Omk4GoldDisc *disc = omk4_gold_open(path, NULL);
    omk4_gold_close(disc);
    return disc != NULL;
}
static bool *gold_switch(Omk4PortGame *g, int item);
bool omk4_port_game_gold(Omk4PortGame *g, const char *path)
{
    if (!g || !path) return false;
    snprintf(g->parts.cfg->play.gold_disc, sizeof g->parts.cfg->play.gold_disc, "%s", path);
    bool *wanted = gold_switch(g, g->gold_for);
    g->gold_for = 0;
    *wanted = true;
    g->gold_path[0] = 0;
    gold_open(g);
    if (!g->gold_disc) *wanted = false;
    omk4_port_game_settings(g);
    g->parts.wishes(g->parts.user, OMK4_WISH_SETTINGS);
    return g->gold_disc != NULL;
}

/* The prototype, in the same way. */
static void proto_forget(Omk4PortGame *g)
{
    models_forget(g, true);
    omk4_port_prototype(NULL, 0);
    omk4_proto_close(g->proto);
    g->proto = NULL;
}
static void proto_open(Omk4PortGame *g)
{
    const Omk4PlayConfig *play = &g->parts.cfg->play;
    if (!play->prototype_graphics || !strcmp(play->prototype, g->proto_path)) return;
    proto_forget(g);
    snprintf(g->proto_path, sizeof g->proto_path, "%s", play->prototype);
    g->proto = omk4_proto_open(play->prototype, &g->proto_why);
    if (!g->proto) return;
    size_t bytes;
    const uint8_t *lists = omk4_proto_lists(g->proto, &bytes);
    omk4_port_prototype(lists, bytes);
}
bool omk4_port_game_is_prototype(const char *path)
{
    Omk4Proto *proto = omk4_proto_open(path, NULL);
    omk4_proto_close(proto);
    return proto != NULL;
}
bool omk4_port_game_prototype(Omk4PortGame *g, const char *path)
{
    if (!g || !path) return false;
    Omk4PlayConfig *play = &g->parts.cfg->play;
    snprintf(play->prototype, sizeof play->prototype, "%s", path);
    play->prototype_graphics = true;
    g->proto_path[0] = 0;
    proto_open(g);
    if (!g->proto) play->prototype_graphics = false;
    omk4_port_game_settings(g);
    g->parts.wishes(g->parts.user, OMK4_WISH_SETTINGS);
    return g->proto != NULL;
}

/* A picture of a film, for so many frames. False: it is over now, because somebody has ended it or leaves. */
static bool film_shows(Omk4PortGame *g, int frames, bool may_end)
{
    (void)omk4_renderer_update_texture_rgba(g->parts.renderer, g->film_picture, g->film_pixels, FILM_W, FILM_H);
    while (frames--) {
        omk4_renderer_begin_frame(g->parts.renderer, 0.0f, 0.0f, 0.0f, 1.0f);
        omk4_renderer_begin_2d(g->parts.renderer, SCREEN_W, SCREEN_H, true);
        omk4_renderer_draw_sprite_2d(g->parts.renderer, g->film_picture, NULL, (Omk4Rect){0.0f, 0.0f, SCREEN_W, SCREEN_H},
                                     OMK4_RGBA(255, 255, 255, 255), false, false, OMK4_BLEND_OPAQUE);
        omk4_renderer_end_2d(g->parts.renderer);
        omk4_renderer_end_frame(g->parts.renderer);
        g->parts.show(g->parts.user);
        if (!g->parts.tick(g->parts.user) || (may_end && somebody_presses(g))) return false;
    }
    return true;
}
/* 15 pictures a second, and the sound comes in seconds. */
static bool on_film(void *user, const char *name, uint32_t first, uint32_t last, bool may_end)
{
    Omk4PortGame *g = user;
    if (!g->parts.films || !g->film_pixels || omk4_ecm_open_in_dir(&g->film, g->parts.data_dir, name) != OMK4_OK) return false;
    static int16_t heard[OMK4_ECM_AUDIO_SAMPLES_PER_GROUP];
    uint32_t count = omk4_ecm_frame_count(&g->film);
    bool goes_on = true;
    if (g->parts.audio) omk4_audio_movie_begin(g->parts.audio, (int)OMK4_ECM_AUDIO_RATE, 1);
    if (last > count) last = count;
    for (uint32_t i = first ? first - 1 : 0, begun = i; i < last && goes_on; i++) {
        uint32_t in_group = i % OMK4_ECM_FRAMES_PER_GROUP;
        if (g->parts.audio && (!in_group || i == begun) &&
            omk4_ecm_decode_group_audio(&g->film, i / OMK4_ECM_FRAMES_PER_GROUP, heard) == OMK4_OK) {
            size_t from = in_group * (size_t)OMK4_ECM_AUDIO_RATE / OMK4_ECM_FPS;
            (void)omk4_audio_movie_push_s16(g->parts.audio, heard + from, OMK4_ECM_AUDIO_SAMPLES_PER_GROUP - from);
        }
        if (omk4_ecm_get_frame_rgba(&g->film, i, g->film_pixels) != OMK4_OK) break;
        goes_on = film_shows(g, TICKS / OMK4_ECM_FPS, may_end);
    }
    if (g->parts.audio) omk4_audio_movie_stop(g->parts.audio);
    omk4_ecm_close(&g->film);
    return !goes_on;
}
/* Mortal Kombat Gold's have 30. The sound for the next AHEAD of them is always given out already, so that it never stops. */
static int on_gold_film(void *user, const char *name, bool may_end)
{
    enum { AHEAD = 8 };
    Omk4PortGame *g = user;
    if (!g->parts.films) return 0;
    Omk4GoldFilm *film = g->film_pixels ? omk4_gold_film_open(g->gold_disc, name) : NULL;
    if (!film) return -1;
    static int16_t heard[OMK4_GOLD_FILM_SAMPLES * 2];
    bool goes_on = true;
    if (g->parts.audio) omk4_audio_movie_begin(g->parts.audio, OMK4_GOLD_FILM_RATE, 2);
    for (int due = AHEAD; goes_on && omk4_gold_film_picture(film, g->film_pixels); due = 1) {
        for (; g->parts.audio && due; due--) {
            omk4_gold_film_sound(film, heard);
            (void)omk4_audio_movie_push_s16(g->parts.audio, heard, OMK4_GOLD_FILM_SAMPLES);
        }
        goes_on = film_shows(g, TICKS / OMK4_GOLD_FILM_FPS, may_end);
    }
    if (g->parts.audio) omk4_audio_movie_stop(g->parts.audio);
    omk4_gold_film_close(film);
    return !goes_on;
}

/* ---- the menu ----------------------------------------------------------------------------------------------------------------- */

static void menu_opens(Omk4PortGame *g, Menu menu)
{
    if (!g->menu) {
        g->risen = 0;
        sound_starts(g, 74, 1.0f, 0);
    }
    g->menu_before = g->menu;
    g->menu = menu;
    g->selected = -1;
    if (!menu) omk4_port_wait_for_release();
}
static void on_pause(void *user) { menu_opens(user, MENU_PAUSED); }

enum { /* items */
    TEXT, GO_ON, MOVES, AGAIN, QUIT, OPTIONS, CONTROLS_1, CONTROLS_2, GRAPHICS, SOUND, PLAY, ADDED, FILES, LEAVE, BACK,
    LOOK, LIGHTING, WIDE_SCREEN, FULL_SCREEN, MORE_GRAPHICS, SOUND_VOLUME, MUSIC_VOLUME, SOUND_ON, CONTINUES, DIFFICULTY, ROUNDS, VERSUS, BLOOD, FATALITIES,
    ARCADE, LOST, GOLD, FIGHTERS, CYBORGS, GOLD_ARENAS, PROTOTYPE, GOLD_DISC, DEFAULT_KEYS, FIRST_KEY
};
/* What needs the Dreamcast disc. If nobody has said what for, it is the graphics. */
static bool *gold_switch(Omk4PortGame *g, int item)
{
    Omk4PlayConfig *play = &g->parts.cfg->play;
    return item == FIGHTERS ? &play->gold_fighters : item == GOLD_ARENAS ? &play->gold_arenas : &play->gold_graphics;
}
static const char *on_off(bool on) { return on ? "ON" : "OFF"; }

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static void add(Omk4PortGame *g, int item, const char *format, ...);
#include <stdarg.h>
static void add(Omk4PortGame *g, int item, const char *format, ...)
{
    if (g->lines >= MOST_LINES) return;
    va_list args;
    va_start(args, format);
    vsnprintf(g->line[g->lines].words, LINE_LENGTH, format, args);
    va_end(args);
    g->line[g->lines++].item = item;
}

static const struct { Omk4ActionSlot slot; const char *name; } keys[] = {
    {OMK4_ACTION_UP, "UP"}, {OMK4_ACTION_DOWN, "DOWN"}, {OMK4_ACTION_LEFT, "LEFT"}, {OMK4_ACTION_RIGHT, "RIGHT"},
    {OMK4_ACTION_HK, "HIGH KICK"}, {OMK4_ACTION_LK, "LOW KICK"}, {OMK4_ACTION_HP, "HIGH PUNCH"}, {OMK4_ACTION_LP, "LOW PUNCH"},
    {OMK4_ACTION_BLK, "BLOCK"}, {OMK4_ACTION_SIDESTEP_UP, "STEP IN"}, {OMK4_ACTION_SIDESTEP_DOWN, "STEP OUT"}, {OMK4_ACTION_RUN, "RUN"},
    {OMK4_ACTION_START, "START"}};
enum { KEY_COUNT = sizeof keys / sizeof *keys };

/* The name of a key and that of the pad's button, out of "key=W;key2=;mouse=0;pad=dpup;axis=-1:0". */
static void part_of(const char *binding, const char *part, char *to, size_t room)
{
    const char *at = strstr(binding, part);
    size_t length = 0;
    if (at) for (at += strlen(part); at[length] && at[length] != ';' && length + 1 < room; length++)
        to[length] = (char)(at[length] >= 'a' && at[length] <= 'z' ? at[length] - 32 : at[length]);
    to[length] = 0;
}
static const char *short_name(const char *button)
{
    static const char *const names[][2] = {
        {"DPUP", "UP"}, {"DPDOWN", "DOWN"}, {"DPLEFT", "LEFT"}, {"DPRIGHT", "RIGHT"}, {"LEFTSHOULDER", "L1"}, {"RIGHTSHOULDER", "R1"},
        {"LEFTSTICK", "L3"}, {"RIGHTSTICK", "R3"}, {"MISC1", "EXTRA"}, {"PADDLE1", "PADDLE 1"}, {"PADDLE2", "PADDLE 2"}, {"PADDLE3", "PADDLE 3"},
        {"PADDLE4", "PADDLE 4"}};
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (!strcmp(button, names[i][0])) return names[i][1];
    return button;
}
static void controls_lines(Omk4PortGame *g, int player)
{
    int asked_player = -1;
    Omk4ActionSlot asked = OMK4_ACTION_UP;
    bool asks = omk4_input_is_rebinding(g->parts.input, &asked_player, &asked);
    add(g, TEXT, "PLAYER %d", player + 1);
    add(g, TEXT, "%10s  %-9s %-8s", "", "KEY", "PAD");
    for (int i = 0; i < KEY_COUNT; i++) {
        Omk4ActionBinding b;
        char all[160], key[20], pad[16];
        if (!omk4_input_get_binding(g->parts.input, player, keys[i].slot, &b)) continue;
        omk4_input_format_binding(&b, all, sizeof all);
        part_of(all, "key=", key, sizeof key);
        part_of(all, "pad=", pad, sizeof pad);
        if (asks && asked_player == player && asked == keys[i].slot) add(g, FIRST_KEY + i, "%10s  %-18s", keys[i].name, "PRESS KEY!");
        else add(g, FIRST_KEY + i, "%10s  %-9.9s %-8.8s", keys[i].name, key, short_name(pad));
    }
    add(g, TEXT, "%s", "");
    add(g, DEFAULT_KEYS, "RESET DEFAULTS");
    add(g, BACK, "GO BACK");
}

/* What there is to say about the line that is chosen, in lines that fit. There are always as many, so that the menu keeps its size. */
static void explain(Omk4PortGame *g, int item)
{
    enum { WIDEST = 34, LINES = 5 };
    const Omk4PlayConfig *play = &g->parts.cfg->play;
    const bool needs_disc = item == GOLD || item == FIGHTERS || item == GOLD_ARENAS || item == GOLD_DISC;
    const char *words = "";
    if (needs_disc && !g->gold_disc)
        words = g->gold_path[0] && g->gold_why ? g->gold_why : "CHOOSE YOUR OWN COPY OF MORTAL KOMBAT GOLD (US), A .CHD OR .GDI IMAGE.";
    else if (item == PROTOTYPE && !g->proto && g->proto_path[0] && g->proto_why) words = g->proto_why;
    else if (item == FIGHTERS && omk4_port_is_paused() && play->gold_fighters != omk4_port_roster())
        words = "THEY COME AND GO IN THE MAIN MENU, NOT IN A MATCH.";
    else switch (item) {
    case ARCADE: words = "THE ARCADE MACHINE SHOWED MORE. SOME OF IT FLASHES BRIGHTLY."; break;
    case LOST: words = "THE SKULL, THE CLIFF AND HELL ARE IN THE GAME'S FILES, BUT IN 1998 NOBODY COULD GO THERE."; break;
    case GOLD: words = "FIGHTERS, WEAPONS AND ARENAS LOOK AS THEY DO ON YOUR DISC OF MORTAL KOMBAT GOLD."; break;
    case FIGHTERS: words = "SIX COME FROM YOUR DISC OF MORTAL KOMBAT GOLD. SMOKE, CYBER SUB-ZERO AND THE MEAT COSTUME ARE OUR OWN."; break;
    case CYBORGS: words = "WHAT CYRAX, SEKTOR, SMOKE AND CYBER SUB-ZERO BLEED."; break;
    case GOLD_ARENAS: words = "THE CHURCH, NETHEREALM, THE SOUL CHAMBER AND THE LADDER, FROM YOUR DISC OF MORTAL KOMBAT GOLD."; break;
    case PROTOTYPE: words = "FINER ARENAS, FROM YOUR COPY OF A PROTOTYPE OF THIS GAME FOR THE DREAMCAST (OCTOBER 1998). ITS PROGRAM IS MK4S4FL.ELF."; break;
    case GOLD_DISC: words = "MORTAL KOMBAT GOLD (US), A .CHD OR .GDI IMAGE. YOU CAN CHOOSE ANOTHER ONE."; break;
    default: break;
    }
    for (int i = 0; i < LINES; i++) {
        char line[WIDEST + 1];
        int length = (int)strlen(words);
        if (length > WIDEST) for (length = WIDEST; length > 1 && words[length] != ' '; length--) {}
        const int before = (WIDEST - length) / 2;
        memset(line, ' ', WIDEST);
        for (int at = 0; at < length; at++) line[before + at] = (char)(words[at] >= 'a' && words[at] <= 'z' ? words[at] - 32 : words[at]);
        line[WIDEST] = 0;
        add(g, TEXT, "%s", line);
        words += length;
        while (*words == ' ') words++;
    }
}

static void menu_lines(Omk4PortGame *g)
{
    static const char *const levels[] = {"VERY EASY", "EASY", "MEDIUM", "HARD", "VERY HARD", "ULTIMATE"};
    static const char *const looks[] = {"SOFTWARE", "3DFX CARD", "ENHANCED"};
    const Omk4Config *cfg = g->parts.cfg;
    g->lines = 0;
    switch (g->menu) {
    case MENU_NONE: return;
    case MENU_PAUSED:
        add(g, TEXT, "PAUSED");
        add(g, TEXT, "%s", "");
        add(g, GO_ON, "CONTINUE MATCH");
        add(g, MOVES, "MOVES LIST");
        add(g, AGAIN, "RESTART MATCH");
        add(g, OPTIONS, "OPTIONS");
        add(g, QUIT, "QUIT MATCH");
        break;
    case MENU_OPTIONS:
        add(g, TEXT, "OPTIONS MENU");
        add(g, TEXT, "%s", "");
        add(g, CONTROLS_1, "CONTROLS, PLAYER 1");
        add(g, CONTROLS_2, "CONTROLS, PLAYER 2");
        add(g, GRAPHICS, "GRAPHICS");
        add(g, SOUND, "SOUND");
        add(g, PLAY, "GAME PLAY");
        add(g, ADDED, "NEW IN OPENMK4");
        add(g, FILES, "GAME FILES");
        add(g, TEXT, "%s", "");
        add(g, BACK, "EXIT OPTIONS");
        add(g, LEAVE, "EXIT GAME");
        break;
    case MENU_CONTROLS_1: controls_lines(g, 0); break;
    case MENU_CONTROLS_2: controls_lines(g, 1); break;
    case MENU_GRAPHICS:
        add(g, TEXT, "GRAPHICS");
        add(g, TEXT, "%s", "");
        add(g, LOOK, "LOOK        : %-10s", looks[omk4_renderer_get_mode(g->parts.renderer) % 3]);
        add(g, LIGHTING, "LIGHTING    : %-10s", on_off(cfg->play.light_sourcing));
        add(g, WIDE_SCREEN, "WIDE SCREEN : %-10s", on_off(cfg->play.wide_screen));
        add(g, FULL_SCREEN, "FULL SCREEN : %-10s", on_off(cfg->video.fullscreen));
        add(g, MORE_GRAPHICS, "MORE...");
        add(g, TEXT, "%s", "");
        add(g, BACK, "GO BACK");
        break;
    case MENU_SOUND:
        add(g, TEXT, "SOUND");
        add(g, TEXT, "%s", "");
        add(g, SOUND_ON, "      ALL SOUND : %-4s", on_off(!cfg->audio.muted));
        add(g, SOUND_VOLUME, " SOUNDFX VOLUME : %3u%%", cfg->audio.sfx_volume);
        add(g, MUSIC_VOLUME, "CD MUSIC VOLUME : %3u%%", cfg->audio.music_volume);
        add(g, TEXT, "%s", "");
        add(g, BACK, "GO BACK");
        break;
    case MENU_PLAY:
        add(g, TEXT, "GAME PLAY");
        add(g, TEXT, "%s", "");
        add(g, CONTINUES, "CONTINUES     : %-13u", cfg->play.continues);
        add(g, DIFFICULTY, "DIFFICULTY    : %-13s", levels[cfg->difficulty % 6]);
        add(g, ROUNDS, "ROUNDS TO WIN : %-13u", cfg->rounds_to_win);
        add(g, VERSUS, "VS SCREEN     : %-13s", on_off(cfg->play.versus_screen));
        add(g, BLOOD, "BLOOD         : %-13s", on_off(cfg->play.blood));
        add(g, FATALITIES, "FATALITIES    : %-13s", cfg->play.easy_fatalities ? "KEYB FRIENDLY" : "ARCADE STYLE");
        add(g, TEXT, "%s", "");
        add(g, TEXT, "MOST OPTIONS TAKE EFFECT");
        add(g, TEXT, "DURING THE TITLES");
        add(g, TEXT, "%s", "");
        add(g, BACK, "GO BACK");
        break;
    case MENU_ADDED:
        add(g, TEXT, "NEW IN OPENMK4");
        add(g, TEXT, "%s", "");
        add(g, ARCADE, "ARCADE EFFECTS     : %-3s", on_off(cfg->play.arcade_effects));
        add(g, LOST, "LOST ARENAS        : %-3s", on_off(cfg->play.lost_arenas));
        add(g, GOLD, "DREAMCAST GRAPHICS : %-3s", on_off(cfg->play.gold_graphics && g->gold_disc));
        add(g, FIGHTERS, "GOLD'S FIGHTERS    : %-3s", on_off(cfg->play.gold_fighters && g->gold_disc));
        if (cfg->play.gold_fighters && g->gold_disc) add(g, CYBORGS, "CYBORG BLOOD       : %-3s", cfg->play.cyborg_oil ? "OIL" : "RED");
        add(g, GOLD_ARENAS, "GOLD'S ARENAS      : %-3s", on_off(cfg->play.gold_arenas && g->gold_disc));
        add(g, PROTOTYPE, "PROTOTYPE ARENAS   : %-3s", on_off(cfg->play.prototype_graphics && g->proto));
        add(g, GOLD_DISC, "DREAMCAST DISC...");
        add(g, TEXT, "%s", "");
        explain(g, g->selected >= 0 && g->selected < g->lines ? g->line[g->selected].item : TEXT);
        add(g, TEXT, "%s", "");
        add(g, BACK, "GO BACK");
        break;
    }
    if (g->selected < 0 || g->selected >= g->lines) g->selected = 0;
    for (int i = 0; i < g->lines && !g->line[g->selected].item; i++) g->selected = (g->selected + 1) % g->lines;
}

static uint32_t changed(uint32_t value, int by, uint32_t least, uint32_t most)
{
    if (by < 0) return value > least ? value - 1 : value;
    if (by == 1) return value < most ? value + 1 : value;
    return value < most ? value + 1 : least; /* Enter goes round */
}
static uint32_t volume(uint32_t value, int by)
{
    if (by < 0) return value > 5 ? value - 5 : 0;
    return value < 95 ? value + 5 : by == 1 ? 100 : value < 100 ? 100 : 0;
}
/* by: -1 to the left, 1 to the right, 2 with Enter. */
static void item_does(Omk4PortGame *g, int item, int by)
{
    Omk4Config *cfg = g->parts.cfg;
    bool enter = by == 2;
    if (enter && item >= FIRST_KEY) {
        omk4_input_begin_rebind(g->parts.input, g->menu == MENU_CONTROLS_2, keys[item - FIRST_KEY].slot);
        return;
    }
    switch (item) {
    case CONTINUES: cfg->play.continues = changed(cfg->play.continues, by, 0, 9); break;
    case DIFFICULTY: cfg->difficulty = changed(cfg->difficulty, by, 0, 5); break;
    case ROUNDS: cfg->rounds_to_win = changed(cfg->rounds_to_win, by, 1, 9); break;
    case VERSUS: cfg->play.versus_screen = !cfg->play.versus_screen; break;
    case BLOOD: cfg->play.blood = !cfg->play.blood; break;
    case FATALITIES: cfg->play.easy_fatalities = !cfg->play.easy_fatalities; break;
    case LIGHTING: cfg->play.light_sourcing = !cfg->play.light_sourcing; break;
    case WIDE_SCREEN: cfg->play.wide_screen = !cfg->play.wide_screen; break;
    case ARCADE: cfg->play.arcade_effects = !cfg->play.arcade_effects; break;
    case LOST: cfg->play.lost_arenas = !cfg->play.lost_arenas; break;
    case CYBORGS: cfg->play.cyborg_oil = !cfg->play.cyborg_oil; break;
    case GOLD: case FIGHTERS: case GOLD_ARENAS: {
        bool *wanted = gold_switch(g, item);
        *wanted = !(*wanted && g->gold_disc);
        gold_open(g);
        if (!*wanted || g->gold_disc) break;
        *wanted = false;
        g->gold_for = item;
        g->parts.wishes(g->parts.user, OMK4_WISH_GOLD);
        return;
    }
    case PROTOTYPE:
        cfg->play.prototype_graphics = !(cfg->play.prototype_graphics && g->proto);
        proto_open(g);
        if (!cfg->play.prototype_graphics || g->proto) break;
        cfg->play.prototype_graphics = false;
        g->parts.wishes(g->parts.user, OMK4_WISH_PROTOTYPE);
        return;
    case SOUND_ON: cfg->audio.muted = !cfg->audio.muted; break;
    case SOUND_VOLUME: cfg->audio.sfx_volume = volume(cfg->audio.sfx_volume, by); break;
    case MUSIC_VOLUME: cfg->audio.music_volume = volume(cfg->audio.music_volume, by); break;
    case FULL_SCREEN: cfg->video.fullscreen = !cfg->video.fullscreen; break;
    case LOOK: {
        int look = ((int)omk4_renderer_get_mode(g->parts.renderer) + (by < 0 ? 2 : 1)) % 3;
        omk4_renderer_set_mode(g->parts.renderer, (Omk4RenderMode)look);
        cfg->video.mode = look == OMK4_RENDER_ENHANCED ? OMK4_VIDEO_ENHANCED_16_9 : OMK4_VIDEO_CLASSIC_4_3;
        cfg->video.classic_internal_width = look == OMK4_RENDER_CLASSIC_SW ? 320u : 640u;
        cfg->video.classic_internal_height = look == OMK4_RENDER_CLASSIC_SW ? 240u : 480u;
        break;
    }
    default:
        if (!enter) return;
        switch (item) {
        case GO_ON: case MOVES: case AGAIN: case QUIT: {
            static const Omk4PortGoOn with[] = {OMK4_PORT_CONTINUE, OMK4_PORT_MOVES_LIST, OMK4_PORT_MATCH_AGAIN, OMK4_PORT_QUIT_MATCH};
            omk4_port_go_on(with[item - GO_ON]);
            menu_opens(g, MENU_NONE);
            return;
        }
        case OPTIONS: menu_opens(g, MENU_OPTIONS); return;
        case CONTROLS_1: menu_opens(g, MENU_CONTROLS_1); return;
        case CONTROLS_2: menu_opens(g, MENU_CONTROLS_2); return;
        case GRAPHICS: menu_opens(g, MENU_GRAPHICS); return;
        case SOUND: menu_opens(g, MENU_SOUND); return;
        case PLAY: menu_opens(g, MENU_PLAY); return;
        case ADDED: menu_opens(g, MENU_ADDED); return;
        case MORE_GRAPHICS: g->parts.wishes(g->parts.user, OMK4_WISH_GRAPHICS); return;
        case FILES: g->parts.wishes(g->parts.user, OMK4_WISH_FILES); return;
        case GOLD_DISC:
            g->gold_for = 0;
            g->parts.wishes(g->parts.user, OMK4_WISH_GOLD);
            return;
        case LEAVE: g->parts.wishes(g->parts.user, OMK4_WISH_LEAVE); return;
        case DEFAULT_KEYS: omk4_input_reset_defaults(g->parts.input); break;
        default: return;
        }
    }
    if (item == DEFAULT_KEYS) omk4_input_write_config(g->parts.input, cfg);
    omk4_port_game_settings(g);
    g->parts.wishes(g->parts.user, OMK4_WISH_SETTINGS);
}
static void menu_back(Omk4PortGame *g)
{
    if (g->menu == MENU_PAUSED) {
        omk4_port_go_on(OMK4_PORT_CONTINUE);
        menu_opens(g, MENU_NONE);
    } else if (g->menu == MENU_OPTIONS) {
        menu_opens(g, omk4_port_is_paused() ? MENU_PAUSED : MENU_NONE);
    } else {
        menu_opens(g, MENU_OPTIONS);
    }
}
static void menu_step(Omk4PortGame *g)
{
    if (g->risen < 100) g->risen = g->risen + 14 > 100 ? 100 : g->risen + 14;
    g->glow += g->glow_step ? g->glow_step : 1;
    if (g->glow >= 31) g->glow = 31, g->glow_step = -1;
    if (g->glow <= 0) g->glow = 0, g->glow_step = 1;
    if (omk4_input_rebind_just_completed(g->parts.input)) {
        omk4_input_write_config(g->parts.input, g->parts.cfg);
        g->parts.wishes(g->parts.user, OMK4_WISH_SETTINGS);
    }
    menu_lines(g);
    if (omk4_input_is_rebinding(g->parts.input, NULL, NULL)) return;

    uint32_t pressed = omk4_input_get_menu_pressed(g->parts.input);
    int item = g->line[g->selected].item;
    if (!(pressed & ~(uint32_t)(OMK4_MENU_REPEAT | OMK4_MENU_PAUSE))) return;
    sound_starts(g, 160, 1.0f, 0);
    if (pressed & OMK4_MENU_UP) do g->selected = (g->selected + g->lines - 1) % g->lines; while (!g->line[g->selected].item);
    else if (pressed & OMK4_MENU_DOWN) do g->selected = (g->selected + 1) % g->lines; while (!g->line[g->selected].item);
    else if (pressed & OMK4_MENU_LEFT) item_does(g, item, -1);
    else if (pressed & OMK4_MENU_RIGHT) item_does(g, item, 1);
    else if (pressed & OMK4_MENU_CANCEL) menu_back(g);
    else if (pressed & OMK4_MENU_CONFIRM) item_does(g, item, 2);
    menu_lines(g);
}

/* ---- the picture ---------------------------------------------------------------------------------------------------------------- */

static void corner_add(Omk4PortGame *g, float x, float y, float away, float u, float v, float behind, const uint8_t color[4], int page, int mixing)
{
    if (g->corners >= MOST_CORNERS + MENU_CORNERS) return;
    Omk4ScreenVertex *c = &g->corner[g->corners++];
    c->x = x;
    c->y = y;
    c->away = away;
    c->u = u;
    c->v = v;
    c->behind = behind;
    memcpy(c->color, color, 4);
    c->page = (uint8_t)page;
    c->mixing = (uint8_t)mixing;
}
static void rectangle_add(Omk4PortGame *g, const float from[4], const float to[4], float behind, const uint8_t color[4], int page, int mixing) /* x, y, u, v */
{
    static const uint8_t which[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
    const float *at[2] = {from, to};
    for (int i = 0; i < 6; i++) {
        corner_add(g, at[which[i][0]][0], at[which[i][1]][1], 1.0f, at[which[i][0]][2], at[which[i][1]][3], behind, color, page, mixing);
    }
}

/* A colour has 5 bits for each part. The 3dfx version makes these brightnesses of them. */
enum { ITS_OWN_LIGHT = 128 };
static void color_of(uint32_t five, uint8_t color[4])
{
    for (int i = 0; i < 3; i++) {
        uint32_t part = five >> (10 - 5 * i) & 31u;
        color[i] = (uint8_t)(part * 8u + (part & 1u ? 7u : 0u));
    }
    color[3] = ITS_OWN_LIGHT;
}
/* And then the flashes of the whole picture that fall on it. */
static void color_at(const Omk4PortPicture *p, uint32_t how, uint32_t five, uint8_t color[4])
{
    color_of(five, color);
    for (uint32_t times = (how & OMK4_PORT_FLASHED) / 0x1000u; times; times--) {
        uint8_t flash[4];
        color_of(p->flash, flash);
        for (int i = 0; i < 3; i++) color[i] = (uint8_t)(color[i] * flash[i] / 255);
        uint32_t light = (uint32_t)color[3] * p->flash_light / ITS_OWN_LIGHT;
        color[3] = (uint8_t)(light < 255 ? light : 255);
    }
}

/* What a wide window shows beside the 1998 picture. The arenas go on there, up to about 21:9 and a little more. */
static float beside(const Omk4PortGame *g)
{
    enum { MOST_BESIDE = 260 };
    if (!g->parts.cfg->play.wide_screen || omk4_renderer_get_mode(g->parts.renderer) != OMK4_RENDER_ENHANCED) return 0.0f;
    float room = omk4_renderer_screen_beside(g->parts.renderer);
    return room < MOST_BESIDE ? room : MOST_BESIDE;
}

/* A mesh of the Dreamcast game's. */
static void piece_add(Omk4PortGame *g, const Omk4PortPicture *p, const Omk4PortPiece *from, uint32_t after)
{
    const GoldModel *model = from->file < GOLD_FILES ? &g->gold[from->file] : NULL;
    if (!model || !model->shown || from->mesh >= model->meshes) return;
    const Omk4GoldMesh *mesh = &model->mesh[from->mesh];
    Omk4ScreenPiece all = {.model = model->shown, .lit = (from->how & OMK4_PORT_SHADED) && (mesh->kind == 1 || mesh->kind == 2),
                           .fronts = from->how & OMK4_PORT_FRONTS, .backdrop = from->how & OMK4_PORT_BACKDROP,
                           .framed = from->how & OMK4_PORT_IN_ORDER,                              /* pictures end where that game's screen does */
                           .oily = from->how & OMK4_PORT_OILY, .after = after};
    uint8_t color[4];
    color_at(p, from->how, 0x7FFF, color);
    memcpy(all.turn, from->turn, sizeof all.turn);
    memcpy(all.place, from->place, sizeof all.place);
    memcpy(all.dark, from->dark, sizeof all.dark);
    memcpy(all.lamp, from->lamp, sizeof all.lamp);
    memcpy(all.lamp_color, from->lamp_colour, sizeof all.lamp_color);
    for (int i = 0; i < 3; i++) all.color[i] = from->light * (float)color[i] / 255.0f * (float)color[3] / ITS_OWN_LIGHT;
    for (uint32_t i = 0; i < mesh->runs && g->pieces < MOST_PIECES; i++) {
        const Omk4GoldRun *run = &model->run[mesh->first_run + i];
        if (all.backdrop && run->mode == OMK4_GOLD_ADDED) continue;
        Omk4ScreenPiece *to = &g->piece[g->pieces++];
        *to = all;
        to->first = run->first;
        to->count = run->count;
        to->page = run->page;
        static const uint8_t in_order[] = {OMK4_PIECE_SOLID_PICTURE, OMK4_PIECE_PICTURE, OMK4_PIECE_ADDED, OMK4_PIECE_SHADOW};
        to->mode = from->how & OMK4_PORT_IN_ORDER ? in_order[run->mode & 3] : run->mode;
        to->number = g->pieces;
    }
}
/* Of those at the same place the last one comes first, as it is with the triangles. */
static int piece_order(const void *a, const void *b)
{
    const Omk4ScreenPiece *x = a, *y = b;
    if (x->after != y->after) return x->after < y->after ? -1 : 1;
    return x->number > y->number ? -1 : x->number < y->number;
}

static void scene_add(Omk4PortGame *g)
{
    Omk4PortPicture p = omk4_port_picture();
    for (int page = 0; page < OMK4_PORT_PAGES; page++) {
        if (p.changed >> page & 1u) omk4_renderer_screen_page(g->parts.renderer, page, p.page[page]);
    }
    Omk4RenderMode mode = omk4_renderer_get_mode(g->parts.renderer);
    bool exact = mode == OMK4_RENDER_ENHANCED;
    int off = mode == OMK4_RENDER_CLASSIC_SW ? ~1 : ~0; /* the software version has half as many points */
    static uint32_t after[3000 + 1]; /* so many corners come before each triangle */
    for (int32_t n = 0; n < p.count; n++) {
        after[n] = g->corners;
        const Omk4PortTriangle *t = &p.triangle[p.order[n]];
        const Omk4PortCorner *c = p.corner[p.order[n]];
        int page = (t->how & OMK4_PORT_PAGE) + (t->how & OMK4_PORT_MORE_PAGE ? 16 : 0), mixing = (t->how & OMK4_PORT_MIXING) >> 7;
        if (t->how & OMK4_PORT_OILY) mixing |= OMK4_SCREEN_OILY;
        uint8_t color[4];
        color_at(&p, t->how, t->colour[0], color);
        if (t->how & OMK4_PORT_UPRIGHT) {
            float at[2][4];
            for (int i = 0; i < 2; i++) {
                at[i][0] = exact ? c[2 * i].x : (float)(t->place[2 * i][0] & off);
                at[i][1] = exact ? c[2 * i].y : (float)(t->place[2 * i][1] & off);
                at[i][2] = (float)t->texture[2 * i][0];
                at[i][3] = (float)t->texture[2 * i][1];
            }
            rectangle_add(g, at[0], at[1], c[0].behind, color, page, mixing);
            continue;
        }
        for (int i = 0; i < 3; i++) {
            if (t->how & OMK4_PORT_SHADED) color_at(&p, t->how, t->colour[i], color);
            if (exact) corner_add(g, c[i].x, c[i].y, c[i].away, c[i].u, c[i].v, c[i].behind, color, page, mixing);
            else corner_add(g, (float)(t->place[i][0] & off), (float)(t->place[i][1] & off), 1.0f, (float)t->texture[i][0], (float)t->texture[i][1],
                            c[i].behind, color, page, mixing);
        }
    }
    after[p.count] = g->corners;
    for (int32_t i = 0; i < p.pieces; i++) piece_add(g, &p, &p.piece[i], after[p.piece[i].after < p.count ? p.piece[i].after : p.count]);
    if (g->pieces > 1) qsort(g->piece, g->pieces, sizeof *g->piece, piece_order);
}

/* The program's own page has the letters, 28 in a row, a ramp of colours for the line that is chosen, and the dragon behind it all.
 * The sizes are those of the software version, on a screen of 320 by 240. */
static void menu_add(Omk4PortGame *g)
{
    enum { PAGE = OMK4_PORT_OWN_PAGE, LETTER_W = 9, LETTER_H = 10, IN_A_ROW = 28, SCALE = 2 };
    static const uint8_t plain[4] = {255, 255, 255, ITS_OWN_LIGHT};
    size_t longest = 0;
    if (!g->menu || !g->lines) return;
    for (int i = 0; i < g->lines; i++) if (strlen(g->line[i].words) > longest) longest = strlen(g->line[i].words);
    float wide = (float)(longest + 4) * LETTER_W * SCALE, high = (float)(g->lines + 4) * LETTER_H * SCALE;
    float left = (SCREEN_W - wide) / 2, top = (SCREEN_H - high) / 2;
    top += (SCREEN_H - top) * (float)(100 - g->risen) / 100;

    rectangle_add(g, (float[4]){left, top, 126, 126}, (float[4]){left + wide, top + high, 254, 254}, 0, plain, PAGE, OMK4_SCREEN_OPAQUE);
    float line = top + (float)(2 + g->selected) * LETTER_H * SCALE;
    float ramp = (float)(3 * g->glow + 1);
    rectangle_add(g, (float[4]){left + LETTER_W * SCALE, line, ramp, 80}, (float[4]){left + wide - LETTER_W * SCALE, line + LETTER_H * SCALE, ramp + 1, 91},
                  0, plain, PAGE, OMK4_SCREEN_HALF);
    for (int i = 0; i < g->lines; i++) {
        const char *words = g->line[i].words;
        float x = (SCREEN_W - (float)strlen(words) * LETTER_W * SCALE) / 2, y = top + (float)(2 + i) * LETTER_H * SCALE;
        for (; *words; words++, x += LETTER_W * SCALE) {
            if (*words < 33 || *words > 126) continue;
            /* Half a texel is left out all around, or else the letters beside it shine through. */
            float u = (float)((*words - 33) % IN_A_ROW * LETTER_W) + 0.5f, v = (float)((*words - 33) / IN_A_ROW * LETTER_H) + 0.5f;
            rectangle_add(g, (float[4]){x + 1, y + 1, u, v},
                          (float[4]){x + LETTER_W * SCALE - 1, y + LETTER_H * SCALE - 1, u + LETTER_W - 1, v + LETTER_H - 1}, 0, plain, PAGE,
                          OMK4_SCREEN_OPAQUE);
        }
    }
}

void omk4_port_game_draw(Omk4PortGame *g)
{
    if (!g) return;
    g->corners = g->pieces = 0;
    scene_add(g);
    menu_add(g);
    omk4_renderer_draw_screen(g->parts.renderer, g->corner, g->corners, g->piece, g->pieces, beside(g));
}

/* ---- the game --------------------------------------------------------------------------------------------------------------------- */

static uint8_t *read_all(const char *path, size_t *bytes)
{
    FILE *f = fopen(path, "rb");
    uint8_t *data = NULL;
    *bytes = 0;
    if (!f) return NULL;
    if (!fseek(f, 0, SEEK_END)) {
        long size = ftell(f);
        rewind(f);
        if (size > 0 && (data = malloc((size_t)size)) != NULL) *bytes = fread(data, 1, (size_t)size, f);
    }
    fclose(f);
    return data;
}
bool omk4_port_game_can_play(const char *data_dir, const char **why_not)
{
    char path[OMK4_MAX_PATH];
    const char *why = "MK4.EXE is not there.";
    bool can = false;
    if (data_dir && omk4_fsys_find_file_ci(data_dir, "MK4.EXE", path, sizeof path) == OMK4_OK) {
        size_t bytes;
        uint8_t *exe = read_all(path, &bytes);
        why = "MK4.EXE can't be read.";
        if (exe) can = omk4_port_load(exe, bytes, &why);
        free(exe);
    }
    if (why_not) *why_not = can ? NULL : why;
    return can;
}

static void on_leave(void *user)
{
    const Omk4PortGame *g = user;
    g->parts.wishes(g->parts.user, OMK4_WISH_LEAVE);
}
static void on_failure(void *user, const char *why)
{
    (void)user;
    fprintf(stderr, "openmk4: the game has stopped: %s\n", why);
    exit(1);
}

static const char kept_mark[] = "OMK4KEEP"; /* the file begins with it, without the 0 at its end */
enum { MARK_BYTES = sizeof kept_mark - 1 };
static void kept_read(Omk4PortGame *g)
{
    size_t bytes = 0;
    uint8_t *data = g->parts.kept_path ? read_all(g->parts.kept_path, &bytes) : NULL;
    if (data && bytes > MARK_BYTES && !memcmp(data, kept_mark, MARK_BYTES)) (void)omk4_port_recall(data + MARK_BYTES, bytes - MARK_BYTES);
    free(data);
    omk4_port_keep(g->kept);
}
static void kept_write(Omk4PortGame *g)
{
    uint8_t now[OMK4_PORT_KEPT_BYTES];
    if (!g->parts.kept_path) return;
    omk4_port_keep(now);
    if (!memcmp(now, g->kept, sizeof now)) return;
    memcpy(g->kept, now, sizeof now);
    FILE *f = fopen(g->parts.kept_path, "wb");
    if (!f) return;
    fwrite(kept_mark, 1, MARK_BYTES, f);
    fwrite(now, 1, sizeof now, f);
    fclose(f);
}

void omk4_port_game_settings(Omk4PortGame *g)
{
    if (!g) return;
    const Omk4Config *cfg = g->parts.cfg;
    Omk4PortSettings s = {(uint8_t)cfg->difficulty, (uint8_t)cfg->rounds_to_win, (uint8_t)cfg->play.continues, cfg->play.versus_screen,
                          cfg->play.blood, cfg->play.light_sourcing, cfg->play.easy_fatalities};
    omk4_port_set(&s);
    extras.arcade = cfg->play.arcade_effects;
    extras.lost_arenas = cfg->play.lost_arenas;
    gold_open(g);
    extras.gold = cfg->play.gold_graphics && g->gold_disc;
    extras.roster = cfg->play.gold_fighters && g->gold_disc;
    extras.gold_arenas = cfg->play.gold_arenas && g->gold_disc;
    extras.red_blood = !cfg->play.cyborg_oil;
    proto_open(g);
    extras.prototype = cfg->play.prototype_graphics && g->proto;
}

Omk4PortGame *omk4_port_game_create(const Omk4PortGameParts *parts)
{
    if (!omk4_port_game_can_play(parts->data_dir, NULL)) return NULL;
    Omk4PortGame *g = calloc(1, sizeof *g);
    if (!g) return NULL;
    g->parts = *parts;
    g->film_picture = omk4_renderer_create_dynamic_texture(parts->renderer, FILM_W, FILM_H, OMK4_TEX_FILTER_LINEAR);
    g->film_pixels = malloc((size_t)FILM_W * FILM_H * 4u);
    omk4_port_start(&(Omk4PortHost){.user = g, .file = on_file, .sound = on_sound, .sound_ends = on_sound_ends, .voice_ends = on_voice_ends,
                                    .sounds_end = on_sounds_end, .music = on_music, .film = on_film, .pause = on_pause, .leave = on_leave,
                                    .fails = on_failure, .gold = on_gold, .gold_mesh = on_gold_mesh,
                                    .gold_bank = on_gold_bank, .gold_film = on_gold_film});
    kept_read(g);
    omk4_port_game_settings(g);
    return g;
}
void omk4_port_game_destroy(Omk4PortGame *g)
{
    if (!g) return;
    kept_write(g);
    if (g->parts.audio) {
        voices_stop(g, true, 0, 0);
        omk4_audio_music_stop(g->parts.audio);
    }
    gold_forget(g);
    proto_forget(g);
    free(g->film_pixels);
    free(g);
}

static uint16_t held_by(const Omk4PortGame *g, int player)
{
    static const struct { uint32_t engine; uint16_t game; } same[] = {
        {OMK4_BTN_UP, OMK4_PORT_UP}, {OMK4_BTN_DOWN, OMK4_PORT_DOWN}, {OMK4_BTN_LEFT, OMK4_PORT_LEFT}, {OMK4_BTN_RIGHT, OMK4_PORT_RIGHT},
        {OMK4_BTN_HP, OMK4_PORT_HIGH_PUNCH}, {OMK4_BTN_LP, OMK4_PORT_LOW_PUNCH}, {OMK4_BTN_HK, OMK4_PORT_HIGH_KICK}, {OMK4_BTN_LK, OMK4_PORT_LOW_KICK},
        {OMK4_BTN_BLK, OMK4_PORT_BLOCK}, {OMK4_BTN_RUN, OMK4_PORT_RUN}, {OMK4_BTN_START, OMK4_PORT_START},
        {OMK4_BTN_SIDESTEP_UP, OMK4_PORT_KEY_9}, {OMK4_BTN_SIDESTEP_DOWN, OMK4_PORT_KEY_10}};
    uint32_t mask = omk4_input_get_mask(g->parts.input, player);
    uint16_t held = 0;
    for (size_t i = 0; i < sizeof same / sizeof *same; i++) if (mask & same[i].engine) held |= same[i].game;
    return held;
}

void omk4_port_game_step(Omk4PortGame *g, bool enter, bool drawn)
{
    if (!g) return;
    uint16_t held[2] = {0, 0};
    g->ticks++;
    omk4_port_widen((int32_t)beside(g));
    if (g->menu) {
        menu_step(g);
        if (!omk4_port_is_paused()) return; /* the game does not know about this menu, so it stands still */
        omk4_port_frame(held, false, drawn);
        return;
    }
    if (omk4_input_get_menu_pressed(g->parts.input) & OMK4_MENU_CANCEL) {
        omk4_port_wants_pause();
        g->wants_menu = true;
    }
    for (int player = 0; player < 2; player++) held[player] = held_by(g, player);
    omk4_port_frame(held, enter, drawn);
    if (g->wants_menu && !g->menu) menu_opens(g, MENU_OPTIONS);
    g->wants_menu = false;
    if (g->menu) menu_lines(g);
    music_goes_on(g);
    if (g->ticks % (10 * TICKS) == 0) kept_write(g);
}
