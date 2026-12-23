/* The game's structures, and the routines the port's files call in one another.
 *
 * Offsets are bytes from the start of the structure. The names are ours unless docs/port.md says otherwise.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_GAME_H
#define OMK4_GAME_H

#include "port.h"

/* Structures without a name within a union: every compiler has them, the standard not. */
#if defined __clang__
#pragma clang diagnostic ignored "-Wnested-anon-types"
#pragma clang diagnostic ignored "-Wgnu-anonymous-struct"
#endif
#if defined __GNUC__
#define ANONYMOUS __extension__
#else
#define ANONYMOUS
#endif

struct vector { fixed x, y, z; };
struct rotation { fixed m[9]; };
struct flat { fixed x, z; };                       /* a place or a direction on the ground */

/* ---- processes (process.cpp) ------------------------------------------------------------------------- */

struct process {
    uint32_t unused;                               /* 000: the arcade's link to the next one */
    ref stack;                                     /* 004: top of its own stack, which grows upwards */
    uint32_t routine;                              /* 008: where it goes on */
    uint32_t id;                                   /* 00C */
    int32_t wait;                                  /* 010: frames until then */
    uint32_t r4, r5, r6, r7;                       /* 014: the registers it keeps */
    ref ar4, ar5, ar6;                             /* 024 */
    union {                                        /* 030: for whatever its routine wants to keep */
        uint32_t local[21];
        fixed number[21];
        ANONYMOUS struct { uint32_t two[2]; struct vector place, velocity; };        /* where what it makes is to be, and how fast */
        ANONYMOUS struct {                         /* where the camera is to be, and when, and its way there */
            uint32_t frames;
            struct vector goal, goal_angles, goal_velocity, goal_spin;
            uint32_t unused13;
            ref starts, stops, starts_turning, stops_turning;
        };
        ANONYMOUS struct {                         /* a fighter's */
            ref weapon;                            /* 30: the one in his hand, with animations and moves of its own, or 0 */
            uint32_t character;                    /* 34 */
            ref opponent, opponent_process;        /* 38, 3C */
            ref toward_x, toward_z;                /* 40, 44: where the direction to the opponent is kept */
            ref script;                            /* 48: where in the script of his move he is (moves.cpp) */
            uint32_t on_landing;                   /* 4C: a routine to call when he reaches the ground, or 0 */
            uint32_t spare[7];                     /* 50: for the move; 60 is what he was doing when he was hit */
            uint32_t otherwise;                    /* 6C: what the computer does if nothing comes up */
            uint32_t unknown70;
            uint32_t doing;                        /* 74: his move or state, by number */
            uint32_t turns;                        /* 78: how often a part of the script is still to be repeated */
            uint32_t blows;                        /* 7C: how many blows he has taken in a row */
            fixed damage;                          /* 80: and what they took off */
        };
    };
    uint32_t step;                                 /* 084: which part of the routine to go on with */
    uint32_t stack_words[19];                      /* 088 */
    uint32_t guard;                                /* 0D4 */
    int32_t running;                               /* 0D8: the routine again; 0 for a free slot, ENDED to be freed */
    int16_t countdown, unused2;                    /* 0DC: wait, as the scheduler counts it down */
    uint32_t tag;                                  /* 0E0: the id again */
    uint32_t next;                                 /* 0E4: address of the next to run */
};
static_assert(sizeof(struct process) == 0xE8, "a process is 232 bytes");
#define SELF EDIT(struct process, AR7)
enum { WAS_DOING = 4 };                            /* of the spare ones */

/* While this is set, only processes with that routine run: whoever paused the game. */
#define paused_by GLOBAL(uint32_t, 0x00541780u)
#define live_count GLOBAL(int32_t, 0x0053FDE4u)    /* how many there are */

/* The step a process's routine goes on with: 0 at first, and again unless it asks for another. */
static inline uint32_t step_now(void) {
    struct process *self = SELF;
    uint32_t step = self->step;
    self->step = 0;
    return step;
}

/* The running process gives up the CPU for some frames, and goes on in a routine at one of its steps. */
static inline void process_sleep(uint32_t frames, uint32_t routine, uint32_t step) {
    struct process *self = SELF;
    self->routine = routine;
    self->step = step;
    AR2 = frames;
    LEAVE = 1;
}

/* Calls a routine that runs over several frames. When it returns, the process goes on in this one at a step. */
void process_return(void);
static inline void process_call(void (*routine)(void), uint32_t back, uint32_t step) {
    struct process *self = SELF;
    self->routine = back;
    AR0 = self->stack;
    *EDIT(uint32_t, AR0) = step << 24 | (back & 0xFFFFFF);
    self->stack = ++AR0;
    self->step = 0;
    routine();
    LEAVE = 1;
}
void process_forget_callers(void);

