#include "trace.h"
#include "hook.h"
#include "replacements.h"

#include <ddraw.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* CD build (45791cdf...40f5) addresses verified from disassembly and live
 * memory diffs (docs/traces.md):
 *   GameLogicStep      0x004B1BE0 (6-byte prologue: 8B 0D 10 D8 7A 00)
 *   GetAsyncKeyState   0x004D01C0 (USER32 IAT slot)
 *   g_frameCounter     0x007AD810 (GameLogicStep: monotonic 60 Hz counter)
 *   g_gameStateResult  0x007AD800 (GameLogicStep: GameStateMachine return)
 *   g_gameState        0x00AB226C (GameStateMachine: top-level UI state)
 *   g_gameMode         0x00541780 (GameTick: 0 = active fight)
 *   g_gtFightTick      0x00538418 (GameTick: active-fight tick counter)
 *   g_roundTimer       0x00538698 (99 down to 0 during active rounds)
 *   input accumulators 0x004D30A4, 0x004D30A8, 0x004D30B0 (active-low masks)
 *   g_p1Health         0x0053865C (16.16 fixed point, 0x10000 = 100%)
 *   g_p2Health         0x00535EAC (16.16 fixed point, 0x10000 = 100%)
 *   g_player1NodeIdx   0x005360D8 (packed ptr << 2: +0x28 anim, +0x54/58/5C XYZ)
 *   g_player2NodeIdx   0x005360DC (packed ptr << 2: +0x28 anim, +0x54/58/5C XYZ)
 *   g_gtPlayerProbe1   0x00535FBC (packed ptr << 2: +0x08 active move-FSM PC)
 *   g_gtPlayerProbe2   0x00535FB8 (packed ptr << 2: +0x08 active move-FSM PC)
 */
#define OMK4_CD_GAMELOGICSTEP_VA   0x004B1BE0u
#define OMK4_CD_IAT_GETASYNCKEY_VA 0x004D01C0u
#define OMK4_CD_DATA_MIN           0x004D3000u
#define OMK4_CD_DATA_MAX           0x00B9E000u

#define OMK4_VA_FRAME_COUNTER      0x007AD810u
#define OMK4_VA_STATE_RESULT       0x007AD800u
#define OMK4_VA_GAME_STATE         0x00AB226Cu
#define OMK4_VA_GAME_MODE          0x00541780u
#define OMK4_VA_FIGHT_TICK         0x00538418u
#define OMK4_VA_ROUND_TIMER        0x00538698u
#define OMK4_VA_IN_A4              0x004D30A4u
#define OMK4_VA_IN_A8              0x004D30A8u
#define OMK4_VA_IN_B0              0x004D30B0u
#define OMK4_VA_P1_HEALTH          0x0053865Cu
#define OMK4_VA_P2_HEALTH          0x00535EACu
#define OMK4_VA_P1_NODE            0x005360D8u
#define OMK4_VA_P2_NODE            0x005360DCu
#define OMK4_VA_P1_PROBE           0x00535FBCu
#define OMK4_VA_P2_PROBE           0x00535FB8u

int omk4_parse_input_script(const char *spec, struct omk4_input_script *out)
{
    const char *p;
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (!spec || !spec[0])
        return 0;

    p = spec;
    while (*p) {
        unsigned long s, e, vk;
        char *endp = NULL;
        while (*p == ' ' || *p == ',' || *p == ';')
            p++;
        if (!*p)
            break;
        if (out->count >= OMK4_MAX_INPUT_EVENTS)
            return -1;
        s = strtoul(p, &endp, 10);
        if (endp == p || *endp != '-')
            return -1;
        p = endp + 1;
        e = strtoul(p, &endp, 10);
        if (endp == p || *endp != ':' || e < s)
            return -1;
        p = endp + 1;
        vk = strtoul(p, &endp, 16);
        if (endp == p || vk > 0xFFul)
            return -1;
        p = endp;
        if (*p && *p != ',' && *p != ';' && *p != ' ')
            return -1;

        out->events[out->count].start_frame = (uint32_t)s;
        out->events[out->count].end_frame = (uint32_t)e;
        out->events[out->count].vk = (uint8_t)vk;
        out->count++;
    }
    return out->count;
}

