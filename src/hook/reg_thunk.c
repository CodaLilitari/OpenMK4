#include "reg_thunk.h"

#include <string.h>

/* Naked x86 bridge that invokes a register-argument trampoline with the exact
 * GPR + EFLAGS state in *ctx and captures all returned GPRs + EFLAGS back
 * into *ctx. */
#pragma warning(push)
#pragma warning(disable: 4100) /* naked asm accesses params via [ebp+...] */
__declspec(naked) void __cdecl omk4_reg_call_trampoline(
    void *trampoline,
    struct omk4_reg_ctx *ctx,
    uint32_t stack_arg_count)
{
    __asm {
        push ebp
        mov  ebp, esp
        push ebx
        push esi
        push edi
        sub  esp, 4                     /* [ebp - 0x10] = saved_esp */
        mov  [ebp - 0x10], esp

        /* Copy stack_arg_count dwords from caller stack (ctx->esp_orig + 4). */
        mov  ecx, [ebp + 0x10]          /* stack_arg_count */
        test ecx, ecx
        jz   copy_done
        mov  esi, [ebp + 0x0C]          /* ctx */
        mov  esi, [esi + 0x0C]          /* ctx->esp_orig */
        lea  esi, [esi + ecx * 4]       /* &arg[stack_arg_count - 1] */
    copy_loop:
        push dword ptr [esi]
        sub  esi, 4
        dec  ecx
        jnz  copy_loop
    copy_done:

        /* Load flags and all 6 general-purpose registers from *ctx. */
        mov  eax, [ebp + 0x0C]
        push dword ptr [eax + 0x20]     /* ctx->eflags */
        popfd
        mov  edi, [eax + 0x00]
        mov  esi, [eax + 0x04]
        mov  ebx, [eax + 0x10]
        mov  edx, [eax + 0x14]
        mov  ecx, [eax + 0x18]
        mov  eax, [eax + 0x1C]

        call dword ptr [ebp + 0x08]     /* invoke trampoline */

        /* Capture returned registers & flags back into *ctx cleanly. */
        pushfd
        push eax
        mov  eax, [ebp + 0x0C]
        mov  [eax + 0x00], edi
        mov  [eax + 0x04], esi
        mov  [eax + 0x10], ebx
        mov  [eax + 0x14], edx
        mov  [eax + 0x18], ecx
        pop  dword ptr [eax + 0x1C]     /* returned eax */
        pop  dword ptr [eax + 0x20]     /* returned eflags */

        /* Restore ESP regardless of whether callee cleaned stack args. */
        mov  esp, [ebp - 0x10]
        add  esp, 4
        pop  edi
        pop  esi
        pop  ebx
        pop  ebp
        ret
    }
}
#pragma warning(pop)

int omk4_reg_ctx_gpr_equal(const struct omk4_reg_ctx *a, const struct omk4_reg_ctx *b)
{
    if (!a || !b)
        return 0;
    return a->eax == b->eax &&
           a->ecx == b->ecx &&
           a->edx == b->edx &&
           a->ebx == b->ebx &&
           a->esi == b->esi &&
           a->edi == b->edi;
}

int omk4_reg_verify_prologue(const uint8_t *code, size_t stolen_len,
                             const uint8_t *expected, size_t expected_len)
{
    if (!code || !expected || stolen_len < 5u || expected_len == 0u ||
        expected_len > stolen_len) {
        return 0;
    }
    return memcmp(code, expected, expected_len) == 0 ? 1 : 0;
}