void process_create(uint32_t routine);
void process_start(uint32_t routine, uint32_t id);
void process_end(void);
void process_end_self(void);
void process_restart(void);
void process_restart_from(uint32_t where);
void process_find_exact(void);
void process_replace(uint32_t routine, uint32_t id);
void process_start_as_this(uint32_t routine);
void process_kill_others(void);
void process_stop(void);                           /* the process AR2 */
void process_kill_all_of(uint32_t id);
void process_kill_id(uint32_t id);
void process_kill_like(uint32_t id, uint32_t mask);
void process_find_id(uint32_t id);
void process_look_for(uint32_t id);
void process_kill_own(uint32_t id);                /* those that were started for the object AR6 */

/* ---- chance (chance.cpp) ----------------------------------------------------------------------------- */

uint32_t random_word(void);
uint32_t random_below(uint32_t n);
int   random_chance(uint32_t in_a_thousand);
fixed random_float(fixed limit);
fixed random_around(fixed limit);

/* ---- lists (lists.cpp) ---------------------------------------------------------------------------- */

struct list { ref last, first; uint32_t link; int32_t count; };    /* link: words from an object to its link */
struct link { ref previous, list, next; };
struct store { ref first; uint32_t link; int32_t count; };
struct spare { ref next, store; };

void list_of_all(ref list, ref first, uint32_t link, uint32_t words, int32_t count);
void list_append(ref list, ref object);
void list_prepend(ref list, ref object);
void list_remove(ref object, uint32_t link);
ref  list_each(ref list, uint32_t routine);
ref  list_visit(ref list, uint32_t routine, void (*visit)(void));
void store_of_all(ref store, ref first, uint32_t link, uint32_t words, int32_t count);
void store_put(ref store, ref object);
ref  store_take(ref store);

/* ---- objects (objects.cpp) ------------------------------------------------------------------------- */

struct object {                                    /* something with a place in the world */
    struct link shown;                             /* 00: on the list it is drawn from */
    struct link moving;                            /* 0C: on the list of those that move by themselves */
    ref parts;                                     /* 18: the part the others hang from */
    ref numbered;                                  /* 1C: how many numbers there are, then the part with each */
    ref owner;                                     /* 20: the process that made it */
    ref animation;                                 /* 24 */
    int32_t frame;                                 /* 28 */
    ref pose;                                      /* 2C: where the frame puts the object */
    uint32_t kind;                                 /* 30 */
    uint32_t flags;                                /* 34: MIRRORED, HIDDEN, HELD */
    ref model;                                     /* 38 */
    union {
        ref light;                                 /* 3C: the object that lights it, or 0 for the scene's */
        fixed brightness;                          /* and for a light, how bright it is */
    };
    uint32_t state;                                /* 40: a fighter's: what may be done to him */
    uint32_t hook;                                 /* 44: a routine to call for him every frame, or 0 */
    fixed ground;                                  /* 48: the height he stands at */
    fixed fall;                                    /* 4C: how much faster he falls every frame */
    fixed depth;                                   /* 50: how far away it was drawn last */
    struct vector position;                        /* 54 */
    struct vector angles;                          /* 60 */
    struct vector velocity;                        /* 6C */
    struct vector spin;                            /* 78 */
};
static_assert(sizeof(struct object) == 33 * 4, "an object is 33 words");
enum { MIRRORED = 1, HIDDEN = 4, HELD = 0x800 };   /* HIDDEN: it is not drawn. HELD: its parts' motions stand still */

struct part {                                      /* a piece of an object's model */
    struct list children;                          /* 00 */
    struct link siblings;                          /* 10: the list is the parent; next is the object for the first part */
    uint32_t number;                               /* 1C */
    uint32_t flags;                                /* 20: ANIMATED */
    ref mesh;                                      /* 24 */
    ref motion;                                    /* 28 */
    ref particles;                                 /* 2C: the part is drawn once for each */
    struct vector position;                        /* 30 */
    struct vector angles;                          /* 3C */
    fixed unknown48;                               /* 48 */
};
static_assert(sizeof(struct part) == 19 * 4, "a part is 19 words");
enum { PART_SIBLINGS = 4 };                        /* words to a part's link */
enum { UNSEEN = 4, ANIMATED = 0x100 };             /* it is not drawn; the object's animation has angles for it */

struct motion {                                    /* what a part does by itself */
    uint32_t flags;                                /* 00: MOVES, TURNS, SIZED */
    ref script;                                    /* 04: meshes to show one after the other */
    ref next;                                      /* 08: where in it */
    int32_t wait;                                  /* 0C: frames until then */
    uint32_t draw;                                 /* 10: routine that draws the part */
    uint32_t shade;                                /* 14: how bright, up to 255; the process that made it at first */
    union {
        ANONYMOUS struct { struct vector velocity, spin, point; };   /* 18, 24; 30: a point on the part (PLACED) */
        struct rotation turned;                    /* 18: how the part is turned in the world (TURNED) */
        ANONYMOUS struct { ref with; uint32_t unused[2]; ref target; uint32_t unused2[2]; uint32_t frames; };    /* for effects:
                                                      whom it stays with, whom it may hit, and for how long */
    };
    struct vector place;                           /* 3C: where that point is in the world */
    fixed size;                                    /* 48 */
};
static_assert(sizeof(struct motion) == 19 * 4, "a motion is 19 words");
/* SCRIPT_OVER is set at the end of its script. */
enum { MOVES = 1, TURNS = 2, PLACED = 4, SIZED = 8, TURNED = 0x10, SCRIPT_OVER = 0x400 };