BOOL omk4_script_key_down(const struct omk4_input_script *script,
                          uint32_t frame, int vk)
{
    int i;
    if (!script || vk < 0 || vk > 0xFF)
        return FALSE;
    for (i = 0; i < script->count; i++) {
        if (script->events[i].vk == (uint8_t)vk &&
            frame >= script->events[i].start_frame &&
            frame <= script->events[i].end_frame) {
            return TRUE;
        }
    }
    return FALSE;
}

int omk4_parse_shot_frames(const char *spec, struct omk4_shot_frames *out)
{
    const char *p;
    if (!out)
        return -1;
    memset(out, 0, sizeof(*out));
    if (!spec || !spec[0])
        return 0;

    p = spec;
    while (*p) {
        unsigned long a, b, step = 1;
        char *endp = NULL;
        while (*p == ' ' || *p == ',' || *p == ';')
            p++;
        if (!*p)
            break;
        if (out->count >= OMK4_MAX_SHOT_RANGES)
            return -1;
        a = strtoul(p, &endp, 10);
        if (endp == p)
            return -1;
        p = endp;
        b = a;
        if (*p == '-') {
            p++;
            b = strtoul(p, &endp, 10);
            if (endp == p || b < a)
                return -1;
            p = endp;
            if (*p == '/') {
                p++;
                step = strtoul(p, &endp, 10);
                if (endp == p || step == 0)
                    return -1;
                p = endp;
            }
        }
        if (*p && *p != ',' && *p != ';' && *p != ' ')
            return -1;
        out->ranges[out->count].first = (uint32_t)a;
        out->ranges[out->count].last = (uint32_t)b;
        out->ranges[out->count].step = (uint32_t)step;
        out->count++;
    }
    return out->count;
}

BOOL omk4_shot_frame_selected(const struct omk4_shot_frames *frames,
                              uint32_t frame)
{
    int i;
    if (!frames)
        return FALSE;
    for (i = 0; i < frames->count; i++) {
        const struct omk4_shot_range *r = &frames->ranges[i];
        if (frame >= r->first && frame <= r->last &&
            (frame - r->first) % r->step == 0)
            return TRUE;
    }
    return FALSE;
}

typedef void (__cdecl *GameLogicStep_fn)(void);
typedef SHORT (WINAPI *GetAsyncKeyState_fn)(int);

static GameLogicStep_fn g_orig_GameLogicStep;
static GetAsyncKeyState_fn g_orig_GetAsyncKeyState;
static FILE *g_trace_fp;
static struct omk4_input_script g_script;
static BOOL g_script_active;
static uint32_t g_stop_frame;
static uint32_t g_key_polls_pre_loop;
static FILE *g_cam_fp;
#define OMK4_VA_CAM_NODE 0x00528A90u

/* Frame capture (OMK4_SHOT_DIR + OMK4_SHOT_FRAMES): Renderer 4, the GDI
 * software renderer, presents each frame through SetDIBitsToDevice
 * (GDI32 IAT slot 0x004D0030, called from Renderer4_PresentFrame
 * 0x004B1D50). Intercepting it hands us the exact 320x240 framebuffer
 * the game shows, independent of window position or desktop scaling. */
#define OMK4_CD_IAT_SETDIBITS_VA 0x004D0030u

typedef int (WINAPI *SetDIBitsToDevice_fn)(HDC, int, int, DWORD, DWORD, int, int,
                                           UINT, UINT, const VOID *,
                                           const BITMAPINFO *, UINT);
static SetDIBitsToDevice_fn g_orig_SetDIBitsToDevice;
static struct omk4_shot_frames g_shot_frames;
static char g_shot_dir[MAX_PATH];
static uint32_t g_last_shot_frame = 0xFFFFFFFFu;
static uint32_t g_shots_written;

static uint32_t read_u32(uint32_t va)
{
    return *(const volatile uint32_t *)(uintptr_t)va;
}

static int32_t read_i32(uint32_t va)
{
    return *(const volatile int32_t *)(uintptr_t)va;
}

