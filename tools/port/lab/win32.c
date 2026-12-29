/* Stand-ins for the 139 Windows functions MK4.EXE imports. Files are real, time is made up, and there is no screen,
 * sound card, joystick or registry. Nothing here depends on the machine, so every run is the same.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#define _GNU_SOURCE
#include "check.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

typedef uint32_t u;
#define S(p) ((const char *)(uintptr_t)(p))
#define P(p) ((void *)(uintptr_t)(p))
#define AT(p) (*(u *)(uintptr_t)(p))

uint64_t clock_us = 1000000;
int (*key_is_down)(int key);
void (*picture_shown)(int width, int height, int bits, const void *pixels, const void *header);

/* All that these functions keep outside of the game's memory. check.c puts it back together with that, so that a call which
 * reads a file or takes memory can be done twice. */
enum { FILES = 64 };
static struct windows {
    u heap_top, pages_top;
    u spare[32];                                   /* freed blocks, by size */
    struct { int file; u at; } open[FILES];        /* a file's number among those that are known, or 0, and the place in it */
    u last_error, slots[64], slots_used;
    u cd_plays, cd_format;
} now = {.heap_top = HEAP_START, .pages_top = HEAP_START + 0x3000000u, .cd_format = 2};
void *windows_state(size_t *bytes) { *bytes = sizeof now; return &now; }

/* Something went wrong: a trial that calls with nonsense ends here, and anything else ends the lab. */
#define WRONG(...) do { if (guarding) guard_leave(5); fail(__VA_ARGS__); } while (0)

/* ---- memory ------------------------------------------------------------------------------------------------ */

/* Everything the game allocates lies in one stretch at a fixed address, so that a snapshot can hold it. */
struct block { u bytes, next; };

static int size_class(u bytes) { int c = 4; while (c < 31 && (1u << c) < bytes) c++; return c; }

