/* OpenMK4 SDL3 input implementation: keyboard, mouse, SDL_Gamepad polling,
 * deterministic 32-bit P1/P2 masks, menu auto-repeat, runtime rebinding with
 * config serialization, and synthetic/replay/rollback override hooks. */
#include "omk4_input.h"

#include <SDL3/SDL.h>

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define OMK4_GAMEPAD_DEADZONE   11468 /* ~35% of 32767 */
#define OMK4_TRIGGER_THRESHOLD  10000 /* ~30% trigger press */
#define OMK4_MENU_REPEAT_DELAY  20    /* 333 ms at 60 Hz */
#define OMK4_MENU_REPEAT_RATE   6     /* 100 ms at 60 Hz */

struct Omk4Input {
    Omk4ActionBinding bindings[OMK4_MAX_PLAYERS][OMK4_INPUT_ACTION_COUNT];

    uint32_t cur_mask[OMK4_MAX_PLAYERS];
    uint32_t prev_mask[OMK4_MAX_PLAYERS];

    uint32_t menu_cur;
    uint32_t menu_prev;
    uint32_t menu_pressed;
    uint32_t menu_hold_frames;

    uint32_t pending_hotkeys;
    uint32_t cur_hotkeys;

    float    mouse_x;
    float    mouse_y;
    uint32_t mouse_buttons;

    /* Connected gamepads mapped to player slots 0..1 */
    SDL_Gamepad   *gamepads[OMK4_MAX_PLAYERS];
    SDL_JoystickID gamepad_ids[OMK4_MAX_PLAYERS];

    /* Synthetic / replay / netcode overrides */
    bool                override_enabled[OMK4_MAX_PLAYERS];
    uint32_t            override_mask[OMK4_MAX_PLAYERS];
    Omk4InputOverrideFn override_cb;
    void               *override_cb_userdata;

    /* Interactive rebinding state */
    bool           rebinding;
    int            rebind_player;
    Omk4ActionSlot rebind_slot;
    bool           rebind_completed;
};

static const char *const k_action_names[OMK4_INPUT_ACTION_COUNT] = {
    "up",
    "down",
    "left",
    "right",
    "hp",
    "lp",
    "hk",
    "lk",
    "blk",
    "run",
    "start",
    "select",
    "sidestep_up",
    "sidestep_down",
    "throw",
    "weapon"
};

static Omk4ActionBinding make_binding(int key1,
                                      int key2,
                                      uint8_t mouse_btn,
                                      int pad_btn,
                                      int pad_axis,
                                      int8_t axis_dir) {
    Omk4ActionBinding b;
    b.key_primary      = key1;
    b.key_secondary    = key2;
    b.mouse_button     = mouse_btn;
    b.gamepad_button   = pad_btn;
    b.gamepad_axis     = pad_axis;
    b.gamepad_axis_dir = axis_dir;
    return b;
}

static void attach_gamepad(Omk4Input *in, SDL_JoystickID id) {
    if (!in || id == 0) {
        return;
    }
    for (int i = 0; i < OMK4_MAX_PLAYERS; ++i) {
        if (in->gamepads[i] && in->gamepad_ids[i] == id) {
            return; /* Already attached */
        }
    }
    for (int i = 0; i < OMK4_MAX_PLAYERS; ++i) {
        if (!in->gamepads[i]) {
            SDL_Gamepad *gp = SDL_OpenGamepad(id);
            if (gp) {
                in->gamepads[i]    = gp;
                in->gamepad_ids[i] = id;
            }
            return;
        }
    }
}

static void detach_gamepad(Omk4Input *in, SDL_JoystickID id) {
    if (!in) {
        return;
    }
    for (int i = 0; i < OMK4_MAX_PLAYERS; ++i) {
        if (in->gamepads[i] && in->gamepad_ids[i] == id) {
            SDL_CloseGamepad(in->gamepads[i]);
            in->gamepads[i]    = NULL;
            in->gamepad_ids[i] = 0;
            return;
        }
    }
}

static void scan_existing_gamepads(Omk4Input *in) {
    if (!in) {
        return;
    }
    int             count = 0;
    SDL_JoystickID *ids   = SDL_GetGamepads(&count);
    if (!ids) {
        return;
    }
    for (int i = 0; i < count; ++i) {
        attach_gamepad(in, ids[i]);
    }
    SDL_free(ids);
}

