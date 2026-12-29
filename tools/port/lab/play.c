/* Runs the game with a script of keys, writes down what the fighters do, in the format of docs/traces.md, and checks the
 * port on the way. usage() below says how to call it; docs/port.md, when to use what.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#define _GNU_SOURCE
#include "check.h"
#include "../../../src/port/extras.h"

#include <setjmp.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/personality.h>
#include <sys/time.h>
#include <ucontext.h>
#include <unistd.h>

#define FRAME      WORD(0x7AD810)
#define FIGHTER_1  0x5360D8u
#define FIGHTER_2  0x5360DCu
#define GAME_STEP  0x4B1BE0u                       /* one frame of the game's logic, with sound and picture */
#define LOGIC      0x41FD70u                       /* the same without */

/* ---- what the command line says ------------------------------------------------------------------------------------- */

static struct { uint32_t first, last; int key; } keys[256];
static int key_count;
static uint32_t stop_frame = 1200;
static FILE *trace;
static const char *report_path, *counts_path, *unseen_path;
static int trial_rounds, move_frames, move_rounds = 12;
FILE *sums;

static void usage(void) {
    fprintf(stderr,
        "lab --game FOLDER ...      runs the MK4.EXE in it, the 1998 CD build's\n"
        "  --keys SCRIPT            FIRST-LAST:KEY ...: frames, and a virtual key code in hexadecimal\n"
        "  --stop FRAME             (1200)\n"
        "  --extra NAME             turns one of OpenMK4's options on: skull (only with --port)\n"
        "  --trace FILE             both fighters, frame by frame\n"
        "  --poke FRAME:ADDRESS=N   writes a word at the end of that frame (address and word in hexadecimal)\n"
        "  --picture FRAME FILE     what is on the screen then, as a PPM file\n"
        "with the port (these also need --facts FOLDER, the one analyse.py has written into):\n"
        "  --port                   our routines run in the place of the original's\n"
        "  --check REPORT           both run at every call, and what they did is compared; the game goes on from the original's\n"
        "  --only LIST              only these addresses, or source files of the port\n"
        "  --trials N               and N rounds of trials every 50 frames of a fight\n"
        "  --unseen FILE            what the trials or moves have not reached\n"
        "  --moves FRAMES           simulated moves of that length every 50 frames, --rounds N of them (12)\n"
        "  --sums FILE              a line for each, with a sum over all that it changed\n"
        "  --seed N\n"
        "to find out where a simulated move goes another way (each of these takes --move N, its line in the sums):\n"
        "  --changes FILE           all that it changed\n"
        "  --log FILE               its calls to our routines, with a sum of the world at each; --original instead of --port\n"
        "                           gives the same list with the original answering\n"
        "  --watch ADDRESS          who writes to this word\n"
        "  --count FILE             how often each of our routines was called (with --port)\n"
        "  --step ADDRESS FILE      the first call of this routine that differs, both ways, call by call (with --check)\n"
        "  --deep                   leave out half of the comparisons, so that calls within calls are compared (with --check)\n");
    exit(2);
}

static void read_keys(const char *s) {
    unsigned first, last, key;
    int n;
    while (sscanf(s, " %u-%u:%x%n", &first, &last, &key, &n) == 3 && key_count < 256) {
        keys[key_count].first = first;
        keys[key_count].last = last;
        keys[key_count++].key = (int)key;
        s += n + strspn(s + n, ", \n");
    }
    if (*s) fail("cannot read the keys at \"%s\"", s);
}
static int scripted(int key) {
    static uint32_t polls;                         /* the first question is whether the game runs already */
    uint32_t frame = FRAME;
    if (!frame && ++polls <= 300) return 0;
    for (int i = 0; i < key_count; i++) if (keys[i].key == key && frame >= keys[i].first && frame <= keys[i].last) return 1;
    return 0;
}

