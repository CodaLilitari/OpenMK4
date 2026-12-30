/* OpenMK4 SDL3 platform implementation: window, OpenGL 3.3 Core context,
 * headless offscreen mode, event pump, and drift-free 60 Hz fixed-step pacer. */
#include "omk4_platform.h"
#include "omk4_input.h"

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct Omk4Platform {
    SDL_Window   *window;
    SDL_GLContext gl_ctx;
    int           window_w;
    int           window_h;
    int           drawable_w;
    int           drawable_h;
    bool          resized_dirty;
    bool          fullscreen;
    bool          headless;
    bool          vsync;
    int           vsync_mode;
    bool          should_quit;
    bool          video_inited;
    bool          gamepad_inited;

    /* Native OS file/folder dialog state (mutex-protected; callbacks may fire off-thread). */
    SDL_Mutex       *dialog_mutex;
    Omk4DialogResult dialog_state;
    char             dialog_path[1024];
    char             dialog_error[256];

    /* Drag-and-drop file/folder path received via SDL_EVENT_DROP_FILE. */
    bool             has_dropped_path;
    char             dropped_path[1024];

    /* Text-input queue for manual path entry fallback. */
    bool             text_input_active;
    char             text_queue[512];
    size_t           text_queue_len;
    bool             text_key_backspace;
    bool             text_key_enter;
    bool             text_key_escape;
    bool             text_key_paste;

    /* Rational fixed-timestep pacer: accum_num holds (elapsed_ns * tick_hz),
     * firing one tick per 1,000,000,000 units with zero rounding drift. */
    int      tick_hz;
    uint64_t last_ticks_ns;
    uint64_t accum_num;
};