void omk4_input_reset_defaults(Omk4Input *in) {
    if (!in) {
        return;
    }

    /* Player 1: WASD movement, U/J/I/K attacks, O/Space block, L/LShift run,
     * 1/Return start, Backspace select, Q/E sidestep, H throw, R weapon. */
    Omk4ActionBinding *p1 = in->bindings[0];
    p1[OMK4_ACTION_UP]            = make_binding(SDL_SCANCODE_W, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_AXIS_LEFTY, -1);
    p1[OMK4_ACTION_DOWN]          = make_binding(SDL_SCANCODE_S, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_AXIS_LEFTY, +1);
    p1[OMK4_ACTION_LEFT]          = make_binding(SDL_SCANCODE_A, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_AXIS_LEFTX, -1);
    p1[OMK4_ACTION_RIGHT]         = make_binding(SDL_SCANCODE_D, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_AXIS_LEFTX, +1);
    p1[OMK4_ACTION_HP]            = make_binding(SDL_SCANCODE_U, SDL_SCANCODE_T, 0, SDL_GAMEPAD_BUTTON_WEST, -1, 0);
    p1[OMK4_ACTION_LP]            = make_binding(SDL_SCANCODE_J, SDL_SCANCODE_G, 0, SDL_GAMEPAD_BUTTON_SOUTH, -1, 0);
    p1[OMK4_ACTION_HK]            = make_binding(SDL_SCANCODE_I, SDL_SCANCODE_Y, 0, SDL_GAMEPAD_BUTTON_NORTH, -1, 0);
    p1[OMK4_ACTION_LK]            = make_binding(SDL_SCANCODE_K, 0, 0, SDL_GAMEPAD_BUTTON_EAST, -1, 0);
    p1[OMK4_ACTION_BLK]           = make_binding(SDL_SCANCODE_O, SDL_SCANCODE_SPACE, 0, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, +1);
    p1[OMK4_ACTION_RUN]           = make_binding(SDL_SCANCODE_L, SDL_SCANCODE_LSHIFT, 0, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, +1);
    p1[OMK4_ACTION_START]         = make_binding(SDL_SCANCODE_RETURN, SDL_SCANCODE_1, 0, SDL_GAMEPAD_BUTTON_START, -1, 0);
    p1[OMK4_ACTION_SELECT]        = make_binding(SDL_SCANCODE_BACKSPACE, 0, 0, SDL_GAMEPAD_BUTTON_BACK, -1, 0);
    p1[OMK4_ACTION_SIDESTEP_UP]   = make_binding(SDL_SCANCODE_Q, 0, 0, -1, -1, 0);
    p1[OMK4_ACTION_SIDESTEP_DOWN] = make_binding(SDL_SCANCODE_E, 0, 0, -1, -1, 0);
    p1[OMK4_ACTION_THROW]         = make_binding(SDL_SCANCODE_H, 0, 0, SDL_GAMEPAD_BUTTON_RIGHT_STICK, -1, 0);
    p1[OMK4_ACTION_WEAPON]        = make_binding(SDL_SCANCODE_R, 0, 0, SDL_GAMEPAD_BUTTON_LEFT_STICK, -1, 0);

    /* Player 2: Arrow keys + Numpad (aligned with MK4 PC defaults) + Gamepad 2. */
    Omk4ActionBinding *p2 = in->bindings[1];
    p2[OMK4_ACTION_UP]            = make_binding(SDL_SCANCODE_UP, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_AXIS_LEFTY, -1);
    p2[OMK4_ACTION_DOWN]          = make_binding(SDL_SCANCODE_DOWN, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_DOWN, SDL_GAMEPAD_AXIS_LEFTY, +1);
    p2[OMK4_ACTION_LEFT]          = make_binding(SDL_SCANCODE_LEFT, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_AXIS_LEFTX, -1);
    p2[OMK4_ACTION_RIGHT]         = make_binding(SDL_SCANCODE_RIGHT, 0, 0, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_AXIS_LEFTX, +1);
    p2[OMK4_ACTION_HP]            = make_binding(SDL_SCANCODE_KP_7, 0, 0, SDL_GAMEPAD_BUTTON_WEST, -1, 0);
    p2[OMK4_ACTION_LP]            = make_binding(SDL_SCANCODE_KP_4, 0, 0, SDL_GAMEPAD_BUTTON_SOUTH, -1, 0);
    p2[OMK4_ACTION_HK]            = make_binding(SDL_SCANCODE_KP_9, 0, 0, SDL_GAMEPAD_BUTTON_NORTH, -1, 0);
    p2[OMK4_ACTION_LK]            = make_binding(SDL_SCANCODE_KP_6, 0, 0, SDL_GAMEPAD_BUTTON_EAST, -1, 0);
    p2[OMK4_ACTION_BLK]           = make_binding(SDL_SCANCODE_KP_8, SDL_SCANCODE_RCTRL, 0, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, +1);
    p2[OMK4_ACTION_RUN]           = make_binding(SDL_SCANCODE_KP_5, SDL_SCANCODE_RSHIFT, 0, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, +1);
    p2[OMK4_ACTION_START]         = make_binding(SDL_SCANCODE_2, SDL_SCANCODE_KP_ENTER, 0, SDL_GAMEPAD_BUTTON_START, -1, 0);
    p2[OMK4_ACTION_SELECT]        = make_binding(SDL_SCANCODE_KP_0, 0, 0, SDL_GAMEPAD_BUTTON_BACK, -1, 0);
    p2[OMK4_ACTION_SIDESTEP_UP]   = make_binding(SDL_SCANCODE_KP_1, 0, 0, -1, -1, 0);
    p2[OMK4_ACTION_SIDESTEP_DOWN] = make_binding(SDL_SCANCODE_KP_3, 0, 0, -1, -1, 0);
    p2[OMK4_ACTION_THROW]         = make_binding(SDL_SCANCODE_KP_2, 0, 0, SDL_GAMEPAD_BUTTON_RIGHT_STICK, -1, 0);
    p2[OMK4_ACTION_WEAPON]        = make_binding(SDL_SCANCODE_KP_PLUS, 0, 0, SDL_GAMEPAD_BUTTON_LEFT_STICK, -1, 0);
}