/* Words to be written, and pictures to be kept. */
static struct { uint32_t frame, address, value; } pokes[64];
static struct { uint32_t frame; const char *path; } pictures[256];
static int poke_count, picture_count;
static void read_poke(const char *s) {
    if (poke_count == 64 || sscanf(s, "%u:%x=%x", &pokes[poke_count].frame, &pokes[poke_count].address, &pokes[poke_count].value) != 3) usage();
    poke_count++;
}
static uint32_t dump_frame;
static const char *dump_path;
static void dump_now(void) {                       /* the game's variables, and then its heap */
    if (!dump_path || FRAME != dump_frame) return;
    FILE *f = fopen(dump_path, "wb");
    size_t bytes;
    const uint32_t *windows = windows_state(&bytes);
    fwrite((void *)DATA_START, 1, DATA_END - DATA_START, f);
    fwrite((void *)HEAP_START, 1, windows[0] - HEAP_START, f);
    fclose(f);
}
static void poke_now(void) {
    for (int i = 0; i < poke_count; i++) if (pokes[i].frame == FRAME) WORD(pokes[i].address) = pokes[i].value;
}

static FILE *open_file(const char *path, const char *how) {
    FILE *f = fopen(path, how);
    if (!f) fail("cannot %s %s", *how == 'r' ? "read" : "write", path);
    return f;
}
static void keep_picture(int width, int height, int bits, const void *pixels, const void *header) {
    for (int i = 0; i < picture_count; i++) {
        if (pictures[i].frame != FRAME || !pictures[i].path) continue;
        int lines = abs(height), row = (width * bits + 31) / 32 * 4;
        FILE *f = open_file(pictures[i].path, "wb");
        fprintf(f, "P6\n%d %d\n255\n", width, lines);
        for (int y = 0; y < lines; y++) {
            const uint8_t *from = (const uint8_t *)pixels + row * (height > 0 ? lines - 1 - y : y);
            for (int x = 0; x < width; x++) {
                const uint8_t *p = from + x * bits / 8;
                uint32_t v = bits == 16 ? (uint32_t)p[0] | (uint32_t)p[1] << 8 : 0;
                if (bits == 8) p = (const uint8_t *)header + 40 + 4 * *p;
                uint8_t rgb[3] = {p[2], p[1], p[0]};
                if (bits == 16) rgb[0] = (uint8_t)((v >> 10 & 31) * 255 / 31), rgb[1] = (uint8_t)((v >> 5 & 31) * 255 / 31), rgb[2] = (uint8_t)((v & 31) * 255 / 31);
                fwrite(rgb, 1, 3, f);
            }
        }
        fclose(f);
        pictures[i].path = NULL;
    }
}
static const char *facts_folder;
static FILE *open_facts(const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", facts_folder, name);
    return open_file(path, "r");
}
static void read_facts(void) {
    unsigned address, after;
    int returns;
    FILE *f = open_facts("private.txt");
    while (fscanf(f, "%x", &address) == 1) private_add(address);
    fclose(f);
    f = open_facts("after.tsv");
    while (fscanf(f, "%x %x %d", &address, &after, &returns) == 3) {
        struct routine *r = routine_at(address);
        if (r) r->after = after, r->returns = returns;
    }
    fclose(f);
    if (trial_rounds || unseen_path) {
        f = open_facts("routines.txt");
        trials_read(f);
        fclose(f);
    }
}
static void keep_only(const char *list) {
    int n = 0;
    for (int i = 0; i < routine_count; i++) {
        char address[16];
        snprintf(address, sizeof address, "%06x", routines[i].address);
        if (strstr(list, address) || strstr(list, routines[i].file)) routines[n++] = routines[i];
    }
    if (!n) fail("the port has none of %s", list);
    routine_count = n;
}

/* ---- frame by frame ------------------------------------------------------------------------------------------------------ */

static void write_fighter(uint32_t object, uint32_t process, uint32_t health) {
    uint32_t o = WORD(object) << 2, p = WORD(process) << 2;
    fprintf(trace, "\t%d", (int)WORD(health));
    if (o) fprintf(trace, "\t%d\t%d\t%d\t%u", (int)WORD(o + 0x54), (int)WORD(o + 0x58), (int)WORD(o + 0x5C), WORD(o + 0x28));
    else fprintf(trace, "\t0\t0\t0\t0");
    fprintf(trace, "\t%08x", p ? WORD(p + 8) : 0);
}
static void write_frame(void) {
    fprintf(trace, "%u\t%u\t%u\t%u\t%u", FRAME, WORD(0x538418), WORD(0x538698), WORD(0xAB226C), WORD(0x541780));
    fprintf(trace, "\t%08x\t%08x\t%08x", WORD(0x4D30A4), WORD(0x4D30A8), WORD(0x4D30B0));
    write_fighter(FIGHTER_1, 0x535FBC, 0x53865C);              /* docs/traces.md says what is wrong with the two processes */
    write_fighter(FIGHTER_2, 0x535FB8, 0x535EAC);
    fprintf(trace, "\n");
}

