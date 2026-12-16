/* Clean MSVC x86 naked register-argument (__usercall / __fastcall) thunk
 * infrastructure for OpenMK4 Phase 2 hook-and-replace.
 *
 * Allows C replacements and shadow verifiers to safely hook MK4.EXE engine,
 * rasterizer, and fight-state-machine functions that pass or return arguments
 * in general-purpose x86 registers (eax, ecx, edx, ebx, esi, edi) and/or
 * combine register arguments with stack arguments.
 *
 * SAFETY RULE: NEVER install a detour whose stolen prologue contains an
 * internal branch target (e.g. DeobfuscateConfig @ 0x004ACFF0 -> +2 loop).
 * Always verify stolen prologue bytes with omk4_install_detour_checked().
 */
#ifndef OMK4_REG_THUNK_H
#define OMK4_REG_THUNK_H

#include <windows.h>
#include <stddef.h>
#include <stdint.h>

/* Exact stack image produced by PUSHFD followed by PUSHAD (low -> high).
 * esp_orig is adjusted by the entry thunk to equal the exact caller ESP
 * on entry (pointing to caller's return address; stack args start at +4). */
struct omk4_reg_ctx {
    uint32_t edi;
    uint32_t esi;
    uint32_t ebp;
    uint32_t esp_orig;
    uint32_t ebx;
    uint32_t edx;
    uint32_t ecx;
    uint32_t eax;
    uint32_t eflags;
};

/* Helper to read the i-th (0-based) 32-bit stack argument from a captured
 * register context (located at [ctx->esp_orig + 4 + 4*i]). */
static __inline uint32_t omk4_reg_stack_arg(const struct omk4_reg_ctx *ctx, uint32_t index)
{
    const uint32_t *sp = (const uint32_t *)(uintptr_t)ctx->esp_orig;
    return sp[1u + index];
}

typedef void (__cdecl *omk4_reg_handler_fn)(struct omk4_reg_ctx *ctx, void *trampoline);

/* Invoke a register-argument trampoline using the registers and flags in *ctx
 * (plus stack_arg_count dwords copied from ctx->esp_orig + 4), writing all
 * returned general-purpose registers (eax, ecx, edx, ebx, esi, edi) and
 * eflags back into *ctx. Safe for both caller-cleanup (ret) and callee-cleanup
 * (ret N) targets. */
void __cdecl omk4_reg_call_trampoline(void *trampoline,
                                      struct omk4_reg_ctx *ctx,
                                      uint32_t stack_arg_count);

/* Compare two register contexts across all 6 general-purpose value registers
 * (eax, ecx, edx, ebx, esi, edi). Returns 1 if identical, 0 if any differ. */
int omk4_reg_ctx_gpr_equal(const struct omk4_reg_ctx *a, const struct omk4_reg_ctx *b);

/* Check whether a function prologue matches an audited expected byte sequence
 * and does not start with an unsafe short loop-back target (host-testable). */
int omk4_reg_verify_prologue(const uint8_t *code, size_t stolen_len,
                             const uint8_t *expected, size_t expected_len);

/* Define a naked x86 entry thunk for a register-argument function returning
 * with plain `ret` (caller cleans any stack args). */
#define OMK4_DEFINE_REG_THUNK(thunk_name, handler_fn, tramp_var) \
    static __declspec(naked) void thunk_name(void)               \
    {                                                            \
        __asm { pushfd }                                         \
        __asm { pushad }                                         \
        __asm { add dword ptr [esp + 0x0C], 4 }                  \
        __asm { mov eax, esp }                                   \
        __asm { push dword ptr [tramp_var] }                     \
        __asm { push eax }                                       \
        __asm { call handler_fn }                                \
        __asm { add esp, 8 }                                     \
        __asm { popad }                                          \
        __asm { popfd }                                          \
        __asm { ret }                                            \
    }

/* Define a naked x86 entry thunk for a register-argument function returning
 * with `ret pop_bytes` (callee-cleanup, e.g. __fastcall with 3+ arguments). */
#define OMK4_DEFINE_REG_THUNK_POP(thunk_name, handler_fn, tramp_var, pop_bytes) \
    static __declspec(naked) void thunk_name(void)                              \
    {                                                                           \
        __asm { pushfd }                                                        \
        __asm { pushad }                                                        \
        __asm { add dword ptr [esp + 0x0C], 4 }                                 \
        __asm { mov eax, esp }                                                  \
        __asm { push dword ptr [tramp_var] }                                    \
        __asm { push eax }                                                      \
        __asm { call handler_fn }                                               \
        __asm { add esp, 8 }                                                    \
        __asm { popad }                                                         \
        __asm { popfd }                                                         \
        __asm { ret pop_bytes }                                                 \
    }

#endif