Omk4Input *omk4_input_create(void) {
    Omk4Input *in = (Omk4Input *)calloc(1, sizeof(*in));
    if (!in) {
        return NULL;
    }
    omk4_input_reset_defaults(in);
    scan_existing_gamepads(in);
    return in;
}

void omk4_input_destroy(Omk4Input *in) {
    if (!in) {
        return;
    }
    for (int i = 0; i < OMK4_MAX_PLAYERS; ++i) {
        if (in->gamepads[i]) {
            SDL_CloseGamepad(in->gamepads[i]);
            in->gamepads[i]    = NULL;
            in->gamepad_ids[i] = 0;
        }
    }
    free(in);
}

void omk4_input_handle_sdl_event(Omk4Input *in, const void *sdl_event) {
    if (!in || !sdl_event) {
        return;
    }
    const SDL_Event *ev = (const SDL_Event *)sdl_event;

    switch (ev->type) {
        case SDL_EVENT_GAMEPAD_ADDED:
            attach_gamepad(in, ev->gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            detach_gamepad(in, ev->gdevice.which);
            break;
        case SDL_EVENT_MOUSE_MOTION:
            in->mouse_x = ev->motion.x;
            in->mouse_y = ev->motion.y;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            in->mouse_x = ev->button.x;
            in->mouse_y = ev->button.y;
            if (in->rebinding && ev->button.button >= 1 && ev->button.button <= 5) {
                in->bindings[in->rebind_player][in->rebind_slot].mouse_button =
                    ev->button.button;
                in->rebinding        = false;
                in->rebind_completed = true;
            }
            break;
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            if (in->rebinding) {
                in->bindings[in->rebind_player][in->rebind_slot].gamepad_button =
                    (int)ev->gbutton.button;
                in->rebinding        = false;
                in->rebind_completed = true;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
            if (ev->key.repeat) {
                break;
            }
            if (in->rebinding) {
                if (ev->key.scancode == SDL_SCANCODE_ESCAPE) {
                    in->rebinding = false;
                } else if (ev->key.scancode != SDL_SCANCODE_UNKNOWN) {
                    in->bindings[in->rebind_player][in->rebind_slot].key_primary =
                        (int)ev->key.scancode;
                    in->rebinding        = false;
                    in->rebind_completed = true;
                }
                break;
            }

            /* System hotkeys (matching MK4's F-keys + modern conveniences) */
            if (ev->key.scancode == SDL_SCANCODE_F11 ||
                (ev->key.scancode == SDL_SCANCODE_RETURN &&
                 (ev->key.mod & SDL_KMOD_ALT))) {
                in->pending_hotkeys |= OMK4_HOTKEY_FULLSCREEN;
            } else if (ev->key.scancode == SDL_SCANCODE_F12 ||
                       ev->key.scancode == SDL_SCANCODE_PRINTSCREEN) {
                in->pending_hotkeys |= OMK4_HOTKEY_SCREENSHOT;
            } else if (ev->key.scancode == SDL_SCANCODE_F2) {
                in->pending_hotkeys |= OMK4_HOTKEY_TOGGLE_RENDER_MODE;
            } else if (ev->key.scancode == SDL_SCANCODE_F3) {
                in->pending_hotkeys |= OMK4_HOTKEY_DEBUG_HUD;
            } else if (ev->key.scancode == SDL_SCANCODE_F4 &&
                       (ev->key.mod & SDL_KMOD_ALT)) {
                in->pending_hotkeys |= OMK4_HOTKEY_QUIT;
            } else if (ev->key.scancode == SDL_SCANCODE_F5) {
                in->pending_hotkeys |= OMK4_HOTKEY_QUICK_RESET;
            } else if (ev->key.scancode == SDL_SCANCODE_F6) {
                in->pending_hotkeys |= OMK4_HOTKEY_ASSET_SETUP;
            } else if (ev->key.scancode == SDL_SCANCODE_F7) {
                in->pending_hotkeys |= OMK4_HOTKEY_GRAPHICS_MENU;
            } else if (ev->key.scancode == SDL_SCANCODE_F8) {
                in->pending_hotkeys |= OMK4_HOTKEY_DUMP_TEXTURES;
            } else if (ev->key.scancode == SDL_SCANCODE_F9) {
                in->pending_hotkeys |= OMK4_HOTKEY_MUTE;
            }
            break;
        default:
            break;
    }
}

static bool key_held(const bool *keys, int num_keys, int scancode) {
    if (!keys || scancode <= 0 || scancode >= num_keys) {
        return false;
    }
    return keys[scancode];
}

static bool poll_binding(const Omk4ActionBinding *b,
                         const bool *keys,
                         int num_keys,
                         uint32_t mouse_buttons,
                         SDL_Gamepad *pad) {
    if (!b) {
        return false;
    }
    if (key_held(keys, num_keys, b->key_primary) ||
        key_held(keys, num_keys, b->key_secondary)) {
        return true;
    }
    if (b->mouse_button >= 1 && b->mouse_button <= 5) {
        if ((mouse_buttons & SDL_BUTTON_MASK(b->mouse_button)) != 0) {
            return true;
        }
    }
    if (pad) {
        if (b->gamepad_button >= 0 &&
            b->gamepad_button < SDL_GAMEPAD_BUTTON_COUNT) {
            if (SDL_GetGamepadButton(pad, (SDL_GamepadButton)b->gamepad_button)) {
                return true;
            }
        }
        if (b->gamepad_axis >= 0 && b->gamepad_axis < SDL_GAMEPAD_AXIS_COUNT &&
            b->gamepad_axis_dir != 0) {
            int16_t val =
                SDL_GetGamepadAxis(pad, (SDL_GamepadAxis)b->gamepad_axis);
            int thresh =
                (b->gamepad_axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ||
                 b->gamepad_axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
                    ? OMK4_TRIGGER_THRESHOLD
                    : OMK4_GAMEPAD_DEADZONE;
            if (b->gamepad_axis_dir < 0 && val < -thresh) {
                return true;
            }
            if (b->gamepad_axis_dir > 0 && val > thresh) {
                return true;
            }
        }
    }
    return false;
}

void omk4_input_update(Omk4Input *in, uint32_t sim_frame) {
    if (!in) {
        return;
    }

    int         num_keys = 0;
    const bool *keys     = SDL_GetKeyboardState(&num_keys);

    float mx = 0.0f;
    float my = 0.0f;
    in->mouse_buttons = (uint32_t)SDL_GetMouseState(&mx, &my);
    if (mx != 0.0f || my != 0.0f) {
        in->mouse_x = mx;
        in->mouse_y = my;
    }

    /* Ignore Alt-modified keys during gameplay polling (matches MK4.EXE). */
    bool alt_held = key_held(keys, num_keys, SDL_SCANCODE_LALT) ||
                    key_held(keys, num_keys, SDL_SCANCODE_RALT);

    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        in->prev_mask[p] = in->cur_mask[p];

        uint32_t mask = 0;
        if (!in->rebinding && !alt_held) {
            for (int slot = 0; slot < OMK4_INPUT_ACTION_COUNT; ++slot) {
                if (poll_binding(&in->bindings[p][slot],
                                 keys,
                                 num_keys,
                                 in->mouse_buttons,
                                 in->gamepads[p])) {
                    mask |= (1u << (unsigned)slot);
                }
            }
        }

        /* Apply direct override or synthetic callback (trace replay / rollback). */
        if (in->override_enabled[p]) {
            mask = in->override_mask[p];
        }
        if (in->override_cb) {
            uint32_t cb_mask = mask;
            if (in->override_cb(p, sim_frame, &cb_mask, in->override_cb_userdata)) {
                mask = cb_mask;
            }
        }

        /* SOCD cleaner: opposing directions cancel cleanly for deterministic sim. */
        if ((mask & (OMK4_BTN_LEFT | OMK4_BTN_RIGHT)) ==
            (OMK4_BTN_LEFT | OMK4_BTN_RIGHT)) {
            mask &= ~(OMK4_BTN_LEFT | OMK4_BTN_RIGHT);
        }
        if ((mask & (OMK4_BTN_UP | OMK4_BTN_DOWN)) ==
            (OMK4_BTN_UP | OMK4_BTN_DOWN)) {
            mask &= ~(OMK4_BTN_UP | OMK4_BTN_DOWN);
        }

        in->cur_mask[p] = mask;
    }

    /* Menu navigation mask aggregates P1/P2, arrow keys, Enter/Space/Esc. */
    in->menu_prev = in->menu_cur;
    uint32_t menu = 0;
    if (!in->rebinding) {
        uint32_t both = in->cur_mask[0] | in->cur_mask[1];
        if ((both & OMK4_BTN_UP) || key_held(keys, num_keys, SDL_SCANCODE_UP)) {
            menu |= OMK4_MENU_UP;
        }
        if ((both & OMK4_BTN_DOWN) ||
            key_held(keys, num_keys, SDL_SCANCODE_DOWN)) {
            menu |= OMK4_MENU_DOWN;
        }
        if ((both & OMK4_BTN_LEFT) ||
            key_held(keys, num_keys, SDL_SCANCODE_LEFT)) {
            menu |= OMK4_MENU_LEFT;
        }
        if ((both & OMK4_BTN_RIGHT) ||
            key_held(keys, num_keys, SDL_SCANCODE_RIGHT)) {
            menu |= OMK4_MENU_RIGHT;
        }
        if ((both & (OMK4_BTN_START | OMK4_BTN_HP | OMK4_BTN_LP)) ||
            (!alt_held && key_held(keys, num_keys, SDL_SCANCODE_RETURN)) ||
            key_held(keys, num_keys, SDL_SCANCODE_KP_ENTER) ||
            key_held(keys, num_keys, SDL_SCANCODE_SPACE)) {
            menu |= OMK4_MENU_CONFIRM;
        }
        if ((both & OMK4_BTN_SELECT) ||
            key_held(keys, num_keys, SDL_SCANCODE_ESCAPE) ||
            key_held(keys, num_keys, SDL_SCANCODE_BACKSPACE)) {
            menu |= OMK4_MENU_CANCEL;
        }
        if (key_held(keys, num_keys, SDL_SCANCODE_ESCAPE) ||
            (both & OMK4_BTN_START)) {
            menu |= OMK4_MENU_PAUSE;
        }
    }

    in->menu_cur = menu;
    uint32_t rising = menu & ~in->menu_prev;
    uint32_t nav_dirs = menu & (OMK4_MENU_UP | OMK4_MENU_DOWN |
                                OMK4_MENU_LEFT | OMK4_MENU_RIGHT);

    if (rising != 0) {
        in->menu_pressed     = rising;
        in->menu_hold_frames = 0;
    } else if (nav_dirs != 0) {
        in->menu_hold_frames++;
        if (in->menu_hold_frames >= OMK4_MENU_REPEAT_DELAY &&
            ((in->menu_hold_frames - OMK4_MENU_REPEAT_DELAY) %
             OMK4_MENU_REPEAT_RATE) == 0) {
            in->menu_pressed = nav_dirs | OMK4_MENU_REPEAT;
        } else {
            in->menu_pressed = 0;
        }
    } else {
        in->menu_pressed     = 0;
        in->menu_hold_frames = 0;
    }

    in->cur_hotkeys     = in->pending_hotkeys;
    in->pending_hotkeys = 0;
}

uint32_t omk4_input_get_mask(const Omk4Input *in, int player) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS) {
        return 0;
    }
    return in->cur_mask[player];
}

