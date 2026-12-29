/* Loads MK4.EXE at its own addresses, binds its imports to win32.c and starts it.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "lab.h"

#include <asm/ldt.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

const char *data_folder;

void fail(const char *format, ...) {
    va_list args;
    va_start(args, format);
    fflush(stdout);
    fprintf(stderr, "lab: ");
    vfprintf(stderr, format, args);
    fprintf(stderr, "\n");
    va_end(args);
    _exit(3);
}

static uint32_t u32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t u16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }

static void *map_at(uint32_t address, uint32_t bytes, int protection) {
    void *p = mmap((void *)(uintptr_t)address, bytes, protection, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (p != (void *)(uintptr_t)address) fail("no room for the program at %08x", address);
    return p;
}

/* An import nobody has written yet: say which one, and stop. */
static void WINAPI missing(const char *name) { fail("the game calls %s, which has no stand-in yet", name); }

/* Each import gets a few bytes of code that go on in its stand-in. Some also leave a note, because a trial has no business
 * with them: when a routine that is called with nonsense shows a message, it was nonsense. */
int called_windows;
static int is_noted(const char *name) {
    static const char *const noted[] = {"MessageBoxA", "MessageBeep", "WriteFile", "RaiseException", "UnhandledExceptionFilter", "RegisterClassA",
        "CreateWindowExA", "ShowWindow", "SetWindowPos", "SetWindowLongA", "SetMenu", "PostQuitMessage", "DirectDrawCreate", "DirectSoundCreate",
        "CreateThread", "TerminateThread", "HeapCreate", "HeapDestroy", "TlsAlloc", "RegSetValueExA", "CreateDIBSection"};
    for (unsigned i = 0; i < sizeof noted / sizeof *noted; i++) if (!strcmp(noted[i], name)) return 1;
    return 0;
}
static uint32_t stand_in(const char *name) {
    static uint8_t *thunks;
    static int used;
    if (!thunks) thunks = mmap(NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    uint8_t *t = thunks + 16 * used++;
    uint32_t here = (uint32_t)(uintptr_t)t, known = (uint32_t)(uintptr_t)win32_find(name);
    if (known && !is_noted(name)) return known;
    if (known) {
        uint32_t noted = (uint32_t)(uintptr_t)&called_windows, one = 1, to = known - (here + 15);
        t[0] = 0xC7;                               /* mov dword [called_windows], 1; jmp known */
        t[1] = 0x05;
        memcpy(t + 2, &noted, 4);
        memcpy(t + 6, &one, 4);
        t[10] = 0xE9;
        memcpy(t + 11, &to, 4);
    } else {
        uint32_t text = (uint32_t)(uintptr_t)strdup(name), to = (uint32_t)(uintptr_t)missing - (here + 10);
        t[0] = 0x68;                               /* push name; call missing */
        memcpy(t + 1, &text, 4);
        t[5] = 0xE8;
        memcpy(t + 6, &to, 4);
    }
    return here;
}

static uint32_t entry_point;

void load_exe(const char *path) {
    int fd = open(path, O_RDONLY);
    struct stat st;
    if (fd < 0 || fstat(fd, &st)) fail("cannot open %s", path);
    uint8_t *file = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (file == MAP_FAILED || st.st_size != 1182720) fail("%s is not the 1998 CD build's MK4.EXE", path);     /* check.py knows its hash */
    const uint8_t *pe = file + u32(file + 0x3C), *optional = pe + 24;
    if (u32(pe) != 0x4550 || u32(optional + 28) != IMAGE_BASE || u32(pe + 8) == 0) fail("%s is no such program", path);
    uint8_t *image = map_at(IMAGE_BASE, IMAGE_END - IMAGE_BASE, PROT_READ | PROT_WRITE | PROT_EXEC);
    memcpy(image, file, u32(optional + 60));
    const uint8_t *section = optional + u16(pe + 20);
    for (int i = 0; i < u16(pe + 6); i++, section += 40) {
        uint32_t size = u32(section + 8), stored = u32(section + 16);
        memcpy(image + u32(section + 12), file + u32(section + 20), stored < size ? stored : size);
    }
    entry_point = IMAGE_BASE + u32(optional + 16);
    for (const uint8_t *d = image + u32(optional + 104); u32(d + 12); d += 20) {
        const uint8_t *names = image + (u32(d) ? u32(d) : u32(d + 16));
        uint8_t *table = image + u32(d + 16);
        for (; u32(names); names += 4, table += 4) {
            uint32_t to = stand_in((const char *)image + u32(names) + 2);
            memcpy(table, &to, 4);
        }
    }
    munmap(file, (size_t)st.st_size);
    close(fd);
    memcpy(map_at(TEXT_START + MIRROR, 0xD0000, PROT_READ | PROT_WRITE | PROT_EXEC), image + 0x1000, TEXT_END - TEXT_START);
}

static uint32_t *in_mirror(uint32_t address) {
    if (address < TEXT_START || address >= TEXT_END) fail("%x is not in the program's code", address);
    return (uint32_t *)(uintptr_t)(address + MIRROR);
}
/* The file lists where the program calls or jumps from one routine to another, and its switches (analyse.py finds them).
 * Those jump within a routine, but their tables hold addresses, so the mirror needs tables of its own. */
void find_way_out_of_mirror(FILE *calls) {
    char line[80];
    while (fgets(line, sizeof line, calls)) {
        unsigned at, table, cases;
        if (sscanf(line, "%x %x %u", &at, &table, &cases) != 3) {
            if (sscanf(line, "%x", &at) == 1) *in_mirror(at + 1) -= MIRROR;            /* counted from where it stands */
            continue;
        }
        if (*in_mirror(at + 3) != table) fail("there is no switch at %x", at);
        *in_mirror(at + 3) += MIRROR;
        for (uint32_t *to = in_mirror(table); cases--; to++) if (*to < TEXT_END) *to += MIRROR;               /* two may share one */
    }
}

void hook(uint32_t address, void *function) {
    uint8_t jump[5] = {0xE9};
    uint32_t by = (uint32_t)(uintptr_t)function - (address + 5);
    memcpy(jump + 1, &by, 4);
    memcpy((void *)(uintptr_t)address, jump, 5);
}

/* From now on nobody writes to the code and the tables behind it, as on Windows, and nothing else can be run: a jump with
 * nonsense ends at once. */
void code_is_final(void) {
    uint32_t code_end = (TEXT_END + 4095) & ~4095u;
    mprotect((void *)IMAGE_BASE, IMAGE_END - IMAGE_BASE, PROT_READ);
    mprotect((void *)TEXT_START, code_end - TEXT_START, PROT_READ | PROT_EXEC);
    mprotect((void *)DATA_START, DATA_PAGES_END - DATA_START, PROT_READ | PROT_WRITE);
    mprotect((void *)(TEXT_START + MIRROR), code_end - TEXT_START, PROT_READ | PROT_EXEC);
}

/* For the breakpoints of trials.c. */
void change_mirror(uint32_t address, uint8_t to) {
    void *page = (void *)(uintptr_t)((address + MIRROR) & ~4095u);
    mprotect(page, 4096, PROT_READ | PROT_WRITE | PROT_EXEC);
    *(uint8_t *)(uintptr_t)(address + MIRROR) = to;
    mprotect(page, 4096, PROT_READ | PROT_EXEC);
}

/* Windows programs find their thread's block through FS. This one only keeps its exception handlers there. */
static void set_up_fs(void) {
    uint32_t *block = map_at(0x7FFD0000u, 4096, PROT_READ | PROT_WRITE);
    block[0] = 0xFFFFFFFFu;
    block[6] = (uint32_t)(uintptr_t)block;
    struct user_desc d = {.entry_number = (unsigned)-1, .base_addr = (uint32_t)(uintptr_t)block, .limit = 0xFFF, .seg_32bit = 1, .useable = 1};
    if (syscall(SYS_set_thread_area, &d)) fail("cannot set FS up");
    __asm__ volatile("movw %w0, %%fs" : : "r"(d.entry_number << 3 | 3));
}

void run_exe(void) {
    set_up_fs();
    ((void (*)(void))(uintptr_t)entry_point)();
    fail("the program returned");
}
