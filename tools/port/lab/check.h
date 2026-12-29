/* The lab's inner parts: who answers the game's calls, comparing, trials and simulated moves.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_CHECK_H
#define OMK4_CHECK_H

#include "lab.h"

/* ---- the port's routines (check.c, port.cpp) ------------------------------------------------------------------------ */

enum mode {                                        /* who answers when the game calls one of them */
    ORIGINAL,                                      /* the original, and nothing is hooked */
    PORT,                                          /* ours, put in place as in the game (src/port/install.h) */
    PORT_SEEN,                                     /* ours, with each call counted or logged */
    ORIGINAL_SEEN,                                 /* the original, in the same way */
    COMPARED                                       /* both, and what they did is compared */
};

struct routine {
    uint32_t address;
    void (*body)(void *call);                      /* ours */
    const char *file;
    int line;
    uint32_t after;                                /* the registers that somebody may read after it, a bit for each */
    int returns;                                   /* somebody reads eax after it */
    uint64_t compared, different, given_up;        /* calls; in the other modes, `compared` counts those answered */
    uint32_t this_frame;
    char note[600];                                /* the first difference */
};
extern struct routine *routines;
extern int routine_count;
struct routine *routine_at(uint32_t address);
void check_add(uint32_t address, void (*body)(void *call), const char *file, int line);
void check_set_up(enum mode how);
void check_new_frame(void);
void check_report(const char *path);
int  check_one_with(struct routine *r, const uint32_t *args);  /* here and now: 1 the same, 0 different, -1 given up */
void private_add(uint32_t address);                /* a word that carries nothing from one routine to another */

void port_add_all(void);                           /* port.cpp: check_add for each */
void port_put_in_place(void);

/* ---- memory (check.c) ----------------------------------------------------------------------------------------------- */

/* Everything the game can write to, put back as it was. */
void world_keep(void);
void world_back(void);
uint64_t world_changes(FILE *list);                /* a sum over all that is different now; the list may be NULL */

/* ---- for the signal handler (play.c) ------------------------------------------------------------------------------------ */

int  tracked_write(uint32_t address);              /* 1 if it was the first write to a page */
void guard_leave(int why);                         /* out of a call that has gone wrong: 1 a crash, 2 no end, 3 too much written, 5 it calls Windows */
int  trap_hit(uint32_t eip);                       /* a mark of trials.c */
void stepped(uint32_t eip);                        /* one instruction, for --step */
_Noreturn void game_ends(uint32_t code);           /* it calls ExitProcess; in a trial that is only the end of the call */
extern volatile int guarding;
extern int time_limit;                             /* for a call, in hundredths of a second */
extern uint32_t crash_at, crash_on;                /* where the last one that went wrong stopped, and the address it wanted */

/* ---- trials and simulated moves (trials.c) --------------------------------------------------------------------------- */

void trials_read(FILE *routines);
void trials_now(int rounds);
int someone_chooses(void);                         /* characters: there are no fighters, but the board is up */
void trials_report(const char *path);              /* how much of the originals ran in a comparison; the file gets the rest */
int  fresh_after(int counted);
extern int last_fresh;                             /* how many stretches of code the last comparison was the first to reach */
int  comparing_now(void);
void original_counts(int now);                     /* with the original answering: what it does now will be compared with the port's */
void moves_now(int rounds, int frames);
void run_frames(int frames);
extern FILE *sums;                                 /* a line for each simulated move */

extern uint32_t seed;
uint32_t dice(void);
extern int called_windows;                         /* a function of Windows was called with which a trial has no business */

/* ---- looking for a difference -------------------------------------------------------------------------------------------- */

extern int deep;                                   /* --deep: half of the calls are left alone, so that those within them are compared */
extern uint32_t step_through;                      /* --step: the routine to go through once more, instruction by instruction */
extern const char *step_path;
extern int one_move;                               /* --move: only this one of the simulated moves is compared, logged or watched */
extern int other_move, depth;                      /* it is another; how many calls to our routines are under way */
extern const char *changes_path;                   /* --changes: all that it changed */
extern FILE *call_log;                             /* --log: its calls into the port, with a sum of the world at each */
extern uint32_t watched;                           /* --watch: who writes to this word in it */
extern int watching;

#endif
