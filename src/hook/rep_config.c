#include "rep_config.h"
#include "hook.h"
#include "replacements.h"

#include <string.h>

/* CD build (45791cdf...40f5) verified Config & Registry VAs. */
#define OMK4_CD_CHECK_INSTALL_PATH_VA    0x004AC9F0u
#define OMK4_CD_CONFIG_RESTORE_VA        0x004ACA80u
#define OMK4_CD_CONFIG_SNAPSHOT_VA       0x004ACC00u
#define OMK4_CD_RESET_CONFIG_DEFAULTS_VA 0x004ACD30u
#define OMK4_CD_COMPUTE_CONFIG_HASH_VA   0x004ACFB0u
/* NOTE: 0x004ACFF0 (DeobfuscateConfig) is intentionally NEVER hooked because
 * its loop jumps back to +2 (0x004ACFF2). Its only two callers are
 * ValidateInstall and Config_SaveToRegistry, both replaced below. */
#define OMK4_CD_VALIDATE_INSTALL_VA      0x004AD010u
#define OMK4_CD_CONFIG_SAVE_REG_VA       0x004AD1B0u
#define OMK4_CD_SHOW_ERROR_MSG_VA        0x004C35D0u

/* CD build Config / Registry globals. */
#define OMK4_VA_CONFIG_BUFFER            0x00541890u /* 588 bytes (0x24C) */
#define OMK4_VA_INSTALL_PATH_BUF         0x00541AE0u /* 1024 bytes */
#define OMK4_VA_INSTALL_VALIDATED        0x00541EE0u /* uint32_t */
#define OMK4_VA_CONFIG_RESTORED          0x00541EE4u /* uint32_t */
#define OMK4_VA_JOYSTICK_PRESENT         0x007AE068u /* uint8_t[16] */
#define OMK4_VA_HINSTANCE                0x00F9D68Cu /* HINSTANCE */
#define OMK4_VA_STR_NOT_INSTALLED        0x004F273Cu

/* Scattered game globals synced by Config_RestoreGlobals / SnapshotGlobals. */
#define OMK4_VA_TBL_5384BC               0x005384BCu
#define OMK4_VA_BLK_4F1F28               0x004F1F28u
#define OMK4_VA_B_4F1238                 0x004F1238u
#define OMK4_VA_U_4F11CC                 0x004F11CCu
#define OMK4_VA_U_4F11D0                 0x004F11D0u
#define OMK4_VA_U_541778                 0x00541778u
#define OMK4_VA_U_54177C                 0x0054177Cu
#define OMK4_VA_U_4F1234                 0x004F1234u
#define OMK4_VA_B_5416A4                 0x005416A4u
#define OMK4_VA_B_5416AC                 0x005416ACu
#define OMK4_VA_B_5416B0                 0x005416B0u
#define OMK4_VA_U_5416B4                 0x005416B4u
#define OMK4_VA_U_5416B8                 0x005416B8u
#define OMK4_VA_U_5416BC                 0x005416BCu
#define OMK4_VA_U_5416C0                 0x005416C0u
#define OMK4_VA_U_4F1814                 0x004F1814u
#define OMK4_VA_U_4F1818                 0x004F1818u
#define OMK4_VA_U_4F181C                 0x004F181Cu
#define OMK4_VA_U_4F1820                 0x004F1820u
#define OMK4_VA_U_4F1AE4                 0x004F1AE4u
#define OMK4_VA_U_4F1AE8                 0x004F1AE8u
#define OMK4_VA_U_528AC0                 0x00528AC0u
#define OMK4_VA_B_4F160C                 0x004F160Cu
#define OMK4_VA_B_4F1610                 0x004F1610u
#define OMK4_VA_U_4F1608                 0x004F1608u
#define OMK4_VA_U_4F1404                 0x004F1404u
#define OMK4_VA_U_538170                 0x00538170u
#define OMK4_VA_U_4F161C                 0x004F161Cu

static const char k_reg_subkey[] = "Software\\GT Interactive\\Mortal Kombat 4\\1.00";

/* 26 default virtual key bindings read from CD MK4.EXE @ 0x004F2690..0x004F26F7
 * (alternating P1 / P2 across 13 actions: Up, Down, Left, Right, HK, LK, HP, LP,
 *  Block, Run, Block2/Throw, Run2/Weapon, Start). */