void *heap_take(u bytes) {
    static int mapped;
    if (!mapped) {
        mapped = 1;
        if (mmap(P(HEAP_START), HEAP_END - HEAP_START, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != P(HEAP_START))
            fail("no room for the heap");
    }
    int c = size_class(bytes ? bytes : 1);
    struct block *b;
    if (now.spare[c]) {
        b = P(now.spare[c]);
        now.spare[c] = b->next;
    } else {
        if ((1u << c) + 16 > HEAP_END - now.heap_top) WRONG("the heap is full");
        b = P(now.heap_top);
        now.heap_top += (1u << c) + 16;
    }
    b->bytes = bytes;
    return (uint8_t *)b + 16;
}
static void heap_give(void *p) {
    struct block *b = P((u)(uintptr_t)p - 16);
    int c = size_class(b->bytes ? b->bytes : 1);
    b->next = now.spare[c];
    now.spare[c] = (u)(uintptr_t)b;
}

static u WINAPI HeapCreate_(u flags, u first, u most) { (void)flags; (void)first; (void)most; return 0x100; }
static u WINAPI HeapDestroy_(u heap) { (void)heap; return 1; }
static u WINAPI HeapAlloc_(u heap, u flags, u bytes) {
    (void)heap; (void)flags;
    void *p = heap_take(bytes);
    memset(p, 0, bytes);
    return (u)(uintptr_t)p;
}
static u WINAPI HeapFree_(u heap, u flags, u p) { (void)heap; (void)flags; if (p) heap_give(P(p)); return 1; }
static u WINAPI VirtualAlloc_(u address, u bytes, u type, u protection) {        /* from the last quarter */
    (void)protection; (void)type;
    if (address) return address;                   /* memory it has reserved before */
    heap_take(1);
    u at = now.pages_top;
    if (bytes > HEAP_END - at) WRONG("no pages left");
    now.pages_top += (bytes + 0xFFFF) & ~0xFFFFu;
    return at;
}
static u WINAPI VirtualFree_(u address, u bytes, u type) {
    if (type == 0x4000) memset(P(address), 0, bytes);
    return 1;
}

/* ---- files -------------------------------------------------------------------------------------------------- */

/* The files the game has asked for so far, by name. Once open they stay so: what counts is the game's place in them. */
static struct { char name[64]; int fd; } known[FILES + 1];
static int find_file(const char *name) {           /* its number, or 0 */
    const char *last = name;
    for (const char *p = name; *p; p++) if (*p == '\\' || *p == '/') last = p + 1;
    for (int i = 1; i <= FILES && known[i].name[0]; i++) if (!strcasecmp(known[i].name, last)) return i;
    DIR *d = opendir(data_folder);
    if (!d) fail("cannot read %s", data_folder);
    int fd = -1;
    for (struct dirent *e; fd < 0 && (e = readdir(d));) {
        char path[1024];
        if (strcasecmp(e->d_name, last)) continue;
        snprintf(path, sizeof path, "%s/%s", data_folder, e->d_name);
        fd = open(path, O_RDONLY);
    }
    closedir(d);
    if (fd < 0 || strlen(last) >= sizeof known->name) return 0;
    for (int i = 1; i <= FILES; i++) if (!known[i].name[0]) {
        strcpy(known[i].name, last);
        known[i].fd = fd;
        return i;
    }
    fail("the game wants more files than anybody expected");
}
#define FILE_BASE 0x1000u
static int is_open(u h) { return h - FILE_BASE < FILES && now.open[h - FILE_BASE].file; }
static u WINAPI CreateFileA_(u name, u access, u share, u security, u how, u flags, u like) {
    (void)share; (void)security; (void)how; (void)flags; (void)like;
    int file = access & 0x40000000u ? 0 : find_file(S(name)), i = 0;          /* it never writes a file here */
    now.last_error = file ? 0 : 2;
    if (!file) return 0xFFFFFFFFu;
    while (i < FILES && now.open[i].file) i++;
    if (i == FILES) WRONG("too many files are open");
    now.open[i].file = file;
    now.open[i].at = 0;
    return FILE_BASE + (u)i;
}
static u WINAPI ReadFile_(u file, u to, u bytes, u done, u overlapped) {
    (void)overlapped;
    if (!is_open(file)) return 0;
    for (u i = 0; i < bytes; i += 1024) ((volatile uint8_t *)P(to))[i] = 0;       /* the kernel can't write to a locked page */
    if (bytes) ((volatile uint8_t *)P(to))[bytes - 1] = 0;
    ssize_t n = pread(known[now.open[file - FILE_BASE].file].fd, P(to), bytes, (off_t)now.open[file - FILE_BASE].at);
    if (n > 0) now.open[file - FILE_BASE].at += (u)n;
    if (done) AT(done) = n < 0 ? 0 : (u)n;
    return n >= 0;
}
static u WINAPI WriteFile_(u file, u from, u bytes, u done, u overlapped) {
    (void)overlapped;
    if (file == 0x2001 || file == 0x2002) fwrite(P(from), 1, bytes, stderr);
    if (done) AT(done) = bytes;
    return 1;
}
static u WINAPI SetFilePointer_(u file, u low, u high, u from) {
    struct stat st;
    if (high) AT(high) = 0;
    if (!is_open(file) || fstat(known[now.open[file - FILE_BASE].file].fd, &st)) return 0xFFFFFFFFu;
    return now.open[file - FILE_BASE].at = low + (from == 0 ? 0 : from == 1 ? now.open[file - FILE_BASE].at : (u)st.st_size);
}
static u WINAPI CloseHandle_(u h) { if (is_open(h)) now.open[h - FILE_BASE].file = 0; return 1; }
static u WINAPI GetFileType_(u h) { return h - FILE_BASE < FILES ? 1 : 2; }
static u WINAPI GetFileAttributesA_(u name) {
    if (find_file(S(name))) return 0x20;
    now.last_error = 2;
    return 0xFFFFFFFFu;
}
static u WINAPI SetEndOfFile_(u h) { (void)h; return 1; }
static u WINAPI FlushFileBuffers_(u h) { (void)h; return 1; }
static u WINAPI GetStdHandle_(u which) { return which == 0xFFFFFFF5u ? 0x2001 : which == 0xFFFFFFF4u ? 0x2002 : 0x2000; }
static u WINAPI SetStdHandle_(u which, u h) { (void)which; (void)h; return 1; }
static u WINAPI SetHandleCount_(u n) { return n; }
static u WINAPI SetCurrentDirectoryA_(u path) { (void)path; return 1; }
static u WINAPI GetLogicalDrives_(void) { return 0x0C; }                      /* C: and D: */
static u WINAPI GetDriveTypeA_(u root) { return root && toupper(*S(root)) == 'D' ? 5 : 3; }

/* ---- the process ----------------------------------------------------------------------------------------------- */

static u WINAPI GetLastError_(void) { return now.last_error; }
static u WINAPI SetLastError_(u e) { now.last_error = e; return 0; }
static u WINAPI CreateFileMappingA_(u f, u s, u p, u high, u low, u name) {           /* it only tells whether the game runs already */
    (void)f; (void)s; (void)p; (void)high; (void)low; (void)name;
    now.last_error = 0;
    return 0x3000;
}
static u WINAPI GetVersion_(void) { return 0x0A280105u; }                     /* Windows XP */
static u WINAPI GetCommandLineA_(void) { return (u)(uintptr_t)"C:\\MK4\\MK4.EXE"; }
static u WINAPI GetModuleFileNameA_(u module, u to, u room) { (void)module; (void)room; strcpy(P(to), "C:\\MK4\\MK4.EXE"); return 14; }
static u WINAPI GetModuleHandleA_(u name) { return name ? 0 : IMAGE_BASE; }
static u WINAPI GetStartupInfoA_(u to) { memset(P(to), 0, 68); AT(to) = 68; return 0; }
static u WINAPI none0(void) { return 0; }
static u WINAPI none1(u a) { (void)a; return 0; }
static u WINAPI none2(u a, u b) { (void)a; (void)b; return 0; }
static u WINAPI none3(u a, u b, u c) { (void)a; (void)b; (void)c; return 0; }
static u WINAPI none4(u a, u b, u c, u d) { (void)a; (void)b; (void)c; (void)d; return 0; }
static u WINAPI none5(u a, u b, u c, u d, u e) { (void)a; (void)b; (void)c; (void)d; (void)e; return 0; }
static u WINAPI none6(u a, u b, u c, u d, u e, u f) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; return 0; }
static u WINAPI yes0(void) { return 1; }
static u WINAPI yes1(u a) { (void)a; return 1; }
static u WINAPI yes2(u a, u b) { (void)a; (void)b; return 1; }
static u WINAPI yes3(u a, u b, u c) { (void)a; (void)b; (void)c; return 1; }
static u WINAPI yes7(u a, u b, u c, u d, u e, u f, u g) { (void)a; (void)b; (void)c; (void)d; (void)e; (void)f; (void)g; return 1; }
static u WINAPI GetEnvironmentStrings_(void) { static char none[4]; return (u)(uintptr_t)none; }
static u WINAPI ExitProcess_(u code) { game_ends(code); }
static u WINAPI TerminateProcess_(u p, u code) { (void)p; return ExitProcess_(code); }
static u WINAPI InterlockedIncrement_(u p) { return ++AT(p); }
static u WINAPI InterlockedDecrement_(u p) { return --AT(p); }
static u WINAPI TlsAlloc_(void) { return now.slots_used++; }
static u WINAPI TlsGetValue_(u i) { now.last_error = 0; return now.slots[i % 64]; }
static u WINAPI TlsSetValue_(u i, u v) { now.slots[i % 64] = v; return 1; }
static u WINAPI RaiseException_(u code, u flags, u n, u args) { (void)flags; (void)n; (void)args; WRONG("the game raises exception %08x", code); }

