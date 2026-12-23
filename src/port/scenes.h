/* What the fatalities have in common (scenes.cpp).
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef MKG_SCENES_H
#define MKG_SCENES_H

#include "game.h"

enum { FIRST = 13, SECOND = 14 };                  /* the director's own words (struct process, local) with the two */
#define film_over   GLOBAL(int8_t, 0x005360C8u)    /* the film between two matches is to end */
#define look_at     GLOBAL(ref, 0x00533C78u)       /* the object a camera on a curve looks at, */
#define curve_from  GLOBAL(ref, 0x00538720u)       /* and the one the curve is laid out from */

void first_speaks(void);
void second_speaks(void);
void scene_sound(void);                       /* number R0 of the scenes' own list */
void sound_1_or_2(void);
void sound_66_to_69(void);                    /* one of the four for what falls down */

void vector_long(void);                            /* AR0 becomes as long as F2 says */
void vector_about(void);                           /* each axis of it a little more or less */
void comes_near(void);                             /* the process of AR4 brings him before the other one, as near as F6 */
void to_the_middle(void);                     /* for process_call: AR4 and AR5 */
void turned_like(ref object, ref other);
void turns_towards(void);                     /* AR6 to the object AR1: the share R6 of the way, or all of it */
void stands_like(ref object, ref other);
void changes_to(void);                        /* for process_call: AR6 to the first picture of the animation AR4 */
void changes_on_ground(void);                 /* the same while his feet stay on it */
void changes_on_ground_by(void);
void gets_there(void);                        /* the same: AR6 to (R4, R1, R2) in R3 frames */
void faces_him(void);                         /* for process_call: AR4, whom AR5 is going to do something to */

void director_begins(void);                        /* AR4 and AR5 are the two */
void director_again(void);
void is_gone(ref fighter);                         /* he is no object any more */
void second_goes_on(uint32_t list);                /* his process: a routine, and what AR3 is to be for it */
void first_let_go(void);
void drops_by_list(ref list);           /* from him: a part and how many, and so on (seconds6.cpp) */
void first_in_dust(void);                     /* at his feet */
void first_is_no_fighter(void);                    /* but he still is an object */
void first_on_list(ref list);                      /* zero is set if the character of AR4 is on it */
void first_body(void);                             /* R0: 0, with zero set, if AR4 is a woman, 2 for Raiden, or 1 */
void second_body(void);                            /* the same for AR5 */
void kind_goes(void);                         /* all of the kind R0 */
void next_in_world(void);                          /* the next object of the kind R0 after AR0, or the first; zero if none */
void next_in_7174(void);                           /* the same on the list of what is drawn after the world */
void bursts_if_few(void);                          /* unless there are too many processes already, the same */
void thrown_to(void);                              /* AR6 to the place AR1, as fast as F1, and it falls by F2 */
void bursts_at(uint32_t routine);                  /* the script R1 at the place AR1 */
void pool_at(void);                           /* on the ground at (F0, F1) */
void flat_pool(void);                         /* the same without looking for the place AR1 is at */
void pool_under(void);                        /* where the motion AR1 is */
void blood_picture(void);                     /* at (R0, R1, R2) */
void fan_spatters(void);
void fountain(void);                               /* AR0: the process of a burst, for the place where it is */
void processes_stop(uint32_t id);
void bars_away(void);                              /* the screen shows nothing but the scene any more */

/* Part number so and so of AR6, and what hangs from it. */
void part_hides(void);                             /* AR0 */
void part_hides_with(uint32_t number);
void part_shows(void);
void part_shows_with(uint32_t number);
void part_alone_hides_with(uint32_t number);       /* but not what has a number itself */
void part_withdraws_with(uint32_t number);
void takes_pose(void);                             /* the object AR0 stands as AR6 does */
void depth_of_place(void);                         /* R0: how far in front of the camera the place AR2 is */
void double_of(void);                         /* AR0: a model of its own of AR6 as he stands, or zero is set */

void drop_between(void);                      /* one flies from part R0 in the direction of part R3 */
void drop_fast_between(void);
void drop_slowly_between(void);
void small_drop_slowly_between(void);
void pool_drop_between(void);                 /* and there is a pool where it falls */
void drop_flies_slowly(void);                 /* one from AR5 in the direction AR2 */
void small_drop_flies(void);                  /* faster */
void loud_drop_flies(void);
void drop_falls(void);                        /* one from AR5 */

/* The camera of a scene (camera_work.cpp). For process_call: along the curve AR5 as seen from the object AR4, by R7 a frame. */
void curve_looking(void);
void curve_slow(void);
void curve_from_point(void);                  /* from the point R6 on */
void curve_at_point(void);                    /* and that is only one point of it */
void curve_as_it_is(void);                    /* the object AR6 instead; R5 is asked (camera_work.cpp) */
void arrow_there(void);                       /* what the curves are laid out from: where AR4 is, along AR5 */
void place_from(void);                        /* the place (R3, R4) as seen from the object AR0 */
void turned_left(void);                       /* that, by the angle R2 */
void turned_right(void);

/* What the processes of a scene do again and again. */
static inline void keep_two(void) { SELF->local[FIRST] = AR4; SELF->local[SECOND] = AR5; }
static inline void two_again(void) { AR4 = SELF->local[FIRST]; AR5 = SELF->local[SECOND]; }
static inline void ends(void) { process_end_self(); }
static inline void script(uint32_t address) { do_script(address); }
static inline int places(void) {              /* where the parts of AR6 are. 0 if the process has to leave */
    motions_start_over();
    parts_find_places();
    return !LEAVE;
}
static inline void goes_to(ref object, const struct vector *place) {
    OBJECT(object)->position = *place;
    F0 = place->z;
}

/* The second fatalities (second_fatalities.cpp). */
void arrow_between(void);                     /* the arrow for the camera's curves looks from AR5 to AR4, */
void arrow_goes(fixed away, fixed height);         /* and stands on that line, so far from AR5 */
void place_on_line_too(void);                      /* R2 from AR5 on it: x and z in R1 and R2. AR0 is the arrow */
void part_flies(void);                        /* AR0: part number R0 of AR6 as an object, or zero is set */
void piece_there(void);
void piece_thrown(void);
void flesh_flies(void);                       /* all that at once: part number R0, shifted by R1, and thrown up */
void hangings_rise(void);                     /* what hangs over the arena makes room, */
void hangings_back(void);                     /* and is there again */
void spin_times(fixed times);                      /* the object AR0 */
fixed within_turn(fixed angle);
void falls_faster(void);
void drips_now_and_then(void);                /* the piece AR0 */
void drips_often(void);
void fatality_counts(void);                        /* fatalities.cpp */
void scenes_get_ready(void);
void ready_from_1(uint32_t routine, uint32_t step, ref animation);
int  gets_ready(uint32_t routine, ref animation);       /* the first steps of the one it is done to: 1 when he is */
void camera_along(ref curve, fixed by, uint32_t routine, uint32_t step);         /* and back in ROUTINE */
void sound_then(uint32_t frame, uint32_t sound, uint32_t then);    /* a whole step of a scene: */
void falls_down(uint32_t how, uint32_t then);          /* the last three are a script */
void goes_to_point(void);                     /* for process_call: AR6 to (R6, R1, R7) */
void neck_of(void);                                /* AR6 gets that of the first fighter if AR4 is 0, or the second one's */

/* Fatalities (finish_parts.cpp). For process_call: they begin where the two stand, or in the middle of the arena. */
void finish_here(void);
void finish_in_middle(void);
void head_falls(void);
void stays(void);                                  /* the end of it: he lies there */
void blood_runs(void);

#endif