static const uint32_t k_default_keys[26] = {
    0x57u, 0x26u, /* W, VK_UP */
    0x5Au, 0x28u, /* Z, VK_DOWN */
    0x41u, 0x25u, /* A, VK_LEFT */
    0x53u, 0x27u, /* S, VK_RIGHT */
    0x55u, 0x69u, /* U, VK_NUMPAD9 */
    0x4Au, 0x66u, /* J, VK_NUMPAD6 */
    0x54u, 0x67u, /* T, VK_NUMPAD7 */
    0x47u, 0x64u, /* G, VK_NUMPAD4 */
    0x20u, 0x60u, /* VK_SPACE, VK_NUMPAD0 */
    0x42u, 0x61u, /* B, VK_NUMPAD1 */
    0x4Du, 0x63u, /* M, VK_NUMPAD3 */
    0x48u, 0x65u, /* H, VK_NUMPAD5 */
    0x31u, 0x32u  /* '1', '2' */
};

static uint32_t rd_u32(const uint8_t *buf, uint32_t off)
{
    uint32_t v;
    memcpy(&v, buf + off, sizeof(v));
    return v;
}

static void wr_u32(uint8_t *buf, uint32_t off, uint32_t v)
{
    memcpy(buf + off, &v, sizeof(v));
}

/* ---- Portable, OS-free C cores ------------------------------------------- */

int32_t omk4_core_compute_config_hash(const uint8_t config_buf[OMK4_CONFIG_SIZE])
{
    uint32_t hash = 0x43464729u;
    uint32_t i;
    for (i = 4u; i < 0x248u; i++) {
        int32_t sb = (int32_t)(int8_t)config_buf[i];
        hash += ((uint32_t)sb) << (i % 23u);
    }
    return (int32_t)hash;
}

void omk4_core_deobfuscate_config(uint8_t config_buf[OMK4_CONFIG_SIZE])
{
    uint32_t i;
    for (i = 0; i < OMK4_CONFIG_SIZE; i++) {
        uint8_t mask = (uint8_t)((i * 0x7Bu) & 0xFFu);
        config_buf[i] ^= mask;
    }
}

void omk4_core_reset_config_to_defaults(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                        const uint8_t joy_present[16])
{
    uint32_t i;
    int32_t p1_joy = -1;
    int32_t p2_joy = -1;

    memset(config_buf, 0, OMK4_CONFIG_SIZE);

    for (i = 0; i < 26u; i++)
        wr_u32(config_buf, 0x190u + i * 4u, k_default_keys[i]);

    wr_u32(config_buf, 0x004u, 1u);   /* launch count */
    wr_u32(config_buf, 0x15Cu, 1u);   /* sound enabled */
    wr_u32(config_buf, 0x160u, 100u); /* sfx volume */
    wr_u32(config_buf, 0x164u, 1u);   /* music enabled */
    wr_u32(config_buf, 0x168u, 100u); /* music volume */
    wr_u32(config_buf, 0x16Cu, 50u);  /* brightness / misc */
    wr_u32(config_buf, 0x170u, 0u);
    wr_u32(config_buf, 0x174u, 2u);
    wr_u32(config_buf, 0x178u, 3u);
    wr_u32(config_buf, 0x17Cu, 4u);   /* default renderer mode = 4 (GDI SW) */
    wr_u32(config_buf, 0x180u, 1u);
    wr_u32(config_buf, 0x184u, 1u);
    wr_u32(config_buf, 0x188u, 2u);
    wr_u32(config_buf, 0x18Cu, 1u);

    /* Default gamepad button mappings (P1/P2 pairs at +0x1F8..+0x23F). */
    wr_u32(config_buf, 0x1F8u, 1u); wr_u32(config_buf, 0x1FCu, 1u);
    wr_u32(config_buf, 0x200u, 2u); wr_u32(config_buf, 0x204u, 2u);
    wr_u32(config_buf, 0x208u, 3u); wr_u32(config_buf, 0x20Cu, 3u);
    wr_u32(config_buf, 0x210u, 4u); wr_u32(config_buf, 0x214u, 4u);
    wr_u32(config_buf, 0x218u, 5u); wr_u32(config_buf, 0x21Cu, 5u);
    wr_u32(config_buf, 0x220u, 8u); wr_u32(config_buf, 0x224u, 8u);
    wr_u32(config_buf, 0x228u, 9u); wr_u32(config_buf, 0x22Cu, 9u);
    wr_u32(config_buf, 0x230u, 6u); wr_u32(config_buf, 0x234u, 6u);
    wr_u32(config_buf, 0x238u, 7u); wr_u32(config_buf, 0x23Cu, 7u);

    if (joy_present) {
        for (i = 0; i < 16u; i++) {
            if (joy_present[i] != 0u) {
                if (p1_joy == -1) {
                    p1_joy = (int32_t)i;
                } else if (p2_joy == -1) {
                    p2_joy = (int32_t)i;
                } else {
                    break;
                }
            }
        }
    }
    wr_u32(config_buf, 0x240u, (uint32_t)p1_joy);
    wr_u32(config_buf, 0x244u, (uint32_t)p2_joy);
}

