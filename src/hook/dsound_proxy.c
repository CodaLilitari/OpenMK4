/* dsound.dll proxy: the CD build imports exactly one function from
 * dsound.dll (DirectSoundCreate; docs/binary-notes.md), so a proxy
 * named dsound.dll beside MK4.EXE is how our code gets loaded.
 * Every export forwards to the real system dsound.dll. On the first
 * DirectSoundCreate call the SHA-256 gate runs and the detour table
 * installs (hook.c); a non-CD host exe gets a clean proxy and no
 * detours. */
#include <windows.h>

#include "hook.h"

static HMODULE g_real;
static INIT_ONCE g_once = INIT_ONCE_STATIC_INIT;

static FARPROC g_pDirectSoundCreate;
static FARPROC g_pDirectSoundCaptureCreate;
static FARPROC g_pDirectSoundCaptureCreate8;
static FARPROC g_pDirectSoundCaptureEnumerateA;
static FARPROC g_pDirectSoundCaptureEnumerateW;
static FARPROC g_pDirectSoundCreate8;
static FARPROC g_pDirectSoundEnumerateA;
static FARPROC g_pDirectSoundEnumerateW;
static FARPROC g_pDirectSoundFullDuplexCreate;
static FARPROC g_pDllCanUnloadNow;
static FARPROC g_pDllGetClassObject;
static FARPROC g_pGetDeviceID;

static BOOL CALLBACK resolve_real(PINIT_ONCE once, PVOID param, PVOID *ctx)
{
    char path[MAX_PATH];
    (void)once; (void)param; (void)ctx;

    /* In a 32-bit process GetSystemDirectoryA yields SysWOW64, so this
     * always names the real system DLL, never this proxy. */
    if (!GetSystemDirectoryA(path, MAX_PATH))
        return FALSE;
    strcat_s(path, MAX_PATH, "\\dsound.dll");
    g_real = LoadLibraryA(path);
    if (!g_real)
        return FALSE;

    g_pDirectSoundCreate = GetProcAddress(g_real, "DirectSoundCreate");
    g_pDirectSoundCaptureCreate = GetProcAddress(g_real, "DirectSoundCaptureCreate");
    g_pDirectSoundCaptureCreate8 = GetProcAddress(g_real, "DirectSoundCaptureCreate8");
    g_pDirectSoundCaptureEnumerateA = GetProcAddress(g_real, "DirectSoundCaptureEnumerateA");
    g_pDirectSoundCaptureEnumerateW = GetProcAddress(g_real, "DirectSoundCaptureEnumerateW");
    g_pDirectSoundCreate8 = GetProcAddress(g_real, "DirectSoundCreate8");
    g_pDirectSoundEnumerateA = GetProcAddress(g_real, "DirectSoundEnumerateA");
    g_pDirectSoundEnumerateW = GetProcAddress(g_real, "DirectSoundEnumerateW");
    g_pDirectSoundFullDuplexCreate = GetProcAddress(g_real, "DirectSoundFullDuplexCreate");
    g_pDllCanUnloadNow = GetProcAddress(g_real, "DllCanUnloadNow");
    g_pDllGetClassObject = GetProcAddress(g_real, "DllGetClassObject");
    g_pGetDeviceID = GetProcAddress(g_real, "GetDeviceID");
    return g_pDirectSoundCreate != NULL;
}

static void ensure_real(void)
{
    InitOnceExecuteOnce(&g_once, resolve_real, NULL, NULL);
}

/* The one export the game calls, with its real signature, so the
 * gate and detours install on first use (never inside DllMain). */
typedef HRESULT (WINAPI *DirectSoundCreate_fn)(const void *guid, void **out, void *outer);

__declspec(dllexport) HRESULT WINAPI DirectSoundCreate(const void *guid, void **out, void *outer)
{
    static volatile LONG logged_dsc;
    HRESULT hr;
    ensure_real();
    omk4_on_host_ready("DirectSoundCreate");
    if (!g_pDirectSoundCreate)
        return E_FAIL; /* real dsound.dll could not be loaded */
    hr = ((DirectSoundCreate_fn)g_pDirectSoundCreate)(guid, out, outer);
    if (InterlockedExchange(&logged_dsc, 1) == 0) {
        omk4_log("openmk4-hook: DirectSoundCreate forwarded -> HRESULT 0x%08lx (obj=%p)",
                 (unsigned long)hr, out ? *out : NULL);
    }
    return hr;
}

/* The other eleven exports: resolve, then jump with the caller's
 * stack and registers untouched, so no signature knowledge is needed. */
#define FORWARD(name)                                                     \
    __declspec(naked) void name(void)                                     \
    {                                                                     \
        __asm { pushad }                                                  \
        __asm { pushfd }                                                  \
        __asm { call ensure_real }                                        \
        __asm { popfd }                                                   \
        __asm { popad }                                                   \
        __asm { jmp dword ptr [g_p##name] }                               \
    }

FORWARD(DirectSoundCaptureCreate)
FORWARD(DirectSoundCaptureCreate8)
FORWARD(DirectSoundCaptureEnumerateA)
FORWARD(DirectSoundCaptureEnumerateW)
FORWARD(DirectSoundCreate8)
FORWARD(DirectSoundEnumerateA)
FORWARD(DirectSoundEnumerateW)
FORWARD(DirectSoundFullDuplexCreate)
FORWARD(GetDeviceID)

/* The two COM exports are declared by combaseapi.h, so they take
 * plain C wrappers with the declared signatures instead of thunks. */
typedef HRESULT (__stdcall *DllCanUnloadNow_fn)(void);
typedef HRESULT (__stdcall *DllGetClassObject_fn)(REFCLSID, REFIID, LPVOID *);

HRESULT __stdcall DllCanUnloadNow(void)
{
    ensure_real();
    if (!g_pDllCanUnloadNow)
        return S_FALSE;
    return ((DllCanUnloadNow_fn)g_pDllCanUnloadNow)();
}

HRESULT __stdcall DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID *ppv)
{
    ensure_real();
    if (!g_pDllGetClassObject)
        return E_FAIL;
    return ((DllGetClassObject_fn)g_pDllGetClassObject)(rclsid, riid, ppv);
}

BOOL WINAPI DllMain(HINSTANCE inst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(inst);
        omk4_arm_winmain_bootstrap();
    }
    return TRUE;
}