static void plat_copy_str(char *dst, size_t cap, const char *src) {
    if (!dst || cap == 0u) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t n = strlen(src);
    if (n >= cap) {
        n = cap - 1u;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static const uint64_t OMK4_NS_PER_SEC = 1000000000ULL;

Omk4PlatformConfig omk4_platform_default_config(void) {
    Omk4PlatformConfig cfg;
    memset(&cfg, 0, sizeof(cfg));
    cfg.title      = "OpenMK4";
    cfg.width      = 1280;
    cfg.height     = 720;
    cfg.fullscreen = false;
    cfg.headless   = false;
    cfg.vsync      = true;
    cfg.vsync_mode = 2; /* Adaptive VSync (fallback to standard VSync) */
    cfg.resizable  = true;
    cfg.tick_hz    = 60;
    return cfg;
}

bool omk4_platform_parse_cli_arg(Omk4PlatformConfig *cfg,
                                 int argc,
                                 char **argv,
                                 int *index) {
    if (!cfg || !argv || !index || *index < 0 || *index >= argc) {
        return false;
    }
    const char *arg = argv[*index];
    if (strcmp(arg, "--headless") == 0) {
        cfg->headless   = true;
        cfg->fullscreen = false;
        cfg->vsync      = false;
        return true;
    }
    if (strcmp(arg, "--fullscreen") == 0) {
        cfg->fullscreen = true;
        return true;
    }
    if (strcmp(arg, "--windowed") == 0) {
        cfg->fullscreen = false;
        return true;
    }
    if (strcmp(arg, "--no-vsync") == 0) {
        cfg->vsync      = false;
        cfg->vsync_mode = 0;
        return true;
    }
    if (strcmp(arg, "--vsync") == 0) {
        cfg->vsync      = true;
        cfg->vsync_mode = 1;
        return true;
    }
    if (strcmp(arg, "--adaptive-vsync") == 0) {
        cfg->vsync      = true;
        cfg->vsync_mode = 2;
        return true;
    }
    if (strcmp(arg, "--width") == 0 && *index + 1 < argc) {
        int v = atoi(argv[++(*index)]);
        if (v >= 160 && v <= 16384) {
            cfg->width = v;
        }
        return true;
    }
    if (strcmp(arg, "--height") == 0 && *index + 1 < argc) {
        int v = atoi(argv[++(*index)]);
        if (v >= 120 && v <= 16384) {
            cfg->height = v;
        }
        return true;
    }
    return false;
}

Omk4Platform *omk4_platform_create(const Omk4PlatformConfig *cfg_in) {
    Omk4PlatformConfig cfg = cfg_in ? *cfg_in : omk4_platform_default_config();
    if (cfg.width <= 0) cfg.width = 1280;
    if (cfg.height <= 0) cfg.height = 720;
    if (cfg.tick_hz <= 0) cfg.tick_hz = 60;
    if (!cfg.title) cfg.title = "OpenMK4";

    Omk4Platform *p = (Omk4Platform *)calloc(1, sizeof(*p));
    if (!p) {
        return NULL;
    }

    p->headless   = cfg.headless;
    p->fullscreen = cfg.headless ? false : cfg.fullscreen;
    p->vsync_mode = cfg.headless ? 0 : (cfg.vsync ? (cfg.vsync_mode ? cfg.vsync_mode : 1) : 0);
    p->vsync      = (p->vsync_mode != 0);
    p->tick_hz    = cfg.tick_hz;
    p->window_w   = cfg.width;
    p->window_h   = cfg.height;
    p->drawable_w = cfg.width;
    p->drawable_h = cfg.height;
    p->dialog_mutex = SDL_CreateMutex();

    if (!SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "[omk4_platform] SDL_InitSubSystem(VIDEO) failed: %s\n",
                SDL_GetError());
        free(p);
        return NULL;
    }
    p->video_inited = true;

    /* Gamepad subsystem is optional so headless CI without evdev still works. */
    if (SDL_InitSubSystem(SDL_INIT_GAMEPAD)) {
        p->gamepad_inited = true;
    }

    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#if defined(__APPLE__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    SDL_WindowFlags flags = SDL_WINDOW_OPENGL;
    if (cfg.headless) {
        flags |= SDL_WINDOW_HIDDEN;
    } else {
        if (cfg.resizable) {
            flags |= SDL_WINDOW_RESIZABLE;
        }
        if (cfg.fullscreen) {
            flags |= SDL_WINDOW_FULLSCREEN;
        }
    }

    p->window = SDL_CreateWindow(cfg.title, cfg.width, cfg.height, flags);
    if (!p->window) {
        fprintf(stderr, "[omk4_platform] SDL_CreateWindow failed: %s\n",
                SDL_GetError());
        omk4_platform_destroy(p);
        return NULL;
    }

    p->gl_ctx = SDL_GL_CreateContext(p->window);
    if (!p->gl_ctx) {
        fprintf(stderr, "[omk4_platform] SDL_GL_CreateContext (3.3 Core) failed: %s\n",
                SDL_GetError());
        omk4_platform_destroy(p);
        return NULL;
    }

    SDL_GL_MakeCurrent(p->window, p->gl_ctx);
    omk4_platform_set_vsync_mode(p, p->vsync_mode);

    if (!cfg.headless) {
        int lw = 0;
        int lh = 0;
        if (SDL_GetWindowSize(p->window, &lw, &lh) && lw > 0 && lh > 0) {
            p->window_w = lw;
            p->window_h = lh;
        }
        int pw = 0;
        int ph = 0;
        if (SDL_GetWindowSizeInPixels(p->window, &pw, &ph) && pw > 0 && ph > 0) {
            p->drawable_w = pw;
            p->drawable_h = ph;
        }
    }

    p->last_ticks_ns = SDL_GetTicksNS();
    p->accum_num     = 0;
    return p;
}

void omk4_platform_destroy(Omk4Platform *p) {
    if (!p) {
        return;
    }
    if (p->gl_ctx) {
        SDL_GL_DestroyContext(p->gl_ctx);
        p->gl_ctx = NULL;
    }
    if (p->window) {
        if (p->text_input_active) {
            SDL_StopTextInput(p->window);
            p->text_input_active = false;
        }
        SDL_DestroyWindow(p->window);
        p->window = NULL;
    }
    if (p->dialog_mutex) {
        SDL_DestroyMutex(p->dialog_mutex);
        p->dialog_mutex = NULL;
    }
    if (p->gamepad_inited) {
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        p->gamepad_inited = false;
    }
    if (p->video_inited) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_EVENTS);
        p->video_inited = false;
    }
    free(p);
}

