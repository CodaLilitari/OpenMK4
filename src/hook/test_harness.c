/* Host-side checks for the hook pieces that do not need the game
 * running (M4 is still blocked): SHA-256 vectors, the CD exe hash,
 * the proxy's forwarding + gate refusal inside a non-CD host, and
 * the raw jump patcher against a local naked function.
 *
 * Usage: test_harness.exe <path-to-proxy-dsound.dll> <path-to-MK4.EXE>
 * Exit code 0 = all checks passed. */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "hook.h"
#include "mci_cue.h"
#include "replacements.h"
#include "sha256.h"
#include "trace.h"

static int total_checks;
static int failures;

static void check(int ok, const char *what)
{
    total_checks++;
    printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok)
        failures++;
}

static void hash_hex(const uint8_t *data, size_t len, char out[65])
{
    omk4_sha256_ctx ctx;
    uint8_t digest[32];
    omk4_sha256_init(&ctx);
    omk4_sha256_update(&ctx, data, len);
    omk4_sha256_final(&ctx, digest);
    omk4_sha256_hex(digest, out);
}

/* mov eax, 41 ; ret  -- 6 bytes: B8 29 00 00 00 C3 */
static __declspec(naked) int __cdecl victim(void)
{
    __asm { mov eax, 41 }
    __asm { ret }
}

typedef int (__cdecl *victim_fn)(void);
static victim_fn victim_original;

static int __cdecl victim_replacement(void)
{
    return victim_original() + 1;
}

typedef HRESULT (WINAPI *DirectSoundCreate_fn)(const void *, void **, void *);

/* Synthetic in-memory FSYS I/O backend for offline host unit testing. */
struct mem_fsys_ctx {
    const uint8_t *data;
    size_t len;
    int fail_open;
    int closed;
};

static int mem_fsys_open(void *vctx, const char *filename)
{
    struct mem_fsys_ctx *c = (struct mem_fsys_ctx *)vctx;
    (void)filename;
    c->closed = 0;
    return !c->fail_open;
}

static void mem_fsys_close(void *vctx)
{
    struct mem_fsys_ctx *c = (struct mem_fsys_ctx *)vctx;
    c->closed = 1;
}

static size_t mem_fsys_read_at(void *vctx, uint32_t abs_offset, void *dst, size_t nbytes)
{
    struct mem_fsys_ctx *c = (struct mem_fsys_ctx *)vctx;
    size_t avail;
    if (abs_offset >= c->len)
        return 0;
    avail = c->len - (size_t)abs_offset;
    if (nbytes > avail)
        nbytes = avail;
    memcpy(dst, c->data + abs_offset, nbytes);
    return nbytes;
}