/* ---- time ------------------------------------------------------------------------------------------------------- */

static u WINAPI QueryPerformanceFrequency_(u to) { AT(to) = 1000000; AT(to + 4) = 0; return 1; }
static u WINAPI QueryPerformanceCounter_(u to) { clock_us++; memcpy(P(to), &clock_us, 8); return 1; }
static u WINAPI timeGetTime_(void) { clock_us++; return (u)(clock_us / 1000); }
static u WINAPI Sleep_(u ms) { clock_us += (uint64_t)ms * 1000; return 0; }

/* ---- the window --------------------------------------------------------------------------------------------------- */

typedef u (WINAPI *procedure)(u window, u message, u w, u l);
static procedure window_procedure;
#define WINDOW 0x4000u
static u WINAPI RegisterClassA_(u c) { window_procedure = (procedure)(uintptr_t)AT(c + 4); return 1; }
static u WINAPI CreateWindowExA_(u ex, u cls, u title, u style, u x, u y, u w, u h, u parent, u menu, u instance, u param) {
    (void)ex; (void)cls; (void)title; (void)style; (void)x; (void)y; (void)w; (void)h; (void)parent; (void)menu; (void)instance; (void)param;
    window_procedure(WINDOW, 0x1C, 1, 0);          /* WM_ACTIVATEAPP */
    return WINDOW;
}
static u WINAPI DefWindowProcA_(u window, u message, u w, u l) { (void)window; (void)message; (void)w; (void)l; return 0; }
static void rectangle(u to, u right, u bottom) { AT(to) = AT(to + 4) = 0; AT(to + 8) = right; AT(to + 12) = bottom; }
static u WINAPI GetClientRect_(u window, u to) { (void)window; rectangle(to, 320, 240); return 1; }
static u WINAPI GetWindowRect_(u window, u to) { (void)window; rectangle(to, 330, 273); return 1; }
static u WINAPI SystemParametersInfoA_(u what, u n, u to, u flags) { (void)n; (void)flags; if (what == 0x30) rectangle(to, 1024, 740); return 1; }
static u WINAPI GetSystemMetrics_(u what) { return what == 0 ? 1024 : what == 1 ? 768 : 4; }
static u WINAPI GetCursorPos_(u to) { AT(to) = AT(to + 4) = 0; return 1; }
static u WINAPI GetWindowPlacement_(u window, u to) { (void)window; memset(P(to + 4), 0, 40); AT(to + 8) = 1; return 1; }
static u WINAPI GetDC_(u window) { (void)window; return 0x5000; }
static u WINAPI BeginPaint_(u window, u to) { (void)window; memset(P(to), 0, 64); return 0x5000; }
static u WINAPI GetAsyncKeyState_(u key) { return key_is_down && key_is_down((int)key) ? 0xFFFF8001u : 0; }
static u WINAPI MessageBoxA_(u window, u text, u title, u flags) {
    (void)window; (void)flags;
    if (!guarding) fprintf(stderr, "lab: the game says: %s: %s\n", title ? S(title) : "", text ? S(text) : "");
    return 1;
}
static u WINAPI GetDeviceCaps_(u dc, u what) { (void)dc; return what == 12 ? 32 : what == 14 ? 1 : what == 38 ? 0 : 0; }
static u WINAPI CreateDIBSection_(u dc, u header, u usage, u bits, u section, u offset) {
    (void)dc; (void)usage; (void)section; (void)offset;
    u width = AT(header + 4), bytes = (width * (AT(header + 12) >> 16) + 31) / 32 * 4 * (u)abs((int)AT(header + 8));
    if (bits) AT(bits) = (u)(uintptr_t)heap_take(bytes);
    return 0x5001;
}
static u WINAPI SetDIBitsToDevice_(u dc, u x, u y, u w, u h, u from_x, u from_y, u start, u lines, u bits, u header, u usage) {
    (void)dc; (void)x; (void)y; (void)w; (void)h; (void)from_x; (void)from_y; (void)start; (void)usage;
    if (picture_shown) picture_shown((int)AT(header + 4), (int)AT(header + 8), (int)(AT(header + 12) >> 16), P(bits), P(header));
    return lines;
}