uint32_t omk4_input_get_pressed(const Omk4Input *in, int player) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS) {
        return 0;
    }
    return in->cur_mask[player] & ~in->prev_mask[player];
}

uint32_t omk4_input_get_released(const Omk4Input *in, int player) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS) {
        return 0;
    }
    return (~in->cur_mask[player]) & in->prev_mask[player];
}

uint32_t omk4_input_get_menu_mask(const Omk4Input *in) {
    return in ? in->menu_cur : 0;
}

uint32_t omk4_input_get_menu_pressed(const Omk4Input *in) {
    return in ? in->menu_pressed : 0;
}

bool omk4_input_any_confirm_pressed(const Omk4Input *in) {
    if (!in) {
        return false;
    }
    if ((in->menu_pressed & (OMK4_MENU_CONFIRM | OMK4_MENU_CANCEL)) != 0) {
        return true;
    }
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        uint32_t pr = omk4_input_get_pressed(in, p);
        if ((pr & (OMK4_BTN_START | OMK4_BTN_HP | OMK4_BTN_LP |
                   OMK4_BTN_HK | OMK4_BTN_LK)) != 0) {
            return true;
        }
    }
    return false;
}

uint32_t omk4_input_get_hotkeys(const Omk4Input *in) {
    return in ? in->cur_hotkeys : 0;
}