static void run_fsys_unit_tests(void)
{
    static uint8_t archive[OMK4_FSYS_HEADER_BYTES + 64];
    struct omk4_fsys_entry *hdr = (struct omk4_fsys_entry *)archive;
    struct omk4_fsys_state st;
    struct mem_fsys_ctx mctx;
    struct omk4_fsys_io io;
    uint32_t h1 = omk4_core_fsys_hash_name("C:\\MK4\\ALPHA.BIN");
    uint32_t h2 = omk4_core_fsys_hash_name("C:\\MK4\\BETA.BIN");
    const char *p_lo, *p_hi;
    uint32_t h_lo, h_hi;
    uint32_t fh;
    int err = 0, bad_prefix = 0;
    uint8_t buf[32];

    if (h1 < h2) {
        h_lo = h1; p_lo = "c:\\mk4\\alpha.bin";
        h_hi = h2; p_hi = "c:\\mk4\\beta.bin";
    } else {
        h_lo = h2; p_lo = "c:\\mk4\\beta.bin";
        h_hi = h1; p_hi = "c:\\mk4\\alpha.bin";
    }

    memset(archive, 0, sizeof(archive));
    hdr[0].hash = h_lo; hdr[0].offset = OMK4_FSYS_HEADER_BYTES + 0;  hdr[0].size = 10;
    hdr[1].hash = h_hi; hdr[1].offset = OMK4_FSYS_HEADER_BYTES + 10; hdr[1].size = 16;
    memcpy(archive + OMK4_FSYS_HEADER_BYTES + 0,  "0123456789", 10);
    memcpy(archive + OMK4_FSYS_HEADER_BYTES + 10, "ABCDEFGHIJKLMNOP", 16);

    io.ctx = &mctx;
    io.open_fn = mem_fsys_open;
    io.close_fn = mem_fsys_close;
    io.read_at_fn = mem_fsys_read_at;

    /* Error path: failed open */
    mctx.data = archive; mctx.len = sizeof(archive); mctx.fail_open = 1; mctx.closed = 0;
    check(omk4_core_fsys_init(&st, "filesys.dat", &io) == OMK4_FSYS_ERR_OPEN,
          "FSYS_Init reports open failure");

    /* Error path: short header */
    mctx.fail_open = 0; mctx.len = 128;
    check(omk4_core_fsys_init(&st, "filesys.dat", &io) == OMK4_FSYS_ERR_READ_HDR,
          "FSYS_Init reports truncated header");

    /* Error path: unsorted hashes */
    mctx.len = sizeof(archive);
    hdr[0].hash = h_hi; hdr[1].hash = h_lo;
    check(omk4_core_fsys_init(&st, "filesys.dat", &io) == OMK4_FSYS_ERR_UNSORTED,
          "FSYS_Init detects unsorted table");
    hdr[0].hash = h_lo; hdr[1].hash = h_hi;

    /* Valid init + fopen + fread + fseek + ftell + fclose */
    check(omk4_core_fsys_init(&st, "filesys.dat", &io) == OMK4_FSYS_OK && st.count == 2u,
          "FSYS_Init loads sorted 2-entry archive");

    fh = omk4_core_fsys_fopen(&st, p_lo, &err, &bad_prefix);
    check(fh == 1u && err == OMK4_FSYS_OK && bad_prefix == 0,
          "FSYS_fopen locates entry 1 (1-based handle)");

    memset(buf, 0, sizeof(buf));
    check(omk4_core_fsys_fread(&st, buf, 1, 4, fh) == 4u &&
          memcmp(buf, "0123", 4) == 0 &&
          omk4_core_fsys_state_ftell(&st, fh) == 4,
          "FSYS_fread reads prefix and advances slot");

    /* Clamped read past EOF (only 6 bytes remain; request 3 items of size 4 -> 1 item) */
    memset(buf, 0, sizeof(buf));
    check(omk4_core_fsys_fread(&st, buf, 4, 3, fh) == 1u &&
          memcmp(buf, "4567", 4) == 0 &&
          omk4_core_fsys_state_ftell(&st, fh) == 8,
          "FSYS_fread clamps item count at entry EOF");

    /* fseek SEEK_SET / SEEK_CUR / SEEK_END / negative clamp */
    check(omk4_core_fsys_fseek(&st, fh, 2, 0) == 0 && omk4_core_fsys_state_ftell(&st, fh) == 2,
          "FSYS_fseek SEEK_SET");
    check(omk4_core_fsys_fseek(&st, fh, 3, 1) == 0 && omk4_core_fsys_state_ftell(&st, fh) == 5,
          "FSYS_fseek SEEK_CUR");
    check(omk4_core_fsys_fseek(&st, fh, -2, 2) == 0 && omk4_core_fsys_state_ftell(&st, fh) == 8,
          "FSYS_fseek SEEK_END");
    check(omk4_core_fsys_fseek(&st, fh, -5, 0) == 0 && omk4_core_fsys_state_ftell(&st, fh) == 10,
          "FSYS_fseek unsigned clamps negative to entry size");
    check(omk4_core_fsys_fseek(&st, 0x401u, 0, 0) == -1,
          "FSYS_fseek rejects OOB handle");
    check(omk4_core_fsys_state_fclose(&st, fh) == 0 && omk4_core_fsys_state_ftell(&st, fh) == -1,
          "FSYS_state_fclose resets handle to -1");

    /* Missing file, fsize, fload, shutdown */
    check(omk4_core_fsys_fopen(&st, "c:\\mk4\\missing.bin", &err, &bad_prefix) == 0u &&
          err == OMK4_FSYS_ERR_NOT_FOUND,
          "FSYS_fopen reports missing path");
    check(omk4_core_fsys_fsize(&st, p_hi, &err, &bad_prefix) == 16 && err == OMK4_FSYS_OK,
          "FSYS_fsize returns exact entry size");
    memset(buf, 0, sizeof(buf));
    check(omk4_core_fsys_fload(&st, p_hi, buf, 16, &bad_prefix) == OMK4_FSYS_OK &&
          memcmp(buf, "ABCDEFGHIJKLMNOP", 16) == 0,
          "FSYS_fload reads entire entry");
    check(omk4_core_fsys_fload(&st, p_hi, buf, 20, &bad_prefix) == OMK4_FSYS_ERR_FLOAD,
          "FSYS_fload reports short read error");
    omk4_core_fsys_shutdown(&st);
    check(st.opened == 0 && mctx.closed == 1,
          "FSYS_Shutdown closes archive handle");
}

