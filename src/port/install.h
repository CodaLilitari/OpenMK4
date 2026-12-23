/* Putting the port in MK4.EXE's place. For the program that loads or hooks the game.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_INSTALL_H
#define OMK4_INSTALL_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* How many bytes of memory that can be executed the stubs need. */
size_t port_stubs_size(void);

/* Every call to a routine the port has goes to the port from now on. The game's code has to be open for writing. */
void port_install(void *stubs);

#ifdef __cplusplus
}
#endif
#endif