void omk4_input_get_mouse(const Omk4Input *in,
                          float *out_x,
                          float *out_y,
                          uint32_t *out_buttons) {
    if (out_x) *out_x = in ? in->mouse_x : 0.0f;
    if (out_y) *out_y = in ? in->mouse_y : 0.0f;
    if (out_buttons) *out_buttons = in ? in->mouse_buttons : 0;
}

int omk4_input_connected_gamepads(const Omk4Input *in) {
    if (!in) {
        return 0;
    }
    int n = 0;
    for (int i = 0; i < OMK4_MAX_PLAYERS; ++i) {
        if (in->gamepads[i]) {
            n++;
        }
    }
    return n;
}

void omk4_input_set_override(Omk4Input *in,
                             int player,
                             uint32_t mask,
                             bool enabled) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS) {
        return;
    }
    in->override_enabled[player] = enabled;
    in->override_mask[player]    = mask;
}

void omk4_input_clear_overrides(Omk4Input *in) {
    if (!in) {
        return;
    }
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        in->override_enabled[p] = false;
        in->override_mask[p]    = 0;
    }
    in->override_cb          = NULL;
    in->override_cb_userdata = NULL;
}

void omk4_input_set_callback(Omk4Input *in,
                             Omk4InputOverrideFn fn,
                             void *userdata) {
    if (!in) {
        return;
    }
    in->override_cb          = fn;
    in->override_cb_userdata = userdata;
}