/* ---- the registry: where the game is, and no settings, so it takes its own ---------------------------------------------- */

static u WINAPI RegOpenKeyExA_(u key, u name, u o, u rights, u to) { (void)key; (void)name; (void)o; (void)rights; AT(to) = 0x6000; return 0; }
static u WINAPI RegCreateKeyExA_(u key, u name, u r, u c, u o, u rights, u s, u to, u what) {
    (void)key; (void)name; (void)r; (void)c; (void)o; (void)rights; (void)s;
    AT(to) = 0x6000;
    if (what) AT(what) = 2;
    return 0;
}
static u WINAPI RegQueryValueExA_(u key, u name, u r, u type, u to, u bytes) {
    (void)key; (void)r;
    if (strcasecmp(S(name), "Path")) return 2;
    if (type) AT(type) = 1;
    if (to) strcpy(P(to), "C:\\MK4");
    if (bytes) AT(bytes) = 7;
    return 0;
}

/* ---- sound, joysticks, and the CD: the game wants to see its own, 15 tracks of the right length -------------------------- */

static u WINAPI joy_unplugged2(u a, u b) { (void)a; (void)b; return 167; }
static u WINAPI joy_unplugged3(u a, u b, u c) { (void)a; (void)b; (void)c; return 165; }
static u WINAPI mciSendCommandA_(u device, u message, u flags, u p) {
    static const uint8_t seconds[16] = {0, 0, 92, 92, 92, 92, 92, 92, 92, 122, 16, 56, 92, 92, 92, 90};
    (void)device;
    switch (message) {
    case 0x803: if (p) AT(p + 4) = 1; return 0;                               /* open */
    case 0x806: now.cd_plays = 1; return 0;                                        /* play */
    case 0x804: case 0x808: case 0x809: now.cd_plays = 0; return 0;                /* close, stop, pause */
    case 0x80D: if (p && flags & 0x400) now.cd_format = AT(p + 4); return 0;         /* set the time format */
    case 0x814: {                                                             /* status */
        u item = AT(p + 8), track = AT(p + 12), value = 0;
        if (item == 5) value = 1;                                             /* a disc is in */
        else if (item == 3) value = 15;
        else if (item == 4) value = now.cd_plays ? 526 : 525;
        else if (item == 0x4001) value = track == 1 ? 1089 : 1088;            /* the first is data */
        else if (item == 1 && flags & 0x10) {
            if (track < 1 || track > 15) return 1;
            value = now.cd_format == 0 ? seconds[track] * 1000u : seconds[track] / 60u | seconds[track] % 60u << 8;
        } else if (item == 2) value = flags & 0x10 ? track & 0xFF : 1;
        AT(p + 4) = value;
        return 0;
    }
    }
    return 0;
}
static u WINAPI DirectDrawCreate_(u a, u to, u c) { (void)a; (void)c; AT(to) = 0; return 0x80004005u; }
static u WINAPI DirectSoundCreate_(u a, u to, u c) { (void)a; (void)c; AT(to) = 0; return 0x88780078u; }