void omk4_core_config_snapshot_globals(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                       uint32_t restored_flag,
                                       const struct omk4_config_globals *g)
{
    if (rd_u32(config_buf, 0x008u) == 0u || restored_flag == 0u)
        return;

    memcpy(config_buf + 0x00Cu, g->table_5384bc, sizeof(g->table_5384bc));
    memcpy(config_buf + 0x144u, g->block_4f1f28, sizeof(g->block_4f1f28));
    config_buf[0x0FCu] = g->b_4f1238;
    wr_u32(config_buf, 0x100u, g->u_4f11cc);
    wr_u32(config_buf, 0x104u, g->u_4f11d0);
    wr_u32(config_buf, 0x108u, g->u_541778);
    wr_u32(config_buf, 0x10Cu, g->u_54177c);
    wr_u32(config_buf, 0x110u, g->u_4f1234);
    config_buf[0x114u] = g->b_5416a4;
    config_buf[0x115u] = g->b_5416ac;
    config_buf[0x116u] = g->b_5416b0;
    wr_u32(config_buf, 0x118u, g->u_5416b4);
    wr_u32(config_buf, 0x11Cu, g->u_5416b8);
    wr_u32(config_buf, 0x120u, g->u_5416bc);
    wr_u32(config_buf, 0x124u, g->u_5416c0);
    wr_u32(config_buf, 0x128u, g->u_4f1814);
    wr_u32(config_buf, 0x12Cu, g->u_4f1818);
    wr_u32(config_buf, 0x130u, g->u_4f181c);
    wr_u32(config_buf, 0x134u, g->u_4f1820);
    wr_u32(config_buf, 0x138u, g->u_4f1ae4);
    wr_u32(config_buf, 0x13Cu, g->u_4f1ae8);
    wr_u32(config_buf, 0x140u, g->u_528ac0);
}

void omk4_core_config_restore_globals(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                      uint32_t *restored_flag,
                                      struct omk4_config_globals *g)
{
    uint32_t saved_flag = rd_u32(config_buf, 0x008u);
    if (saved_flag == 0u || *restored_flag == 0u) {
        wr_u32(config_buf, 0x008u, 1u);
        *restored_flag = 1u;
        if (saved_flag == 0u)
            omk4_core_config_snapshot_globals(config_buf, *restored_flag, g);

        memcpy(g->table_5384bc, config_buf + 0x00Cu, sizeof(g->table_5384bc));
        memcpy(g->block_4f1f28, config_buf + 0x144u, sizeof(g->block_4f1f28));
        g->b_4f1238 = config_buf[0x0FCu];
        g->u_4f11cc = rd_u32(config_buf, 0x100u);
        g->u_4f11d0 = rd_u32(config_buf, 0x104u);
        g->u_541778 = rd_u32(config_buf, 0x108u);
        g->u_54177c = rd_u32(config_buf, 0x10Cu);
        g->u_4f1234 = rd_u32(config_buf, 0x110u);
        g->b_5416a4 = config_buf[0x114u];
        g->b_5416ac = config_buf[0x115u];
        g->b_5416b0 = config_buf[0x116u];
        g->u_5416b4 = rd_u32(config_buf, 0x118u);
        g->u_5416b8 = rd_u32(config_buf, 0x11Cu);
        g->u_5416bc = rd_u32(config_buf, 0x120u);
        g->u_5416c0 = rd_u32(config_buf, 0x124u);
        g->u_4f1814 = rd_u32(config_buf, 0x128u);
        g->u_4f1818 = rd_u32(config_buf, 0x12Cu);
        g->u_4f181c = rd_u32(config_buf, 0x130u);
        g->u_4f1820 = rd_u32(config_buf, 0x134u);
        g->u_4f1ae4 = rd_u32(config_buf, 0x138u);
        g->u_4f1ae8 = rd_u32(config_buf, 0x13Cu);
        g->u_528ac0 = rd_u32(config_buf, 0x140u);
    }

    g->b_4f160c = config_buf[0x18Cu];
    g->b_4f1610 = config_buf[0x18Cu];
    g->u_4f1608 = rd_u32(config_buf, 0x188u);
    g->u_4f1404 = rd_u32(config_buf, 0x184u);
    g->u_538170 = rd_u32(config_buf, 0x174u);
    g->u_4f161c = rd_u32(config_buf, 0x178u);
}