static void read_fighter(uint32_t node_idx_va, uint32_t probe_idx_va,
                         int32_t *x, int32_t *y, int32_t *z,
                         uint32_t *anim_frame, uint32_t *move_fn)
{
    uint32_t packed = read_u32(node_idx_va);
    uintptr_t ptr = (uintptr_t)packed << 2;
    if (packed != 0 && ptr >= OMK4_CD_DATA_MIN && ptr + 0x80u <= OMK4_CD_DATA_MAX) {
        *anim_frame = *(const volatile uint32_t *)(ptr + 0x28u);
        *x          = *(const volatile int32_t *)(ptr + 0x54u);
        *y          = *(const volatile int32_t *)(ptr + 0x58u);
        *z          = *(const volatile int32_t *)(ptr + 0x5Cu);
    } else {
        *anim_frame = 0;
        *x = *y = *z = 0;
    }

    packed = read_u32(probe_idx_va);
    ptr = (uintptr_t)packed << 2;
    if (packed != 0 && ptr >= OMK4_CD_DATA_MIN && ptr + 0x10u <= OMK4_CD_DATA_MAX)
        *move_fn = *(const volatile uint32_t *)(ptr + 0x08u);
    else
        *move_fn = 0;
}

static void write_shot_bmp(uint32_t frame, UINT lines, const VOID *bits,
                           const BITMAPINFO *bmi, UINT color_use)
{
    const BITMAPINFOHEADER *h = &bmi->bmiHeader;
    char path[MAX_PATH + 32];
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER out_h;
    DWORD extra = 0, stride, bits_size;
    FILE *fp;

    if (color_use != DIB_RGB_COLORS) {
        omk4_log("openmk4-hook: shot %u skipped (DIB_PAL_COLORS)", frame);
        return;
    }
    if (h->biCompression == BI_BITFIELDS)
        extra = 3 * sizeof(DWORD);
    else if (h->biBitCount <= 8)
        extra = (h->biClrUsed ? h->biClrUsed : (1u << h->biBitCount)) * sizeof(RGBQUAD);
    stride = (((DWORD)h->biWidth * h->biBitCount + 31u) / 32u) * 4u;
    bits_size = stride * lines;

    out_h = *h;
    out_h.biSize = sizeof(out_h);
    /* Keep the source's top-down/bottom-up sign; only the lines passed in. */
    out_h.biHeight = h->biHeight < 0 ? -(LONG)lines : (LONG)lines;
    out_h.biSizeImage = bits_size;

    memset(&fh, 0, sizeof(fh));
    fh.bfType = 0x4D42; /* "BM" */
    fh.bfOffBits = (DWORD)(sizeof(fh) + sizeof(out_h) + extra);
    fh.bfSize = fh.bfOffBits + bits_size;

    _snprintf(path, sizeof(path), "%s\\shot_%05u.bmp", g_shot_dir, frame);
    path[sizeof(path) - 1] = '\0';
    fp = fopen(path, "wb");
    if (!fp) {
        omk4_log("openmk4-hook: cannot write %s", path);
        return;
    }
    fwrite(&fh, sizeof(fh), 1, fp);
    fwrite(&out_h, sizeof(out_h), 1, fp);
    if (extra)
        fwrite((const uint8_t *)bmi + h->biSize, extra, 1, fp);
    fwrite(bits, bits_size, 1, fp);
    fclose(fp);
    if (g_shots_written++ == 0)
        omk4_log("openmk4-hook: first shot %s (%ldx%ld, %u bpp, compression %u)",
                 path, h->biWidth, h->biHeight, h->biBitCount, h->biCompression);
}

static int WINAPI omk4_SetDIBitsToDevice(HDC hdc, int x, int y, DWORD w, DWORD h,
                                         int sx, int sy, UINT start, UINT lines,
                                         const VOID *bits, const BITMAPINFO *bmi,
                                         UINT color_use)
{
    uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
    if (bits && bmi && start == 0 && frame != g_last_shot_frame &&
        omk4_shot_frame_selected(&g_shot_frames, frame)) {
        g_last_shot_frame = frame;
        write_shot_bmp(frame, lines, bits, bmi, color_use);
    }
    return g_orig_SetDIBitsToDevice(hdc, x, y, w, h, sx, sy, start, lines,
                                    bits, bmi, color_use);
}

/* Renderers 2 and 5 (DirectDraw; Renderer2_PresentFrame 0x004AE6F0,
 * Renderer5_PresentFrame 0x004AF430) present with
 * IDirectDrawSurface::Flip (vtable +0x2C) on the primary surface held at
 * 0x0058A718 (renderer 2) or 0x0058A7CC (renderer 5); renderer 2 passes
 * its back buffer (0x0058A71C) as the flip target. The Flip vtable slot is
 * patched once the primary exists, and the back buffer is copied through
 * its GDI DC (GDI converts any 8/16-bit surface format to 24-bit RGB). */