struct particle {                                  /* one of the places a part is drawn at */
    ref next;
    struct vector position;
    struct vector velocity;
};
static_assert(sizeof(struct particle) == 7 * 4, "a particle is 7 words");

#define OBJECT(r) EDIT(struct object, r)
#define PART(r)   EDIT(struct part, r)
#define MOTION(r) EDIT(struct motion, r)

/* Where the lists and stores are: the game keeps a pointer to each. */
#define the_objects    GLOBAL(ref, 0x0053FDFCu)
#define the_parts      GLOBAL(ref, 0x0053FE24u)
#define the_motions    GLOBAL(ref, 0x0053FE2Cu)
#define moving_objects GLOBAL(ref, 0x0053FE20u)
#define object_store   GLOBAL(ref, 0x0053FE00u)
#define part_store     GLOBAL(ref, 0x0053FE28u)
#define motion_store   GLOBAL(ref, 0x0053FE30u)
/* Those that objects are drawn from. Projectiles and what they leave behind are on the third, flat pictures on the next three
 * and lights on the last; what the second is for is not known yet. */
#define world_objects  GLOBAL(ref, 0x0053FE04u)
#define drawn_fe08     GLOBAL(ref, 0x0053FE08u)
#define drawn_fe0c     GLOBAL(ref, 0x0053FE0Cu)
#define drawn_fe10     GLOBAL(ref, 0x0053FE10u)
#define drawn_fe14     GLOBAL(ref, 0x0053FE14u)
#define drawn_fe18     GLOBAL(ref, 0x0053FE18u)
#define drawn_fe1c     GLOBAL(ref, 0x0053FE1Cu)

ref  object_create(void);
ref  object_from_model(void);                 /* AR1; 0, with zero set, if it failed. AR0 has the object */
ref  object_from_mesh(void);
ref  object_from_model_numbered(void);        /* the same with numbers and motions for its parts, and in AR6 as well */
void object_draw_solid(void);
ref  parts_from_model(void);                       /* AR1; the first of its parts in AR0, or 0 with zero set */
void motion_with(uint32_t number);                 /* that part's motion of object AR6, in AR1 */
void object_free(ref object);
ref  part_create(void);
void part_free(ref part, ref object);
ref  part_with(ref object, uint32_t number);
void part_set_mesh(ref part, ref mesh);
void motion_set_script(ref motion, ref script);
void object_change_meshes(void);                    /* of AR6: one after the other from the list AR1 */
int  object_number_parts(ref object);
int  object_add_motions(ref object);
ref  object_find_part(ref object, uint32_t number);
void object_free_quietly(ref object);
ref  object_find_kind(uint32_t kind);
void find_kind(void);                         /* AR0 is one of the kind R0, or 0 */
void object_free_kind(uint32_t kind);
void objects_init(void);
void object_start(ref object);
void object_stop(ref object);
void object_animate(ref object, ref animation, int32_t frame);
void object_go_to(ref object, ref other);
void object_stand_still(ref object);
void motions_start_over(void);
void object_stop_turning(ref object);
ref  part_from_mesh(ref mesh);
ref  part_object(ref part);
ref  part_add_motion(ref part);
void part_enter(void);
void part_detach(ref part, ref object);
void part_attach(void);
void part_add_beside(ref part, ref other);
void object_hide(ref object);
void show_flat(ref list, ref object, uint32_t flags);
void picture_set_layer(uint32_t layer);
void objects_free_kind(void);                 /* all in the world of the kind R0 */
void all_unseen(ref list);                         /* none on the list is drawn any more */
void height_from_part(void);                       /* the object AR6 is as high as its part 4 */
void object_plain(void);
void part_and_motion_with(uint32_t number);
void object_sized(void);
ref  opponent_of(ref object);
static inline void object_leave_list(ref object) { list_remove(object, 0); }
static inline void object_show(ref list, ref object) { list_prepend(list, object); }
static inline void object_show_last(ref object) { list_append(world_objects, object); }
void never_busy(void);

int  object_from_script(ref script);              /* AR0 and AR6; 0, with zero set, if it failed */
void object_show_world(ref object);
void object_clear_80(void);
void show_in_world(void);                     /* AR6; AR0 stays */
/* Works out where the points of the parts of object AR6 are, and how those are turned that want to know (struct motion). */
static inline void parts_find_places(void) { port_call(0x004B8380u); }

