/* OpenMK4's port: the game's own code, rewritten one routine at a time.
 *
 * Mortal Kombat 4 for PC was translated from the arcade's assembly and still works its way. Values pass from routine to
 * routine in the arcade CPU's registers, which are words at fixed addresses, and a pointer to one of its structures is
 * the arcade's: an address counted in 32-bit words. While part of the game is still MK4.EXE's own code, ours works on
 * the same memory, so either kind of routine can call the other. docs/port.md has the whole method.
 *
 * SPDX-License-Identifier: Apache-2.0 (with the project's AI Attribution Addendum)
 */
#ifndef OMK4_PORT_H
#define OMK4_PORT_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* ---- numbers -------------------------------------------------------------------------------------- */

/* A number with 16 bits before the point and 16 behind it. The original cuts its constants off, shifts its products
 * down and never rounds, and so does this. Nothing turns into one by itself: 0.2_f is a constant, fixed_of(3) a whole
 * number. */
struct fixed { int32_t bits; };
constexpr fixed operator""_f(long double number) { return {(int32_t)(number * 65536.0L)}; }
constexpr fixed fixed_of(int32_t whole) { return {(int32_t)((uint32_t)whole << 16)}; }
static inline int32_t fixed_whole(fixed a) { return a.bits >> 16; }
static inline fixed operator*(fixed a, fixed b) { return {(int32_t)(((int64_t)a.bits * b.bits) >> 16)}; }
/* Where a factor is known, the 1998 compiler sometimes made shifts and sums of the product, and those have only 32 bits:
 * from a certain size on the result is wrong, and has to be. The factor is times 65,536. */
static inline fixed times_constant(fixed a, int32_t factor) { return {(int32_t)((uint32_t)a.bits * (uint32_t)factor) >> 16}; }
/* Divided by 2, and that goes towards 0. */
static inline fixed halved(fixed a) { return {a.bits / 2}; }
static inline fixed operator/(fixed a, int32_t by) { return {a.bits / by}; }               /* the same with other numbers */
static inline fixed operator+(fixed a, fixed b) { return {(int32_t)((uint32_t)a.bits + (uint32_t)b.bits)}; }
static inline fixed operator-(fixed a, fixed b) { return {(int32_t)((uint32_t)a.bits - (uint32_t)b.bits)}; }
constexpr fixed operator-(fixed a) { return {(int32_t)(0u - (uint32_t)a.bits)}; }
static inline fixed &operator+=(fixed &a, fixed b) { return a = a + b; }
static inline fixed &operator-=(fixed &a, fixed b) { return a = a - b; }
static inline fixed &operator*=(fixed &a, fixed b) { return a = a * b; }
static inline bool operator<(fixed a, fixed b) { return a.bits < b.bits; }
static inline bool operator>(fixed a, fixed b) { return a.bits > b.bits; }
static inline bool operator<=(fixed a, fixed b) { return a.bits <= b.bits; }
static inline bool operator>=(fixed a, fixed b) { return a.bits >= b.bits; }
static inline bool operator==(fixed a, fixed b) { return a.bits == b.bits; }
static inline bool operator!=(fixed a, fixed b) { return a.bits != b.bits; }

/* ---- the game's memory ------------------------------------------------------------------------- */

typedef uint32_t ref;                              /* a pointer the arcade way: address / 4 */
#define REF(address) ((ref)((int32_t)(address) >> 2))
#define ADDRESS(r)   ((r) << 2)
#ifdef OMK4_APART
/* In OpenMK4's engine nothing of MK4.EXE runs. The game's memory is a block, which begins with what the player's own MK4.EXE has
 * in its data, and an address is how far into the block something is. */
enum : uint32_t { MEMORY_BYTES = 0x01700000 };
extern uint8_t the_memory[MEMORY_BYTES];
#define PLACE(address) (the_memory + (uint32_t)(address))
static inline uint32_t address_of(const void *place) {             /* 0 for something of our own */
    size_t at = (size_t)((const uint8_t *)place - the_memory);
    return at < MEMORY_BYTES ? (uint32_t)at : 0;
}
#else
#define PLACE(address) ((uint8_t *)(uintptr_t)(uint32_t)(address))
static inline uint32_t address_of(const void *place) { return (uint32_t)(uintptr_t)place; }
#endif
#define VIEW(type, r) ((const type *)(const void *)PLACE(ADDRESS(r)))
#define EDIT(type, r) ((type *)(void *)PLACE(ADDRESS(r)))
#define GLOBAL(type, address) (*(type *)(void *)PLACE(address))