#define OMK4_VA_R2_PRIMARY 0x0058A718u
#define OMK4_VA_R2_BACK    0x0058A71Cu
#define OMK4_VA_R5_PRIMARY 0x0058A7CCu

typedef HRESULT (WINAPI *DDFlip_fn)(LPDIRECTDRAWSURFACE, LPDIRECTDRAWSURFACE, DWORD);
static DDFlip_fn g_orig_DDFlip;
static void **g_flip_vtable;

static void capture_dd_surface(uint32_t frame, LPDIRECTDRAWSURFACE surf)
{
    DDSURFACEDESC desc;
    HDC sdc = NULL, mdc = NULL;
    HBITMAP dib = NULL, old = NULL;
    BITMAPINFO bmi;
    void *bits = NULL;

    memset(&desc, 0, sizeof(desc));
    desc.dwSize = sizeof(desc);
    if (FAILED(surf->lpVtbl->GetSurfaceDesc(surf, &desc)) ||
        desc.dwWidth == 0 || desc.dwHeight == 0)
        return;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(bmi.bmiHeader);
    bmi.bmiHeader.biWidth = (LONG)desc.dwWidth;
    bmi.bmiHeader.biHeight = -(LONG)desc.dwHeight; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    if (FAILED(surf->lpVtbl->GetDC(surf, &sdc)))
        return;
    mdc = CreateCompatibleDC(sdc);
    dib = mdc ? CreateDIBSection(mdc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0) : NULL;
    if (dib) {
        old = (HBITMAP)SelectObject(mdc, dib);
        BitBlt(mdc, 0, 0, (int)desc.dwWidth, (int)desc.dwHeight, sdc, 0, 0, SRCCOPY);
        GdiFlush();
    }
    surf->lpVtbl->ReleaseDC(surf, sdc);
    if (dib) {
        write_shot_bmp(frame, desc.dwHeight, bits, &bmi, DIB_RGB_COLORS);
        SelectObject(mdc, old);
        DeleteObject(dib);
    }
    if (mdc)
        DeleteDC(mdc);
}

static HRESULT WINAPI omk4_DDFlip(LPDIRECTDRAWSURFACE self, LPDIRECTDRAWSURFACE target,
                                  DWORD flags)
{
    uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
    if (frame != g_last_shot_frame && omk4_shot_frame_selected(&g_shot_frames, frame)) {
        LPDIRECTDRAWSURFACE back = target;
        BOOL release = FALSE;
        if (!back) {
            DDSCAPS caps;
            caps.dwCaps = DDSCAPS_BACKBUFFER;
            if (SUCCEEDED(self->lpVtbl->GetAttachedSurface(self, &caps, &back)))
                release = TRUE;
            else
                back = NULL;
        }
        if (back) {
            g_last_shot_frame = frame;
            capture_dd_surface(frame, back);
            if (release)
                back->lpVtbl->Release(back);
        }
    }
    return g_orig_DDFlip(self, target, flags);
}

/* Called every logic step while capture is armed: patch the primary's
 * Flip slot once the DirectDraw renderer has created it. */
static void arm_dd_flip_capture(void)
{
    LPDIRECTDRAWSURFACE prim;
    void **vtbl;
    DWORD old_protect;

    if (g_flip_vtable || !g_shot_dir[0] || g_shot_frames.count == 0)
        return;
    prim = *(LPDIRECTDRAWSURFACE *)(uintptr_t)OMK4_VA_R2_PRIMARY;
    if (!prim)
        prim = *(LPDIRECTDRAWSURFACE *)(uintptr_t)OMK4_VA_R5_PRIMARY;
    if (!prim)
        return;
    vtbl = *(void ***)prim;
    if (!VirtualProtect(&vtbl[11], sizeof(void *), PAGE_READWRITE, &old_protect))
        return;
    g_orig_DDFlip = (DDFlip_fn)vtbl[11];
    vtbl[11] = (void *)omk4_DDFlip;
    VirtualProtect(&vtbl[11], sizeof(void *), old_protect, &old_protect);
    g_flip_vtable = vtbl;
    omk4_log("openmk4-hook: DirectDraw Flip capture armed (primary %p, vtable %p)",
             (void *)prim, (void *)vtbl);
}

static SHORT WINAPI omk4_GetAsyncKeyState(int vk)
{
    if (g_script_active) {
        uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
        if (frame == 0) {
            g_key_polls_pre_loop++;
            if (g_key_polls_pre_loop > 300 && omk4_script_key_down(&g_script, 0, vk))
                return (SHORT)-32767; /* 0x8001 */
            return 0;
        }
        return omk4_script_key_down(&g_script, frame, vk) ? (SHORT)-32767 : 0;
    }
    return g_orig_GetAsyncKeyState(vk);
}