#define the_camera    GLOBAL(ref, 0x00528A90u)     /* the object the scene is seen from */
#define light_1       GLOBAL(ref, 0x00535EF8u)     /* the scene's two, and one for effects */
#define light_2       GLOBAL(ref, 0x0053FD60u)
#define effect_light  GLOBAL(ref, 0x00533DECu)
#define fighter_1     GLOBAL(ref, 0x005360D8u)
#define fighter_2     GLOBAL(ref, 0x005360DCu)
#define fighter_1_process GLOBAL(ref, 0x00535FB8u)
#define fighter_2_process GLOBAL(ref, 0x00535FBCu)
#define character_1   GLOBAL(uint32_t, 0x00535EC8u)
#define character_2   GLOBAL(uint32_t, 0x00536060u)
#define from_centre_1 GLOBAL(fixed, 0x005386F4u)       /* the square of how far each is from the middle of the arena */
#define from_centre_2 GLOBAL(fixed, 0x00533C84u)
#define edge          GLOBAL(fixed, 0x00538100u)       /* and that of the edge */
/* What is held down, on the arcade's first two input ports: a 0 for a button that is down. */
#define input_1       GLOBAL(uint32_t, 0x004D30A4u)    /* both sticks, the punches, the high kicks and block */
#define input_2       GLOBAL(uint32_t, 0x004D30A8u)    /* the low kicks and run */
#define first_human   GLOBAL(uint32_t, 0x00538388u)    /* is a player at the controls? 0 if the computer is */
#define second_human  GLOBAL(uint32_t, 0x00535E08u)

#define health_1      GLOBAL(fixed, 0x0053865Cu)       /* from 1 down to 0 */
#define health_2      GLOBAL(fixed, 0x00535EACu)
#define run_meter_1   GLOBAL(fixed, 0x005382A8u)       /* the same: running empties it */
#define run_meter_2   GLOBAL(fixed, 0x0053C2C8u)
#define run_delay_1   GLOBAL(int32_t, 0x00538708u)     /* frames until it fills again */
#define run_delay_2   GLOBAL(int32_t, 0x0053C2CCu)

#define game_phase    GLOBAL(uint32_t, 0x00528A44u)    /* 4 is a fight */
#define round_number  GLOBAL(int32_t, 0x00535EB0u)
#define round_winner  GLOBAL(uint32_t, 0x00535F14u)    /* 1 or 2 once somebody has nothing left */
#define practising     GLOBAL(uint32_t, 0x005413B8u)   /* the practice mode: nobody loses health */
#define struck        GLOBAL(uint32_t, 0x00535F18u)    /* somebody has been hit in this round */
#define no_blows      GLOBAL(uint32_t, 0x0052B6A4u)    /* none lands any more */
#define finish_timer  GLOBAL(uint32_t, 0x00535E14u)
enum : uint32_t {                                  /* characters, as in the list of names at 004F11D8 */
    SCORPION, RAIDEN, SONYA, LIU_KANG, SUB_ZERO, FUJIN, SHINNOK, REIKO, QUAN_CHI, TANYA, REPTILE, KAI,
    JAREK, JAX, CAGE, GORO, KITANA, NOOB_SAIBOT
};
/* Weapons are objects of the kinds from 96 on (weapons.cpp). One of these has a motor: Sonya's. The other is nobody's, and
 * lies about (guess: the rocks that some arenas have). */
enum { WITH_MOTOR = 98, A_ROCK = 108 };
/* Two are hidden, and have the animations and sounds of others. */
static inline uint32_t as_another(uint32_t character, uint32_t kitana, uint32_t noob_saibot) {
    return character == KITANA ? kitana : character == NOOB_SAIBOT ? noob_saibot : character;
}
static inline uint32_t moves_like(uint32_t character) { return as_another(character, SONYA, REIKO); }
static inline uint32_t throws_like(uint32_t character) { return as_another(character, SONYA, SUB_ZERO); }
#define the_arena     GLOBAL(int32_t, 0x0053849Cu)
#define arena_radius  GLOBAL(fixed, 0x005383ECu)
#define kodes         GLOBAL(uint32_t, 0x00528AC0u)    /* a bit for each that two players can enter before a match */
enum { ENDLESS_RUN = 0x4000 };
#define frames_passed GLOBAL(uint32_t, 0x00538418u)

/* What the frame works out about the two of them. */
#define apart   GLOBAL(fixed, 0x00533D5Cu)         /* the distance on the ground */
#define middle  GLOBAL(struct flat, 0x00528A84u)   /* the place half way */
/* Two numbers that belong together but lie apart. */
struct flat_apart {
    fixed &x, &z;
    operator flat() const { return {x, z}; }
    const flat_apart &operator=(flat v) const { x = v.x; z = v.z; return *this; }
    const flat_apart &operator=(const flat_apart &v) const { return *this = (flat)v; }
};
#define FLAT_APART(at_x, at_z) (flat_apart{GLOBAL(fixed, at_x), GLOBAL(fixed, at_z)})
static constexpr struct {                          /* the direction from the first to the second, then back */
    flat_apart operator[](int back) const { return FLAT_APART(0x00533DF8u - 8u * (uint32_t)back, 0x00533DFCu - 8u * (uint32_t)back); }
} towards;
/* The camera keeps to one side of the line between the two: a place on that side, and the direction to it. */
#define camera_side FLAT_APART(0x00533CE8u, 0x00533CE0u)
#define camera_way  FLAT_APART(0x00538734u, 0x0053FCE8u)   /* from the middle: length 1 */
#define sides_swapped GLOBAL(uint32_t, 0x005386B0u)    /* the first one stands to the right on the screen */

