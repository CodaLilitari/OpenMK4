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
    int         vsync_mode; /* 0=OFF, 1=ON, 2=ADAPTIVE (-1 with fallback to 1) */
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

/* Query current logical window size (for mapping mouse coordinates on HiDPI). */
void omk4_platform_get_window_size(const Omk4Platform *platform,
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

/* Resize logical window (windowed mode; re-centers window on desktop). */
bool omk4_platform_set_window_size(Omk4Platform *platform, int width, int height);

/* Enable/disable swap-interval vsync or set explicit mode (0=OFF, 1=ON, 2=ADAPTIVE). */
bool omk4_platform_set_vsync(Omk4Platform *platform, bool vsync);
bool omk4_platform_set_vsync_mode(Omk4Platform *platform, int mode);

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

/* Per-user writable configuration/asset directory (Windows AppData, macOS
 * Application Support, Linux XDG data home). Creates directory if needed. */
bool omk4_platform_get_pref_dir(char *out_dir, size_t out_cap);

/* Native OS folder & disk-image file dialogs (SDL3 async dialogs). */
typedef enum Omk4DialogResult {
    OMK4_DIALOG_IDLE = 0,
    OMK4_DIALOG_PENDING,
    OMK4_DIALOG_SELECTED,
    OMK4_DIALOG_CANCELLED,
    OMK4_DIALOG_ERROR
} Omk4DialogResult;

bool omk4_platform_show_folder_dialog(Omk4Platform *platform,
                                      const char *default_location);
bool omk4_platform_show_disk_image_dialog(Omk4Platform *platform,
                                          const char *default_location);
/* For the player's copy of Mortal Kombat Gold, a Dreamcast disc. */
bool omk4_platform_show_gold_dialog(Omk4Platform *platform,
                                    const char *default_location);
/* And for the program of the Dreamcast prototype. */
bool omk4_platform_show_prototype_dialog(Omk4Platform *platform,
                                         const char *default_location);
Omk4DialogResult omk4_platform_poll_dialog(Omk4Platform *platform,
                                           char *out_path,
                                           size_t out_cap,
                                           char *out_err,
                                           size_t err_cap);

/* Drag-and-drop file/folder path received on the window. */
bool omk4_platform_pop_dropped_path(Omk4Platform *platform,
                                    char *out_path,
                                    size_t out_cap);

/* Manual text-input & clipboard helpers (fallback when OS dialogs unavailable). */
void   omk4_platform_set_text_input(Omk4Platform *platform, bool enabled);
size_t omk4_platform_pop_text_input(Omk4Platform *platform,
                                    char *out_utf8,
                                    size_t out_cap);
bool   omk4_platform_pop_text_keys(Omk4Platform *platform,
                                   bool *out_backspace,
                                   bool *out_enter,
                                   bool *out_escape,
                                   bool *out_paste);
bool   omk4_platform_get_clipboard_text(char *out_utf8, size_t out_cap);

/* Lightweight portable thread/mutex wrappers (keeps SDL3 isolated in platform). */
typedef struct Omk4Thread Omk4Thread;
typedef struct Omk4Mutex  Omk4Mutex;

Omk4Thread *omk4_platform_thread_create(int (*fn)(void *),
                                        const char *name,
                                        void *userdata);
int         omk4_platform_thread_wait(Omk4Thread *thread);
Omk4Mutex  *omk4_platform_mutex_create(void);
void        omk4_platform_mutex_destroy(Omk4Mutex *mutex);
void        omk4_platform_mutex_lock(Omk4Mutex *mutex);
void        omk4_platform_mutex_unlock(Omk4Mutex *mutex);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_PLATFORM_H */