void omk4_platform_poll_events(Omk4Platform *p, struct Omk4Input *input) {
    if (!p) {
        return;
    }
    SDL_Event ev;
    while (SDL_PollEvent(&ev)) {
        switch (ev.type) {
            case SDL_EVENT_QUIT:
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                p->should_quit = true;
                break;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                if (!p->headless && p->window) {
                    int lw = 0;
                    int lh = 0;
                    if (SDL_GetWindowSize(p->window, &lw, &lh) && lw > 0 && lh > 0) {
                        p->window_w = lw;
                        p->window_h = lh;
                    }
                    int pw = 0;
                    int ph = 0;
                    if (SDL_GetWindowSizeInPixels(p->window, &pw, &ph) &&
                        pw > 0 && ph > 0) {
                        if (pw != p->drawable_w || ph != p->drawable_h) {
                            p->drawable_w    = pw;
                            p->drawable_h    = ph;
                            p->resized_dirty = true;
                        }
                    }
                }
                break;
            case SDL_EVENT_DROP_FILE:
                if (ev.drop.data && ev.drop.data[0]) {
                    plat_copy_str(p->dropped_path, sizeof(p->dropped_path), ev.drop.data);
                    p->has_dropped_path = true;
                }
                break;
            case SDL_EVENT_TEXT_INPUT:
                if (p->text_input_active && ev.text.text && ev.text.text[0]) {
                    size_t add = strlen(ev.text.text);
                    if (p->text_queue_len + add >= sizeof(p->text_queue)) {
                        add = (sizeof(p->text_queue) - 1u) - p->text_queue_len;
                    }
                    if (add > 0u) {
                        memcpy(p->text_queue + p->text_queue_len, ev.text.text, add);
                        p->text_queue_len += add;
                        p->text_queue[p->text_queue_len] = '\0';
                    }
                }
                break;
            case SDL_EVENT_KEY_DOWN:
                if (p->text_input_active) {
                    if (ev.key.scancode == SDL_SCANCODE_BACKSPACE) {
                        p->text_key_backspace = true;
                    } else if (ev.key.scancode == SDL_SCANCODE_RETURN ||
                               ev.key.scancode == SDL_SCANCODE_KP_ENTER) {
                        p->text_key_enter = true;
                    } else if (ev.key.scancode == SDL_SCANCODE_ESCAPE) {
                        p->text_key_escape = true;
                    } else if (ev.key.scancode == SDL_SCANCODE_V &&
                               (ev.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) {
                        p->text_key_paste = true;
                    }
                }
                break;
            default:
                break;
        }
        if (input) {
            omk4_input_handle_sdl_event(input, &ev);
        }
    }
}

bool omk4_platform_should_quit(const Omk4Platform *p) {
    return p ? p->should_quit : true;
}

void omk4_platform_request_quit(Omk4Platform *p) {
    if (p) {
        p->should_quit = true;
    }
}

void omk4_platform_get_drawable_size(const Omk4Platform *p,
                                     int *out_width,
                                     int *out_height) {
    int w = p ? p->drawable_w : 0;
    int h = p ? p->drawable_h : 0;
    if (out_width) *out_width = w;
    if (out_height) *out_height = h;
}

void omk4_platform_get_window_size(const Omk4Platform *p,
                                   int *out_width,
                                   int *out_height) {
    int w = p ? p->window_w : 0;
    int h = p ? p->window_h : 0;
    if (out_width) *out_width = w;
    if (out_height) *out_height = h;
}

bool omk4_platform_was_resized(Omk4Platform *p,
                               int *out_width,
                               int *out_height) {
    if (!p || !p->resized_dirty) {
        return false;
    }
    p->resized_dirty = false;
    if (out_width) *out_width = p->drawable_w;
    if (out_height) *out_height = p->drawable_h;
    return true;
}

bool omk4_platform_set_fullscreen(Omk4Platform *p, bool fullscreen) {
    if (!p || !p->window) {
        return false;
    }
    if (p->headless) {
        p->fullscreen = false;
        return true;
    }
    if (!SDL_SetWindowFullscreen(p->window, fullscreen)) {
        return false;
    }
    p->fullscreen = fullscreen;
    int pw = 0;
    int ph = 0;
    if (SDL_GetWindowSizeInPixels(p->window, &pw, &ph) && pw > 0 && ph > 0) {
        if (pw != p->drawable_w || ph != p->drawable_h) {
            p->drawable_w    = pw;
            p->drawable_h    = ph;
            p->resized_dirty = true;
        }
    }
    return true;
}

bool omk4_platform_toggle_fullscreen(Omk4Platform *p) {
    if (!p) {
        return false;
    }
    return omk4_platform_set_fullscreen(p, !p->fullscreen);
}

bool omk4_platform_is_fullscreen(const Omk4Platform *p) {
    return p ? p->fullscreen : false;
}

bool omk4_platform_set_window_size(Omk4Platform *p, int width, int height) {
    if (!p || !p->window || width < 320 || height < 240) {
        return false;
    }
    if (p->headless) {
        p->window_w      = width;
        p->window_h      = height;
        p->drawable_w    = width;
        p->drawable_h    = height;
        p->resized_dirty = true;
        return true;
    }
    if (p->fullscreen) {
        (void)omk4_platform_set_fullscreen(p, false);
    }
    if (!SDL_SetWindowSize(p->window, width, height)) {
        return false;
    }
    (void)SDL_SetWindowPosition(p->window,
                                SDL_WINDOWPOS_CENTERED,
                                SDL_WINDOWPOS_CENTERED);
    p->window_w = width;
    p->window_h = height;
    int pw = 0, ph = 0;
    if (SDL_GetWindowSizeInPixels(p->window, &pw, &ph) && pw > 0 && ph > 0) {
        p->drawable_w = pw;
        p->drawable_h = ph;
    } else {
        p->drawable_w = width;
        p->drawable_h = height;
    }
    p->resized_dirty = true;
    return true;
}

bool omk4_platform_set_vsync_mode(Omk4Platform *p, int mode) {
    if (!p) {
        return false;
    }
    if (p->headless) {
        p->vsync      = false;
        p->vsync_mode = 0;
        return true;
    }
    if (mode == 2) {
        if (SDL_GL_SetSwapInterval(-1)) {
            p->vsync      = true;
            p->vsync_mode = 2;
            return true;
        }
        /* Fallback cleanly to standard VSync if adaptive tear-control is unavailable. */
        if (SDL_GL_SetSwapInterval(1)) {
            p->vsync      = true;
            p->vsync_mode = 1;
            return true;
        }
        return false;
    }
    bool on = (mode != 0);
    if (!SDL_GL_SetSwapInterval(on ? 1 : 0)) {
        return false;
    }
    p->vsync      = on;
    p->vsync_mode = on ? 1 : 0;
    return true;
}

bool omk4_platform_set_vsync(Omk4Platform *p, bool vsync) {
    return omk4_platform_set_vsync_mode(p, vsync ? 1 : 0);
}

void omk4_platform_set_title(Omk4Platform *p, const char *title) {
    if (!p || !p->window || p->headless || !title) {
        return;
    }
    SDL_SetWindowTitle(p->window, title);
}

bool omk4_platform_is_headless(const Omk4Platform *p) {
    return p ? p->headless : true;
}

bool omk4_platform_make_gl_current(Omk4Platform *p) {
    if (!p || !p->window || !p->gl_ctx) {
        return false;
    }
    return SDL_GL_MakeCurrent(p->window, p->gl_ctx);
}

void omk4_platform_swap_buffers(Omk4Platform *p) {
    if (!p || !p->window || p->headless) {
        return;
    }
    SDL_GL_SwapWindow(p->window);
}

void *omk4_platform_get_gl_proc(const char *proc_name) {
    if (!proc_name) {
        return NULL;
    }
    /* SDL_FunctionPointer -> void* conversion via memcpy avoids pedantic
     * ISO C function-to-object pointer cast warnings under -Werror. */
    SDL_FunctionPointer fp = SDL_GL_GetProcAddress(proc_name);
    void               *vp = NULL;
    memcpy(&vp, &fp, sizeof(vp));
    return vp;
}

uint64_t omk4_platform_ticks_ns(void) {
    return SDL_GetTicksNS();
}

void omk4_platform_sleep_ns(uint64_t ns) {
    if (ns > 0) {
        SDL_DelayNS(ns);
    }
}

void omk4_platform_pacer_reset(Omk4Platform *p) {
    if (!p) {
        return;
    }
    p->last_ticks_ns = SDL_GetTicksNS();
    p->accum_num     = 0;
}

int omk4_platform_pacer_advance(Omk4Platform *p, int max_steps) {
    if (!p) {
        return 0;
    }
    if (max_steps <= 0) {
        max_steps = 4;
    }
    if (p->headless) {
        /* Headless runs deterministically 1 tick per frame without wall-clock sleeps. */
        return 1;
    }

    uint64_t now   = SDL_GetTicksNS();
    uint64_t delta = (now >= p->last_ticks_ns) ? (now - p->last_ticks_ns) : 0;
    p->last_ticks_ns = now;

    /* Clamp huge stalls (e.g. debugger pause or window drag) to 250 ms. */
    if (delta > 250000000ULL) {
        delta = 250000000ULL;
    }

    p->accum_num += delta * (uint64_t)p->tick_hz;

    int steps = 0;
    while (p->accum_num >= OMK4_NS_PER_SEC && steps < max_steps) {
        p->accum_num -= OMK4_NS_PER_SEC;
        steps++;
    }

    /* Drop excess backlog if we hit max_steps to prevent spiral of death. */
    uint64_t max_rem = OMK4_NS_PER_SEC;
    if (p->accum_num >= max_rem) {
        p->accum_num = max_rem - 1;
    }
    return steps;
}

double omk4_platform_pacer_alpha(const Omk4Platform *p) {
    if (!p || p->headless) {
        return 1.0;
    }
    return (double)p->accum_num / (double)OMK4_NS_PER_SEC;
}

void omk4_platform_pacer_wait_next_tick(Omk4Platform *p) {
    if (!p || p->headless || p->vsync) {
        return;
    }
    if (p->accum_num < OMK4_NS_PER_SEC) {
        uint64_t rem_ns = (OMK4_NS_PER_SEC - p->accum_num) / (uint64_t)p->tick_hz;
        if (rem_ns > 1500000ULL) {
            SDL_DelayNS(rem_ns - 1000000ULL);
        }
    }
}

bool omk4_platform_get_pref_dir(char *out_dir, size_t out_cap) {
    if (!out_dir || out_cap == 0u) {
        return false;
    }
    out_dir[0] = '\0';
    char *pref = SDL_GetPrefPath("OpenMK4", "OpenMK4");
    if (!pref) {
        return false;
    }
    plat_copy_str(out_dir, out_cap, pref);
    SDL_free(pref);
    size_t len = strlen(out_dir);
    while (len > 1u && (out_dir[len - 1u] == '/' || out_dir[len - 1u] == '\\')) {
        if (len == 3u && out_dir[1] == ':') {
            break;
        }
        out_dir[--len] = '\0';
    }
    return out_dir[0] != '\0';
}

static void SDLCALL omk4_sdl_dialog_cb(void *userdata,
                                       const char *const *filelist,
                                       int filter) {
    (void)filter;
    Omk4Platform *p = (Omk4Platform *)userdata;
    if (!p) {
        return;
    }
    if (p->dialog_mutex) {
        SDL_LockMutex(p->dialog_mutex);
    }
    if (!filelist) {
        p->dialog_state = OMK4_DIALOG_ERROR;
        const char *err = SDL_GetError();
        plat_copy_str(p->dialog_error, sizeof(p->dialog_error),
                      (err && err[0]) ? err : "Native file dialog unavailable.");
        p->dialog_path[0] = '\0';
    } else if (!filelist[0] || !filelist[0][0]) {
        p->dialog_state   = OMK4_DIALOG_CANCELLED;
        p->dialog_path[0] = '\0';
        p->dialog_error[0] = '\0';
    } else {
        p->dialog_state = OMK4_DIALOG_SELECTED;
        plat_copy_str(p->dialog_path, sizeof(p->dialog_path), filelist[0]);
        p->dialog_error[0] = '\0';
    }
    if (p->dialog_mutex) {
        SDL_UnlockMutex(p->dialog_mutex);
    }
}

static const SDL_DialogFileFilter k_disk_image_filters[] = {
    { "MK4 Disk Images (*.cue, *.iso, *.bin)", "cue;iso;bin" },
    { "MK4 Archive (FILESYS.DAT)",             "dat"         },
    { "All Files",                             "*"           }
};

static const SDL_DialogFileFilter k_gold_disc_filters[] = {
    { "Mortal Kombat Gold (*.chd, *.gdi)", "chd;gdi" },
    { "All Files",                         "*"       }
};

static const SDL_DialogFileFilter k_prototype_filters[] = {
    { "Mortal Kombat 4 prototype (MK4S4FL.elf)", "elf" },
    { "All Files",                               "*"   }
};

bool omk4_platform_show_folder_dialog(Omk4Platform *p,
                                      const char *default_location) {
    if (!p || !p->window) {
        return false;
    }
    if (p->headless) {
        if (p->dialog_mutex) SDL_LockMutex(p->dialog_mutex);
        p->dialog_state = OMK4_DIALOG_ERROR;
        plat_copy_str(p->dialog_error, sizeof(p->dialog_error),
                      "OS file dialog unavailable in headless mode.");
        if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);
        return false;
    }
    if (p->dialog_mutex) SDL_LockMutex(p->dialog_mutex);
    if (p->dialog_state == OMK4_DIALOG_PENDING) {
        if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);
        return false;
    }
    p->dialog_state    = OMK4_DIALOG_PENDING;
    p->dialog_path[0]  = '\0';
    p->dialog_error[0] = '\0';
    if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);

    SDL_ShowOpenFolderDialog(omk4_sdl_dialog_cb,
                             p,
                             p->window,
                             (default_location && default_location[0]) ? default_location : NULL,
                             false);
    return true;
}