static void run_config_unit_tests(void)
{
    uint8_t cfg[OMK4_CONFIG_SIZE], saved[OMK4_CONFIG_SIZE];
    uint8_t joy[16];
    struct omk4_config_globals g1, g2;
    uint32_t restored = 0;
    char root[4];
    uint32_t i;

    /* ResetConfigToDefaults + joystick auto-assignment */
    memset(joy, 0, sizeof(joy));
    joy[2] = 1; joy[5] = 1; joy[9] = 1;
    omk4_core_reset_config_to_defaults(cfg, joy);
    check(*(uint32_t *)(cfg + 0x004u) == 1u &&
          *(uint32_t *)(cfg + 0x17Cu) == 4u &&
          *(uint32_t *)(cfg + 0x190u) == 0x57u &&
          *(int32_t  *)(cfg + 0x240u) == 2 &&
          *(int32_t  *)(cfg + 0x244u) == 5,
          "ResetConfigToDefaults sets defaults and assigns first two joysticks");

    /* DeobfuscateConfig self-inverse property + known XOR mask */
    memcpy(saved, cfg, sizeof(cfg));
    omk4_core_deobfuscate_config(cfg);
    check(cfg[0] == saved[0] && cfg[1] == (uint8_t)(saved[1] ^ 0x7Bu) &&
          cfg[4] == (uint8_t)(saved[4] ^ ((4u * 0x7Bu) & 0xFFu)),
          "DeobfuscateConfig applies i*0x7B XOR mask");
    omk4_core_deobfuscate_config(cfg);
    check(memcmp(cfg, saved, sizeof(cfg)) == 0,
          "DeobfuscateConfig is involutory");

    /* Prepare-for-save -> validate_config_blob round-trip + corruption check */
    memset(&g1, 0, sizeof(g1));
    for (i = 0; i < 60u; i++) g1.table_5384bc[i] = 0x1000u + i;
    for (i = 0; i < 21u; i++) g1.block_4f1f28[i] = (uint8_t)(0xA0u + i);
    g1.b_4f1238 = 0x11u; g1.u_4f11cc = 0x2222u; g1.u_4f11d0 = 0x3333u;
    g1.u_541778 = 0x4444u; g1.u_54177c = 0x5555u; g1.u_4f1234 = 0x6666u;
    g1.b_5416a4 = 1u; g1.b_5416ac = 2u; g1.b_5416b0 = 3u;
    g1.u_5416b4 = 4u; g1.u_5416b8 = 5u; g1.u_5416bc = 6u; g1.u_5416c0 = 7u;
    g1.u_4f1814 = 8u; g1.u_4f1818 = 9u; g1.u_4f181c = 10u; g1.u_4f1820 = 11u;
    g1.u_4f1ae4 = 12u; g1.u_4f1ae8 = 13u; g1.u_528ac0 = 14u;

    /* First restore when saved_flag==0 snapshots g1 into cfg and sets flags */
    omk4_core_config_restore_globals(cfg, &restored, &g1);
    check(restored == 1u && *(uint32_t *)(cfg + 0x008u) == 1u &&
          g1.b_4f160c == 1u && g1.u_538170 == 2u && g1.u_4f161c == 3u,
          "Config_RestoreGlobals snapshots on first run and restores tail");

    /* Prepare for save (snapshot + hash + obfuscate), then validate */
    omk4_core_prepare_config_for_save(cfg, restored, &g1);
    check(omk4_core_validate_config_blob(cfg) == 1 &&
          *(uint32_t *)(cfg + 0x004u) == 2u,
          "Config save/validate round-trip passes hash and increments launch count");

    /* Restore into a fresh globals struct (restored=0 -> triggers restore) */
    memset(&g2, 0, sizeof(g2));
    restored = 0;
    omk4_core_config_restore_globals(cfg, &restored, &g2);
    check(memcmp(&g1, &g2, sizeof(g1)) == 0,
          "Config_RestoreGlobals restores all 26 synced globals identically");

    /* Corrupt blob detection */
    omk4_core_prepare_config_for_save(cfg, 1u, &g1);
    cfg[10] ^= 0xFFu;
    check(omk4_core_validate_config_blob(cfg) == 0,
          "ValidateInstall rejects corrupted config checksum");

    /* Drive root extraction & HKLM->HKCU IAT shim retirement policy */
    omk4_core_extract_drive_root("E:\\OpenMK4-work\\install\\MK4.EXE", root);
    check(strcmp(root, "E:\\") == 0, "extract_drive_root extracts drive prefix");
    omk4_core_extract_drive_root("\\\\server\\share\\MK4.EXE", root);
    check(strcmp(root, "\\") == 0, "extract_drive_root handles UNC/no-drive");

    SetEnvironmentVariableA("OMK4_REG_IAT_SHIM", NULL);
    check(omk4_rep_need_reg_iat_shim() == FALSE,
          "HKLM->HKCU IAT shim retired by default in active mode");
    SetEnvironmentVariableA("OMK4_REG_IAT_SHIM", "1");
    check(omk4_rep_need_reg_iat_shim() == TRUE,
          "OMK4_REG_IAT_SHIM=1 forces legacy HKLM->HKCU IAT shim");
    SetEnvironmentVariableA("OMK4_REG_IAT_SHIM", NULL);
}

/* ---- E8 relative CALL relocation & naked reg_thunk offline tests --------- */

static int __cdecl reloc_callee(void)
{
    return 77;
}

/* Starts with 5-byte relative CALL (E8 rel32), like ESF_Open & Crt_rand. */
static __declspec(naked) int __cdecl reloc_victim(void)
{
    __asm { call reloc_callee }
    __asm { add eax, 3 }
    __asm { ret }
}

typedef int (__cdecl *reloc_victim_fn)(void);
static reloc_victim_fn g_reloc_orig;

static int __cdecl reloc_replacement(void)
{
    return g_reloc_orig() + 10;
}

/* Synthetic __usercall victim: takes args in eax, ecx, esi + stack_arg[0];
 * returns eax = (eax + ecx + stack_arg[0]), edx = (esi * 2), preserving ebx/edi. */
static __declspec(naked) void reg_victim(void)
{
    __asm { add eax, ecx }
    __asm { add eax, dword ptr [esp + 4] }
    __asm { lea edx, [esi + esi] }
    __asm { ret }
}

static void *g_reg_victim_tramp;
static int g_reg_shadow_matched;