bool omk4_input_vk_to_player_btn(uint8_t win32_vk,
                                 int *out_player,
                                 uint32_t *out_btn_mask) {
    int      player = 0;
    uint32_t btn    = 0;
    switch (win32_vk) {
        /* Global / P1 bindings from CD MK4.EXE ResetConfigToDefaults (0x004F2690) */
        case 0x0D: player = 0; btn = OMK4_BTN_START; break; /* VK_RETURN */
        case 0x1B: player = 0; btn = OMK4_BTN_SELECT; break;/* VK_ESCAPE */
        case 0x31: player = 0; btn = OMK4_BTN_START; break; /* '1' */
        case 0x57: player = 0; btn = OMK4_BTN_UP; break;    /* 'W' */
        case 0x58: /* 'X' */
        case 0x5A: player = 0; btn = OMK4_BTN_DOWN; break;  /* 'Z' */
        case 0x41: player = 0; btn = OMK4_BTN_LEFT; break;  /* 'A' */
        case 0x53: player = 0; btn = OMK4_BTN_RIGHT; break; /* 'S' (CD P1 Right) */
        case 0x54: player = 0; btn = OMK4_BTN_HP; break;    /* 'T' */
        case 0x47: player = 0; btn = OMK4_BTN_LP; break;    /* 'G' */
        case 0x55: player = 0; btn = OMK4_BTN_HK; break;    /* 'U' */
        case 0x4A: player = 0; btn = OMK4_BTN_LK; break;    /* 'J' */
        case 0x59: player = 0; btn = OMK4_BTN_BLK; break;   /* 'Y' */
        case 0x48: player = 0; btn = OMK4_BTN_RUN; break;   /* 'H' */

        /* P2 bindings from CD MK4.EXE */
        case 0x32: player = 1; btn = OMK4_BTN_START; break; /* '2' */
        case 0x26: player = 1; btn = OMK4_BTN_UP; break;    /* VK_UP */
        case 0x28: player = 1; btn = OMK4_BTN_DOWN; break;  /* VK_DOWN */
        case 0x25: player = 1; btn = OMK4_BTN_LEFT; break;  /* VK_LEFT */
        case 0x27: player = 1; btn = OMK4_BTN_RIGHT; break; /* VK_RIGHT */
        case 0x67: player = 1; btn = OMK4_BTN_HP; break;    /* VK_NUMPAD7 */
        case 0x64: player = 1; btn = OMK4_BTN_LP; break;    /* VK_NUMPAD4 */
        case 0x69: player = 1; btn = OMK4_BTN_HK; break;    /* VK_NUMPAD9 */
        case 0x66: player = 1; btn = OMK4_BTN_LK; break;    /* VK_NUMPAD6 */
        case 0x68: player = 1; btn = OMK4_BTN_BLK; break;   /* VK_NUMPAD8 */
        case 0x65: player = 1; btn = OMK4_BTN_RUN; break;   /* VK_NUMPAD5 */
        default:
            return false;
    }
    if (out_player) *out_player = player;
    if (out_btn_mask) *out_btn_mask = btn;
    return true;
}