static bool show_file_dialog(Omk4Platform *p,
                             const SDL_DialogFileFilter *filters,
                             int filter_count,
                             const char *default_location) {
    if (!p || !p->window) {
        return false;
    }
    if (p->headless) {
        if (p->dialog_mutex) SDL_LockMutex(p->dialog_mutex);
        p->dialog_state = OMK4_DIALOG_ERROR;
        plat_copy_str(p->dialog_error, sizeof(p->dialog_error),
                      "OS file dialog unavailable in headless mode.");
        if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);
        return false;
    }
    if (p->dialog_mutex) SDL_LockMutex(p->dialog_mutex);
    if (p->dialog_state == OMK4_DIALOG_PENDING) {
        if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);
        return false;
    }
    p->dialog_state    = OMK4_DIALOG_PENDING;
    p->dialog_path[0]  = '\0';
    p->dialog_error[0] = '\0';
    if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);

    SDL_ShowOpenFileDialog(omk4_sdl_dialog_cb,
                           p,
                           p->window,
                           filters,
                           filter_count,
                           (default_location && default_location[0]) ? default_location : NULL,
                           false);
    return true;
}

bool omk4_platform_show_disk_image_dialog(Omk4Platform *p,
                                          const char *default_location) {
    return show_file_dialog(p, k_disk_image_filters,
                            (int)(sizeof(k_disk_image_filters) / sizeof(k_disk_image_filters[0])),
                            default_location);
}

