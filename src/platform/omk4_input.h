/* OpenMK4 SDL3 input subsystem: keyboard, mouse, and SDL_Gamepad polling,
 * deterministic 32-bit MK4 P1/P2 action masks, menu navigation with repeat,
 * system hotkeys, runtime key/button rebinding with config persistence, and
 * synthetic/replay/rollback input injection hooks. */
#ifndef OMK4_INPUT_H
#define OMK4_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "omk4_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define OMK4_MAX_PLAYERS 2

typedef enum Omk4ActionSlot {
    OMK4_ACTION_UP = 0,
    OMK4_ACTION_DOWN,
    OMK4_ACTION_LEFT,
    OMK4_ACTION_RIGHT,
    OMK4_ACTION_HP,            /* High Punch */
    OMK4_ACTION_LP,            /* Low Punch */
    OMK4_ACTION_HK,            /* High Kick */
    OMK4_ACTION_LK,            /* Low Kick */
    OMK4_ACTION_BLK,           /* Block */
    OMK4_ACTION_RUN,           /* Run */
    OMK4_ACTION_START,         /* Start / Confirm */
    OMK4_ACTION_SELECT,        /* Select / Back */
    OMK4_ACTION_SIDESTEP_UP,   /* Dedicated 3D sidestep into background */
    OMK4_ACTION_SIDESTEP_DOWN, /* Dedicated 3D sidestep into foreground */
    OMK4_ACTION_THROW,         /* Optional throw shortcut */
    OMK4_ACTION_WEAPON,        /* Optional weapon draw/drop shortcut */
    OMK4_INPUT_ACTION_COUNT
} Omk4ActionSlot;

/* Deterministic 32-bit player input bitmasks (bit i == Omk4ActionSlot i). */
enum {
    OMK4_BTN_UP            = (1u << OMK4_ACTION_UP),
    OMK4_BTN_DOWN          = (1u << OMK4_ACTION_DOWN),
    OMK4_BTN_LEFT          = (1u << OMK4_ACTION_LEFT),
    OMK4_BTN_RIGHT         = (1u << OMK4_ACTION_RIGHT),
    OMK4_BTN_HP            = (1u << OMK4_ACTION_HP),
    OMK4_BTN_LP            = (1u << OMK4_ACTION_LP),
    OMK4_BTN_HK            = (1u << OMK4_ACTION_HK),
    OMK4_BTN_LK            = (1u << OMK4_ACTION_LK),
    OMK4_BTN_BLK           = (1u << OMK4_ACTION_BLK),
    OMK4_BTN_RUN           = (1u << OMK4_ACTION_RUN),
    OMK4_BTN_START         = (1u << OMK4_ACTION_START),
    OMK4_BTN_SELECT        = (1u << OMK4_ACTION_SELECT),
    OMK4_BTN_SIDESTEP_UP   = (1u << OMK4_ACTION_SIDESTEP_UP),
    OMK4_BTN_SIDESTEP_DOWN = (1u << OMK4_ACTION_SIDESTEP_DOWN),
    OMK4_BTN_THROW         = (1u << OMK4_ACTION_THROW),
    OMK4_BTN_WEAPON        = (1u << OMK4_ACTION_WEAPON)
};

/* Menu navigation bitmask (bit 15 marks auto-repeat, matching MK4 convention). */
enum {
    OMK4_MENU_UP      = (1u << 0),
    OMK4_MENU_DOWN    = (1u << 1),
    OMK4_MENU_LEFT    = (1u << 2),
    OMK4_MENU_RIGHT   = (1u << 3),
    OMK4_MENU_CONFIRM = (1u << 4),
    OMK4_MENU_CANCEL  = (1u << 5),
    OMK4_MENU_PAUSE   = (1u << 6),
    OMK4_MENU_REPEAT  = (1u << 15)
};

/* System/engine hotkeys (one-shot rising edges per tick). */
enum {
    OMK4_HOTKEY_FULLSCREEN         = (1u << 0),
    OMK4_HOTKEY_SCREENSHOT         = (1u << 1),
    OMK4_HOTKEY_TOGGLE_RENDER_MODE = (1u << 2),
    OMK4_HOTKEY_DUMP_TEXTURES      = (1u << 3),
    OMK4_HOTKEY_MUTE               = (1u << 4),
    OMK4_HOTKEY_DEBUG_HUD          = (1u << 5),
    OMK4_HOTKEY_QUICK_RESET        = (1u << 6),
    OMK4_HOTKEY_QUIT               = (1u << 7),
    OMK4_HOTKEY_ASSET_SETUP        = (1u << 8),
    OMK4_HOTKEY_GRAPHICS_MENU      = (1u << 9)
};

/* Per-action physical binding (SDL scancode/gamepad codes stored as ints so
 * callers do not need to include SDL3 headers). 0 / -1 means unbound. */
typedef struct Omk4ActionBinding {
    int     key_primary;      /* SDL_Scancode (0 = unbound) */
    int     key_secondary;    /* Optional alternate SDL_Scancode (0 = unbound) */
    uint8_t mouse_button;     /* SDL_BUTTON_* 1..5 (0 = unbound) */
    int     gamepad_button;   /* SDL_GamepadButton (-1 = unbound) */
    int     gamepad_axis;     /* SDL_GamepadAxis (-1 = unbound) */
    int8_t  gamepad_axis_dir; /* -1 for negative, +1 for positive, 0 = unused */
} Omk4ActionBinding;

/* Callback for deterministic trace replay or rollback netcode input injection.
 * Return true to replace the player's polled hardware mask with *out_mask. */