#define finishing_move GLOBAL(uint32_t, 0x005383B0u)   /* which one is on, or 0 */

/* ---- fighters (fighters.cpp) --------------------------------------------------------------------------- */

void fighter_stop(ref object);
void fighter_stand(ref object);
void go_towards(fixed speed);
void go_back(uint32_t where);
void fighter_ready(void);
void fighter_free(void);
void shinnok_again(void);
void find_winner(void);
int  round_is_over(void);
void set_moves(void);
void no_moves(void);
void set_hook(uint32_t routine);
void set_hook_at(uint32_t where);
void clear_hook(void);
#define SLIDE 0x004913F0u                           /* the hook with which he slides to a stop */
void walks(void);
void go_right(fixed speed);
void speed_up(fixed times);
void rise(fixed up, fixed fall);
void leap(fixed ahead, fixed up, fixed fall);
void turn_over(void);
void look_straight(void);
void look_ahead(void);
void shift_height(fixed by);
void settle_height(void);
void own_height(void);
void opponent_height(void);
void own_from_centre(void);
void opponent_safe(void);
void closing_in(void);
void direction_to_opponent(void);
void take_hold(void);
void hook_timer(void);                             /* throws.cpp */
void empty_run_meter(void);
void empty_whole_run_meter(void);
void happens_now(uint32_t what);
uint32_t frames_since(uint32_t what);
void test_block_held(void);
void test_left_held(void);
void test_right_held(void);
void holds_back(void);
void opponent_holds_back(void);
void test_opponent_open(void);
uint32_t opponent_blows(void);
int  opponent_on_right(void);
ref  own_animations(void);
ref  animation_for(uint32_t where);
void animation_of_three(uint32_t where);
void fighter_ready_kept(void);
void finish_music(void);
#define FIGHTER_LANDS 0x00457D00u
void fighter_lands(void);
void face_opponent(void);
void turn_to_opponent(void);
int  looks_at_opponent(void);
void test_in_air(ref fighter);
static inline void he_in_air(void) { test_in_air(AR0 = AR6); }
void opponent_in_air(void);
void opponent_guards(void);
void opponent_guards_low(void);
void test_down_held(void);
void test_opponent_at_edge(void);
void watch_edge(void);
void both_move_in(void);
void test_at_edge(void);
void stand_as_first(void);
void opponent_in_front(void);
void before_opponent(void);                   /* the other way round: he is put there, in front of the opponent */
void opponent_same_way(void);
void look_same_way(ref object);
void onto_line(fixed side);                        /* throws.cpp */
void on_spiral(void);                              /* reactions.cpp: F0 and F1, by the angle F2 and F5 steps from F3 and F4 */
void dust_at(void);
void put_velocity_aside(void);
void take_velocity_back(void);
void put_place_aside(void);
void take_place_back(void);
void test_character(uint32_t which);
void own_costume(void);                            /* match.cpp */
int  plays_in_pairs(void);
void until_he_fights(void);                   /* for process_call: until AR6 is one of the two */
void is_meat(void);
void turns_to_ice(void);                           /* the fighter AR6 */
void own_colours(void);                                /* zero is set if AR6 is not */
void is_fighter(void);                             /* zero is set if the object R0 is one of the two */
void towards_ar5(void);
void test_nearer(void);
void face_away(void);
void from_centre_of(ref object);
void own_process(void);                            /* air.cpp */
void allow_if_held(uint32_t list);                 /* stances.cpp */
#define along_line FLAT_APART(0x0053839Cu, 0x0053835Cu) /* the direction of a throw */
void driven(void);
void go_four_ways(void);
void shift_towards(void);
void send_opponent_away(void);
void state_set(uint32_t bits);
void state_clear(uint32_t bits);
int  is_human(ref fighter);
ref  of_player(uint32_t where);
uint32_t opponent_doing(void);
ref  own_table(uint32_t number);

/* ---- animation (animation.cpp, playing.cpp) --------------------------------------------------------------- */

struct animation {
    uint32_t frames;                               /* address of the first */
    int32_t count;
    uint16_t flags;                                /* MOVES_OBJECT */
    uint16_t words;                                /* to a frame */
};
enum { MOVES_OBJECT = 1, POSE_WORDS = 3 };