bool omk4_platform_show_gold_dialog(Omk4Platform *p,
                                    const char *default_location) {
    return show_file_dialog(p, k_gold_disc_filters,
                            (int)(sizeof(k_gold_disc_filters) / sizeof(k_gold_disc_filters[0])),
                            default_location);
}

bool omk4_platform_show_prototype_dialog(Omk4Platform *p,
                                         const char *default_location) {
    return show_file_dialog(p, k_prototype_filters,
                            (int)(sizeof(k_prototype_filters) / sizeof(k_prototype_filters[0])),
                            default_location);
}

Omk4DialogResult omk4_platform_poll_dialog(Omk4Platform *p,
                                           char *out_path,
                                           size_t out_cap,
                                           char *out_err,
                                           size_t err_cap) {
    if (out_path && out_cap > 0u) out_path[0] = '\0';
    if (out_err && err_cap > 0u) out_err[0] = '\0';
    if (!p) {
        return OMK4_DIALOG_IDLE;
    }
    if (p->dialog_mutex) SDL_LockMutex(p->dialog_mutex);
    Omk4DialogResult res = p->dialog_state;
    if (res == OMK4_DIALOG_SELECTED) {
        plat_copy_str(out_path, out_cap, p->dialog_path);
        p->dialog_state   = OMK4_DIALOG_IDLE;
        p->dialog_path[0] = '\0';
    } else if (res == OMK4_DIALOG_ERROR) {
        plat_copy_str(out_err, err_cap, p->dialog_error);
        p->dialog_state    = OMK4_DIALOG_IDLE;
        p->dialog_error[0] = '\0';
    } else if (res == OMK4_DIALOG_CANCELLED) {
        p->dialog_state = OMK4_DIALOG_IDLE;
    }
    if (p->dialog_mutex) SDL_UnlockMutex(p->dialog_mutex);
    return res;
}