void omk4_core_extract_drive_root(const char *exe_path, char out_root[4])
{
    if (exe_path && exe_path[0] != '\0' && exe_path[1] == ':') {
        out_root[0] = exe_path[0];
        out_root[1] = ':';
        out_root[2] = '\\';
        out_root[3] = '\0';
    } else {
        out_root[0] = '\\';
        out_root[1] = '\0';
        out_root[2] = '\0';
        out_root[3] = '\0';
    }
}

int omk4_core_validate_config_blob(uint8_t config_buf[OMK4_CONFIG_SIZE])
{
    uint32_t stored;
    uint32_t computed;

    omk4_core_deobfuscate_config(config_buf);
    computed = (uint32_t)omk4_core_compute_config_hash(config_buf);
    stored = rd_u32(config_buf, 0x000u);
    if (stored == computed || stored == 0xFFFFFFFFu) {
        wr_u32(config_buf, 0x004u, rd_u32(config_buf, 0x004u) + 1u);
        return 1;
    }
    return 0;
}

void omk4_core_prepare_config_for_save(uint8_t config_buf[OMK4_CONFIG_SIZE],
                                       uint32_t restored_flag,
                                       const struct omk4_config_globals *g)
{
    uint32_t h;
    omk4_core_config_snapshot_globals(config_buf, restored_flag, g);
    h = (uint32_t)omk4_core_compute_config_hash(config_buf);
    wr_u32(config_buf, 0x000u, h);
    omk4_core_deobfuscate_config(config_buf);
}

/* ---- Live game global marshaling & native HKLM->HKCU registry I/O -------- */

static void read_game_globals(struct omk4_config_globals *g)
{
    memset(g, 0, sizeof(*g));
    memcpy(g->table_5384bc, (const void *)(uintptr_t)OMK4_VA_TBL_5384BC, sizeof(g->table_5384bc));
    memcpy(g->block_4f1f28, (const void *)(uintptr_t)OMK4_VA_BLK_4F1F28, sizeof(g->block_4f1f28));
    g->b_4f1238 = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_4F1238;
    g->u_4f11cc = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F11CC;
    g->u_4f11d0 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F11D0;
    g->u_541778 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_541778;
    g->u_54177c = *(const uint32_t *)(uintptr_t)OMK4_VA_U_54177C;
    g->u_4f1234 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1234;
    g->b_5416a4 = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_5416A4;
    g->b_5416ac = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_5416AC;
    g->b_5416b0 = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_5416B0;
    g->u_5416b4 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_5416B4;
    g->u_5416b8 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_5416B8;
    g->u_5416bc = *(const uint32_t *)(uintptr_t)OMK4_VA_U_5416BC;
    g->u_5416c0 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_5416C0;
    g->u_4f1814 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1814;
    g->u_4f1818 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1818;
    g->u_4f181c = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F181C;
    g->u_4f1820 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1820;
    g->u_4f1ae4 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1AE4;
    g->u_4f1ae8 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1AE8;
    g->u_528ac0 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_528AC0;
    g->b_4f160c = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_4F160C;
    g->b_4f1610 = *(const uint8_t  *)(uintptr_t)OMK4_VA_B_4F1610;
    g->u_4f1608 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1608;
    g->u_4f1404 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F1404;
    g->u_538170 = *(const uint32_t *)(uintptr_t)OMK4_VA_U_538170;
    g->u_4f161c = *(const uint32_t *)(uintptr_t)OMK4_VA_U_4F161C;
}

static void write_game_globals(const struct omk4_config_globals *g)
{
    memcpy((void *)(uintptr_t)OMK4_VA_TBL_5384BC, g->table_5384bc, sizeof(g->table_5384bc));
    memcpy((void *)(uintptr_t)OMK4_VA_BLK_4F1F28, g->block_4f1f28, sizeof(g->block_4f1f28));
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_4F1238 = g->b_4f1238;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F11CC = g->u_4f11cc;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F11D0 = g->u_4f11d0;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_541778 = g->u_541778;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_54177C = g->u_54177c;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1234 = g->u_4f1234;
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_5416A4 = g->b_5416a4;
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_5416AC = g->b_5416ac;
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_5416B0 = g->b_5416b0;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_5416B4 = g->u_5416b4;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_5416B8 = g->u_5416b8;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_5416BC = g->u_5416bc;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_5416C0 = g->u_5416c0;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1814 = g->u_4f1814;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1818 = g->u_4f1818;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F181C = g->u_4f181c;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1820 = g->u_4f1820;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1AE4 = g->u_4f1ae4;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1AE8 = g->u_4f1ae8;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_528AC0 = g->u_528ac0;
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_4F160C = g->b_4f160c;
    *(uint8_t  *)(uintptr_t)OMK4_VA_B_4F1610 = g->b_4f1610;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1608 = g->u_4f1608;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F1404 = g->u_4f1404;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_538170 = g->u_538170;
    *(uint32_t *)(uintptr_t)OMK4_VA_U_4F161C = g->u_4f161c;
}

