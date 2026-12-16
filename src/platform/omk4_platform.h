/* OpenMK4 SDL3 platform layer: window, OpenGL 3.3 Core context, event pump,
 * fullscreen/resize management, headless offscreen mode, and deterministic
 * 60 Hz fixed-timestep pacing. */
#ifndef OMK4_PLATFORM_H
#define OMK4_PLATFORM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct Omk4Input;
typedef struct Omk4Platform Omk4Platform;

typedef struct Omk4PlatformConfig {
    const char *title;
    int         width;
    int         height;
    bool        fullscreen;
    bool        headless;
    bool        vsync;
    bool        resizable;
    int         tick_hz; /* Default: 60 */
} Omk4PlatformConfig;

/* Return sensible defaults: 1280x720 windowed, vsync on, 60 Hz tick. */
Omk4PlatformConfig omk4_platform_default_config(void);

/* Parse optional platform CLI flags at argv[*index] (--headless, --fullscreen,
 * --width N, --height N, --no-vsync). Advances *index if consumed and returns
 * true; returns false if argv[*index] is not a platform flag. */
bool omk4_platform_parse_cli_arg(Omk4PlatformConfig *cfg,
                                 int argc,
                                 char **argv,
                                 int *index);

/* Initialize SDL3 video + OpenGL 3.3 Core context (hidden window when headless).
 * Returns NULL on failure (error message printed to stderr). */
Omk4Platform *omk4_platform_create(const Omk4PlatformConfig *cfg);

/* Destroy OpenGL context, window, and platform resources. Safe on NULL. */
void omk4_platform_destroy(Omk4Platform *platform);

/* Pump all pending SDL3 events, updating quit/resize/fullscreen state and
 * forwarding keyboard/mouse/gamepad events to input (if non-NULL). */
void omk4_platform_poll_events(Omk4Platform *platform, struct Omk4Input *input);

/* True once window close or quit event has been received. */
bool omk4_platform_should_quit(const Omk4Platform *platform);

/* Programmatically request application exit. */
void omk4_platform_request_quit(Omk4Platform *platform);

/* Query current drawable framebuffer size in physical pixels. */
void omk4_platform_get_drawable_size(const Omk4Platform *platform,
                                     int *out_width,
                                     int *out_height);

/* Returns true once after a window resize and writes the new pixel size. */
bool omk4_platform_was_resized(Omk4Platform *platform,
                               int *out_width,
                               int *out_height);

/* Toggle or explicitly set borderless desktop fullscreen. */
bool omk4_platform_set_fullscreen(Omk4Platform *platform, bool fullscreen);
bool omk4_platform_toggle_fullscreen(Omk4Platform *platform);
bool omk4_platform_is_fullscreen(const Omk4Platform *platform);

/* Enable or disable swap-interval vsync. */
bool omk4_platform_set_vsync(Omk4Platform *platform, bool vsync);

/* Update window title bar text (no-op in headless mode). */
void omk4_platform_set_title(Omk4Platform *platform, const char *title);

/* True when created with headless=true. */
bool omk4_platform_is_headless(const Omk4Platform *platform);

/* Make this platform's OpenGL 3.3 Core context current on the calling thread. */
bool omk4_platform_make_gl_current(Omk4Platform *platform);

/* Present backbuffer (no-op swap in headless offscreen mode). */
void omk4_platform_swap_buffers(Omk4Platform *platform);

/* Resolve an OpenGL function pointer via SDL_GL_GetProcAddress. */
void *omk4_platform_get_gl_proc(const char *proc_name);

/* Monotonic nanosecond timestamp and sleep utilities. */
uint64_t omk4_platform_ticks_ns(void);
void     omk4_platform_sleep_ns(uint64_t ns);

/* Deterministic fixed-timestep (60 Hz) accumulator pacer.
 * - Call pacer_reset() when entering gameplay or resuming after a long pause.
 * - Call pacer_advance(platform, max_steps) once per frame; returns the number
 *   of fixed simulation ticks to execute (always 1 in headless mode).
 * - Call pacer_wait_next_tick() when vsync is disabled to avoid busy-spinning. */
void   omk4_platform_pacer_reset(Omk4Platform *platform);
int    omk4_platform_pacer_advance(Omk4Platform *platform, int max_steps);
double omk4_platform_pacer_alpha(const Omk4Platform *platform);
void   omk4_platform_pacer_wait_next_tick(Omk4Platform *platform);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_PLATFORM_H */