bool omk4_platform_pop_dropped_path(Omk4Platform *p,
                                    char *out_path,
                                    size_t out_cap) {
    if (!p || !p->has_dropped_path) {
        return false;
    }
    plat_copy_str(out_path, out_cap, p->dropped_path);
    p->has_dropped_path = false;
    p->dropped_path[0]  = '\0';
    return out_path && out_path[0] != '\0';
}

void omk4_platform_set_text_input(Omk4Platform *p, bool enabled) {
    if (!p || !p->window) {
        return;
    }
    if (enabled == p->text_input_active) {
        return;
    }
    p->text_input_active  = enabled;
    p->text_queue_len     = 0u;
    p->text_queue[0]      = '\0';
    p->text_key_backspace = false;
    p->text_key_enter     = false;
    p->text_key_escape    = false;
    p->text_key_paste     = false;
    if (!p->headless) {
        if (enabled) {
            SDL_StartTextInput(p->window);
        } else {
            SDL_StopTextInput(p->window);
        }
    }
}

size_t omk4_platform_pop_text_input(Omk4Platform *p,
                                    char *out_utf8,
                                    size_t out_cap) {
    if (!p || p->text_queue_len == 0u || !out_utf8 || out_cap == 0u) {
        if (out_utf8 && out_cap > 0u) out_utf8[0] = '\0';
        return 0u;
    }
    size_t n = p->text_queue_len < (out_cap - 1u) ? p->text_queue_len : (out_cap - 1u);
    memcpy(out_utf8, p->text_queue, n);
    out_utf8[n]        = '\0';
    p->text_queue_len  = 0u;
    p->text_queue[0]   = '\0';
    return n;
}