static void __cdecl omk4_GameLogicStep_observer(void)
{
    g_orig_GameLogicStep();
    arm_dd_flip_capture();
    if (g_cam_fp) {
        /* Fight camera node: packed index at 0x00528A90 (mk4decomp g_camRecIdx
         * 0x0052AB10; this part of the CD .data sits 0x2080 lower), node
         * +0x54..+0x5C position and +0x60..+0x68 rotation in 16.16 (MK4 axes:
         * X right, Y down, Z into the screen; rotation in radians). */
        uint32_t packed = read_u32(OMK4_VA_CAM_NODE);
        uintptr_t ptr = (uintptr_t)packed << 2;
        uint32_t fr = read_u32(OMK4_VA_FRAME_COUNTER);
        if (packed && ptr >= OMK4_CD_DATA_MIN && ptr + 0x90u <= OMK4_CD_DATA_MAX) {
            fprintf(g_cam_fp, "%u\t%d\t%d\t%d\t%d\t%d\t%d\n", fr,
                    *(const volatile int32_t *)(ptr + 0x54u), *(const volatile int32_t *)(ptr + 0x58u),
                    *(const volatile int32_t *)(ptr + 0x5Cu), *(const volatile int32_t *)(ptr + 0x60u),
                    *(const volatile int32_t *)(ptr + 0x64u), *(const volatile int32_t *)(ptr + 0x68u));
        }
        if ((fr & 63u) == 0)
            fflush(g_cam_fp);
    }
    if (g_trace_fp) {
        uint32_t frame      = read_u32(OMK4_VA_FRAME_COUNTER);
        uint32_t fight_tick = read_u32(OMK4_VA_FIGHT_TICK);
        uint32_t timer      = read_u32(OMK4_VA_ROUND_TIMER);
        uint32_t game_state = read_u32(OMK4_VA_GAME_STATE);
        int32_t  game_mode  = read_i32(OMK4_VA_GAME_MODE);
        uint32_t in_a4      = read_u32(OMK4_VA_IN_A4);
        uint32_t in_a8      = read_u32(OMK4_VA_IN_A8);
        uint32_t in_b0      = read_u32(OMK4_VA_IN_B0);
        int32_t  p1_hp      = read_i32(OMK4_VA_P1_HEALTH);
        int32_t  p2_hp      = read_i32(OMK4_VA_P2_HEALTH);
        int32_t  p1x, p1y, p1z, p2x, p2y, p2z;
        uint32_t p1anim, p1move, p2anim, p2move;

        read_fighter(OMK4_VA_P1_NODE, OMK4_VA_P1_PROBE,
                     &p1x, &p1y, &p1z, &p1anim, &p1move);
        read_fighter(OMK4_VA_P2_NODE, OMK4_VA_P2_PROBE,
                     &p2x, &p2y, &p2z, &p2anim, &p2move);

        fprintf(g_trace_fp,
                "%u\t%u\t%u\t%u\t%d\t%08x\t%08x\t%08x\t"
                "%d\t%d\t%d\t%d\t%u\t%08x\t"
                "%d\t%d\t%d\t%d\t%u\t%08x\n",
                frame, fight_tick, timer, game_state, game_mode,
                in_a4, in_a8, in_b0,
                p1_hp, p1x, p1y, p1z, p1anim, p1move,
                p2_hp, p2x, p2y, p2z, p2anim, p2move);
        if ((frame & 63u) == 0)
            fflush(g_trace_fp);

        if (g_stop_frame && frame >= g_stop_frame) {
            fflush(g_trace_fp);
            fclose(g_trace_fp);
            g_trace_fp = NULL;
            omk4_log_replacement_summary();
            omk4_log("openmk4-hook: trace reached stop frame %u; exiting cleanly", frame);
            if (g_cam_fp) fflush(g_cam_fp);
            ExitProcess(0);
        }
    } else if (g_stop_frame) {
        uint32_t frame = read_u32(OMK4_VA_FRAME_COUNTER);
        if (frame >= g_stop_frame) {
            omk4_log_replacement_summary();
            omk4_log("openmk4-hook: reached stop frame %u; exiting cleanly", frame);
            if (g_cam_fp) fflush(g_cam_fp);
            ExitProcess(0);
        }
    }
}