/* Pictures of the animation of object AR6. */
void frame_show(void);
void pose(void);                              /* as its frame says */
void frame_go(uint32_t frame);
void frame_play(void);
void frame_play_fast(void);
void frame_play_back(void);
void frame_run(void);
void frame_run_new(void);
void frame_next(void);
void frame_go_next(void);
void frame_run_back(void);
void frame_go_on(void);
void show_first(void);
void show_last(void);
void changes_to_ar1(void);
void show_last_of(ref animation);
void show_one_new(void);
void frame_count_up(void);
void object_step(int32_t step);
void object_settle(ref object);
void both_play(void (*play)(void));
void object_blend(void);
void part_unpack_places(void);
void motion_step(ref part, ref motion);
void object_set_scripts(void);
void animation_waits(ref animation);
void animation_hold(void);
void animation_runs(ref animation);
void animation_runs_at(uint32_t where);
void animation_run(void);
enum { SOMERSAULT = REF(0x004FEB88u), JUMP = REF(0x004FEBACu), TURN = REF(0x004FEBB8u) };

/* For process_call: these return when it is done. */
void play_from_here(void);
void play_from_here_fast(void);
void play_fast(void);
void play_back_from_here(void);
void play_from_first(void);
void play_back(void);
void play_frames(void);
void play_back_frames(void);
void show_frame_for(void);
void play_until(void);
void play_from_first_until(void);
void play_until_fast(void);
void play_back_until(void);
void play_faster_until(void);
void play_slowly(void);
void play_slowly_on(void);
void play_slowly_frames(void);
void play_new_fast(void);
void blend_into(void);
void blend_into_stand(void);
void blend_to(void);
void play_from_frame(void);
void play_from_next(void);
void play_new(void);
void play_new_back(void);
void play_new_frames(void);
void play_three(void);
void play_unless_moved(void);
void play_new_from_first(void);
void play_or_think(void);
void play_then(uint32_t list);          /* throws.cpp */
void glow_while_above(void);
void glow_until_lower(void);
void show_first_picture(ref animation);
void show_last_picture(ref animation);

/* For the running process. */
#define WAIT_FOREVER 0x004314E0u
void wait_forever(void);
void wait_for_height(void);
void wait_to_fall(void);
void wait_to_land(void);
void wait_until_rising(void);                 /* for process_call */

/* ---- moves (moves.cpp), blows (blows.cpp), the computer's fighter (drone.cpp) ---------------------------------- */

#define NEXT_MOVE 0x00470470u                       /* where a process goes on after a move, by address */
#define MOVE_OVER 0x0046F6A0u
void next_move(void);                         /* states.cpp */
void move_over(void);
static inline void doing(uint32_t what) { R0 = SELF->doing = what; }
void doing_1006(void);                             /* after a blow */
void do_script(uint32_t script);
void do_move(void);
#define STATES REF(0x004E9EE0u)
void put_into(uint32_t state);
void go_into(uint32_t state);
void go_through(uint32_t state);

/* Lists of them. The last one is for missiles. */
enum { BLOWS_1 = REF(0x00540E28u), BLOWS_2 = REF(0x00540E78u), BLOWS_3 = REF(0x00540C80u), BLOWS_4 = REF(0x00540D38u), BLOWS_FROM_AFAR = REF(0x00540DC8u) };
void test_blow(void);
void try_blow(ref list);
void take_health(void);
void opponent_reacts(void);
void opponent_begins(void);
void for_opponent(uint32_t routine);
void opponent_calls(uint32_t routine);
void bleed(void);
void bursts_of_blood(void);                             /* hits.cpp */

void opponent_does(void);
void opponent_suffers(void);
void opponent_changes_back(void);
void interrupt_opponent(void);
void drop_weapon(void);                       /* reactions.cpp */

/* What a fighter does by himself (stances.cpp, air.cpp). */
void sway(void);
void show_block(void);
void lower_block(void);
void show_ducked(void);
void find_weapon(void);
void take_weapon(void);
void stand_anew(void);
void by_stick(uint32_t list);
void may_finish(void);
void high_punch(void);
void high_kick(void);
#define DIZZY 0x0046A5D0u                           /* where the loser waits for the end */
void hop_back(void);
void jump_back_after(void);
void ducked_at_once(void);
void blocking_low(void);
void low_kick(void);
void landing(void);
void somersault(void);
void tries_from_air(uint32_t list);
void show_frames(uint32_t list);        /* states.cpp */
void go_down(void);
void both_ports(void);
uint32_t stick(void);
void jump_right(void);
void jump_left(void);

/* Weapons (weapons.cpp). */
void arm(void);                               /* he takes his out */
void lose_weapon(void);
void take_into_hand(void);
void weapon_comes_down(void);                        /* the weapon AR4, for process_call */
#define WEAPON_FALLS 0x004945E0u                    /* the process of one that has been lost */
void weapon_falls(void);
void begins_to_turn(void);
void turns_on(void);
void turns_no_more(void);
void hook_with(uint32_t list);
void may_throw(void);                         /* states.cpp */
void pressed_again(void);