bool omk4_platform_pop_text_keys(Omk4Platform *p,
                                 bool *out_backspace,
                                 bool *out_enter,
                                 bool *out_escape,
                                 bool *out_paste) {
    if (!p) {
        return false;
    }
    bool any = p->text_key_backspace || p->text_key_enter ||
               p->text_key_escape || p->text_key_paste;
    if (out_backspace) *out_backspace = p->text_key_backspace;
    if (out_enter) *out_enter         = p->text_key_enter;
    if (out_escape) *out_escape       = p->text_key_escape;
    if (out_paste) *out_paste         = p->text_key_paste;
    p->text_key_backspace = false;
    p->text_key_enter     = false;
    p->text_key_escape    = false;
    p->text_key_paste     = false;
    return any;
}

bool omk4_platform_get_clipboard_text(char *out_utf8, size_t out_cap) {
    if (!out_utf8 || out_cap == 0u) {
        return false;
    }
    out_utf8[0] = '\0';
    char *txt = SDL_GetClipboardText();
    if (!txt) {
        return false;
    }
    plat_copy_str(out_utf8, out_cap, txt);
    SDL_free(txt);
    return out_utf8[0] != '\0';
}

struct Omk4Thread {
    SDL_Thread *handle;
};

struct Omk4Mutex {
    SDL_Mutex *handle;
};

Omk4Thread *omk4_platform_thread_create(int (*fn)(void *),
                                        const char *name,
                                        void *userdata) {
    if (!fn) {
        return NULL;
    }
    Omk4Thread *t = (Omk4Thread *)calloc(1, sizeof(*t));
    if (!t) {
        return NULL;
    }
    t->handle = SDL_CreateThread(fn, name ? name : "omk4_worker", userdata);
    if (!t->handle) {
        free(t);
        return NULL;
    }
    return t;
}

int omk4_platform_thread_wait(Omk4Thread *t) {
    if (!t) {
        return -1;
    }
    int status = 0;
    if (t->handle) {
        SDL_WaitThread(t->handle, &status);
        t->handle = NULL;
    }
    free(t);
    return status;
}

Omk4Mutex *omk4_platform_mutex_create(void) {
    Omk4Mutex *m = (Omk4Mutex *)calloc(1, sizeof(*m));
    if (!m) {
        return NULL;
    }
    m->handle = SDL_CreateMutex();
    if (!m->handle) {
        free(m);
        return NULL;
    }
    return m;
}

void omk4_platform_mutex_destroy(Omk4Mutex *m) {
    if (!m) {
        return;
    }
    if (m->handle) {
        SDL_DestroyMutex(m->handle);
        m->handle = NULL;
    }
    free(m);
}

void omk4_platform_mutex_lock(Omk4Mutex *m) {
    if (m && m->handle) {
        SDL_LockMutex(m->handle);
    }
}

void omk4_platform_mutex_unlock(Omk4Mutex *m) {
    if (m && m->handle) {
        SDL_UnlockMutex(m->handle);
    }
}
