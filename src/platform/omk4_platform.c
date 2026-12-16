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
    int           drawable_w;
    int           drawable_h;
    bool          resized_dirty;
    bool          fullscreen;
    bool          headless;
    bool          vsync;
    bool          should_quit;
    bool          video_inited;
    bool          gamepad_inited;

    /* Rational fixed-timestep pacer: accum_num holds (elapsed_ns * tick_hz),
     * firing one tick per 1,000,000,000 units with zero rounding drift. */
    int      tick_hz;
    uint64_t last_ticks_ns;
    uint64_t accum_num;
};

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
        cfg->vsync = false;
        return true;
    }
    if (strcmp(arg, "--vsync") == 0) {
        cfg->vsync = true;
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
    p->vsync      = cfg.headless ? false : cfg.vsync;
    p->tick_hz    = cfg.tick_hz;
    p->drawable_w = cfg.width;
    p->drawable_h = cfg.height;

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
    SDL_GL_SetSwapInterval(p->vsync ? 1 : 0);

    if (!cfg.headless) {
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
        SDL_DestroyWindow(p->window);
        p->window = NULL;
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

bool omk4_platform_set_vsync(Omk4Platform *p, bool vsync) {
    if (!p) {
        return false;
    }
    if (p->headless) {
        p->vsync = false;
        return true;
    }
    if (!SDL_GL_SetSwapInterval(vsync ? 1 : 0)) {
        return false;
    }
    p->vsync = vsync;
    return true;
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