const char *omk4_input_action_name(Omk4ActionSlot slot) {
    if ((int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return "unknown";
    }
    return k_action_names[slot];
}

bool omk4_input_get_binding(const Omk4Input *in,
                            int player,
                            Omk4ActionSlot slot,
                            Omk4ActionBinding *out_binding) {
    if (!in || !out_binding || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return false;
    }
    *out_binding = in->bindings[player][slot];
    return true;
}

bool omk4_input_set_binding(Omk4Input *in,
                            int player,
                            Omk4ActionSlot slot,
                            const Omk4ActionBinding *binding) {
    if (!in || !binding || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return false;
    }
    in->bindings[player][slot] = *binding;
    return true;
}

bool omk4_input_bind_key(Omk4Input *in,
                         int player,
                         Omk4ActionSlot slot,
                         int sdl_scancode,
                         bool secondary) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return false;
    }
    if (secondary) {
        in->bindings[player][slot].key_secondary = sdl_scancode;
    } else {
        in->bindings[player][slot].key_primary = sdl_scancode;
    }
    return true;
}

bool omk4_input_bind_mouse(Omk4Input *in,
                           int player,
                           Omk4ActionSlot slot,
                           uint8_t mouse_button) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return false;
    }
    in->bindings[player][slot].mouse_button = mouse_button;
    return true;
}

bool omk4_input_bind_gamepad(Omk4Input *in,
                             int player,
                             Omk4ActionSlot slot,
                             int sdl_gamepad_button) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return false;
    }
    in->bindings[player][slot].gamepad_button = sdl_gamepad_button;
    return true;
}

void omk4_input_begin_rebind(Omk4Input *in, int player, Omk4ActionSlot slot) {
    if (!in || player < 0 || player >= OMK4_MAX_PLAYERS ||
        (int)slot < 0 || slot >= OMK4_INPUT_ACTION_COUNT) {
        return;
    }
    in->rebinding        = true;
    in->rebind_player    = player;
    in->rebind_slot      = slot;
    in->rebind_completed = false;
}

void omk4_input_cancel_rebind(Omk4Input *in) {
    if (!in) {
        return;
    }
    in->rebinding        = false;
    in->rebind_completed = false;
}

bool omk4_input_is_rebinding(const Omk4Input *in,
                             int *out_player,
                             Omk4ActionSlot *out_slot) {
    if (!in || !in->rebinding) {
        return false;
    }
    if (out_player) *out_player = in->rebind_player;
    if (out_slot) *out_slot = in->rebind_slot;
    return true;
}

bool omk4_input_rebind_just_completed(Omk4Input *in) {
    if (!in || !in->rebind_completed) {
        return false;
    }
    in->rebind_completed = false;
    return true;
}

void omk4_input_format_binding(const Omk4ActionBinding *b,
                               char *buf,
                               size_t buf_size) {
    if (!b || !buf || buf_size == 0) {
        return;
    }
    const char *k1 = (b->key_primary > 0)
                         ? SDL_GetScancodeName((SDL_Scancode)b->key_primary)
                         : "";
    const char *k2 = (b->key_secondary > 0)
                         ? SDL_GetScancodeName((SDL_Scancode)b->key_secondary)
                         : "";
    const char *gp = (b->gamepad_button >= 0)
                         ? SDL_GetGamepadStringForButton(
                               (SDL_GamepadButton)b->gamepad_button)
                         : "";
    if (!k1) k1 = "";
    if (!k2) k2 = "";
    if (!gp) gp = "";

    snprintf(buf,
             buf_size,
             "key=%s;key2=%s;mouse=%u;pad=%s;axis=%d:%d",
             k1,
             k2,
             (unsigned)b->mouse_button,
             gp,
             b->gamepad_axis,
             (int)b->gamepad_axis_dir);
}

static int parse_scancode_value(const char *val) {
    if (!val || val[0] == '\0') {
        return 0;
    }
    SDL_Scancode sc = SDL_GetScancodeFromName(val);
    if (sc != SDL_SCANCODE_UNKNOWN) {
        return (int)sc;
    }
    if (isdigit((unsigned char)val[0])) {
        int n = atoi(val);
        if (n > 0 && n < SDL_SCANCODE_COUNT) {
            return n;
        }
    }
    return 0;
}

static int parse_pad_button_value(const char *val) {
    if (!val || val[0] == '\0') {
        return -1;
    }
    SDL_GamepadButton btn = SDL_GetGamepadButtonFromString(val);
    if (btn != SDL_GAMEPAD_BUTTON_INVALID) {
        return (int)btn;
    }
    if (val[0] == '-' || isdigit((unsigned char)val[0])) {
        int n = atoi(val);
        if (n >= 0 && n < SDL_GAMEPAD_BUTTON_COUNT) {
            return n;
        }
    }
    return -1;
}