/* The special moves (specials.cpp). */
void steered(void);
void slows_down(void);
void until_higher(void);
void until_lower(void);
void bounce_off(void);
void bounce_off_far(void);
void opponent_place(void);
void opponent_to_him(void);
void flight_over(void);
void blades_in(void);
void may_hit(void);                           /* goro.cpp. For process_call: R4 pictures in which the blow R5 may land */

/* What they throw (shots.cpp). */
void aims(void);
int missile_from(uint32_t list);        /* AR0; zero is set if there is none left */
void missile_begins(void);
void set_off(void);
void weapon_by_character(void);

void after_move(void);
void look_and_go_on(void);
void keep_facing(void);
void forget_seen(void);
int  one_of_these(uint32_t doing);
void drone_sees_through(void);
void drone_begins(void);

/* ---- sounds (sounds.cpp) ------------------------------------------------------------------------------- */

enum { SOUNDS_1, SOUNDS_2, SOUNDS_3, SOUNDS_4 };   /* lists of them */
void play_sound(int32_t number);
void play_numbered(void);
void play_from_list(int list, uint32_t which);
void play_voice(void);
void play_one_of(uint32_t list);
void play_by_character(void);
void play_random_step(void);
void play_at(void);                           /* the one in the word R0 */
void air_sound(void);
void sounds_let_go(void);
void motor_on(void);                          /* the noise of a weapon with a motor */
void motor_off(void);
void wanted_begin(void);                      /* the voices that were asked for */

/* ---- buttons (buttons.cpp) ------------------------------------------------------------------------------ */

void buttons_reset(void);

/* ---- the camera (camera.cpp) --------------------------------------------------------------------------- */

void shake(uint32_t how);
void after_finish(uint32_t where);
fixed off_centre(ref object);
void camera_does(uint32_t where);
void towards_place(void);
void camera_forward(fixed steps);
void camera_begin(void);
void face_camera(void);
void camera_flies(void);                      /* camera_work.cpp. For process_call: to the goal of the process */
void view_numbered(void);                          /* R5, of the fighter AR4 */

/* ---- particles (particles.cpp) ------------------------------------------------------------------------ */

void particles_init(void);
void part_free_particles(ref part);
void part_step_particles(ref part);
void part_add_particles(ref part, uint32_t wanted);
void part_add_half(ref part, uint32_t wanted);
void particles_scatter(ref box);
void particles_burst(ref first, ref burst);
void particles_carry(void);                        /* those from AR0 on, by the vector AR1 */
void particles_lie_down(void);                     /* those from AR0 on, all at the same height */
void particles_slow(void);                         /* their velocity times the vector AR1 */
void part_drop_particle(void);                     /* AR1 goes from the part AR0 */
void particle_at(void);                            /* AR0, at F1, F2 and F3 */
void process_place(ref process, ref place);
void burst_begin(ref burst);
void particle_place(ref particle, ref at);
void particle_throw(ref particle, ref velocity);
void process_place_at(ref process, ref object);
void process_place_still(ref process);

void picture_begin(fixed size, fixed spin, uint32_t draw);         /* projectiles.cpp */
void picture_leave_world(void);
void purple_blast(void);
void purple_trail(void);

/* ---- what flies off a fighter (hits.cpp), effects (effects.cpp) ----------------------------------------------- */

enum { BLOOD = 194 };                              /* a kind of object */
#define blood_is_on GLOBAL(int8_t, 0x004F160Cu)    /* a player can turn it off */
fixed about_length(fixed x, fixed y);
void splash_with(uint32_t numbers);
void flash_begin(void);
#define DROP_DRAW 0x00411890u
void drop_draw(void);
void vanish(void);                                 /* the object AR6 and the running process */
void drops_there(void);                            /* bursts at the place AR0, with the velocity at AR1 */
void ice_there(void);
void ring_there(void);                        /* where AR6 is: a ring, */
void orange_flash(void);                      /* and flashes */
void large_flash(void);
void green_flash(void);
void slow_flash(void);
void green_flash_too(void);
void bursts_slower(void);                          /* with a fifth of its speed */
void pieces_bounce(void);                     /* burning ones */
void fire_trail(void);                        /* what the missile AR6 leaves behind */
void skull_trail(void);
void spark_near(void);
void swarm_gathers(void);                     /* around the fighter AR6 */
void splinters_fly(void);                     /* off him */
void bursts_on_him(void);                          /* on his opponent */
void part_to_object(void);                    /* part number R0 of AR6 comes off: AR0, or zero is set */
void part_to_model(void);