static LONG native_open_mk4_key_read(HKEY *out_key)
{
    LONG rc = RegOpenKeyExA(HKEY_LOCAL_MACHINE, k_reg_subkey, 0, KEY_READ, out_key);
    if (rc != ERROR_SUCCESS && (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_ACCESS_DENIED)) {
        LONG rc_cu = RegOpenKeyExA(HKEY_CURRENT_USER, k_reg_subkey, 0, KEY_READ, out_key);
        if (rc_cu == ERROR_SUCCESS)
            return ERROR_SUCCESS;
    }
    return rc;
}

static LONG native_create_mk4_key_write(HKEY *out_key)
{
    DWORD disp = 0;
    LONG rc = RegCreateKeyExA(HKEY_LOCAL_MACHINE, k_reg_subkey, 0, NULL, 0,
                              KEY_WRITE, NULL, out_key, &disp);
    if (rc != ERROR_SUCCESS && (rc == ERROR_FILE_NOT_FOUND || rc == ERROR_ACCESS_DENIED)) {
        LONG rc_cu = RegCreateKeyExA(HKEY_CURRENT_USER, k_reg_subkey, 0, NULL, 0,
                                     KEY_WRITE, NULL, out_key, &disp);
        if (rc_cu == ERROR_SUCCESS)
            return ERROR_SUCCESS;
    }
    return rc;
}

/* ---- Live hook adapters & shadow verifier -------------------------------- */

typedef int32_t (__cdecl *CheckInstallPath_fn)(void);
typedef void    (__cdecl *Config_RestoreGlobals_fn)(void);
typedef void    (__cdecl *Config_SnapshotGlobals_fn)(void);
typedef void    (__cdecl *ResetConfigToDefaults_fn)(void);
typedef int32_t (__cdecl *ComputeConfigHash_fn)(void);
typedef int32_t (__cdecl *ValidateInstall_fn)(void);
typedef void    (__cdecl *Config_SaveToRegistry_fn)(void);
typedef void    (__cdecl *ShowErrorMessage_fn)(const char *);

static CheckInstallPath_fn       g_orig_CheckInstallPath;
static Config_RestoreGlobals_fn  g_orig_Config_RestoreGlobals;
static Config_SnapshotGlobals_fn g_orig_Config_SnapshotGlobals;
static ResetConfigToDefaults_fn  g_orig_ResetConfigToDefaults;
static ComputeConfigHash_fn      g_orig_ComputeConfigHash;
static ValidateInstall_fn        g_orig_ValidateInstall;
static Config_SaveToRegistry_fn  g_orig_Config_SaveToRegistry;

static int g_st_check_path, g_st_restore, g_st_snapshot;
static int g_st_defaults, g_st_hash, g_st_validate, g_st_save;

static int32_t run_native_check_install_path(void)
{
    HKEY hkey = NULL;
    char *path_buf = (char *)(uintptr_t)OMK4_VA_INSTALL_PATH_BUF;
    DWORD cb = 0x400u;

    if (native_open_mk4_key_read(&hkey) != ERROR_SUCCESS)
        return 0;
    if (RegQueryValueExA(hkey, "Path", NULL, NULL, (LPBYTE)path_buf, &cb) != ERROR_SUCCESS) {
        RegCloseKey(hkey);
        return 0;
    }
    RegCloseKey(hkey);
    return SetCurrentDirectoryA(path_buf) ? 1 : 0;
}

static int32_t __cdecl hook_CheckInstallPath(void)
{
    omk4_rep_record_call(g_st_check_path);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        char *path_buf = (char *)(uintptr_t)OMK4_VA_INSTALL_PATH_BUF;
        char before_path[1024], orig_path[1024];
        char before_cwd[MAX_PATH], orig_cwd[MAX_PATH], ours_cwd[MAX_PATH];
        int32_t orig_ret, ours_ret;

        memcpy(before_path, path_buf, sizeof(before_path));
        GetCurrentDirectoryA(sizeof(before_cwd), before_cwd);

        orig_ret = g_orig_CheckInstallPath();
        memcpy(orig_path, path_buf, sizeof(orig_path));
        GetCurrentDirectoryA(sizeof(orig_cwd), orig_cwd);

        memcpy(path_buf, before_path, sizeof(before_path));
        SetCurrentDirectoryA(before_cwd);

        ours_ret = run_native_check_install_path();
        GetCurrentDirectoryA(sizeof(ours_cwd), ours_cwd);

        if (ours_ret != orig_ret ||
            strcmp(path_buf, orig_path) != 0 ||
            _stricmp(ours_cwd, orig_cwd) != 0) {
            omk4_rep_record_mismatch(g_st_check_path,
                "ours=%d orig=%d cwd_ours=%s cwd_orig=%s",
                ours_ret, orig_ret, ours_cwd, orig_cwd);
        }
        return orig_ret;
    }
    return run_native_check_install_path();
}