typedef bool (*Omk4InputOverrideFn)(int player,
                                    uint32_t sim_frame,
                                    uint32_t *out_mask,
                                    void *userdata);

/* Generic key-value callbacks for config persistence (adapted to omk4_config). */
typedef const char *(*Omk4InputConfigGetFn)(void *ctx,
                                            const char *section,
                                            const char *key);
typedef void (*Omk4InputConfigSetFn)(void *ctx,
                                     const char *section,
                                     const char *key,
                                     const char *value);

typedef struct Omk4Input Omk4Input;

Omk4Input *omk4_input_create(void);
void       omk4_input_destroy(Omk4Input *input);

/* Restore default P1/P2 keyboard, mouse, and gamepad bindings. */
void omk4_input_reset_defaults(Omk4Input *input);

/* Feed an SDL_Event pointer (called automatically by omk4_platform_poll_events). */
void omk4_input_handle_sdl_event(Omk4Input *input, const void *sdl_event);

/* Poll current hardware state and compute deterministic P1/P2/menu/hotkey masks
 * for sim_frame. Call once per 60 Hz simulation tick. */
void omk4_input_update(Omk4Input *input, uint32_t sim_frame);

/* Player masks for current tick (player = 0 for P1, 1 for P2). */
uint32_t omk4_input_get_mask(const Omk4Input *input, int player);
uint32_t omk4_input_get_pressed(const Omk4Input *input, int player);
uint32_t omk4_input_get_released(const Omk4Input *input, int player);

/* Aggregated menu navigation masks (from P1/P2 dirs, arrows, Enter/Space/Esc,
 * and gamepads). get_menu_pressed() includes held auto-repeat (with OMK4_MENU_REPEAT). */
uint32_t omk4_input_get_menu_mask(const Omk4Input *input);
uint32_t omk4_input_get_menu_pressed(const Omk4Input *input);
bool     omk4_input_any_confirm_pressed(const Omk4Input *input);

/* One-shot system hotkeys triggered since last omk4_input_update(). */
uint32_t omk4_input_get_hotkeys(const Omk4Input *input);

/* Current mouse cursor coordinates (window pixels) and button bitmask. */
void omk4_input_get_mouse(const Omk4Input *input,
                          float *out_x,
                          float *out_y,
                          uint32_t *out_buttons);

/* Number of currently opened SDL_Gamepad devices. */
int omk4_input_connected_gamepads(const Omk4Input *input);

/* Synthetic / trace replay / rollback netcode injection hooks. */
void omk4_input_set_override(Omk4Input *input,
                             int player,
                             uint32_t mask,
                             bool enabled);
void omk4_input_clear_overrides(Omk4Input *input);
void omk4_input_set_callback(Omk4Input *input,
                             Omk4InputOverrideFn fn,
                             void *userdata);

/* Map a CD MK4.EXE Win32 VK code (from M6 trace scripts) to player index and
 * OMK4_BTN_* mask. Returns true if recognized (including 0x0D Enter -> P1 START). */
bool omk4_input_vk_to_player_btn(uint8_t win32_vk,
                                 int *out_player,
                                 uint32_t *out_btn_mask);

/* Runtime key/mouse/gamepad rebinding API. */
const char *omk4_input_action_name(Omk4ActionSlot slot);
bool        omk4_input_get_binding(const Omk4Input *input,
                                   int player,
                                   Omk4ActionSlot slot,
                                   Omk4ActionBinding *out_binding);
bool        omk4_input_set_binding(Omk4Input *input,
                                   int player,
                                   Omk4ActionSlot slot,
                                   const Omk4ActionBinding *binding);
bool        omk4_input_bind_key(Omk4Input *input,
                                int player,
                                Omk4ActionSlot slot,
                                int sdl_scancode,
                                bool secondary);
bool        omk4_input_bind_mouse(Omk4Input *input,
                                  int player,
                                  Omk4ActionSlot slot,
                                  uint8_t mouse_button);
bool        omk4_input_bind_gamepad(Omk4Input *input,
                                    int player,
                                    Omk4ActionSlot slot,
                                    int sdl_gamepad_button);

/* Interactive "Press any key/button..." rebind capture flow.
 * While active, the next key press, mouse click, or gamepad button press
 * binds (player, slot) and exits capture mode (Esc cancels without saving). */
void omk4_input_begin_rebind(Omk4Input *input, int player, Omk4ActionSlot slot);
void omk4_input_cancel_rebind(Omk4Input *input);
bool omk4_input_is_rebinding(const Omk4Input *input,
                             int *out_player,
                             Omk4ActionSlot *out_slot);
bool omk4_input_rebind_just_completed(Omk4Input *input);

/* Human-readable / config-file binding serialization. */
void omk4_input_format_binding(const Omk4ActionBinding *binding,
                               char *buf,
                               size_t buf_size);
bool omk4_input_parse_binding(const char *str, Omk4ActionBinding *out_binding);

/* Persist/restore all P1/P2 bindings via key-value config callbacks. */
void omk4_input_load_bindings_kv(Omk4Input *input,
                                 Omk4InputConfigGetFn getter,
                                 void *ctx);
void omk4_input_save_bindings_kv(const Omk4Input *input,
                                 Omk4InputConfigSetFn setter,
                                 void *ctx);

/* Sync P1/P2 primary keyboard & gamepad bindings directly with Omk4Config. */
void omk4_input_apply_config(Omk4Input *input, const Omk4Config *cfg);
void omk4_input_write_config(const Omk4Input *input, Omk4Config *cfg);

#ifdef __cplusplus
}
#endif

#endif /* OMK4_INPUT_H */