void screen_set(uint32_t brightness);
void screen_flashes(void);                         /* effects_moves.cpp */
void reptile_hurt(void);
void into_the_camera(void);
void light_gathers(void);                          /* in his hand */
void green_light(void);                       /* where AR6 is */
void streaks(void);
#define shadow_is_other GLOBAL(uint32_t, 0x0053FF7Cu)       /* which of the two colours Cage's has */
void whirlwind(void);
void whirled(void);                                /* it is AR6 that it lifts */
void ring_of_flames(void);
void sprays(void);
void mask_off(void);                               /* Scorpion's */
void mask_on(void);
void breathes_fire(void);
void light_rises(void);                          /* it grows and rises between AR6 and the camera */
void mouth_closed(void);
void smoke_rises(void);                            /* from AR6 */
void blood_drops_there(void);                      /* at the place AR0 */
void blood_bursts_there(void);
void burns(void);
void stiffens(void);                               /* nothing moves any more on AR6, and nothing burns */
void burns_no_more(void);
void stops_572(void);
void drop_from(void);
void pool_there(void);
void place_as(fixed sign);                         /* the part AR0 is where AR1 is, or on the other side */
void bursts_to_pieces(void);                  /* explosion.cpp. For process_call: his opponent does */
void drop_ahead(void);

/* ---- places for models (places.cpp) ------------------------------------------------------------------ */

void places_for_two(void);
void place_find(void);                             /* R0, or -1 */
void place_keep(void);
void models_go(uint32_t group);
void fighters_read(void);                          /* in the version for a fatality */
void model_read(void);                        /* the model AR0 */
void model_read_and_tell(void);               /* the word AR4 is 1 then */
void model_read_into(void);                   /* place R1 */

/* ---- memory blocks (heap.cpp) ----------------------------------------------------------------------- */

ref  heap_take(uint32_t words);
void heap_give(ref memory);
void heap_init(void);
void words_clear(uint32_t address, int32_t count);

/* ---- lights and the glow (lights.cpp) ----------------------------------------------------------------------- */

void lights_init(void);
void glow_reset(void);
void glow_add(uint32_t colour);
void glow_add_times(uint32_t colour, uint32_t times);
void glow_from(ref object);
void part_shade(ref motion);

/* ---- angles and vectors (vectors.cpp) --------------------------------------------------------------- */

#define QUARTER_TURN 1.5707963705062866_f
#define HALF_TURN    3.1415927410125732_f
#define FULL_TURN    6.2831854820251465_f           /* the game also keeps them in variables: */

#define VECTOR(r) EDIT(struct vector, r)
#define half_turn  GLOBAL(fixed, 0x004D3320u)
#define full_turn  GLOBAL(fixed, 0x004D3324u)
#define minus_turn GLOBAL(fixed, 0x004D3328u)
#define scratch_a  GLOBAL(ref, 0x0053FF18u)        /* two vectors for working out */
#define scratch_b  GLOBAL(ref, 0x0053FF1Cu)
#define scratch_rotation GLOBAL(ref, 0x0053FF14u)
#define quarter_turn GLOBAL(fixed, 0x004D331Cu)

fixed angle_wrap(fixed angle);
void cosine_fine(void);                            /* of the angle R2, in finer steps */
void sine_fine(void);
void angles_wrap(void);                            /* the three at AR0 */
void angles_half(ref angles);                      /* between half a turn back and half a turn on */
void angles_whole(ref angles);                     /* between none and a whole turn */
static inline fixed turn_back(fixed angle) { return angle < 0.0_f ? full_turn : minus_turn; }
void angles_add(struct vector *out, const struct vector *a, const struct vector *b);
void vector_add(struct vector *out, const struct vector *a, const struct vector *b);
void vector_subtract(struct vector *out, const struct vector *a, const struct vector *b);
void angles_between(struct vector *out, const struct vector *a, const struct vector *b);
void rotation_from_angles_or_none(struct rotation *out, const struct vector *angles);
void rotate_and_add(struct vector *out, const struct rotation *r, const struct vector *v, const struct vector *add);

/* These are whole routines of the game: they leave the registers as it does, the result in R0 above all. */
fixed angle_wrap_r0(fixed angle);
fixed direction_of(fixed x, fixed z);              /* 0 along z, a quarter turn along x */
fixed sine_of(fixed angle);                        /* the angle, brought into the turn, is left in R2 */
fixed cosine_of(fixed angle);
void sine_and_cosine(void);
fixed inverse_of(fixed number);
fixed root_of(fixed number);
fixed divide_of(fixed a, fixed b);
void rotation_from_angles(ref out, ref angles);
void rotate(ref out, ref rotation, ref v);
void rotation_upright_of(ref out);                 /* by the angle in R2, about the upright axis */
void vector_negate(ref v);
void vector_normalize(void);                       /* AR0 */
void vector_scale(void);                           /* AR0 is AR1 times F0 */
void angles_towards(void);                    /* AR0: under which angles the place AR1 is seen from AR2 */
void distance_on_ground(void);                     /* F0: from R2 to AR2. AR0 is R2 then */
void vector_limit(struct vector *out, const struct vector *v, fixed limit);
void vector_vary(void);                            /* AR0: each axis times something from F1 to F2 */

#endif