/* ------------------------------------------------------------------------------------------------------------------------- */

static const struct { const char *name; void *function; } table[] = {
#define A(name) {#name, name##_}
    A(HeapCreate), A(HeapDestroy), A(HeapAlloc), A(HeapFree), A(VirtualAlloc), A(VirtualFree), A(CreateFileA), A(ReadFile),
    A(WriteFile), A(SetFilePointer), A(CloseHandle), A(GetFileType), A(GetFileAttributesA), A(SetEndOfFile), A(FlushFileBuffers),
    A(GetStdHandle), A(SetStdHandle), A(SetHandleCount), A(SetCurrentDirectoryA), A(GetLogicalDrives), A(GetDriveTypeA),
    A(GetLastError), A(SetLastError), A(CreateFileMappingA), A(GetVersion), A(GetCommandLineA), A(GetModuleFileNameA),
    A(GetModuleHandleA), A(GetStartupInfoA), A(GetEnvironmentStrings), A(ExitProcess), A(TerminateProcess),
    A(InterlockedIncrement), A(InterlockedDecrement), A(TlsAlloc), A(TlsGetValue), A(TlsSetValue), A(RaiseException),
    A(QueryPerformanceFrequency), A(QueryPerformanceCounter), A(timeGetTime), A(Sleep), A(RegisterClassA), A(CreateWindowExA),
    A(DefWindowProcA), A(GetClientRect), A(GetWindowRect), A(SystemParametersInfoA), A(GetSystemMetrics), A(GetCursorPos),
    A(GetWindowPlacement), A(GetDC), A(BeginPaint), A(GetAsyncKeyState), A(MessageBoxA), A(GetDeviceCaps),
    A(CreateDIBSection), A(SetDIBitsToDevice), A(RegOpenKeyExA), A(RegCreateKeyExA), A(RegQueryValueExA), A(mciSendCommandA),
    A(DirectDrawCreate), A(DirectSoundCreate),
#undef A
    {"FreeEnvironmentStringsA", yes1}, {"FreeEnvironmentStringsW", yes1}, {"GetEnvironmentStringsW", none0},
    {"InitializeCriticalSection", none1}, {"EnterCriticalSection", none1}, {"LeaveCriticalSection", none1},
    {"DeleteCriticalSection", none1}, {"GetCurrentThreadId", yes0}, {"GetCurrentThread", yes0}, {"GetCurrentProcess", yes0},
    {"GetPriorityClass", yes1}, {"SetPriorityClass", yes2}, {"GetThreadPriority", none1}, {"SetThreadPriority", yes2},
    {"CreateThread", none6}, {"SuspendThread", none1}, {"ResumeThread", none1}, {"TerminateThread", none2},
    {"LoadLibraryA", none1}, {"GetProcAddress", none2}, {"FreeLibrary", yes1}, {"UnhandledExceptionFilter", yes1},
    {"GetACP", none0}, {"GetOEMCP", none0}, {"GetCPInfo", none2}, {"GetStringTypeA", none5}, {"GetStringTypeW", none4},
    {"LCMapStringA", none6}, {"LCMapStringW", none6}, {"GetLocaleInfoA", none4}, {"GetLocaleInfoW", none4},
    {"LoadIconA", yes2}, {"LoadCursorA", yes2}, {"GetStockObject", yes1}, {"DeleteObject", yes1}, {"GdiFlush", yes0},
    {"ShowWindow", yes2}, {"UpdateWindow", yes1}, {"InvalidateRect", yes3}, {"SetWindowPos", yes7}, {"GetWindowLongA", none2},
    {"SetWindowLongA", none3}, {"GetMenu", none1}, {"SetMenu", yes2}, {"SetCursorPos", yes2}, {"ShowCursor", none1},
    {"SetWindowTextA", yes2}, {"SetCursor", none1}, {"ReleaseDC", yes2}, {"FillRect", yes3}, {"EndPaint", yes2}, {"MessageBeep", yes1},
    {"PeekMessageA", none5}, {"TranslateMessage", none1}, {"DispatchMessageA", none1}, {"PostQuitMessage", none1},
    {"SendNotifyMessageA", none4}, {"MapVirtualKeyA", none2}, {"RegCloseKey", none1}, {"RegSetValueExA", none6},
    {"timeBeginPeriod", none1}, {"timeEndPeriod", none1}, {"joyGetPosEx", joy_unplugged2}, {"joyGetPos", joy_unplugged2},
    {"joyGetDevCapsA", joy_unplugged3}, {"auxGetNumDevs", none0}, {"auxGetDevCapsA", yes3}, {"auxGetVolume", yes2},
    {"auxSetVolume", yes2}, {"DirectDrawEnumerateA", none2},
};

void *win32_find(const char *name) {
    for (unsigned i = 0; i < sizeof table / sizeof *table; i++) if (!strcmp(table[i].name, name)) return table[i].function;
    return NULL;
}