void omk4_install_trace_if_configured(void)
{
    char trace_path[MAX_PATH];
    char script_buf[4096];
    char stop_buf[32];
    DWORD n;

    n = GetEnvironmentVariableA("OMK4_STOP_FRAME", stop_buf, sizeof(stop_buf));
    if (n > 0 && n < sizeof(stop_buf))
        g_stop_frame = (uint32_t)strtoul(stop_buf, NULL, 10);

    n = GetEnvironmentVariableA("OMK4_INPUT_SCRIPT", script_buf, sizeof(script_buf));
    if (n > 0 && n < sizeof(script_buf)) {
        int ev = omk4_parse_input_script(script_buf, &g_script);
        if (ev >= 0) {
            if (omk4_install_iat_hook(OMK4_CD_IAT_GETASYNCKEY_VA, "GetAsyncKeyState",
                                      (void *)omk4_GetAsyncKeyState,
                                      (void **)&g_orig_GetAsyncKeyState)) {
                g_script_active = TRUE;
                omk4_log("openmk4-hook: input script active (%d event(s))", ev);
            }
        } else {
            omk4_log("openmk4-hook: OMK4_INPUT_SCRIPT parse error");
        }
    }

    n = GetEnvironmentVariableA("OMK4_SHOT_DIR", g_shot_dir, sizeof(g_shot_dir));
    if (n > 0 && n < sizeof(g_shot_dir)) {
        int nr = -1;
        n = GetEnvironmentVariableA("OMK4_SHOT_FRAMES", script_buf, sizeof(script_buf));
        if (n > 0 && n < sizeof(script_buf))
            nr = omk4_parse_shot_frames(script_buf, &g_shot_frames);
        if (nr > 0) {
            CreateDirectoryA(g_shot_dir, NULL);
            if (omk4_install_iat_hook(OMK4_CD_IAT_SETDIBITS_VA, "SetDIBitsToDevice",
                                      (void *)omk4_SetDIBitsToDevice,
                                      (void **)&g_orig_SetDIBitsToDevice))
                omk4_log("openmk4-hook: frame capture active (%d range(s)) -> %s",
                         nr, g_shot_dir);
        } else {
            omk4_log("openmk4-hook: OMK4_SHOT_DIR set but OMK4_SHOT_FRAMES missing or invalid");
        }
    }

    n = GetEnvironmentVariableA("OMK4_CAM_OUT", trace_path, sizeof(trace_path));
    if (n > 0 && n < sizeof(trace_path)) {
        g_cam_fp = fopen(trace_path, "w");
        if (g_cam_fp) {
            fputs("frame\tcam_x\tcam_y\tcam_z\trot_x\trot_y\trot_z\n", g_cam_fp);
            omk4_log("openmk4-hook: camera trace -> %s", trace_path);
        }
    }

    n = GetEnvironmentVariableA("OMK4_TRACE_OUT", trace_path, sizeof(trace_path));
    if (n > 0 && n < sizeof(trace_path)) {
        g_trace_fp = fopen(trace_path, "w");
        if (!g_trace_fp) {
            omk4_log("openmk4-hook: cannot open OMK4_TRACE_OUT=%s", trace_path);
            return;
        }
        fputs("frame\tfight_tick\ttimer\tgame_state\tgame_mode\t"
              "in_a4\tin_a8\tin_b0\t"
              "p1_hp\tp1_x\tp1_y\tp1_z\tp1_anim\tp1_move_fn\t"
              "p2_hp\tp2_x\tp2_y\tp2_z\tp2_anim\tp2_move_fn\n", g_trace_fp);
        fflush(g_trace_fp);
    }

    if (g_trace_fp || g_stop_frame || g_shot_frames.count > 0 || g_cam_fp) {
        /* 0x004B1BE0: 8B 0D 10 D8 7A 00 (6 bytes: mov ecx, [0x7AD810]) */
        g_orig_GameLogicStep = (GameLogicStep_fn)omk4_install_detour(
            OMK4_CD_GAMELOGICSTEP_VA, "GameLogicStep",
            (void *)omk4_GameLogicStep_observer, 6);
        if (g_orig_GameLogicStep)
            omk4_log("openmk4-hook: observation trace active (out=%s, stop=%u)",
                     g_trace_fp ? trace_path : "<none>", g_stop_frame);
    }
}