bool omk4_input_parse_binding(const char *str, Omk4ActionBinding *out_binding) {
    if (!str || !out_binding) {
        return false;
    }
    Omk4ActionBinding b = make_binding(0, 0, 0, -1, -1, 0);
    bool              any = false;

    const char *p = str;
    while (*p != '\0') {
        while (*p == ';' || *p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        const char *eq = strchr(p, '=');
        if (!eq) {
            break;
        }
        const char *semi = strchr(eq + 1, ';');
        size_t      klen = (size_t)(eq - p);
        size_t      vlen = semi ? (size_t)(semi - (eq + 1)) : strlen(eq + 1);

        char val[128];
        if (vlen >= sizeof(val)) {
            vlen = sizeof(val) - 1;
        }
        memcpy(val, eq + 1, vlen);
        val[vlen] = '\0';

        if (klen == 3 && strncmp(p, "key", 3) == 0) {
            b.key_primary = parse_scancode_value(val);
            any           = true;
        } else if (klen == 4 && strncmp(p, "key2", 4) == 0) {
            b.key_secondary = parse_scancode_value(val);
            any             = true;
        } else if (klen == 5 && strncmp(p, "mouse", 5) == 0) {
            int m = atoi(val);
            if (m >= 0 && m <= 5) {
                b.mouse_button = (uint8_t)m;
            }
            any = true;
        } else if (klen == 3 && strncmp(p, "pad", 3) == 0) {
            b.gamepad_button = parse_pad_button_value(val);
            any              = true;
        } else if (klen == 4 && strncmp(p, "axis", 4) == 0) {
            int ax  = -1;
            int dir = 0;
            if (sscanf(val, "%d:%d", &ax, &dir) == 2) {
                b.gamepad_axis     = ax;
                b.gamepad_axis_dir = (int8_t)(dir < 0 ? -1 : (dir > 0 ? 1 : 0));
            }
            any = true;
        }

        if (!semi) {
            break;
        }
        p = semi + 1;
    }

    if (any) {
        *out_binding = b;
    }
    return any;
}

void omk4_input_load_bindings_kv(Omk4Input *in,
                                 Omk4InputConfigGetFn getter,
                                 void *ctx) {
    if (!in || !getter) {
        return;
    }
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        const char *section = (p == 0) ? "input_p1" : "input_p2";
        for (int slot = 0; slot < OMK4_INPUT_ACTION_COUNT; ++slot) {
            const char *val = getter(ctx, section, k_action_names[slot]);
            if (val && val[0] != '\0') {
                Omk4ActionBinding parsed;
                if (omk4_input_parse_binding(val, &parsed)) {
                    in->bindings[p][slot] = parsed;
                }
            }
        }
    }
}

void omk4_input_save_bindings_kv(const Omk4Input *in,
                                 Omk4InputConfigSetFn setter,
                                 void *ctx) {
    if (!in || !setter) {
        return;
    }
    char buf[256];
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        const char *section = (p == 0) ? "input_p1" : "input_p2";
        for (int slot = 0; slot < OMK4_INPUT_ACTION_COUNT; ++slot) {
            omk4_input_format_binding(&in->bindings[p][slot], buf, sizeof(buf));
            setter(ctx, section, k_action_names[slot], buf);
        }
    }
}

void omk4_input_apply_config(Omk4Input *in, const Omk4Config *cfg) {
    if (!in || !cfg) {
        return;
    }
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        for (int a = 0; a < OMK4_ACTION_COUNT; ++a) {
            int32_t sc  = cfg->bindings[p].key_scancode[a];
            int32_t pad = cfg->bindings[p].pad_button[a];
            if (sc > 0 && sc < SDL_SCANCODE_COUNT) {
                in->bindings[p][a].key_primary = (int)sc;
            }
            if (pad >= -1 && pad < SDL_GAMEPAD_BUTTON_COUNT) {
                in->bindings[p][a].gamepad_button = (int)pad;
            }
        }
    }
}

void omk4_input_write_config(const Omk4Input *in, Omk4Config *cfg) {
    if (!in || !cfg) {
        return;
    }
    for (int p = 0; p < OMK4_MAX_PLAYERS; ++p) {
        for (int a = 0; a < OMK4_ACTION_COUNT; ++a) {
            cfg->bindings[p].key_scancode[a] = (int32_t)in->bindings[p][a].key_primary;
            cfg->bindings[p].pad_button[a]   = (int32_t)in->bindings[p][a].gamepad_button;
        }
    }
}