static void finish(void) {
    if (trace) fclose(trace);
    if (sums) fclose(sums);
    if (call_log) fclose(call_log);
    if (counts_path) {
        FILE *f = open_file(counts_path, "w");
        for (int i = 0; i < routine_count; i++) if (routines[i].compared) fprintf(f, "%06x\t%llu\n", routines[i].address, (unsigned long long)routines[i].compared);
        fclose(f);
    }
    if (report_path) check_report(report_path);
    if (trial_rounds || unseen_path) trials_report(unseen_path);
    exit(0);
}

static void step(void) {                           /* in the place of GAME_STEP */
    check_new_frame();
    ((void (*)(void))(uintptr_t)(GAME_STEP + MIRROR))();
    if (trace) write_frame();
    poke_now();
    dump_now();
    if (FRAME % 50 == 0 && (WORD(FIGHTER_1) || someone_chooses())) {
        if (trial_rounds) trials_now(trial_rounds);
        if (move_frames) moves_now(move_rounds, move_frames);
    }
    if (FRAME >= stop_frame) finish();
}

/* Floating-point numbers have 53 bits there. */
static void numbers_as_on_windows(void) {
    static const uint16_t control = 0x27F;
    __asm__ volatile("fninit\n fldcw %0" : : "m"(control));
}

/* The game's logic goes on for some frames without sound or picture, with random buttons. */
static sigjmp_buf no_more;
static int running_on;
void run_frames(int frames) {
    static uint32_t held[2];
    running_on = 1;
    if (!sigsetjmp(no_more, 0)) {
        for (int i = 0; i < frames; i++) {
            if (i % 6 == 0) {
                held[0] = ~(dice() & dice());
                held[1] = ~(dice() & dice() & dice());
            }
            WORD(0x4D30A4) = held[0] & 0xFFFF;
            WORD(0x4D30A8) = held[1] & 0xFFFF;
            check_new_frame();
            ((void (*)(int))(uintptr_t)LOGIC)(0);
        }
    }
    numbers_as_on_windows();                       /* a signal has changed that */
    running_on = 0;
}

/* ---- signals --------------------------------------------------------------------------------------------------------------- */

uint32_t crash_at, crash_on;
int time_limit;
static int game_ended;
static void on_time(int sig) {
    (void)sig;
    if (guarding && ++guarding > time_limit) guard_leave(2);
}

void game_ends(uint32_t code) {
    if (guarding || running_on) {                  /* the way out is through the signal handler */
        game_ended = 1;
        __builtin_trap();
    }
    fprintf(stderr, "lab: the game ended itself with %u, in frame %u\n", code, FRAME);
    _exit(5);
}

uint32_t watched;
int watching;
static uint32_t writer, was_there;                 /* the instruction that writes to the watched page right now */
static void tell_write(uint32_t esp) {
    fprintf(stderr, "%08x: %x -> %x; called from", writer, was_there, WORD(watched));
    for (uint32_t i = 0, n = 0; i < 300 && n < 10; i++) {
        uint32_t v = WORD(esp + 4 * i);
        if ((v > TEXT_START && v < TEXT_END) || (v > 0x08048000 && v < 0x10000000)) fprintf(stderr, " %x", v), n++;
    }
    fprintf(stderr, "\n");
}

