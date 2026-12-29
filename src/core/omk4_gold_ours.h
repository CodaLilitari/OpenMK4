/*
 * OpenMK4 - What the fighters of OpenMKGold look and sound like who are on no disc: Smoke, Cyber Sub-Zero and human Smoke.
 *
 * All of it is made from the player's own copy of Mortal Kombat Gold, when it is wanted: other colours for a model, a name put together
 * from the letters of others, a portrait, the steel of a fork.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_GOLD_OURS_H
#define OMK4_GOLD_OURS_H

#include "omk4_gold.h"

#ifdef __cplusplus
extern "C" {
#endif

/* As omk4_gold_model_read, but a name may go on with a colon and other colours, such as "SE_GEO:CHARCOAL", or be one of ours:
 *   OURS_LAD  portraits as LADDER_G has them: Smoke in his four colours, Cyber Sub-Zero in two, human Smoke in two, and Meat. After these
 *             come the left halves of all of them, and the right ones
 *   OURS_NAM  names for under the bars: Smoke's, Cyber Sub-Zero's
 *   OURS_MEA  Meat before a match of two, as the files that begin with VS have the others
 *   OURS_FOR  cyborg Smoke's fork, a piece of its rope that is as long as one of the game's units, and the coiled rope in several lengths
 *   OURS_BOM  Cyber Sub-Zero's bomb
 * The bodies of the cyborgs, in whichever colours, have more meshes than on the disc: the two plates on the chest and what is behind them. The
 * first has them a little open, and the last all the way. */
bool omk4_gold_ours_read(Omk4GoldDisc *disc, const char *name, Omk4GoldModel *model);
enum { OMK4_OURS_MEAT = 8, OMK4_OURS_PORTRAITS };
enum { OMK4_OURS_COILS = 14 };                     /* the first is one step long, the second two, and so on */
#define OMK4_OURS_COIL_STEP 0.5f
enum { OMK4_OURS_PLATES = 38, OMK4_OURS_PLATES_STEPS = 16 };                              /* the number of the first one, and how many there are */
#define OMK4_OURS_BARREL(open) 0, -0.174f, -0.146f - 0.08f * (open)                       /* the place of its end, if the plates are 0 to 1 open */

/* Four sounds with these numbers: "Smoke", "Smoke wins", "Cyber Sub-Zero" and "Cyber Sub-Zero wins". */
enum { OMK4_OURS_FIRST_SOUND = 2100, OMK4_OURS_SOUNDS = 4 };
bool omk4_gold_ours_speech(Omk4GoldDisc *disc, Omk4GoldSound *give, void *user);

/* So many texels wide are the names. */
enum { OMK4_OURS_SMOKE_WIDE = 48, OMK4_OURS_CYBER_WIDE = 120 };

#ifdef __cplusplus
}
#endif

#endif /* OMK4_GOLD_OURS_H */
