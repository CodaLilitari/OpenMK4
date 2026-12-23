/* Puts the port's routines in the place of MK4.EXE's own: a jump at the address of each, to a stub that hands on what it
 * was called with.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#include "install.h"

#include "port.h"

/* A routine finds its caller's address on the stack, and its arguments behind that. The stub puts eax in that place, so
 * the stack itself is the `call` that a PORT body gets:
 *
 *     pop edx; push eax; mov eax, esp; push edx; push eax; call BODY; pop ecx; pop edx; pop eax; push edx; ret
 */
static const uint8_t before[] = {0x5A, 0x50, 0x89, 0xE0, 0x52, 0x50, 0xE8}, after[] = {0x59, 0x5A, 0x58, 0x52, 0xC3};
enum { STUB = 16 };
static_assert(sizeof before + 4 + sizeof after == STUB);
static_assert(offsetof(call, argument) == 4);

static uint8_t *put_distance(uint8_t *at, uint32_t target) {       /* as the processor counts it: from behind the number */
    uint32_t distance = target - ((uint32_t)(uintptr_t)at + 4);
    memcpy(at, &distance, 4);
    return at + 4;
}

size_t port_stubs_size(void) {
    size_t routines = 0;
    for (const replacement *r = replacement::first; r; r = r->next) routines++;
    return routines * STUB;
}

void port_install(void *stubs) {
    uint8_t *at = (uint8_t *)stubs;
    for (const replacement *r = replacement::first; r; r = r->next) {
        uint8_t *routine = (uint8_t *)(uintptr_t)r->address;
        *routine = 0xE9;                           /* jump */
        put_distance(routine + 1, (uint32_t)(uintptr_t)at);
        memcpy(at, before, sizeof before);
        at = put_distance(at + sizeof before, (uint32_t)(uintptr_t)r->body);
        memcpy(at, after, sizeof after);
        at += sizeof after;
    }
}
