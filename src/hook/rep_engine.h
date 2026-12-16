/* Phase 2 core math, PRNG, timing & key engine / fight-state-machine
 * replacements for 1998 CD MK4.EXE (SHA-256 45791cdf...40f5, base 0x00400000).
 *
 * Includes BOTH standard __cdecl / VM-register replacements AND live
 * MSVC x86 naked register-argument thunk hooks (reg_thunk.{h,c}) across
 * hot combat/fight-state-machine functions.
 *
 * 32 functions replaced in this module:
 *   [Math / Fixed / Trig / 3D Matrix]
 *     1. FixedMul16             (0x00404AF0)
 *     2. ExtractBitsToVec3      (0x00407C00) [naked reg_thunk]
 *     3. Trig_Cos_Fixed         (0x0041F1F0, CSV: RandSarMod0xFFFSub400)
 *     4. Trig_Sin_Fixed         (0x0041F230, CSV: RandSarMod0xFFF)
 *     5. IdentityMatrix         (0x00424B60) [naked reg_thunk]
 *     6. TripleSubVec3          (0x004250E0) [naked reg_thunk]
 *     7. TripleAddVec3          (0x00425120) [naked reg_thunk]
 *     8. FixedDiv16             (0x004AB230)
 *     9. IntDiv_Globals         (0x004AB290)
 *    10. FixedRecip32_Globals   (0x004AB2B0)
 *    11. FpuSqrtMul             (0x004AB2E0)
 *    12. Mat3x3VecMul6Bit       (0x004B2A90)
 *    13. Mat3x3VecMul           (0x004B2B30)
 *    14. BuildRotMatrix_OrderC  (0x004B2BC0)
 *    15. BuildRotMatrix_OrderA  (0x004B2D00)
 *    16. BuildRotMatrix_OrderB  (0x004B2E40)
 *    17. MatrixScale3x3Q12      (0x004B2F90)
 *    18. MatrixTranspose3x3     (0x004B3030)
 *    19. MatrixTransform3x3Q12  (0x004B3080)
 *    20. Min3_Globals           (0x004B3270)
 *    21. Max3_Globals           (0x004B3290)
 *   [PRNG & Microsecond Timing]
 *    22. Timer_Init             (0x004C3180)
 *    23. Timer_Shutdown         (0x004C3200)
 *    24. QueryMicroTimer        (0x004C3220)
 *    25. Crt_rand               (0x004C51A0, E8 reloc)
 *   [Engine / Fight State Machine / Renderer]
 *    26. NodeUnlink             (0x0041F710)
 *    27. OrListLoop             (0x0041FCC0)
 *    28. ZeroTriple             (0x00421C10) [naked reg_thunk]
 *    29. ClampP1HealthRun       (0x00422690, CSV: ClampTwoToMax_004226a0) [naked reg_thunk]
 *    30. ClampP2HealthRun       (0x004226D0, CSV: ClampTwoToMax_004226e0) [naked reg_thunk]
 *    31. FightFrameStep         (0x0045C5B0)
 *    32. Renderer_SetReqMode    (0x004B3540, CSV: Helper_GSM_PlayMusic)
 */
#ifndef OMK4_REP_ENGINE_H
#define OMK4_REP_ENGINE_H

#include <stdint.h>

/* ---- Portable, OS-free C cores (tested offline in test_harness.exe) ---- */

int32_t omk4_core_fixed_mul16(int32_t a, int32_t b);
int32_t omk4_core_fixed_div16(int32_t num, int32_t den);
int32_t omk4_core_int_div(int32_t num, int32_t den);
int32_t omk4_core_fixed_recip32(int32_t x);
int32_t omk4_core_fpu_sqrt_mul(int32_t x);

int32_t omk4_core_trig_lookup(int32_t angle_q16, int subtract_quarter,
                              const int32_t sin_table[4096], int32_t *idx_out);
void    omk4_core_extract_bits_to_vec3(uint32_t packed, int32_t out_vec[3],
                                       int32_t *reg_f0_out, int32_t *reg_ec_out);
void    omk4_core_identity_matrix_q16(int32_t out_mat[9]);
void    omk4_core_triple_sub_vec3(int32_t dst[3], const int32_t a[3], const int32_t b[3]);
void    omk4_core_triple_add_vec3(int32_t dst[3], const int32_t a[3], const int32_t b[3]);

void    omk4_core_mat3x3_vec_mul6(const int16_t mat[9], const int32_t in_v[3], int32_t out_v[3]);
void    omk4_core_mat3x3_vec_mul(const int16_t mat[9], const int32_t in_v[3], int32_t out_v[3]);
void    omk4_core_build_rot_matrix_order_c(const int16_t angles[3], const int32_t tbl[4096], int16_t out[9]);
void    omk4_core_build_rot_matrix_order_a(const int16_t angles[3], const int32_t tbl[4096], int16_t out[9]);
void    omk4_core_build_rot_matrix_order_b(const int16_t angles[3], const int32_t tbl[4096], int16_t out[9]);
void    omk4_core_matrix_scale_q12(int16_t mat[9], const int32_t scale[3]);
void    omk4_core_matrix_transpose_3x3(const int16_t src[9], int16_t dst[9]);
void    omk4_core_matrix_mul_3x3_q12(const int16_t lhs[9], const int16_t rhs[9], int16_t dst[9]);

int32_t omk4_core_min3(int32_t a, int32_t b, int32_t c);
int32_t omk4_core_max3(int32_t a, int32_t b, int32_t c);
int32_t omk4_core_crt_rand_step(uint32_t *seed_inout);
int32_t omk4_core_query_micro_timer_qpc(int64_t now_qpc, int64_t start_qpc, double us_per_tick);

int32_t omk4_core_clamp_pair_max10000(int32_t *first, int32_t *second);
int32_t omk4_core_renderer_set_req_mode(int32_t req_mode, int32_t *req_out, int32_t cur_mode);

/* Install all 32 Math/PRNG/Timing/Engine/Fight detours. */
void omk4_install_engine_replacements(void);

#endif
