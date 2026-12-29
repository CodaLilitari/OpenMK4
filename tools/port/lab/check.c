/* Compares the port with MK4.EXE's own routines, call by call.
 *
 * A routine the port has is entered through a jump to on_call. The original runs first, from the mirror of the program's
 * code that has no such jumps. Then the memory is put back, ours runs, and every word that either of them wrote is
 * compared. The game goes on from the original's work, so a check never changes a run.
 *
 * To know what was written, all the game's memory is made read-only before a call. The first write to a page then ends
 * in tracked_write, which keeps a copy of it and lets the writer go on.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#define _GNU_SOURCE
#include "check.h"

#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

struct routine *routines;
int routine_count;
static int routine_room;
static enum mode mode;
static int inside;                                 /* a comparison is running */
static int trial;                                  /* and it is none of the game's own calls */
static int original_runs;
int last_fresh;
static int counts;
int comparing_now(void) { return original_runs || counts; }
void original_counts(int now) { counts = now && mode == ORIGINAL_SEEN; }

uint32_t seed = 1;
uint32_t dice(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

/* ---- the game's memory, page by page ------------------------------------------------------------------------- */

#define PAGE 4096u
static const struct { uint32_t start, end; } tracked[] = {{DATA_START, DATA_PAGES_END}, {HEAP_START, HEAP_END}};
enum { DATA_PAGES = (DATA_PAGES_END - DATA_START) / PAGE, HEAP_PAGES = (HEAP_END - HEAP_START) / PAGE, PAGES = DATA_PAGES + HEAP_PAGES };
static uint32_t page_address(int p) { return p < DATA_PAGES ? DATA_START + (uint32_t)p * PAGE : HEAP_START + (uint32_t)(p - DATA_PAGES) * PAGE; }
static int page_of(uint32_t a) {
    if (a >= DATA_START && a < DATA_START + DATA_PAGES * PAGE) return (int)((a - DATA_START) / PAGE);
    if (a >= HEAP_START && a < HEAP_END) return DATA_PAGES + (int)((a - HEAP_START) / PAGE);
    return -1;
}

/* One level of "as it was": the pages written since it began, and their old contents. */
enum { MOST_PAGES = 6144 };
struct past { int count; int page[MOST_PAGES]; uint8_t (*old)[PAGE]; uint8_t written[PAGES]; int tracking; };
static struct past outer, inner;                   /* outer: around a trial of many frames; inner: around one call */

static void past_begin(struct past *p) {
    if (!p->old) p->old = mmap(NULL, MOST_PAGES * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (int i = 0; i < p->count; i++) p->written[p->page[i]] = 0;
    p->count = 0;
    p->tracking = 1;
    for (int i = 0; i < 2; i++) mprotect((void *)(uintptr_t)tracked[i].start, tracked[i].end - tracked[i].start, PROT_READ);
}
static void past_add(struct past *p, int page) {
    if (!p->tracking || p->written[page]) return;
    if (p->count == MOST_PAGES) {
        if (guarding) guard_leave(3);
        fail("too many pages written in one go");
    }
    memcpy(p->old[p->count], (void *)(uintptr_t)page_address(page), PAGE);
    p->page[p->count++] = page;
    p->written[page] = 1;
}
int tracked_write(uint32_t address) {
    int page = page_of(address);
    if (page < 0 || (!inner.tracking && !outer.tracking)) return 0;
    past_add(&outer, page);
    past_add(&inner, page);
    mprotect((void *)(uintptr_t)page_address(page), PAGE, PROT_READ | PROT_WRITE);
    return 1;
}
static void past_restore(const struct past *p) {
    for (int i = 0; i < p->count; i++) {
        uint32_t a = page_address(p->page[i]);
        mprotect((void *)(uintptr_t)a, PAGE, PROT_READ | PROT_WRITE);
        memcpy((void *)(uintptr_t)a, p->old[i], PAGE);
    }
}
static void past_end(struct past *p) {
    p->tracking = 0;
    if (inner.tracking || outer.tracking) return;
    for (int i = 0; i < 2; i++) mprotect((void *)(uintptr_t)tracked[i].start, tracked[i].end - tracked[i].start, PROT_READ | PROT_WRITE);
}

/* What belongs to it outside of the game's memory: its time, and what the stand-ins for Windows keep. */
struct outside { uint64_t clock; uint8_t windows[1024]; };
static void outside_keep(struct outside *o) {
    size_t bytes;
    const void *state = windows_state(&bytes);
    if (bytes > sizeof o->windows) fail("windows_state has become too large");
    memcpy(o->windows, state, bytes);
    o->clock = clock_us;
}
static void outside_back(const struct outside *o) {
    size_t bytes;
    void *state = windows_state(&bytes);
    memcpy(state, o->windows, bytes);
    clock_us = o->clock;
}
static struct outside before_all;
void world_keep(void) { past_begin(&outer); outside_keep(&before_all); }
void world_back(void) { past_restore(&outer); past_end(&outer); outside_back(&before_all); }

/* ---- calls that may go wrong ---------------------------------------------------------------------------------- */

volatile int guarding;
static sigjmp_buf way_out;
void guard_leave(int why) { siglongjmp(way_out, why); }

struct frame { uint32_t flags, edi, esi, ebp, esp, ebx, edx, ecx, eax, index, back, args[8]; };

/* Calls a routine with the registers and arguments of a frame, on a stack of its own: a routine that is called with
 * nonsense might spoil ours. Gives back what it returns. One may be under way already. */
uint32_t call_with(uint32_t address, const struct frame *f);
__asm__(
    ".text\n.globl call_with\ncall_with:\n"
    "  push %ebp\n  mov %esp, %ebp\n  push %ebx\n  push %esi\n  push %edi\n  push kept_ebp\n"
    "  mov 12(%ebp), %eax\n"                       /* the frame */
    "  mov 8(%ebp), %edx\n"
    "  cmpl $0, apart\n  je 1f\n  mov apart, %esp\n1:\n"
    "  push 72(%eax)\n  push 68(%eax)\n  push 64(%eax)\n  push 60(%eax)\n  push 56(%eax)\n  push 52(%eax)\n  push 48(%eax)\n  push 44(%eax)\n"
    "  mov %edx, called\n"
    "  mov %ebp, kept_ebp\n"
    "  mov 4(%eax), %edi\n  mov 8(%eax), %esi\n  mov 20(%eax), %ebx\n  mov 24(%eax), %edx\n  mov 28(%eax), %ecx\n  mov 32(%eax), %eax\n"
    "  cmpl $0, stepping\n  je 1f\n  pushfl\n  orl $0x100, (%esp)\n  popfl\n1:\n"
    "  call *called\n"
    "  pushfl\n  andl $~0x100, (%esp)\n  popfl\n"
    "  mov kept_ebp, %ebp\n"
    "  lea -16(%ebp), %esp\n  pop kept_ebp\n"
    "  pop %edi\n  pop %esi\n  pop %ebx\n  pop %ebp\n  ret\n"
    ".data\ncalled: .long 0\nkept_ebp: .long 0\n.text\n");
__attribute__((used)) static uint32_t apart;
static uint32_t apart_top;
__attribute__((used)) int stepping;

/* One guarded call. 0 if it came back, or why not. */
static int try_call(uint32_t address, const struct frame *f, int limit, uint32_t *result) {
    static uint16_t control;                       /* of the floating-point unit, which a crash can leave in disorder */
    __asm__ volatile("fnstcw %0" : "=m"(control));
    time_limit = limit;
    guarding = 1;
    apart = apart_top;
    int why = sigsetjmp(way_out, 0);
    if (!why) {
        uint32_t eax = call_with(address, f);
        if (result) *result = eax;
    } else {
        __asm__ volatile("fninit\n fldcw %0" : : "m"(control));
    }
    apart = 0;
    guarding = 0;
    stepping = 0;
    return why;
}

/* ---- what counts ------------------------------------------------------------------------------------------------------ */

#define STACK_POINTER 0x4D37ACu
#define LEAVES        0x53FDECu                    /* set when the running process gives up the CPU */
#define RANDOM        0x4D3100u
enum { STACK_START = 0x5360E8, STACK_END = 0x5380E8 };       /* the arcade's software stack: 2,048 words */

/* The registers by number, as analyse.py counts them. The last five are not the arcade CPU's, but used in the same way. */
static const struct { uint32_t at; const char *name; } registers[] = {
    {0x53FFC4, "AR0"}, {0x53FFC8, "AR1"}, {0x53FFCC, "AR2"}, {0x53FFD0, "AR3"}, {0x53FFD4, "AR4"}, {0x53FFD8, "AR5"}, {0x53FFDC, "AR6"}, {0x53FFE0, "AR7"},
    {0x53FFEC, "R0"}, {0x53FFF0, "R1"}, {0x53FFF4, "R2"}, {0x53FFF8, "R3"}, {0x53FFFC, "R4"}, {0x540000, "R5"}, {0x540004, "R6"}, {0x540008, "R7"},
    {0x54000C, "FLAGS"}, {0x5380E8, "BK"}, {0x540010, "540010"}, {0x540014, "540014"}, {0x540018, "540018"}, {0x53FD44, "53fd44"}};
enum { REGISTERS = sizeof registers / sizeof *registers };
static int register_number(uint32_t a) {
    if (a < 0x5380E8 || a > 0x540018) return -1;
    for (int i = 0; i < REGISTERS; i++) if (registers[i].at == a) return i;
    return -1;
}

static uint8_t private_word[(DATA_PAGES_END - DATA_START) / 4];
void private_add(uint32_t a) { if (a >= DATA_START && a < DATA_PAGES_END) private_word[(a - DATA_START) / 4] = 1; }
static int is_private(uint32_t a) { return a < DATA_PAGES_END && private_word[(a - DATA_START) / 4]; }

/* What lies above the top of a stack means nothing: the arcade's own, or that of a process. `sp` is the pointer to the first. */
static int above_a_stack(uint32_t a, uint32_t sp) {
    enum { FIRST = 0x53C2E8, SIZE = 0xE8, STACK = 0x88, STACK_ENDS = 0xD4 };                /* 64 processes */
    if (a > sp * 4 && a < STACK_END && (a >= STACK_START || (sp * 4 < STACK_START && a >= STACK_START - 32))) return 1;
    if (a < FIRST || a >= FIRST + 64 * SIZE) return 0;
    uint32_t in = (a - FIRST) % SIZE;
    return in >= STACK && in < STACK_ENDS && a >= WORD(a - in + 4) * 4;
}

/* When a process gives up the CPU, every routine on the way out returns at once, and then the scheduler keeps AR2, AR4 to
 * AR7 and R4 to R7. The other registers are lost, and so is what the original still has on the software stack; ours, with
 * its registers in local variables, has nothing there. */
static int forgotten(uint32_t a) {
    int number = register_number(a);
    return a == STACK_POINTER || (number >= 0 && !(0x0000F0F4u >> number & 1));
}

/* The list of what is to be drawn has 28 bytes for each piece, copied from the PC's stack. Four of them, two halves of
 * the last two words, are often left as they were there. Of a sound, two bytes are. */
static uint32_t meant(uint32_t a) {
    enum { UPRIGHT = 0x20, DRAWN = 0xF6F1E0, DRAWN_END = DRAWN + 28 * 3000, SOUNDS = 0xF8D9A0, SOUNDS_END = SOUNDS + 28 * 2200 };
    if (a >= SOUNDS && a < SOUNDS_END) return (a - SOUNDS) % 28 ? 0xFFFFFFFFu : 0xFFFF0000u;
    if (a < DRAWN || a >= DRAWN_END) return 0xFFFFFFFFu;
    uint32_t in = (a - DRAWN) % 28;
    if ((in == 4 || in == 12) && WORD(a - in + 24) >> 16 & UPRIGHT) return in == 4 ? 0 : 0x0000FFFFu;           /* it has two corners */
    return in == 20 ? 0x0000FFFFu : in == 24 ? 0xFFFF0000u : 0xFFFFFFFFu;
}

/* The software stack is left out: between two processes nothing on it means anything. */
uint64_t world_changes(FILE *list) {
    uint64_t sum = 0;
    uint32_t sp = WORD(STACK_POINTER);
    for (int i = 0; i < outer.count; i++) {
        uint32_t page = page_address(outer.page[i]);
        const uint32_t *now = (const uint32_t *)(uintptr_t)page, *was = (const uint32_t *)outer.old[i];
        for (uint32_t w = 0; w < PAGE / 4; w++) {
            uint32_t a = page + 4 * w;
            if (now[w] == was[w] || a == STACK_POINTER || (a >= STACK_START && a < STACK_END)) continue;
            if (is_private(a) || register_number(a) >= 0 || above_a_stack(a, sp)) continue;
            uint32_t matters = meant(a), value = now[w] & matters;
            if (value == (was[w] & matters)) continue;
            sum += (uint64_t)(a ^ 0x9E3779B9u) * 0x100000001B3ull ^ (uint64_t)value * 0xC2B2AE3D27D4EB4Full;
            if (list) fprintf(list, "%06x\t%x\n", a, value);
        }
    }
    return sum;
}

/* ---- one comparison ------------------------------------------------------------------------------------------------ */

static uint8_t (*theirs)[PAGE];                    /* pages as the original left them */
static int their_page[MOST_PAGES], their_count;
static uint32_t their_word(uint32_t a) {           /* after the original; ours has just run */
    int page = page_of(a);
    for (int i = 0; i < inner.count; i++) if (inner.page[i] == page) {
        const uint8_t *p = i < their_count ? theirs[i] : inner.old[i];
        return *(const uint32_t *)(const void *)(p + (a - page_address(page)));
    }
    return WORD(a);
}

static const char *name_of(uint32_t a) {
    static char room[32];
    if (register_number(a) >= 0) return registers[register_number(a)].name;
    if (a == STACK_POINTER) return "SP";
    if (a == LEAVES) return "LEAVE";
    uint32_t f1 = WORD(0x5360D8) << 2, f2 = WORD(0x5360DC) << 2, self = WORD(0x53FFE0) << 2;
    if (a >= f1 && a < f1 + 132) snprintf(room, sizeof room, "fighter 1+%02x", a - f1);
    else if (a >= f2 && a < f2 + 132) snprintf(room, sizeof room, "fighter 2+%02x", a - f2);
    else if (a >= self && a < self + 232) snprintf(room, sizeof room, "self+%02x", a - self);
    else snprintf(room, sizeof room, "%06x", a);
    return room;
}

static char *note, *note_end;                      /* where the first difference of a routine is written down */
static void write_note(const char *format, ...) __attribute__((format(printf, 1, 2)));
static void write_note(const char *format, ...) {
    if (!note || note_end - note < 40) return;
    va_list args;
    va_start(args, format);
    int n = vsnprintf(note, (size_t)(note_end - note), format, args);
    va_end(args);
    note += n < note_end - note ? n : note_end - note - 1;
}

/* A few routines leave the address of a variable on the PC's stack in a register. It means nothing once they are back. */
static int on_pc_stack(uint32_t ref) {
    uint32_t a = ref << 2;
    return (a < apart_top + 1024 && a >= apart_top - (1 << 19)) || (a >= PC_STACK && a < PC_STACK + PC_STACK_SIZE);
}

/* Has ours left the same behind? A private word it may have left alone. */
static int same_as_theirs(const struct routine *r) {
    int same = 1;
    uint32_t sp = WORD(STACK_POINTER);
    int leaves = WORD(LEAVES) && their_word(LEAVES);
    for (int i = 0; i < inner.count; i++) {
        const uint32_t *ours = (const uint32_t *)(uintptr_t)page_address(inner.page[i]);
        const uint32_t *their = (const uint32_t *)(const void *)(i < their_count ? theirs[i] : inner.old[i]);
        if (!memcmp(ours, their, PAGE)) continue;
        for (uint32_t w = 0; w < PAGE / 4; w++) {
            uint32_t a = page_address(inner.page[i]) + 4 * w;
            int number = register_number(a);
            if (!((ours[w] ^ their[w]) & meant(a)) || (leaves && forgotten(a)) || above_a_stack(a, sp)) continue;
            if (number >= 0 && !(r->after >> number & 1)) continue;             /* nobody reads this register after it */
            if (number >= 0 && on_pc_stack(their[w])) continue;
            if (is_private(a) && ours[w] == ((const uint32_t *)(const void *)inner.old[i])[w]) continue;            /* ours has left it alone */
            same = 0;
            write_note("%s %x, ours %x; ", name_of(a), their[w], ours[w]);
        }
    }
    return same;
}

/* --step: every call and return on the way, with the registers. */
uint32_t step_through;
const char *step_path;
static FILE *steps;
static void write_registers(FILE *f) {
    for (int i = 0; i < 17; i++) fprintf(f, "%s%x", i == 0 ? "  AR " : i == 8 ? "  R " : i == 16 ? "  FLAGS " : " ", WORD(registers[i].at));
    fprintf(f, "  SP %x  LEAVE %x", WORD(STACK_POINTER), WORD(LEAVES));
}
void stepped(uint32_t eip) {
    static uint32_t last;
    static int was_call;
    if (!steps) return;
    if (was_call && last) {
        fprintf(steps, "%08x -> %08x", last, eip);
        write_registers(steps);
        fputc('\n', steps);
    }
    const uint8_t *p = (const uint8_t *)(uintptr_t)eip;
    was_call = p[0] == 0xE8 || p[0] == 0xE9 || p[0] == 0xC3 || (p[0] == 0xFF && ((p[1] >> 3 & 7) == 2 || (p[1] >> 3 & 7) == 4));
    last = eip;
}
static void step_both(const struct routine *r, const struct frame *f, const struct frame *one) {
    steps = fopen(step_path, "w");
    for (int way = 0; way < 2; way++) {
        past_restore(&inner);
        fprintf(steps, way ? "== ours\n" : "== the original\n");
        stepping = 1;
        try_call(way ? (uint32_t)(uintptr_t)r->body : r->address + MIRROR, way ? one : f, 3000, NULL);
    }
    fclose(steps);
    steps = NULL;
    step_through = 0;                              /* once is enough */
}

/* With a model that is none, the original goes down from part to part until it has none left. It may read its own software
 * stack as part of that model, where ours has something else. The game never needs that many words of it. */
static int went_deep(void) {
    enum { MANY = STACK_START + 4 * 200 };
    for (int i = 0; i < inner.count; i++) {
        uint32_t page = page_address(inner.page[i]);
        if (page + PAGE <= MANY || page >= STACK_END) continue;
        const uint32_t *now = (const uint32_t *)(uintptr_t)page, *was = (const uint32_t *)(const void *)inner.old[i];
        for (uint32_t w = page < MANY ? (MANY - page) / 4 : 0; w < PAGE / 4 && page + 4 * w < STACK_END; w++) if (now[w] != was[w]) return 1;
    }
    return 0;
}

/* For the report: why a routine has never been compared. */
static void why_not(struct routine *r, int why) {
    static const char *const reasons[] = {"", "", "does not come back", "writes too much", "spoils the registers or its stack", "calls Windows"};
    if (r->compared) return;
    if (why != 1) snprintf(r->note, sizeof r->note, "the original %s", reasons[why]);
    else snprintf(r->note, sizeof r->note, "the original crashes at %08x, on %08x", crash_at >= MIRROR + TEXT_START && crash_at < MIRROR + TEXT_END ? crash_at - MIRROR : crash_at, crash_on);
}

/* 1 the same, 0 different, -1 given up: then nothing has happened. */
static int compare(struct routine *r, const struct frame *f, uint32_t *result) {
    struct outside before_it, after_it = {0};
    uint32_t their_eax = 0, call[9], sp;
    inside = 1;
    called_windows = 0;
    outside_keep(&before_it);
    past_begin(&inner);
    original_runs = 1;
    int why = try_call(r->address + MIRROR, f, trial ? 10 : 300, &their_eax);      /* a model is read in its own time */
    original_runs = 0;
    sp = WORD(STACK_POINTER) * 4;
    if (WORD(LEAVES) > 1 || sp < STACK_START - 32 || sp >= STACK_END) why = 4;     /* a trial made it write over the registers */
    if (trial && went_deep()) why = 4;
    if (trial && called_windows) why = 5;
    last_fresh = fresh_after(!why);
    if (why) {
        past_restore(&inner);
        past_end(&inner);
        outside_back(&before_it);
        inside = 0;
        r->given_up++;
        why_not(r, why);
        return -1;
    }
    outside_keep(&after_it);
    outside_back(&before_it);
    their_count = inner.count;
    for (int i = 0; i < their_count; i++) {
        their_page[i] = inner.page[i];
        memcpy(theirs[i], (void *)(uintptr_t)page_address(inner.page[i]), PAGE);
    }
    past_restore(&inner);
    uint32_t before[17];                           /* the registers it was called with */
    for (int i = 0; i < 17; i++) before[i] = WORD(registers[i].at);

    call[0] = 0xDEADBEEFu;                         /* the result, and the arguments */
    memcpy(call + 1, f->args, sizeof f->args);
    struct frame one = {.args = {(uint32_t)(uintptr_t)call}};
    note = r->different ? NULL : r->note;
    note_end = r->note + sizeof r->note;
    int same;
    why = try_call((uint32_t)(uintptr_t)r->body, &one, trial ? 100 : 3000, NULL);     /* it has the same to do, so it does come back */
    if (why) {
        same = 0;
        write_note(why == 1 ? "ours crashed at %08x, on %08x; " : "ours did not come back; ", crash_at, crash_on);
    } else {
        same = same_as_theirs(r);
        if (r->returns && call[0] != their_eax) {
            same = 0;
            write_note("returns %x, ours %x; ", their_eax, call[0]);
        }
        struct outside our_end = {0}, their_end = after_it;
        outside_keep(&our_end);
        if (memcmp(our_end.windows, their_end.windows, sizeof our_end.windows)) {
            same = 0;
            write_note("a file or the heap is left otherwise; ");
        }
    }
    if (!same) {
        write_note(trial ? "| in a trial with" : "| with");
        for (int i = 0; i < 17; i++) write_note(" %x", before[i]);
        write_note(" and %x %x", f->args[0], f->args[1]);
        if (r->address == step_through) {
            memcpy(call + 1, f->args, sizeof f->args);
            step_both(r, f, &one);
        }
    }
    /* the game goes on from the original's work */
    past_restore(&inner);
    for (int i = 0; i < their_count; i++) memcpy((void *)(uintptr_t)page_address(their_page[i]), theirs[i], PAGE);
    past_end(&inner);
    outside_back(&after_it);
    inside = 0;
    *result = their_eax;
    r->compared++;
    r->different += !same;
    return same;
}

int check_one_with(struct routine *r, const uint32_t *args) {
    struct frame f;
    uint32_t result;
    memset(&f, 0, sizeof f);
    memcpy(f.args, args, sizeof f.args);
    trial = 1;
    int same = compare(r, &f, &result);
    trial = 0;
    return same;
}

/* ---- where the game's calls arrive ------------------------------------------------------------------------------------ */

FILE *call_log;
static void log_call(char way, const struct routine *r) {
    fprintf(call_log, "%c %06x  %016llx  random %x", way, r->address, (unsigned long long)world_changes(NULL), WORD(RANDOM));
    write_registers(call_log);
    fputc('\n', call_log);
}

/* Two things of the PC's own that a trial has no business with: a film takes minutes, and the window's menus are not at hand.
 * There they only leave a mark. Whether somebody ends a film depends on its number then. */
enum { FILM = 0x4BD380, WINDOW_MENU = 0x4B5740, MARK = HEAP_END - 4 };
static uint32_t film(uint32_t number, uint32_t may_end) {
    if (!trial) return ((uint32_t (*)(uint32_t, uint32_t))(uintptr_t)(FILM + MIRROR))(number, may_end);
    WORD(MARK) = WORD(MARK) * 31 + 2 * number + may_end + 1;
    return may_end && number % 3 == 1 ? 10 : 0;
}
static uint32_t window_menu(uint32_t which) {
    if (!trial) return ((uint32_t (*)(uint32_t))(uintptr_t)(WINDOW_MENU + MIRROR))(which);
    WORD(MARK) = WORD(MARK) * 31 + which;
    return 0;
}

int one_move, other_move, depth, deep;

/* Returns 0 to go on in the mirror, 1 when the call has been answered. */
__attribute__((used, force_align_arg_pointer)) static int on_call(struct frame *f) {
    struct routine *r = &routines[f->index];
    static uint32_t some = 1;                      /* random, but not from dice(): the moves are the same in every mode */
    some = some * 1103515245u + 12345u;
    if (mode == PORT_SEEN || mode == ORIGINAL_SEEN) {
        int logged = call_log && !other_move && !depth;
        if (logged) log_call('>', r);
        r->compared++;
        depth++;
        if (mode == PORT_SEEN) {
            uint32_t call[9];
            call[0] = f->eax;
            memcpy(call + 1, f->args, sizeof f->args);
            r->body(call);
            f->eax = call[0];
        } else {
            f->eax = call_with(r->address + MIRROR, f);
        }
        depth--;
        if (logged) log_call('<', r);
        return 1;
    }
    /* One that is called all the time is not compared each time. */
    int alone = inside || other_move || (deep && some >> 20 & 1) || (++r->this_frame > 12 && !one_move && some >> 16 & 15);
    uint32_t result;
    if (alone || compare(r, f, &result) < 0) {     /* what can't be repeated the original does once */
        f->index = r->address + MIRROR;
        return 0;
    }
    f->eax = result;
    return 1;
}
void arrival(void);
__asm__(
    ".text\n.globl arrival\narrival:\n"
    "  pushal\n  pushfl\n  cld\n  push %esp\n  call on_call\n  add $4, %esp\n"
    "  test %eax, %eax\n  jnz 1f\n"
    "  popfl\n  popal\n  ret\n"                    /* the index has become the address to go on at */
    "1: popfl\n  popal\n  lea 4(%esp), %esp\n  ret\n");

void check_add(uint32_t address, void (*body)(void *call), const char *file, int line) {
    if (routine_count == routine_room) routines = realloc(routines, sizeof *routines * (size_t)(routine_room = routine_room ? 2 * routine_room : 256));
    routines[routine_count++] = (struct routine){.address = address, .body = body, .file = file, .line = line, .after = 0xFFFFFFFFu};
}
struct routine *routine_at(uint32_t address) {
    for (int i = 0; i < routine_count; i++) if (routines[i].address == address) return &routines[i];
    return NULL;
}
void check_set_up(enum mode how) {
    mode = how;
    if (mode == PORT) port_put_in_place();
    if (mode == PORT || mode == ORIGINAL) return;
    theirs = mmap(NULL, MOST_PAGES * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mode == COMPARED) {
        enum { ROOM = 1 << 20 };                   /* with a page on either side that nobody can write to */
        uint8_t *stack = mmap(NULL, ROOM + 2 * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        mprotect(stack, PAGE, PROT_NONE);          /* a list that goes round in a circle would lead down for good */
        mprotect(stack + PAGE + ROOM, PAGE, PROT_NONE);
        apart_top = (uint32_t)(uintptr_t)stack + PAGE + ROOM - 1024;
        hook(FILM, film);
        hook(WINDOW_MENU, window_menu);
    }
    uint8_t *t = mmap(NULL, (size_t)routine_count * 16, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    for (int i = 0; i < routine_count; i++, t += 16) {
        uint32_t to = (uint32_t)(uintptr_t)arrival - ((uint32_t)(uintptr_t)t + 10);
        t[0] = 0x68;                               /* push index; jump arrival */
        memcpy(t + 1, &i, 4);
        t[5] = 0xE9;
        memcpy(t + 6, &to, 4);
        hook(routines[i].address, t);
    }
}
void check_new_frame(void) { for (int i = 0; i < routine_count; i++) routines[i].this_frame = 0; }

void check_report(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) fail("cannot write %s", path);
    for (int i = 0; i < routine_count; i++) {
        const struct routine *r = &routines[i];
        fprintf(f, "%06x\t%s:%d\t%llu\t%llu\t%llu\t%s\n", r->address, r->file, r->line, (unsigned long long)r->compared,
                (unsigned long long)r->different, (unsigned long long)r->given_up, r->different || !r->compared ? r->note : "");
    }
    fclose(f);
}