/* ---- the arcade CPU's registers ---------------------------------------------------------------- */

#define REGISTER(address) GLOBAL(uint32_t, address)
#define AR0 REGISTER(0x0053FFC4u)
#define AR1 REGISTER(0x0053FFC8u)
#define AR2 REGISTER(0x0053FFCCu)
#define AR3 REGISTER(0x0053FFD0u)
#define AR4 REGISTER(0x0053FFD4u)
#define AR5 REGISTER(0x0053FFD8u)
#define AR6 REGISTER(0x0053FFDCu)
#define AR7 REGISTER(0x0053FFE0u)                  /* the running process */
#define R0  REGISTER(0x0053FFECu)
#define R1  REGISTER(0x0053FFF0u)
#define R2  REGISTER(0x0053FFF4u)
#define R3  REGISTER(0x0053FFF8u)
#define R4  REGISTER(0x0053FFFCu)
#define R5  REGISTER(0x00540000u)
#define R6  REGISTER(0x00540004u)
#define R7  REGISTER(0x00540008u)
#define F0  GLOBAL(fixed, 0x0053FFECu)             /* the same registers holding a number with a fraction */
#define F1  GLOBAL(fixed, 0x0053FFF0u)
#define F2  GLOBAL(fixed, 0x0053FFF4u)
#define F3  GLOBAL(fixed, 0x0053FFF8u)
#define F4  GLOBAL(fixed, 0x0053FFFCu)
#define F5  GLOBAL(fixed, 0x00540000u)
#define F6  GLOBAL(fixed, 0x00540004u)
#define F7  GLOBAL(fixed, 0x00540008u)

#define IR0 REGISTER(0x00533DC8u)                  /* two for indexing */
#define IR1 REGISTER(0x00533DD0u)
#define SP  REGISTER(0x004D37ACu)                  /* top of the software stack, which grows upwards */
#define FLAGS REGISTER(0x0054000Cu)                /* of the last comparison or result */
#define TESTED REGISTER(0x00540014u)               /* what the last test of a bit gave */
#define MATCHES REGISTER(0x00540018u)              /* the last two were the same */
enum { CARRY = 1, ZERO = 4 };
static inline void set_flag(uint32_t flag, int on) { FLAGS = on ? FLAGS | flag : FLAGS & ~flag; }

/* All eight pointers, for a routine that puts them back when it is done. The original keeps them on the software stack. */
struct pointers { ref ar[8]; };
#define POINTERS GLOBAL(struct pointers, 0x0053FFC4u)

/* Set when the running process gives up the CPU. Every routine on the way out then returns at once. */
#define LEAVE REGISTER(0x0053FDECu)

static inline void stack_push(uint32_t value) {
    SP++;
    *EDIT(uint32_t, SP) = value;
}
static inline uint32_t stack_pop(void) {
    uint32_t value = *VIEW(uint32_t, SP);
    SP--;
    return value;
}

/* ---- standing in for one of MK4.EXE's routines ------------------------------------------------------ */

/* What it was called with on the PC's own stack, and what it gives back in eax. */
typedef struct { uint32_t result, argument[8]; } call;
static inline fixed number_in(uint32_t bits) { return {(int32_t)bits}; }

/* Calls one of the game's routines, wherever it lives by now. */
#ifdef OMK4_APART
void port_call(uint32_t routine);
void port_call_with(uint32_t routine, uint32_t argument);
#else
static inline void port_call(uint32_t routine) { ((void (*)(void))(uintptr_t)routine)(); }
static inline void port_call_with(uint32_t routine, uint32_t argument) { ((void (*)(uint32_t))(uintptr_t)routine)(argument); }
#endif
/* The last thing a routine does: the original jumps there. */
static inline void port_go_on(uint32_t routine) { port_call(routine); }

/* PORT(0041f290) { ... } stands at that address in the game. */
struct replacement {
    uint32_t address;
    void (*body)(call *c);
    const char *file;
    int line;
    const replacement *next;
    static inline const replacement *first = nullptr;
    replacement(uint32_t at, void (*with)(call *c), const char *in, int on) : address(at), body(with), file(in), line(on), next(first) { first = this; }
};
#define PORT(address) \
    static void port_body_##address(call *c); \
    static const replacement port_##address(0x##address##u, port_body_##address, __FILE__, __LINE__); \
    static void port_body_##address([[maybe_unused]] call *c)
#endif