static void on_signal(int sig, siginfo_t *info, void *context) {
    enum { ONE_STEP = 0x100, WRITING = 2 };        /* a bit of the processor's flags, and one of a page fault's code */
    greg_t *registers = ((ucontext_t *)context)->uc_mcontext.gregs;
    uint32_t at = (uint32_t)registers[REG_EIP], esp = (uint32_t)registers[REG_ESP], on = (uint32_t)(uintptr_t)info->si_addr;
    if (sig == SIGSEGV && registers[REG_ERR] & WRITING && tracked_write(on)) {
        if (watching && (on ^ watched) < 4096) {   /* only this one write, and then a look */
            writer = at;
            was_there = WORD(watched);
            registers[REG_EFL] |= ONE_STEP;
        }
        return;
    }
    if (sig == SIGTRAP && info->si_code == TRAP_TRACE) {
        if (writer) {
            if (WORD(watched) != was_there) tell_write(esp);
            writer = 0;
            registers[REG_EFL] &= ~ONE_STEP;
            mprotect((void *)(uintptr_t)(watched & ~4095u), 4096, PROT_READ);
        } else {
            stepped(at);
        }
        return;
    }
    if (sig == SIGTRAP && trap_hit(at)) {
        registers[REG_EIP]--;
        return;
    }
    if (guarding) {
        crash_at = at;
        crash_on = on;
        int why = game_ended ? 5 : 1;
        game_ended = 0;
        guard_leave(why);
    }
    game_ended = 0;
    if (running_on) siglongjmp(no_more, 1);
    fprintf(stderr, "lab: signal %d at %08x, on %08x, in frame %u; called from", sig, at, on, FRAME);
    for (uint32_t i = 0, n = 0; i < 400 && n < 16; i++) {
        uint32_t v = WORD(esp + 4 * i);
        if ((v > TEXT_START && v < TEXT_END) || (v > TEXT_START + MIRROR && v < TEXT_END + MIRROR)) fprintf(stderr, " %x", v), n++;
    }
    fprintf(stderr, "\n");
    _exit(4);
}
static void catch_signals(void) {
    static uint8_t stack[65536];
    sigaltstack(&(stack_t){.ss_sp = stack, .ss_size = sizeof stack}, NULL);
    struct sigaction faults = {.sa_sigaction = on_signal, .sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER};
    const int which[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP};
    for (size_t i = 0; i < sizeof which / sizeof *which; i++) sigaction(which[i], &faults, NULL);
    struct sigaction time = {.sa_handler = on_time, .sa_flags = SA_ONSTACK | SA_NODEFER | SA_RESTART};
    sigaction(SIGPROF, &time, NULL);
    setitimer(ITIMER_PROF, &(struct itimerval){{0, 10000}, {0, 10000}}, NULL);     /* our own time: it doesn't matter what else the computer does */
}

/* ---- the start ------------------------------------------------------------------------------------------------------------------ */

/* The arcade's pointers count words, so a small negative one leads to the top of memory. That is where Linux puts our stack,
 * and a routine that is called with nonsense would write into it. So the game gets another, and nobody may touch the first. */