static void __cdecl reg_victim_handler(struct omk4_reg_ctx *ctx, void *tramp)
{
    struct omk4_reg_ctx orig_ctx = *ctx;
    uint32_t s0 = omk4_reg_stack_arg(ctx, 0u);
    uint32_t want_eax = ctx->eax + ctx->ecx + s0;
    uint32_t want_edx = ctx->esi * 2u;

    /* Shadow-call trampoline to verify exact register/stack marshaling. */
    omk4_reg_call_trampoline(tramp, &orig_ctx, 1u);
    g_reg_shadow_matched = (orig_ctx.eax == want_eax &&
                            orig_ctx.edx == want_edx &&
                            orig_ctx.ebx == ctx->ebx &&
                            orig_ctx.edi == ctx->edi);
    /* Return modified eax (+1) to prove active thunk ran. */
    ctx->eax = want_eax + 1u;
    ctx->edx = want_edx;
}
OMK4_DEFINE_REG_THUNK(reg_victim_thunk, reg_victim_handler, g_reg_victim_tramp)

#pragma warning(push)
#pragma warning(disable: 4100)
static __declspec(naked) void call_reg_victim_helper(
    uint32_t a, uint32_t c, uint32_t s, uint32_t st0,
    uint32_t *out_eax, uint32_t *out_edx, uint32_t *out_ebx_ok)
{
    __asm {
        push ebp
        mov  ebp, esp
        push ebx
        push esi
        push edi
        mov  ebx, 0x13572468
        mov  edi, 0x24681357
        push dword ptr [ebp + 0x14] /* st0 */
        mov  eax, [ebp + 0x08]      /* a */
        mov  ecx, [ebp + 0x0C]      /* c */
        mov  esi, [ebp + 0x10]      /* s */
        call reg_victim
        add  esp, 4
        push eax
        mov  eax, [ebp + 0x18]
        pop  dword ptr [eax]        /* *out_eax = eax */
        mov  eax, [ebp + 0x1C]
        mov  [eax], edx             /* *out_edx = edx */
        xor  ecx, ecx
        cmp  ebx, 0x13572468
        jne  bad_callee
        cmp  edi, 0x24681357
        jne  bad_callee
        mov  ecx, 1
    bad_callee:
        mov  eax, [ebp + 0x20]
        mov  [eax], ecx
        pop  edi
        pop  esi
        pop  ebx
        pop  ebp
        ret
    }
}
#pragma warning(pop)

static void run_thunk_and_reloc_unit_tests(void)
{
    void *tramp;
    uint32_t out_a = 0, out_d = 0, callee_ok = 0;
    static const uint8_t fake_code[6] = { 0xA1, 0x11, 0x22, 0x33, 0x44, 0xC3 };
    static const uint8_t bad_exp[5]   = { 0xA1, 0x99, 0x22, 0x33, 0x44 };

    /* Leading E8 relative CALL relocation test. */
    check(reloc_victim() == 80, "reloc_victim before detour (77+3=80)");
    tramp = omk4_patch_jump((void *)reloc_victim, (void *)reloc_replacement, 5);
    check(tramp != NULL, "patch_jump relocates leading E8 call");
    g_reloc_orig = (reloc_victim_fn)tramp;
    check(reloc_victim() == 90, "reloc_victim after detour (80 via relocated E8 + 10)");

    /* Naked register-argument thunk + shadow trampoline invoker test. */
    call_reg_victim_helper(10u, 20u, 7u, 5u, &out_a, &out_d, &callee_ok);
    check(out_a == 35u && out_d == 14u && callee_ok == 1u,
          "reg_victim before naked detour");

    /* reg_victim prologue: add eax,ecx (2b) + add eax,[esp+4] (4b) = 6 bytes! */
    g_reg_victim_tramp = omk4_patch_jump((void *)reg_victim, (void *)reg_victim_thunk, 6);
    check(g_reg_victim_tramp != NULL, "patch_jump installs naked reg_thunk");

    g_reg_shadow_matched = 0;
    call_reg_victim_helper(10u, 20u, 7u, 5u, &out_a, &out_d, &callee_ok);
    check(g_reg_shadow_matched == 1 && out_a == 36u && out_d == 14u && callee_ok == 1u,
          "reg_thunk shadow-verifies GPRs+stack arg and preserves callee-saved regs");

    check(omk4_reg_verify_prologue(fake_code, 5, fake_code, 5) == 1 &&
          omk4_reg_verify_prologue(fake_code, 5, bad_exp, 5) == 0,
          "reg_verify_prologue accepts exact match and rejects mismatch");
}

