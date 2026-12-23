/* What camera.cpp does for camera_work.cpp.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef MKG_CAMERA_H
#define MKG_CAMERA_H

#include "game.h"

fixed camera_aim(void);                            /* where the camera AR6 should stand: R4 and R5, and the angle in R0 */
void camera_off_aim(void);                         /* how far its angle is from that: R3 */
void both_off_centre(void);                        /* how far the two are from the middle of the picture: R0, R1; R2 the limit */
void far_from_middle(ref object);                  /* R4: the square of how far it is from the middle of the two */
void camera_drift(void);
void camera_catch_up(void);
void camera_height(void);
void camera_circle(void);
void camera_reset(void);
void eye_height(void);
void view_choose(void);
void camera_arrive(ref camera);
void speeds_between(void);

#endif