__attribute__((used, noreturn)) static void on_another_stack(void) {
    FILE *f = open_file("/proc/self/maps", "r");
    char line[256];
    unsigned long from = 0, to = 0;
    while (fgets(line, sizeof line, f)) if (strstr(line, "[stack]")) sscanf(line, "%lx-%lx", &from, &to);
    fclose(f);
    if (!from || mprotect((void *)from, to - from, PROT_NONE)) fail("cannot put the first stack away");
    run_exe();
}
static void leave_the_stack(void) {
    static char *no_environment[] = {NULL};        /* that is up there too */
    environ = no_environment;
    uint8_t *room = mmap((void *)PC_STACK, PC_STACK_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (room != (uint8_t *)PC_STACK) fail("no room for a stack");
    __asm__ volatile("mov %0, %%esp\n xor %%ebp, %%ebp\n call on_another_stack" : : "r"(room + PC_STACK_SIZE - 64));
    __builtin_unreachable();
}

int main(int argc, char **argv) {
    if (!(personality(0xFFFFFFFF) & ADDR_NO_RANDOMIZE)) {      /* the same addresses in every run */
        personality(personality(0xFFFFFFFF) | ADDR_NO_RANDOMIZE);
        execv("/proc/self/exe", argv);
    }
    numbers_as_on_windows();
    enum mode mode = ORIGINAL;
    const char *only = NULL, *trace_path = NULL, *sums_path = NULL, *log_path = NULL;
    for (int i = 1; i < argc; i++) {
        const char *option = argv[i];
#define VALUE (i + 1 < argc ? strdup(argv[++i]) : (usage(), ""))
#define NUMBER(base) ((uint32_t)strtoul(VALUE, NULL, base))
        if (!strcmp(option, "--game")) data_folder = VALUE;
        else if (!strcmp(option, "--keys")) read_keys(VALUE);
        else if (!strcmp(option, "--stop")) stop_frame = NUMBER(10);
        else if (!strcmp(option, "--trace")) trace_path = VALUE;
        else if (!strcmp(option, "--poke")) read_poke(VALUE);
        else if (!strcmp(option, "--extra")) {
            const char *name = VALUE;
            if (!strcmp(name, "skull")) extras.skull = 1;
            else usage();
        }
        else if (!strcmp(option, "--dump")) dump_frame = NUMBER(10), dump_path = VALUE;
        else if (!strcmp(option, "--picture") && picture_count < 256) pictures[picture_count].frame = NUMBER(10), pictures[picture_count++].path = VALUE;
        else if (!strcmp(option, "--facts")) facts_folder = VALUE;
        else if (!strcmp(option, "--port")) mode = PORT;
        else if (!strcmp(option, "--original")) mode = ORIGINAL_SEEN;
        else if (!strcmp(option, "--check")) mode = COMPARED, report_path = VALUE;
        else if (!strcmp(option, "--only")) only = VALUE;
        else if (!strcmp(option, "--trials")) trial_rounds = (int)NUMBER(10);
        else if (!strcmp(option, "--unseen")) unseen_path = VALUE;
        else if (!strcmp(option, "--moves")) move_frames = (int)NUMBER(10);
        else if (!strcmp(option, "--rounds")) move_rounds = (int)NUMBER(10);
        else if (!strcmp(option, "--sums")) sums_path = VALUE;
        else if (!strcmp(option, "--seed")) seed = NUMBER(10);
        else if (!strcmp(option, "--move")) one_move = (int)NUMBER(10);
        else if (!strcmp(option, "--changes")) changes_path = VALUE;
        else if (!strcmp(option, "--log")) log_path = VALUE;
        else if (!strcmp(option, "--watch")) watched = NUMBER(16);
        else if (!strcmp(option, "--count")) counts_path = VALUE;
        else if (!strcmp(option, "--step")) step_through = NUMBER(16), step_path = VALUE;
        else if (!strcmp(option, "--deep")) deep = 1;
        else usage();
    }
    if (!data_folder || !seed || (trial_rounds && mode != COMPARED)) usage();
    if ((mode != ORIGINAL || sums_path) && !facts_folder) usage();
    if ((changes_path || log_path || watched) && !one_move) usage();
    if (mode == PORT && (log_path || counts_path)) mode = PORT_SEEN;
    if (sums_path) sums = open_file(sums_path, "w");
    if (log_path) call_log = open_file(log_path, "w");
    if (trace_path) {
        trace = open_file(trace_path, "w");
        fprintf(trace, "frame\tfight_tick\ttimer\tgame_state\tgame_mode\tin_a4\tin_a8\tin_b0\tp1_hp\tp1_x\tp1_y\tp1_z\tp1_anim\tp1_move_fn"
                       "\tp2_hp\tp2_x\tp2_y\tp2_z\tp2_anim\tp2_move_fn\n");
    }
    other_move = one_move != 0;
    key_is_down = scripted;
    if (picture_count) picture_shown = keep_picture;
    catch_signals();
    char path[1024];
    snprintf(path, sizeof path, "%s/MK4.EXE", data_folder);
    load_exe(path);
    hook(GAME_STEP, step);
    if (mode != ORIGINAL) {
        FILE *f = open_facts("calls.txt");
        find_way_out_of_mirror(f);
        fclose(f);
        port_add_all();
        if (only) keep_only(only);
    }
    if (facts_folder) read_facts();
    check_set_up(mode);
    code_is_final();
    leave_the_stack();
}