static void run_audio_unit_tests(void)
{
    /* ESF header parser */
    struct omk4_esf_info info;
    uint32_t fmt_adpcm_22k_stereo = (1u << 31) | (1u << 30) | (1u << 29) | 0x00001000u;
    uint32_t fmt_pcm8_11k_mono    = 0x00000800u;
    check(omk4_core_esf_parse_header(OMK4_ESF_MAGIC, fmt_adpcm_22k_stereo, &info) == 1 &&
          info.decoded_bytes == 0x1000u && info.bits_per_sample == 16u &&
          info.sample_rate == 22050u && info.is_stereo == 1u &&
          info.is_adpcm == 1u && info.encoded_bytes == 0x400u,
          "ESF header parser decodes 16-bit 22050Hz stereo ADPCM");
    check(omk4_core_esf_parse_header(OMK4_ESF_MAGIC, fmt_pcm8_11k_mono, &info) == 1 &&
          info.bits_per_sample == 8u && info.sample_rate == 11025u &&
          info.is_stereo == 0u && info.is_adpcm == 0u,
          "ESF header parser decodes 8-bit 11025Hz mono PCM");
    check(omk4_core_esf_parse_header(0x12345678u, fmt_pcm8_11k_mono, &info) == 0,
          "ESF header parser rejects bad magic");

    /* ESF_DecodeADPCM: verify exact CD non-canonical step[5]==12 + state carry */
    {
        /* Nibble 4 (delta=4, idx+=2->2, diff=7+0=7, pred=7),
         * Nibble 5 (delta=5, idx+=4->6, step=9, diff=9+2+1=12, pred=19),
         * Nibble 0xF (sign=1, delta=7, idx+=8->14, step=13 [CD step[6]=13, canonical is 14!]) */
        static const uint8_t encoded[2] = { 0x45u, 0xF0u };
        int16_t pcm[4];
        uint32_t st = 0u;
        int16_t pcm_split[4];
        uint32_t st_split = 0u;

        omk4_core_esf_decode_adpcm(encoded, pcm, 8, &st);
        /* step[0]=7 -> n0=4 (+7 -> 7, idx=2, step=9)
         * n1=5 (+(9+2+1)=+12 -> 19, idx=6, step=13 [CD non-canonical!])
         * n2=0xF (-(13+6+3+1)=-23 -> -4, idx=14, step=28)
         * n3=0 (+(28>>3)=+3 -> -1, idx=13, step=25) */
        check(pcm[0] == 7 && pcm[1] == 19 && pcm[2] == -4 && pcm[3] == -1 &&
              (st & 0xFFu) == 13u && ((int32_t)st >> 8) == -1,
              "ESF_DecodeADPCM matches exact CD non-canonical step table");

        /* Streaming carry across two calls (2 samples + 2 samples) */
        omk4_core_esf_decode_adpcm(encoded, pcm_split, 4, &st_split);
        omk4_core_esf_decode_adpcm(encoded + 1, pcm_split + 2, 4, &st_split);
        check(memcmp(pcm, pcm_split, sizeof(pcm)) == 0 && st == st_split,
              "ESF_DecodeADPCM preserves predictor+index across chunks");
    }

    /* CD-DA TMSF packer & loop timer threshold */
    check(omk4_core_pack_tmsf(2u, 92) == (2u | (1u << 8) | (32u << 16)),
          "pack_tmsf encodes track=2, 92s -> 01m:32s");
    check(omk4_core_audio_timer_should_loop(2u, 95000u, 5000u, 0, 92) == 0 &&
          omk4_core_audio_timer_should_loop(2u, 97000u, 5000u, 0, 92) == 1 &&
          omk4_core_audio_timer_should_loop(0u, 99999u, 0u, 0, 1) == 0,
          "Audio_TimerTick loop threshold checks track and elapsed ms");

    /* Voice mask, round-robin voice allocator, and 101x101 vol/pan index */
    {
        struct omk4_voice_slot slots[OMK4_AUDIO_VOICE_SLOTS];
        int8_t cursor = 14;
        uint32_t i;
        for (i = 0; i < OMK4_AUDIO_VOICE_SLOTS; i++) {
            slots[i].sound_id = -1;
            slots[i].buf_idx = 0;
        }
        slots[0].sound_id = 10;
        slots[15].sound_id = 20;
        check(omk4_core_audio_active_voice_mask(slots) == ((1u << 0) | (1u << 15)),
              "Audio_GetActiveVoiceMask computes 16-bit mask");
        check(omk4_core_audio_alloc_voice_slot(slots, &cursor) == 1 && cursor == 1,
              "Audio_AllocVoiceSlot wraps circularly past busy slots 15 and 0");
        for (i = 0; i < OMK4_AUDIO_VOICE_SLOTS; i++)
            slots[i].sound_id = (int16_t)i;
        check(omk4_core_audio_alloc_voice_slot(slots, &cursor) == -1,
              "Audio_AllocVoiceSlot returns -1 when all 16 slots busy");
        check(omk4_core_vol_pan_index(100u, 50u) == 10150u,
              "Audio_PlaySoundId vol/pan LUT stride is 101");
    }
}