static void __cdecl hook_Config_RestoreGlobals(void)
{
    uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    uint32_t *restored = (uint32_t *)(uintptr_t)OMK4_VA_CONFIG_RESTORED;
    struct omk4_config_globals g;

    omk4_rep_record_call(g_st_restore);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint8_t before_cfg[OMK4_CONFIG_SIZE], orig_cfg[OMK4_CONFIG_SIZE];
        uint32_t before_restored, orig_restored;
        struct omk4_config_globals before_g, orig_g, ours_g;

        memcpy(before_cfg, cfg, OMK4_CONFIG_SIZE);
        before_restored = *restored;
        read_game_globals(&before_g);

        g_orig_Config_RestoreGlobals();
        memcpy(orig_cfg, cfg, OMK4_CONFIG_SIZE);
        orig_restored = *restored;
        read_game_globals(&orig_g);

        memcpy(cfg, before_cfg, OMK4_CONFIG_SIZE);
        *restored = before_restored;
        write_game_globals(&before_g);

        ours_g = before_g;
        omk4_core_config_restore_globals(cfg, restored, &ours_g);
        write_game_globals(&ours_g);

        if (*restored != orig_restored ||
            memcmp(cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0 ||
            memcmp(&ours_g, &orig_g, sizeof(orig_g)) != 0) {
            omk4_rep_record_mismatch(g_st_restore,
                "restored ours=%u orig=%u cfg_diff=%d g_diff=%d",
                *restored, orig_restored,
                memcmp(cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0,
                memcmp(&ours_g, &orig_g, sizeof(orig_g)) != 0);
            memcpy(cfg, orig_cfg, OMK4_CONFIG_SIZE);
            *restored = orig_restored;
            write_game_globals(&orig_g);
        }
        return;
    }

    read_game_globals(&g);
    omk4_core_config_restore_globals(cfg, restored, &g);
    write_game_globals(&g);
}

static void __cdecl hook_Config_SnapshotGlobals(void)
{
    uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    uint32_t restored = *(const uint32_t *)(uintptr_t)OMK4_VA_CONFIG_RESTORED;
    struct omk4_config_globals g;

    omk4_rep_record_call(g_st_snapshot);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint8_t before_cfg[OMK4_CONFIG_SIZE], orig_cfg[OMK4_CONFIG_SIZE];

        memcpy(before_cfg, cfg, OMK4_CONFIG_SIZE);
        read_game_globals(&g);

        g_orig_Config_SnapshotGlobals();
        memcpy(orig_cfg, cfg, OMK4_CONFIG_SIZE);

        memcpy(cfg, before_cfg, OMK4_CONFIG_SIZE);
        omk4_core_config_snapshot_globals(cfg, restored, &g);

        if (memcmp(cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0) {
            omk4_rep_record_mismatch(g_st_snapshot, "config blob mismatch");
            memcpy(cfg, orig_cfg, OMK4_CONFIG_SIZE);
        }
        return;
    }

    read_game_globals(&g);
    omk4_core_config_snapshot_globals(cfg, restored, &g);
}

static void __cdecl hook_ResetConfigToDefaults(void)
{
    uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    const uint8_t *joy = (const uint8_t *)(uintptr_t)OMK4_VA_JOYSTICK_PRESENT;

    omk4_rep_record_call(g_st_defaults);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint8_t orig_cfg[OMK4_CONFIG_SIZE];
        uint8_t ours_cfg[OMK4_CONFIG_SIZE];

        g_orig_ResetConfigToDefaults();
        memcpy(orig_cfg, cfg, OMK4_CONFIG_SIZE);
        omk4_core_reset_config_to_defaults(ours_cfg, joy);
        if (memcmp(ours_cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0) {
            omk4_rep_record_mismatch(g_st_defaults, "defaults blob mismatch");
        }
        return;
    }

    omk4_core_reset_config_to_defaults(cfg, joy);
}

static int32_t __cdecl hook_ComputeConfigHash(void)
{
    const uint8_t *buf = (const uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    int32_t ours = omk4_core_compute_config_hash(buf);
    omk4_rep_record_call(g_st_hash);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_ComputeConfigHash();
        if (ours != orig) {
            omk4_rep_record_mismatch(g_st_hash, "ours=0x%08x orig=0x%08x",
                                     (unsigned)ours, (unsigned)orig);
        }
    }
    return ours;
}

static int32_t run_native_validate_install(void)
{
    uint32_t *validated = (uint32_t *)(uintptr_t)OMK4_VA_INSTALL_VALIDATED;
    uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    const uint8_t *joy = (const uint8_t *)(uintptr_t)OMK4_VA_JOYSTICK_PRESENT;
    char exe_path[0x400];
    char drive_root[4];
    HMODULE hinst;
    HKEY hkey = NULL;

    if (*validated != 0u)
        return 1;

    if (!run_native_check_install_path()) {
        ((ShowErrorMessage_fn)(uintptr_t)OMK4_CD_SHOW_ERROR_MSG_VA)(
            (const char *)(uintptr_t)OMK4_VA_STR_NOT_INSTALLED);
        *validated = 0u;
        return 0;
    }

    hinst = *(HMODULE *)(uintptr_t)OMK4_VA_HINSTANCE;
    exe_path[0] = '\0';
    GetModuleFileNameA(hinst, exe_path, sizeof(exe_path));
    omk4_core_extract_drive_root(exe_path, drive_root);
    if (GetDriveTypeA(drive_root) != DRIVE_FIXED)
        return 0;

    if (native_open_mk4_key_read(&hkey) == ERROR_SUCCESS && hkey != NULL) {
        DWORD cb = OMK4_CONFIG_SIZE;
        LONG qrc = RegQueryValueExA(hkey, "Config", NULL, NULL, cfg, &cb);
        RegCloseKey(hkey);
        hkey = NULL;
        if (qrc == ERROR_SUCCESS && cb == OMK4_CONFIG_SIZE) {
            if (omk4_core_validate_config_blob(cfg)) {
                *validated = 1u;
                return 1;
            }
        }
    }
    if (hkey != NULL)
        RegCloseKey(hkey);

    omk4_core_reset_config_to_defaults(cfg, joy);
    *validated = 1u;
    return 1;
}

static int32_t __cdecl hook_ValidateInstall(void)
{
    omk4_rep_record_call(g_st_validate);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t *validated = (uint32_t *)(uintptr_t)OMK4_VA_INSTALL_VALIDATED;
        uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
        uint32_t before_val, orig_val;
        uint8_t before_cfg[OMK4_CONFIG_SIZE], orig_cfg[OMK4_CONFIG_SIZE];
        int32_t orig_ret, ours_ret;

        before_val = *validated;
        memcpy(before_cfg, cfg, OMK4_CONFIG_SIZE);

        orig_ret = g_orig_ValidateInstall();
        orig_val = *validated;
        memcpy(orig_cfg, cfg, OMK4_CONFIG_SIZE);

        *validated = before_val;
        memcpy(cfg, before_cfg, OMK4_CONFIG_SIZE);

        ours_ret = run_native_validate_install();
        if (ours_ret != orig_ret || *validated != orig_val ||
            memcmp(cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0) {
            omk4_rep_record_mismatch(g_st_validate,
                "ret ours=%d orig=%d val ours=%u orig=%u cfg_diff=%d",
                ours_ret, orig_ret, *validated, orig_val,
                memcmp(cfg, orig_cfg, OMK4_CONFIG_SIZE) != 0);
            *validated = orig_val;
            memcpy(cfg, orig_cfg, OMK4_CONFIG_SIZE);
        }
        return orig_ret;
    }
    return run_native_validate_install();
}

static void run_native_save_config(void)
{
    uint32_t *validated = (uint32_t *)(uintptr_t)OMK4_VA_INSTALL_VALIDATED;
    uint32_t restored = *(const uint32_t *)(uintptr_t)OMK4_VA_CONFIG_RESTORED;
    uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
    struct omk4_config_globals g;
    HKEY hkey = NULL;

    if (*validated == 0u)
        return;

    read_game_globals(&g);
    omk4_core_prepare_config_for_save(cfg, restored, &g);

    if (native_create_mk4_key_write(&hkey) == ERROR_SUCCESS && hkey != NULL) {
        RegSetValueExA(hkey, "Config", 0, REG_BINARY, cfg, OMK4_CONFIG_SIZE);
        RegCloseKey(hkey);
        *validated = 0u;
    }
}

static void __cdecl hook_Config_SaveToRegistry(void)
{
    omk4_rep_record_call(g_st_save);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t *validated = (uint32_t *)(uintptr_t)OMK4_VA_INSTALL_VALIDATED;
        uint32_t restored = *(const uint32_t *)(uintptr_t)OMK4_VA_CONFIG_RESTORED;
        uint8_t *cfg = (uint8_t *)(uintptr_t)OMK4_VA_CONFIG_BUFFER;
        uint8_t before_cfg[OMK4_CONFIG_SIZE], ours_cfg[OMK4_CONFIG_SIZE];
        struct omk4_config_globals g;
        uint32_t before_val = *validated;

        memcpy(before_cfg, cfg, OMK4_CONFIG_SIZE);
        read_game_globals(&g);

        g_orig_Config_SaveToRegistry();

        memcpy(ours_cfg, before_cfg, OMK4_CONFIG_SIZE);
        if (before_val != 0u) {
            omk4_core_prepare_config_for_save(ours_cfg, restored, &g);
            if (memcmp(ours_cfg, cfg, OMK4_CONFIG_SIZE) != 0) {
                omk4_rep_record_mismatch(g_st_save, "saved config blob mismatch");
            }
        }
        return;
    }
    run_native_save_config();
}

