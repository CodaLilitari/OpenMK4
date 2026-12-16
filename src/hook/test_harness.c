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

static int failures;

static void check(int ok, const char *what)
{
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

    printf(failures ? "%d CHECK(S) FAILED\n" : "ALL CHECKS PASSED\n", failures);
    return failures ? 1 : 0;
}