static void run_engine_unit_tests(void)
{
    int32_t v_in[3] = { 4096, -8192, 12288 }, v_out[3];
    int16_t id12[9] = { 4096, 0, 0,  0, 4096, 0,  0, 0, 4096 };
    int16_t mat_a[9] = { 1, 2, 3,  4, 5, 6,  7, 8, 9 }, mat_t[9], mat_p[9];
    int32_t sc[3] = { 8192, 4096, 2048 };
    int32_t id16[9];
    int32_t a3[3] = { 10, 20, 30 }, b3[3] = { 3, 5, 7 }, d3[3];
    int32_t f0 = 0, ec = 0;
    int32_t hp = 0x12000, run = 0x08000, req = 0;
    uint32_t seed = 1u;

    check(omk4_core_fixed_mul16(0x00020000, 0x00038000) == 0x00070000 &&
          omk4_core_fixed_mul16(-0x00020000, 0x00018000) == -0x00030000,
          "FixedMul16 signed 16.16 multiply");
    check(omk4_core_fixed_div16(0x00030000, 0x00020000) == 0x00018000 &&
          omk4_core_fixed_div16(100, 0) == 0,
          "FixedDiv16 16.16 divide and div-by-zero");
    check(omk4_core_int_div(-100, 7) == -14 && omk4_core_int_div(5, 0) == 0,
          "IntDiv_Globals signed divide and div-by-zero");
    check(omk4_core_fixed_recip32(0x00020000) == 0x00008000 &&
          omk4_core_fixed_recip32(0) == 0,
          "FixedRecip32_Globals 1<<32 reciprocal");
    check(omk4_core_fpu_sqrt_mul(0x00040000) == 0x00020000 &&
          omk4_core_fpu_sqrt_mul(0) == 0 &&
          omk4_core_fpu_sqrt_mul(-5) == -5,
          "FpuSqrtMul Q16 sqrt and non-positive passthrough");

    omk4_core_extract_bits_to_vec3((10u) | (20u << 11) | (30u << 22), d3, &f0, &ec);
    check(d3[0] == 20 && d3[1] == 40 && d3[2] == 120 && f0 == 40 && ec == 120,
          "ExtractBitsToVec3 unpacks 11-11-10 bitfields");

    omk4_core_identity_matrix_q16(id16);
    check(id16[0] == 0x10000 && id16[4] == 0x10000 && id16[8] == 0x10000 && id16[1] == 0,
          "IdentityMatrix writes Q16 diagonal");
    omk4_core_triple_sub_vec3(d3, a3, b3);
    check(d3[0] == 7 && d3[1] == 15 && d3[2] == 23, "TripleSubVec3");
    omk4_core_triple_add_vec3(d3, a3, b3);
    check(d3[0] == 13 && d3[1] == 25 && d3[2] == 37, "TripleAddVec3");

    omk4_core_mat3x3_vec_mul(id12, v_in, v_out);
    check(memcmp(v_in, v_out, sizeof(v_in)) == 0, "Mat3x3VecMul Q12 identity");
    omk4_core_mat3x3_vec_mul6(id12, v_in, v_out);
    check(memcmp(v_in, v_out, sizeof(v_in)) == 0, "Mat3x3VecMul6Bit Q12 identity");

    omk4_core_matrix_transpose_3x3(mat_a, mat_t);
    check(mat_t[1] == 4 && mat_t[3] == 2 && mat_t[2] == 7 && mat_t[6] == 3,
          "MatrixTranspose3x3 transposes 3x3");
    omk4_core_matrix_mul_3x3_q12(id12, mat_a, mat_p);
    check(memcmp(mat_a, mat_p, sizeof(mat_a)) == 0,
          "MatrixTransform3x3Q12 identity multiply");
    omk4_core_matrix_scale_q12(id12, sc);
    check(id12[0] == 8192 && id12[4] == 4096 && id12[8] == 2048,
          "MatrixScale3x3Q12 scales columns by Q12 vector");

    check(omk4_core_min3(5, -2, 9) == -2 && omk4_core_max3(5, -2, 9) == 9,
          "Min3/Max3 globals cores");

    /* Exact MSVC CRT rand() reference sequence from seed=1: 41, 18467, 6334 */
    check(omk4_core_crt_rand_step(&seed) == 41 &&
          omk4_core_crt_rand_step(&seed) == 18467 &&
          omk4_core_crt_rand_step(&seed) == 6334,
          "Crt_rand matches exact MSVC LCG sequence");

    check(omk4_core_query_micro_timer_qpc(2000000LL, 1000000LL, 0.1) == 100000,
          "QueryMicroTimer converts QPC delta to microseconds");

    check(omk4_core_clamp_pair_max10000(&hp, &run) == 0x08000 && hp == 0x10000 && run == 0x08000,
          "ClampP1/P2 health+run clamps > 0x10000");
    check(omk4_core_renderer_set_req_mode(2, &req, 4) == 4 && req == 2 &&
          omk4_core_renderer_set_req_mode(99, &req, 4) == 4 && req == 4,
          "Renderer_SetReqMode clamps [1..4] default 4");

    /* Trig_Cos_Fixed / Trig_Sin_Fixed + BuildRotMatrix_OrderA/B/C with synthetic table */
    {
        static int32_t sin_tbl[4096];
        int16_t zero_ang[3] = { 0, 0, 0 };
        int16_t rA[9], rB[9], rC[9];
        int32_t idx = -1, v_sin, v_cos;
        memset(sin_tbl, 0, sizeof(sin_tbl));
        /* At index 0: cos(0)=1 -> 0x1000 << 16 = 0x10000000; at -0x400 (0xC00): sin(0)=0 */
        sin_tbl[0] = 0x10000000;
        sin_tbl[0xC00] = 0;
        v_sin = omk4_core_trig_lookup(0, 0, sin_tbl, &idx);
        check(idx == 0 && v_sin == 0x10000, "Trig_Sin_Fixed(0) indexes 0 and shifts >>12");
        v_cos = omk4_core_trig_lookup(0, 1, sin_tbl, &idx);
        check(idx == 0xC00 && v_cos == 0, "Trig_Cos_Fixed(0) subtracts 0x400 mod 0xFFF");

        omk4_core_build_rot_matrix_order_a(zero_ang, sin_tbl, rA);
        omk4_core_build_rot_matrix_order_b(zero_ang, sin_tbl, rB);
        omk4_core_build_rot_matrix_order_c(zero_ang, sin_tbl, rC);
        check(rA[0] == 4096 && rA[4] == 4096 && rA[8] == 4096 && rA[1] == 0 &&
              rB[0] == 4096 && rB[4] == 4096 && rB[8] == 4096 && rB[2] == 0 &&
              rC[0] == 4096 && rC[4] == 4096 && rC[8] == 4096 && rC[5] == 0,
              "BuildRotMatrix_OrderA/B/C zero angles yield Q12 identity");
    }
}