void omk4_install_config_replacements(void)
{
    g_st_check_path = omk4_rep_register_stat("CheckInstallPath",       OMK4_CD_CHECK_INSTALL_PATH_VA);
    g_st_restore    = omk4_rep_register_stat("Config_RestoreGlobals",  OMK4_CD_CONFIG_RESTORE_VA);
    g_st_snapshot   = omk4_rep_register_stat("Config_SnapshotGlobals", OMK4_CD_CONFIG_SNAPSHOT_VA);
    g_st_defaults   = omk4_rep_register_stat("ResetConfigToDefaults",  OMK4_CD_RESET_CONFIG_DEFAULTS_VA);
    g_st_hash       = omk4_rep_register_stat("ComputeConfigHash",      OMK4_CD_COMPUTE_CONFIG_HASH_VA);
    g_st_validate   = omk4_rep_register_stat("ValidateInstall",        OMK4_CD_VALIDATE_INSTALL_VA);
    g_st_save       = omk4_rep_register_stat("Config_SaveToRegistry",  OMK4_CD_CONFIG_SAVE_REG_VA);

    /* Audited stolen prologue byte counts (zero internal branch targets):
     *   0x004AC9F0 CheckInstallPath       : 7b (83 ec 08 8d 44 24 00)
     *   0x004ACA80 Config_RestoreGlobals  : 5b (a1 98 18 54 00)
     *   0x004ACC00 Config_SnapshotGlobals : 5b (a1 98 18 54 00)
     *   0x004ACD30 ResetConfigToDefaults  : 8b (53 57 8b 15 94 26 4f 00)
     *   0x004ACFB0 ComputeConfigHash      : 8b (53 56 57 bf 29 47 46 43)
     *   0x004AD010 ValidateInstall        : 6b (81 ec 18 04 00 00)
     *   0x004AD1B0 Config_SaveToRegistry  : 8b (83 ec 08 a1 e0 1e 54 00) */
    g_orig_CheckInstallPath = (CheckInstallPath_fn)omk4_install_detour(
        OMK4_CD_CHECK_INSTALL_PATH_VA, "CheckInstallPath",
        (void *)hook_CheckInstallPath, 7);
    g_orig_Config_RestoreGlobals = (Config_RestoreGlobals_fn)omk4_install_detour(
        OMK4_CD_CONFIG_RESTORE_VA, "Config_RestoreGlobals",
        (void *)hook_Config_RestoreGlobals, 5);
    g_orig_Config_SnapshotGlobals = (Config_SnapshotGlobals_fn)omk4_install_detour(
        OMK4_CD_CONFIG_SNAPSHOT_VA, "Config_SnapshotGlobals",
        (void *)hook_Config_SnapshotGlobals, 5);
    g_orig_ResetConfigToDefaults = (ResetConfigToDefaults_fn)omk4_install_detour(
        OMK4_CD_RESET_CONFIG_DEFAULTS_VA, "ResetConfigToDefaults",
        (void *)hook_ResetConfigToDefaults, 8);
    g_orig_ComputeConfigHash = (ComputeConfigHash_fn)omk4_install_detour(
        OMK4_CD_COMPUTE_CONFIG_HASH_VA, "ComputeConfigHash",
        (void *)hook_ComputeConfigHash, 8);
    g_orig_ValidateInstall = (ValidateInstall_fn)omk4_install_detour(
        OMK4_CD_VALIDATE_INSTALL_VA, "ValidateInstall",
        (void *)hook_ValidateInstall, 6);
    g_orig_Config_SaveToRegistry = (Config_SaveToRegistry_fn)omk4_install_detour(
        OMK4_CD_CONFIG_SAVE_REG_VA, "Config_SaveToRegistry",
        (void *)hook_Config_SaveToRegistry, 8);
}