int main(int argc, char **argv)
{
    char hex[65];
    uint8_t digest[32];
    HMODULE proxy;
    DirectSoundCreate_fn dsc;
    void *ds_obj = NULL;
    HRESULT hr;
    void *tramp;

    if (argc != 3) {
        printf("usage: test_harness.exe <proxy dsound.dll> <MK4.EXE>\n");
        return 2;
    }

    /* SHA-256 known vectors (FIPS 180-4 examples). */
    hash_hex((const uint8_t *)"", 0, hex);
    check(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0,
          "sha256 empty");
    hash_hex((const uint8_t *)"abc", 3, hex);
    check(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0,
          "sha256 abc");
    hash_hex((const uint8_t *)"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, hex);
    check(strcmp(hex, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1") == 0,
          "sha256 56-byte (padding edge)");

    /* The gate's input: the real CD exe hashes to the pinned value. */
    check(omk4_sha256_file(argv[2], digest) == 1, "hash CD MK4.EXE readable");
    omk4_sha256_hex(digest, hex);
    check(strcmp(hex, OMK4_CD_EXE_SHA256) == 0, "CD MK4.EXE matches gate constant");

    /* The gate itself must refuse: this harness is not the CD exe. */
    check(omk4_gate_check() == FALSE, "gate refuses non-CD host exe");

    /* The gated installer must refuse too. */
    check(omk4_install_detour(0x00401000, "harness-probe", (void *)victim_replacement, 5) == NULL,
          "gated installer refuses without gate");

    /* Proxy: loads, resolves, forwards DirectSoundCreate. */
    proxy = LoadLibraryA(argv[1]);
    check(proxy != NULL, "proxy dsound.dll loads");
    if (proxy) {
        dsc = (DirectSoundCreate_fn)GetProcAddress(proxy, "DirectSoundCreate");
        check(dsc != NULL, "proxy exports DirectSoundCreate");
        if (dsc) {
            hr = dsc(NULL, &ds_obj, NULL);
            printf("     DirectSoundCreate through proxy -> HRESULT 0x%08lx, object %p\n",
                   (unsigned long)hr, ds_obj);
            check(hr == S_OK && ds_obj != NULL, "proxy forwards DirectSoundCreate");
            if (ds_obj) {
                /* IUnknown::Release is vtable slot 2. */
                void **vt = *(void ***)ds_obj;
                ((ULONG (__stdcall *)(void *))vt[2])(ds_obj);
            }
        }
        check(GetProcAddress(proxy, "DirectSoundCreate8") != NULL, "proxy exports DirectSoundCreate8");
        check(GetProcAddress(proxy, "GetDeviceID") != NULL, "proxy exports GetDeviceID");
        FreeLibrary(proxy);
    }

    /* Raw patcher (mechanism only, gate tested above): detour the
     * naked victim, stealing its 5-byte mov instruction. */
    check(victim() == 41, "victim before detour");
    tramp = omk4_patch_jump((void *)victim, (void *)victim_replacement, 5);
    check(tramp != NULL, "patch_jump returns trampoline");
    victim_original = (victim_fn)tramp;
    check(victim() == 42, "victim after detour (41 via trampoline + 1)");

    /* Registry subkey filter used by the HKLM->HKCU fallback shim. */
    check(omk4_is_mk4_reg_subkey("Software\\GT Interactive\\Mortal Kombat 4\\1.00") == TRUE,
          "reg filter matches MK4 1.00");
    check(omk4_is_mk4_reg_subkey("SOFTWARE\\gt interactive\\Mortal Kombat 4") == TRUE,
          "reg filter case-insensitive root");
    check(omk4_is_mk4_reg_subkey("Software\\GT Interactive\\Mortal Kombat 40") == FALSE,
          "reg filter rejects prefix collision");
    check(omk4_is_mk4_reg_subkey("Software\\Microsoft\\Windows") == FALSE,
          "reg filter rejects unrelated key");
    check(omk4_is_mk4_reg_subkey(NULL) == FALSE,
          "reg filter rejects NULL");

    /* CUE TOC parser against a tiny synthetic temp directory (no game files). */
    {
        char tmpdir[MAX_PATH], cuep[MAX_PATH], bin1[MAX_PATH], bin2[MAX_PATH];
        FILE *f;
        struct omk4_cd_toc toc;
        static uint8_t zero_sec[2352 * 75]; /* 1 second of raw CD sectors */
        GetTempPathA(MAX_PATH, tmpdir);
        snprintf(cuep, sizeof(cuep), "%somk4_test.cue", tmpdir);
        snprintf(bin1, sizeof(bin1), "%somk4_t1.bin", tmpdir);
        snprintf(bin2, sizeof(bin2), "%somk4_t2.bin", tmpdir);
        f = fopen(bin1, "wb"); if (f) { fwrite(zero_sec, 1, sizeof(zero_sec), f); fclose(f); }
        f = fopen(bin2, "wb"); if (f) { fwrite(zero_sec, 1, sizeof(zero_sec), f); fwrite(zero_sec, 1, sizeof(zero_sec), f); fclose(f); }
        f = fopen(cuep, "w");
        if (f) {
            fputs("FILE \"omk4_t1.bin\" BINARY\n  TRACK 01 MODE1/2352\n    INDEX 01 00:00:00\n"
                  "FILE \"omk4_t2.bin\" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n", f);
            fclose(f);
        }
        check(omk4_cue_load(cuep, &toc) == TRUE, "cue parser loads synthetic CUE");
        check(toc.count == 2 && toc.tracks[0].is_audio == 0 && toc.tracks[0].seconds == 1,
              "cue track 1 data 1s");
        check(toc.tracks[1].is_audio == 1 && toc.tracks[1].seconds == 2,
              "cue track 2 audio 2s");
        DeleteFileA(cuep); DeleteFileA(bin1); DeleteFileA(bin2);
    }

    /* Input script parser checks. */
    {
        struct omk4_input_script sc;
        check(omk4_parse_input_script("10-20:0D, 30-35:53", &sc) == 2,
              "input script parses 2 events");
        check(omk4_script_key_down(&sc, 10, 0x0D) == TRUE &&
              omk4_script_key_down(&sc, 21, 0x0D) == FALSE &&
              omk4_script_key_down(&sc, 32, 0x53) == TRUE,
              "input script frame bounds");
        check(omk4_parse_input_script("bad-range", &sc) == -1,
              "input script rejects malformed spec");
    }

    /* OMK4_SHOT_FRAMES parser (frame capture through SetDIBitsToDevice). */
    {
        struct omk4_shot_frames sf;
        check(omk4_parse_shot_frames("100, 200-260/30;900-902", &sf) == 3,
              "shot frames parse 3 ranges");
        check(omk4_shot_frame_selected(&sf, 100) &&
              !omk4_shot_frame_selected(&sf, 101) &&
              omk4_shot_frame_selected(&sf, 230) &&
              !omk4_shot_frame_selected(&sf, 231) &&
              !omk4_shot_frame_selected(&sf, 290) &&
              omk4_shot_frame_selected(&sf, 901),
              "shot frames single/step/range selection");
        check(omk4_parse_shot_frames("5-1", &sf) == -1 &&
              omk4_parse_shot_frames("1-9/0", &sf) == -1 &&
              omk4_parse_shot_frames("x", &sf) == -1,
              "shot frames reject malformed spec");
    }

    /* M7 portable C core offline checks (no running game required). */
    {
        uint8_t cfg[588];
        char norm[1024];
        int bad_prefix = 0;
        int32_t slots[8] = { -1, 123, 456, -1, -1, -1, -1, -1 };
        int32_t mode = 4;

        memset(cfg, 0, sizeof(cfg));
        check(omk4_core_compute_config_hash(cfg) == (int32_t)0x43464729u,
              "ComputeConfigHash zero buffer seed");
        cfg[4] = 1;
        check(omk4_core_compute_config_hash(cfg) == (int32_t)(0x43464729u + (1u << 4)),
              "ComputeConfigHash byte[4]=1 shift");

        check(omk4_core_fsys_normalize_path("c:\\source\\mk4\\win\\menu.tga", norm, &bad_prefix) == norm &&
              strcmp(norm, "C:\\SOURCE\\MK4\\WIN\\MENU.TGA") == 0 && bad_prefix == 0,
              "FSYS_NormalizePath uppercases valid path");
        check(omk4_core_fsys_normalize_path("relative.tga", norm, &bad_prefix) == norm && bad_prefix == 1,
              "FSYS_NormalizePath flags missing drive prefix");
        check(omk4_core_fsys_normalize_path("", norm, &bad_prefix) == NULL,
              "FSYS_NormalizePath returns NULL on empty");

        check(omk4_core_fsys_hash_name("A") == (uint32_t)('A' + 1),
              "FSYS_HashName single char");
        check(omk4_core_fsys_hash_name("C:\\SOURCE\\MK4\\WIN\\MENU.TGA") == 0x20841528u ||
              omk4_core_fsys_hash_name("ABCD") == (uint32_t)('A' + ('B' << 8) + ('C' << 16) + ('D' << 24) + 4u),
              "FSYS_HashName 4-byte shift+len");

        check(omk4_core_fsys_ftell(2, slots, 7) == 456 &&
              omk4_core_fsys_ftell(8, slots, 7) == -1,
              "FSYS_ftell in-range and OOB");
        check(omk4_core_fsys_fclose(2, slots, 7) == 0 && slots[2] == -1,
              "FSYS_fclose clears slot to -1");
        check(omk4_core_renderer_get_mode(&mode) == 4,
              "Renderer_GetMode reads mode ptr");
    }

    /* Phase 2 complete FSYS, Config, Thunk/Reloc, Audio, and Engine tests. */
    run_fsys_unit_tests();
    run_config_unit_tests();
    run_thunk_and_reloc_unit_tests();
    run_audio_unit_tests();
    run_engine_unit_tests();

    if (failures)
        printf("%d/%d CHECK(S) FAILED\n", failures, total_checks);
    else
        printf("ALL %d CHECKS PASSED\n", total_checks);
    return failures ? 1 : 0;
}
