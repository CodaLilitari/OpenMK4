#include "rep_engine.h"
#include "hook.h"
#include "reg_thunk.h"
#include "replacements.h"

#include <math.h>
#include <mmsystem.h>
#include <string.h>

/* CD build (45791cdf...40f5) verified Math / PRNG / Timing / Engine VAs. */
#define OMK4_CD_FIXED_MUL16_VA          0x00404AF0u
#define OMK4_CD_EXTRACT_BITS_VEC3_VA    0x00407C00u
#define OMK4_CD_TRIG_COS_FIXED_VA       0x0041F1F0u
#define OMK4_CD_TRIG_SIN_FIXED_VA       0x0041F230u
#define OMK4_CD_NODE_UNLINK_VA          0x0041F710u
#define OMK4_CD_OR_LIST_LOOP_VA         0x0041FCC0u
#define OMK4_CD_ZERO_TRIPLE_VA          0x00421C10u
#define OMK4_CD_CLAMP_P1_HR_VA          0x00422690u
#define OMK4_CD_CLAMP_P2_HR_VA          0x004226D0u
#define OMK4_CD_IDENTITY_MATRIX_VA      0x00424B60u
#define OMK4_CD_TRIPLE_SUB_VEC3_VA      0x004250E0u
#define OMK4_CD_TRIPLE_ADD_VEC3_VA      0x00425120u
#define OMK4_CD_FIGHT_FRAME_STEP_VA     0x0045C5B0u
#define OMK4_CD_FIGHT_FRAME_INNER_VA    0x0045C6B0u
#define OMK4_CD_FIXED_DIV16_VA          0x004AB230u
#define OMK4_CD_INT_DIV_GLOBALS_VA      0x004AB290u
#define OMK4_CD_FIXED_RECIP32_VA        0x004AB2B0u
#define OMK4_CD_FPU_SQRT_MUL_VA         0x004AB2E0u
#define OMK4_CD_MAT3X3_VEC_MUL6_VA      0x004B2A90u
#define OMK4_CD_MAT3X3_VEC_MUL_VA       0x004B2B30u
#define OMK4_CD_BUILD_ROT_ORDER_C_VA    0x004B2BC0u
#define OMK4_CD_BUILD_ROT_ORDER_A_VA    0x004B2D00u
#define OMK4_CD_BUILD_ROT_ORDER_B_VA    0x004B2E40u
#define OMK4_CD_MATRIX_SCALE_Q12_VA     0x004B2F90u
#define OMK4_CD_MATRIX_TRANSPOSE_VA     0x004B3030u
#define OMK4_CD_MATRIX_TRANSFORM_Q12_VA 0x004B3080u
#define OMK4_CD_MIN3_GLOBALS_VA         0x004B3270u
#define OMK4_CD_MAX3_GLOBALS_VA         0x004B3290u
#define OMK4_CD_RENDERER_SET_REQ_VA     0x004B3540u
#define OMK4_CD_TIMER_INIT_VA           0x004C3180u
#define OMK4_CD_TIMER_SHUTDOWN_VA       0x004C3200u
#define OMK4_CD_QUERY_MICRO_TIMER_VA    0x004C3220u
#define OMK4_CD_CRT_RAND_VA             0x004C51A0u
#define OMK4_CD_CRT_GETPTD_VA           0x004C9250u

/* CD build VM-register, scene, fight, renderer, and timer globals. */
#define OMK4_VA_VM_R_C4                 0x0053FFC4u
#define OMK4_VA_VM_R_C8                 0x0053FFC8u
#define OMK4_VA_VM_R_CC                 0x0053FFCCu
#define OMK4_VA_VM_R_D0                 0x0053FFD0u
#define OMK4_VA_VM_R_DC                 0x0053FFDCu
#define OMK4_VA_VM_R_EC                 0x0053FFECu
#define OMK4_VA_VM_R_F0                 0x0053FFF0u
#define OMK4_VA_VM_R_F4                 0x0053FFF4u
#define OMK4_VA_PAUSE_FLAG              0x0053FDECu

#define OMK4_VA_NODE_HEAD               0x00528ABCu
#define OMK4_VA_NODE_POOL_NEXT0         0x0053C3CCu /* node[0] + 0xE4 */
#define OMK4_VA_NODE_POOL_END           0x0053FDCCu /* 64 * 0xE8 bytes */
#define OMK4_VA_NODE_ACTIVE_COUNT       0x0053FDE4u

#define OMK4_VA_ZERO_TRIPLE_A           0x0053FD68u
#define OMK4_VA_ZERO_TRIPLE_B           0x0053FD6Cu

#define OMK4_VA_P1_HEALTH               0x0053865Cu
#define OMK4_VA_P1_RUN                  0x005382A8u
#define OMK4_VA_P2_HEALTH               0x00535EACu
#define OMK4_VA_P2_RUN                  0x0053C2C8u

#define OMK4_VA_SIN_TABLE               0x007AE080u /* int32_t[4096] */
#define OMK4_VA_CUR_MATRIX_Q12          0x007AD870u /* int16_t[9] */
#define OMK4_VA_MINMAX_A                0x007AD864u
#define OMK4_VA_MINMAX_B                0x007AD868u
#define OMK4_VA_MINMAX_C                0x007AD86Cu

#define OMK4_VA_RENDERER_REQ_MODE       0x004F2B20u
#define OMK4_VA_RENDERER_CUR_MODE       0x004F2B24u

#define OMK4_VA_TIMER_INIT_FLAG         0x00F9CED0u
#define OMK4_VA_TIMER_US_PER_TICK       0x00F9CED8u /* double */
#define OMK4_VA_TIMER_START_QPC         0x00F9CEE0u /* int64_t */

#define OMK4_CD_IAT_TIMEGETTIME_VA      0x004D0240u
#define OMK4_CD_IAT_TIMEBEGINPERIOD_VA  0x004D0220u
#define OMK4_CD_IAT_TIMEENDPERIOD_VA    0x004D021Cu

/* ---- Portable, OS-free C cores ------------------------------------------- */

int32_t omk4_core_fixed_mul16(int32_t a, int32_t b)
{
    return (int32_t)(((int64_t)a * (int64_t)b) >> 16);
}

int32_t omk4_core_fixed_div16(int32_t num, int32_t den)
{
    if (den == 0)
        return 0;
    if (num >= -32768 && num < 32768)
        return (int32_t)((num << 16) / den);
    return (int32_t)((((int64_t)num) << 16) / (int64_t)den);
}

int32_t omk4_core_int_div(int32_t num, int32_t den)
{
    if (den == 0)
        return 0;
    return num / den;
}

int32_t omk4_core_fixed_recip32(int32_t x)
{
    if (x == 0)
        return 0;
    return (int32_t)((1LL << 32) / (int64_t)x);
}

int32_t omk4_core_fpu_sqrt_mul(int32_t x)
{
    if (x <= 0)
        return x;
    return (int32_t)(sqrt((double)x * (1.0 / 65536.0)) * 65536.0);
}

int32_t omk4_core_trig_lookup(int32_t angle_q16, int subtract_quarter,
                              const int32_t sin_table[4096], int32_t *idx_out)
{
    int32_t prod = omk4_core_fixed_mul16(0x028BE602, angle_q16);
    int32_t idx = prod >> 16;
    if (subtract_quarter)
        idx -= 0x400;
    idx &= 0xFFF;
    if (idx_out)
        *idx_out = idx;
    return sin_table[idx] >> 12;
}

void omk4_core_extract_bits_to_vec3(uint32_t packed, int32_t out_vec[3],
                                    int32_t *reg_f0_out, int32_t *reg_ec_out)
{
    int32_t x = (int32_t)((packed & 0x7FFu) << 1);
    int32_t y = (int32_t)(((packed >> 11) & 0x7FFu) << 1);
    int32_t z = (int32_t)((packed >> 22) << 2);
    out_vec[0] = x;
    out_vec[1] = y;
    out_vec[2] = z;
    if (reg_f0_out)
        *reg_f0_out = y;
    if (reg_ec_out)
        *reg_ec_out = z;
}

void omk4_core_identity_matrix_q16(int32_t out_mat[9])
{
    out_mat[0] = 0x10000; out_mat[1] = 0;       out_mat[2] = 0;
    out_mat[3] = 0;       out_mat[4] = 0x10000; out_mat[5] = 0;
    out_mat[6] = 0;       out_mat[7] = 0;       out_mat[8] = 0x10000;
}

void omk4_core_triple_sub_vec3(int32_t dst[3], const int32_t a[3], const int32_t b[3])
{
    int32_t x = a[0] - b[0];
    int32_t y = a[1] - b[1];
    int32_t z = a[2] - b[2];
    dst[0] = x;
    dst[1] = y;
    dst[2] = z;
}

void omk4_core_triple_add_vec3(int32_t dst[3], const int32_t a[3], const int32_t b[3])
{
    int32_t x = a[0] + b[0];
    int32_t y = a[1] + b[1];
    int32_t z = a[2] + b[2];
    dst[0] = x;
    dst[1] = y;
    dst[2] = z;
}

void omk4_core_mat3x3_vec_mul6(const int16_t mat[9], const int32_t in_v[3], int32_t out_v[3])
{
    int32_t x = in_v[0] >> 6;
    int32_t y = in_v[1] >> 6;
    int32_t z = in_v[2] >> 6;
    out_v[0] = (mat[0] * x + mat[1] * y + mat[2] * z) >> 6;
    out_v[1] = (mat[3] * x + mat[4] * y + mat[5] * z) >> 6;
    out_v[2] = (mat[6] * x + mat[7] * y + mat[8] * z) >> 6;
}

void omk4_core_mat3x3_vec_mul(const int16_t mat[9], const int32_t in_v[3], int32_t out_v[3])
{
    int32_t x = in_v[0];
    int32_t y = in_v[1];
    int32_t z = in_v[2];
    out_v[0] = (mat[0] * x + mat[1] * y + mat[2] * z) >> 12;
    out_v[1] = (mat[3] * x + mat[4] * y + mat[5] * z) >> 12;
    out_v[2] = (mat[6] * x + mat[7] * y + mat[8] * z) >> 12;
}

void omk4_core_build_rot_matrix_order_c(const int16_t angles[3],
                                        const int32_t tbl[4096], int16_t out[9])
{
    int32_t ax = angles[0], ay = angles[1], az = angles[2];
    int32_t s0 = tbl[(ax - 0x400) & 0xFFF] >> 16;
    int32_t c0 = tbl[ax & 0xFFF] >> 16;
    int32_t s1 = tbl[(ay - 0x400) & 0xFFF] >> 16;
    int32_t c1 = tbl[ay & 0xFFF] >> 16;
    int32_t s2 = tbl[(az - 0x400) & 0xFFF] >> 16;
    int32_t c2 = tbl[az & 0xFFF] >> 16;
    int32_t t1 = (int16_t)((s1 * s0) >> 12);
    int32_t t2 = (int16_t)((-(s1 * c0)) >> 12);

    out[0] = (int16_t)((c2 * c1) >> 12);
    out[1] = (int16_t)((-(s2 * c1)) >> 12);
    out[2] = (int16_t)s1;
    out[3] = (int16_t)((c2 * t1 + s2 * c0) >> 12);
    out[4] = (int16_t)((c2 * c0 - s2 * t1) >> 12);
    out[5] = (int16_t)((-(s0 * c1)) >> 12);
    out[6] = (int16_t)((c2 * t2 + s2 * s0) >> 12);
    out[7] = (int16_t)((s0 * c2 - s2 * t2) >> 12);
    out[8] = (int16_t)((c1 * c0) >> 12);
}

void omk4_core_build_rot_matrix_order_a(const int16_t angles[3],
                                        const int32_t tbl[4096], int16_t out[9])
{
    int32_t ax = angles[0], ay = angles[1], az = angles[2];
    int32_t s0 = tbl[(ax - 0x400) & 0xFFF] >> 16;
    int32_t c0 = tbl[ax & 0xFFF] >> 16;
    int32_t s1 = tbl[(ay - 0x400) & 0xFFF] >> 16;
    int32_t c1 = tbl[ay & 0xFFF] >> 16;
    int32_t s2 = tbl[(az - 0x400) & 0xFFF] >> 16;
    int32_t c2 = tbl[az & 0xFFF] >> 16;
    int32_t t1 = (int16_t)((s1 * s0) >> 12);
    int32_t t2 = (int16_t)((s0 * c1) >> 12);

    out[0] = (int16_t)((s2 * t1 + c2 * c1) >> 12);
    out[1] = (int16_t)((c2 * t1 - s2 * c1) >> 12);
    out[2] = (int16_t)((s1 * c0) >> 12);
    out[3] = (int16_t)((s2 * c0) >> 12);
    out[4] = (int16_t)((c2 * c0) >> 12);
    out[5] = (int16_t)(-s0);
    out[6] = (int16_t)((s2 * t2 - s1 * c2) >> 12);
    out[7] = (int16_t)((c2 * t2 + s2 * s1) >> 12);
    out[8] = (int16_t)((c1 * c0) >> 12);
}

void omk4_core_build_rot_matrix_order_b(const int16_t angles[3],
                                        const int32_t tbl[4096], int16_t out[9])
{
    int32_t ax = angles[0], ay = angles[1], az = angles[2];
    int32_t s0 = tbl[(ax - 0x400) & 0xFFF] >> 16;
    int32_t c0 = tbl[ax & 0xFFF] >> 16;
    int32_t s1 = tbl[(ay - 0x400) & 0xFFF] >> 16;
    int32_t c1 = tbl[ay & 0xFFF] >> 16;
    int32_t s2 = tbl[(az - 0x400) & 0xFFF] >> 16;
    int32_t c2 = tbl[az & 0xFFF] >> 16;
    int32_t t1 = (int16_t)((s1 * c2) >> 12);
    int32_t t2 = (int16_t)((s2 * s1) >> 12);

    out[0] = (int16_t)((c2 * c1) >> 12);
    out[1] = (int16_t)((s0 * t1 - s2 * c0) >> 12);
    out[2] = (int16_t)((c0 * t1 + s2 * s0) >> 12);
    out[3] = (int16_t)((s2 * c1) >> 12);
    out[4] = (int16_t)((s0 * t2 + c2 * c0) >> 12);
    out[5] = (int16_t)((c0 * t2 - s0 * c2) >> 12);
    out[6] = (int16_t)(-s1);
    out[7] = (int16_t)((s0 * c1) >> 12);
    out[8] = (int16_t)((c1 * c0) >> 12);
}

void omk4_core_matrix_scale_q12(int16_t mat[9], const int32_t scale[3])
{
    int i;
    for (i = 0; i < 9; i++)
        mat[i] = (int16_t)(((int32_t)mat[i] * scale[i % 3]) >> 12);
}

void omk4_core_matrix_transpose_3x3(const int16_t src[9], int16_t dst[9])
{
    int16_t tmp[9];
    tmp[0] = src[0]; tmp[1] = src[3]; tmp[2] = src[6];
    tmp[3] = src[1]; tmp[4] = src[4]; tmp[5] = src[7];
    tmp[6] = src[2]; tmp[7] = src[5]; tmp[8] = src[8];
    memcpy(dst, tmp, sizeof(tmp));
}

void omk4_core_matrix_mul_3x3_q12(const int16_t lhs[9], const int16_t rhs[9], int16_t dst[9])
{
    int16_t tmp[9];
    int r, c;
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) {
            int32_t sum = (int32_t)lhs[r * 3 + 0] * (int32_t)rhs[0 * 3 + c] +
                          (int32_t)lhs[r * 3 + 1] * (int32_t)rhs[1 * 3 + c] +
                          (int32_t)lhs[r * 3 + 2] * (int32_t)rhs[2 * 3 + c];
            tmp[r * 3 + c] = (int16_t)(sum >> 12);
        }
    }
    memcpy(dst, tmp, sizeof(tmp));
}

int32_t omk4_core_min3(int32_t a, int32_t b, int32_t c)
{
    int32_t m = (b < a) ? b : a;
    return (c < m) ? c : m;
}

int32_t omk4_core_max3(int32_t a, int32_t b, int32_t c)
{
    int32_t m = (b > a) ? b : a;
    return (c > m) ? c : m;
}

int32_t omk4_core_crt_rand_step(uint32_t *seed_inout)
{
    uint32_t next = (*seed_inout) * 214013u + 2531011u;
    *seed_inout = next;
    return (int32_t)((next >> 16) & 0x7FFFu);
}

int32_t omk4_core_query_micro_timer_qpc(int64_t now_qpc, int64_t start_qpc, double us_per_tick)
{
    double elapsed_us = (double)(now_qpc - start_qpc) * us_per_tick;
    return (int32_t)fmod(elapsed_us, 2147483648.0);
}

int32_t omk4_core_clamp_pair_max10000(int32_t *first, int32_t *second)
{
    if (*first > 0x10000)
        *first = 0x10000;
    if (*second > 0x10000)
        *second = 0x10000;
    return *second;
}

int32_t omk4_core_renderer_set_req_mode(int32_t req_mode, int32_t *req_out, int32_t cur_mode)
{
    *req_out = (req_mode >= 1 && req_mode <= 4) ? req_mode : 4;
    return cur_mode;
}

/* ---- Live hook adapters, naked reg_thunk handlers & shadow verifiers ----- */

typedef int32_t (__cdecl *FixedMul16_fn)(int32_t, int32_t);
typedef void    (__cdecl *Void_fn)(void);
typedef void    (__cdecl *NodeUnlink_fn)(void *);
typedef void    (__cdecl *OrListLoop_fn)(const uint32_t *);
typedef void    (__cdecl *MatVec_fn)(const int32_t *, int32_t *);
typedef void    (__cdecl *RotMat_fn)(const int16_t *, int16_t *);
typedef void    (__cdecl *MatScale_fn)(int16_t *, const int32_t *);
typedef void    (__cdecl *MatXform_fn)(const int16_t *, int16_t *);
typedef int32_t (__cdecl *Int32Void_fn)(void);
typedef int32_t (__cdecl *Int32Int32_fn)(int32_t);
typedef uint8_t *(__cdecl *GetPtd_fn)(void);
typedef MMRESULT (WINAPI *TimePeriod_fn)(UINT);
typedef DWORD    (WINAPI *TimeGetTime_fn)(void);

static FixedMul16_fn g_orig_FixedMul16;
static void         *g_tramp_ExtractBitsToVec3;
static Void_fn       g_orig_Trig_Cos_Fixed;
static Void_fn       g_orig_Trig_Sin_Fixed;
static NodeUnlink_fn g_orig_NodeUnlink;
static OrListLoop_fn g_orig_OrListLoop;
static void         *g_tramp_ZeroTriple;
static void         *g_tramp_ClampP1HealthRun;
static void         *g_tramp_ClampP2HealthRun;
static void         *g_tramp_IdentityMatrix;
static void         *g_tramp_TripleSubVec3;
static void         *g_tramp_TripleAddVec3;
static Void_fn       g_orig_FightFrameStep;
static Void_fn       g_orig_FixedDiv16;
static Void_fn       g_orig_IntDiv_Globals;
static Void_fn       g_orig_FixedRecip32;
static Void_fn       g_orig_FpuSqrtMul;
static MatVec_fn     g_orig_Mat3x3VecMul6Bit;
static MatVec_fn     g_orig_Mat3x3VecMul;
static RotMat_fn     g_orig_BuildRotOrderC;
static RotMat_fn     g_orig_BuildRotOrderA;
static RotMat_fn     g_orig_BuildRotOrderB;
static MatScale_fn   g_orig_MatrixScaleQ12;
static MatXform_fn   g_orig_MatrixTranspose;
static MatXform_fn   g_orig_MatrixTransformQ12;
static Int32Void_fn  g_orig_Min3_Globals;
static Int32Void_fn  g_orig_Max3_Globals;
static Int32Int32_fn g_orig_Renderer_SetReqMode;
static Void_fn       g_orig_Timer_Init;
static Void_fn       g_orig_Timer_Shutdown;
static Int32Void_fn  g_orig_QueryMicroTimer;
static Int32Void_fn  g_orig_Crt_rand;

static int g_st_fmul16, g_st_extbits, g_st_tcos, g_st_tsin, g_st_unlink, g_st_orlist;
static int g_st_zerotrip, g_st_clampp1, g_st_clampp2, g_st_idmat, g_st_subvec, g_st_addvec;
static int g_st_fightstep, g_st_fdiv16, g_st_intdiv, g_st_frecip, g_st_fsqrt;
static int g_st_mvmul6, g_st_mvmul, g_st_rotc, g_st_rota, g_st_rotb;
static int g_st_mscale, g_st_mtrans, g_st_mxform, g_st_min3, g_st_max3;
static int g_st_setreq, g_st_tinit, g_st_tshut, g_st_qmtimer, g_st_crtrand;

static int32_t __cdecl hook_FixedMul16(int32_t a, int32_t b)
{
    int32_t ours = omk4_core_fixed_mul16(a, b);
    omk4_rep_record_call(g_st_fmul16);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_FixedMul16(a, b);
        if (ours != orig)
            omk4_rep_record_mismatch(g_st_fmul16, "a=%d b=%d ours=%d orig=%d", a, b, ours, orig);
    }
    return ours;
}

/* ---- Naked register-argument thunked fight/engine functions -------------- */

static void __cdecl reg_handler_ExtractBitsToVec3(struct omk4_reg_ctx *ctx, void *tramp)
{
    uint32_t *r_ec = (uint32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    int32_t  *r_f0 = (int32_t  *)(uintptr_t)OMK4_VA_VM_R_F0;
    uint32_t  r_cc = *(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_CC;
    int32_t  *dst  = (int32_t *)((uintptr_t)r_cc << 2);

    omk4_rep_record_call(g_st_extbits);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t packed = *r_ec;
        int32_t ours_vec[3], ours_f0 = 0, ours_ec = 0;
        omk4_core_extract_bits_to_vec3(packed, ours_vec, &ours_f0, &ours_ec);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (memcmp(dst, ours_vec, sizeof(ours_vec)) != 0 ||
            *r_f0 != ours_f0 || (int32_t)(*r_ec) != ours_ec) {
            omk4_rep_record_mismatch(g_st_extbits, "packed=0x%08x", packed);
        }
        return;
    }
    {
        int32_t new_f0 = 0, new_ec = 0;
        omk4_core_extract_bits_to_vec3(*r_ec, dst, &new_f0, &new_ec);
        *r_f0 = new_f0;
        *r_ec = (uint32_t)new_ec;
        ctx->eax = (uint32_t)new_ec;
    }
}
OMK4_DEFINE_REG_THUNK(thunk_ExtractBitsToVec3, reg_handler_ExtractBitsToVec3, g_tramp_ExtractBitsToVec3)

static void __cdecl reg_handler_ZeroTriple(struct omk4_reg_ctx *ctx, void *tramp)
{
    uint32_t *r_ec = (uint32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    uint32_t *za   = (uint32_t *)(uintptr_t)OMK4_VA_ZERO_TRIPLE_A;
    uint32_t *zb   = (uint32_t *)(uintptr_t)OMK4_VA_ZERO_TRIPLE_B;

    omk4_rep_record_call(g_st_zerotrip);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (*r_ec != 0u || *za != 0u || *zb != 0u || ctx->eax != 0u)
            omk4_rep_record_mismatch(g_st_zerotrip, "nonzero after zero");
        return;
    }
    *r_ec = 0u;
    *za = 0u;
    *zb = 0u;
    ctx->eax = 0u;
}
OMK4_DEFINE_REG_THUNK(thunk_ZeroTriple, reg_handler_ZeroTriple, g_tramp_ZeroTriple)

static void __cdecl reg_handler_ClampP1HealthRun(struct omk4_reg_ctx *ctx, void *tramp)
{
    int32_t *hp  = (int32_t *)(uintptr_t)OMK4_VA_P1_HEALTH;
    int32_t *run = (int32_t *)(uintptr_t)OMK4_VA_P1_RUN;
    int32_t *ec  = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;

    omk4_rep_record_call(g_st_clampp1);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t o_hp = *hp, o_run = *run;
        int32_t o_ec = omk4_core_clamp_pair_max10000(&o_hp, &o_run);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (*hp != o_hp || *run != o_run || *ec != o_ec)
            omk4_rep_record_mismatch(g_st_clampp1, "hp=%d run=%d", *hp, *run);
        return;
    }
    *ec = omk4_core_clamp_pair_max10000(hp, run);
    ctx->eax = (uint32_t)(*ec);
}
OMK4_DEFINE_REG_THUNK(thunk_ClampP1HealthRun, reg_handler_ClampP1HealthRun, g_tramp_ClampP1HealthRun)

static void __cdecl reg_handler_ClampP2HealthRun(struct omk4_reg_ctx *ctx, void *tramp)
{
    int32_t *hp  = (int32_t *)(uintptr_t)OMK4_VA_P2_HEALTH;
    int32_t *run = (int32_t *)(uintptr_t)OMK4_VA_P2_RUN;
    int32_t *ec  = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;

    omk4_rep_record_call(g_st_clampp2);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t o_hp = *hp, o_run = *run;
        int32_t o_ec = omk4_core_clamp_pair_max10000(&o_hp, &o_run);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (*hp != o_hp || *run != o_run || *ec != o_ec)
            omk4_rep_record_mismatch(g_st_clampp2, "hp=%d run=%d", *hp, *run);
        return;
    }
    *ec = omk4_core_clamp_pair_max10000(hp, run);
    ctx->eax = (uint32_t)(*ec);
}
OMK4_DEFINE_REG_THUNK(thunk_ClampP2HealthRun, reg_handler_ClampP2HealthRun, g_tramp_ClampP2HealthRun)

static void __cdecl reg_handler_IdentityMatrix(struct omk4_reg_ctx *ctx, void *tramp)
{
    uint32_t r_c4 = *(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_C4;
    int32_t *dst  = (int32_t *)((uintptr_t)r_c4 << 2);

    omk4_rep_record_call(g_st_idmat);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t ours[9];
        omk4_core_identity_matrix_q16(ours);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (memcmp(dst, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_idmat, "matrix mismatch");
        return;
    }
    omk4_core_identity_matrix_q16(dst);
    ctx->eax = (uint32_t)(uintptr_t)dst;
}
OMK4_DEFINE_REG_THUNK(thunk_IdentityMatrix, reg_handler_IdentityMatrix, g_tramp_IdentityMatrix)

static void __cdecl reg_handler_TripleSubVec3(struct omk4_reg_ctx *ctx, void *tramp)
{
    int32_t *dst = (int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_C4) << 2);
    const int32_t *a = (const int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_C8) << 2);
    const int32_t *b = (const int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_CC) << 2);

    omk4_rep_record_call(g_st_subvec);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t ours[3];
        omk4_core_triple_sub_vec3(ours, a, b);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (memcmp(dst, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_subvec, "vec3 sub mismatch");
        return;
    }
    omk4_core_triple_sub_vec3(dst, a, b);
}
OMK4_DEFINE_REG_THUNK(thunk_TripleSubVec3, reg_handler_TripleSubVec3, g_tramp_TripleSubVec3)

static void __cdecl reg_handler_TripleAddVec3(struct omk4_reg_ctx *ctx, void *tramp)
{
    int32_t *dst = (int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_C4) << 2);
    const int32_t *a = (const int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_C8) << 2);
    const int32_t *b = (const int32_t *)((uintptr_t)(*(const uint32_t *)(uintptr_t)OMK4_VA_VM_R_CC) << 2);

    omk4_rep_record_call(g_st_addvec);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t ours[3];
        omk4_core_triple_add_vec3(ours, a, b);
        omk4_reg_call_trampoline(tramp, ctx, 0u);
        if (memcmp(dst, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_addvec, "vec3 add mismatch");
        return;
    }
    omk4_core_triple_add_vec3(dst, a, b);
}
OMK4_DEFINE_REG_THUNK(thunk_TripleAddVec3, reg_handler_TripleAddVec3, g_tramp_TripleAddVec3)

/* ---- Standard __cdecl & VM-register engine/math/timing hooks ------------- */

static void __cdecl hook_Trig_Cos_Fixed(void)
{
    int32_t *r_f4 = (int32_t *)(uintptr_t)OMK4_VA_VM_R_F4;
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    const int32_t *tbl = (const int32_t *)(uintptr_t)OMK4_VA_SIN_TABLE;

    omk4_rep_record_call(g_st_tcos);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t o_idx = 0;
        int32_t o_val = omk4_core_trig_lookup(*r_f4, 1, tbl, &o_idx);
        g_orig_Trig_Cos_Fixed();
        if (*r_f4 != o_idx || *r_ec != o_val)
            omk4_rep_record_mismatch(g_st_tcos, "idx=%d/%d val=%d/%d", o_idx, *r_f4, o_val, *r_ec);
        return;
    }
    *r_ec = omk4_core_trig_lookup(*r_f4, 1, tbl, r_f4);
}

static void __cdecl hook_Trig_Sin_Fixed(void)
{
    int32_t *r_f4 = (int32_t *)(uintptr_t)OMK4_VA_VM_R_F4;
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    const int32_t *tbl = (const int32_t *)(uintptr_t)OMK4_VA_SIN_TABLE;

    omk4_rep_record_call(g_st_tsin);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t o_idx = 0;
        int32_t o_val = omk4_core_trig_lookup(*r_f4, 0, tbl, &o_idx);
        g_orig_Trig_Sin_Fixed();
        if (*r_f4 != o_idx || *r_ec != o_val)
            omk4_rep_record_mismatch(g_st_tsin, "idx=%d/%d val=%d/%d", o_idx, *r_f4, o_val, *r_ec);
        return;
    }
    *r_ec = omk4_core_trig_lookup(*r_f4, 0, tbl, r_f4);
}

static void run_native_node_unlink(void *node)
{
    uint8_t *n = (uint8_t *)node;
    void **head = (void **)(uintptr_t)OMK4_VA_NODE_HEAD;
    void *next = *(void **)(n + 0xE4u);
    int found = 0;

    if (*head == node) {
        *head = next;
        found = 1;
    } else {
        uintptr_t p;
        for (p = OMK4_VA_NODE_POOL_NEXT0; p < OMK4_VA_NODE_POOL_END; p += 0xE8u) {
            if (*(void **)p == node) {
                *(void **)p = next;
                found = 1;
                break;
            }
        }
    }
    if (!found)
        return;
    *(uint32_t *)(n + 0xD8u) = 0u;
    *(void **)(n + 0xE4u) = NULL;
    (*(int32_t *)(uintptr_t)OMK4_VA_NODE_ACTIVE_COUNT)--;
}

static void __cdecl hook_NodeUnlink(void *node)
{
    omk4_rep_record_call(g_st_unlink);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        void *before_head = *(void **)(uintptr_t)OMK4_VA_NODE_HEAD;
        int32_t before_cnt = *(int32_t *)(uintptr_t)OMK4_VA_NODE_ACTIVE_COUNT;
        void *pred_slot = NULL;
        void *node_next = *(void **)((uint8_t *)node + 0xE4u);
        uintptr_t p;

        if (before_head != node) {
            for (p = OMK4_VA_NODE_POOL_NEXT0; p < OMK4_VA_NODE_POOL_END; p += 0xE8u) {
                if (*(void **)p == node) {
                    pred_slot = (void *)p;
                    break;
                }
            }
        }
        g_orig_NodeUnlink(node);
        if (before_head == node) {
            if (*(void **)(uintptr_t)OMK4_VA_NODE_HEAD != node_next ||
                *(int32_t *)(uintptr_t)OMK4_VA_NODE_ACTIVE_COUNT != before_cnt - 1) {
                omk4_rep_record_mismatch(g_st_unlink, "head unlink mismatch");
            }
        } else if (pred_slot != NULL) {
            if (*(void **)pred_slot != node_next ||
                *(int32_t *)(uintptr_t)OMK4_VA_NODE_ACTIVE_COUNT != before_cnt - 1) {
                omk4_rep_record_mismatch(g_st_unlink, "mid unlink mismatch");
            }
        } else if (*(int32_t *)(uintptr_t)OMK4_VA_NODE_ACTIVE_COUNT != before_cnt) {
            omk4_rep_record_mismatch(g_st_unlink, "missing unlink changed count");
        }
        return;
    }
    run_native_node_unlink(node);
}

static void __cdecl hook_OrListLoop(const uint32_t *pairs)
{
    omk4_rep_record_call(g_st_orlist);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_OrListLoop(pairs);
        return;
    }
    while (pairs[0] != 0u || pairs[1] != 0u) {
        uint32_t *dst = (uint32_t *)(uintptr_t)pairs[0];
        int32_t val = (int32_t)pairs[1];
        *dst |= (uint32_t)(val >> 2);
        pairs += 2;
    }
}

static void __cdecl hook_FightFrameStep(void)
{
    omk4_rep_record_call(g_st_fightstep);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_FightFrameStep();
        return;
    }
    {
        static const uint32_t ports[3][5] = {
            { 0x00538420u, 0x00538424u, 0x004E7250u, 0x005408C8u, 0x004D30A4u },
            { 0x00538428u, 0x0053842Cu, 0x004E72C8u, 0x004E7300u, 0x004D30A8u },
            { 0x00538430u, 0x00538434u, 0x004E7318u, 0x005408CCu, 0x004D30B0u }
        };
        int i;
        for (i = 0; i < 3; i++) {
            *(uint32_t *)(uintptr_t)OMK4_VA_VM_R_C4 = ports[i][0] >> 2;
            *(uint32_t *)(uintptr_t)OMK4_VA_VM_R_C8 = ports[i][1] >> 2;
            *(uint32_t *)(uintptr_t)OMK4_VA_VM_R_CC = ports[i][2] >> 2;
            *(uint32_t *)(uintptr_t)OMK4_VA_VM_R_D0 = ports[i][3] >> 2;
            *(uint32_t *)(uintptr_t)OMK4_VA_VM_R_DC = ports[i][4] >> 2;
            ((Void_fn)(uintptr_t)OMK4_CD_FIGHT_FRAME_INNER_VA)();
            if (i < 2 && *(const uint32_t *)(uintptr_t)OMK4_VA_PAUSE_FLAG != 0u)
                break;
        }
    }
}

static void __cdecl hook_FixedDiv16(void)
{
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    int32_t  r_f0 = *(const int32_t *)(uintptr_t)OMK4_VA_VM_R_F0;
    int32_t  ours = omk4_core_fixed_div16(*r_ec, r_f0);
    omk4_rep_record_call(g_st_fdiv16);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t in_ec = *r_ec;
        g_orig_FixedDiv16();
        if (*r_ec != ours)
            omk4_rep_record_mismatch(g_st_fdiv16, "a=%d b=%d ours=%d orig=%d", in_ec, r_f0, ours, *r_ec);
        return;
    }
    *r_ec = ours;
}

static void __cdecl hook_IntDiv_Globals(void)
{
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    int32_t  r_f0 = *(const int32_t *)(uintptr_t)OMK4_VA_VM_R_F0;
    int32_t  ours = omk4_core_int_div(*r_ec, r_f0);
    omk4_rep_record_call(g_st_intdiv);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_IntDiv_Globals();
        if (*r_ec != ours)
            omk4_rep_record_mismatch(g_st_intdiv, "ours=%d orig=%d", ours, *r_ec);
        return;
    }
    *r_ec = ours;
}

static void __cdecl hook_FixedRecip32(void)
{
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    int32_t  ours = omk4_core_fixed_recip32(*r_ec);
    omk4_rep_record_call(g_st_frecip);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_FixedRecip32();
        if (*r_ec != ours)
            omk4_rep_record_mismatch(g_st_frecip, "ours=%d orig=%d", ours, *r_ec);
        return;
    }
    *r_ec = ours;
}

static void __cdecl hook_FpuSqrtMul(void)
{
    int32_t  r_f4 = *(const int32_t *)(uintptr_t)OMK4_VA_VM_R_F4;
    int32_t *r_ec = (int32_t *)(uintptr_t)OMK4_VA_VM_R_EC;
    int32_t  ours = omk4_core_fpu_sqrt_mul(r_f4);
    omk4_rep_record_call(g_st_fsqrt);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_FpuSqrtMul();
        if (*r_ec != ours)
            omk4_rep_record_mismatch(g_st_fsqrt, "x=%d ours=%d orig=%d", r_f4, ours, *r_ec);
        return;
    }
    *r_ec = ours;
}

static void __cdecl hook_Mat3x3VecMul6Bit(const int32_t *in_v, int32_t *out_v)
{
    const int16_t *mat = (const int16_t *)(uintptr_t)OMK4_VA_CUR_MATRIX_Q12;
    omk4_rep_record_call(g_st_mvmul6);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t ours[3];
        omk4_core_mat3x3_vec_mul6(mat, in_v, ours);
        g_orig_Mat3x3VecMul6Bit(in_v, out_v);
        if (memcmp(out_v, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_mvmul6, "vec mismatch");
        return;
    }
    omk4_core_mat3x3_vec_mul6(mat, in_v, out_v);
}

static void __cdecl hook_Mat3x3VecMul(const int32_t *in_v, int32_t *out_v)
{
    const int16_t *mat = (const int16_t *)(uintptr_t)OMK4_VA_CUR_MATRIX_Q12;
    omk4_rep_record_call(g_st_mvmul);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t ours[3];
        omk4_core_mat3x3_vec_mul(mat, in_v, ours);
        g_orig_Mat3x3VecMul(in_v, out_v);
        if (memcmp(out_v, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_mvmul, "vec mismatch");
        return;
    }
    omk4_core_mat3x3_vec_mul(mat, in_v, out_v);
}

static void __cdecl hook_BuildRotOrderC(const int16_t *angles, int16_t *out)
{
    const int32_t *tbl = (const int32_t *)(uintptr_t)OMK4_VA_SIN_TABLE;
    omk4_rep_record_call(g_st_rotc);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        omk4_core_build_rot_matrix_order_c(angles, tbl, ours);
        g_orig_BuildRotOrderC(angles, out);
        if (memcmp(out, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_rotc, "rotC mismatch");
        return;
    }
    omk4_core_build_rot_matrix_order_c(angles, tbl, out);
}

static void __cdecl hook_BuildRotOrderA(const int16_t *angles, int16_t *out)
{
    const int32_t *tbl = (const int32_t *)(uintptr_t)OMK4_VA_SIN_TABLE;
    omk4_rep_record_call(g_st_rota);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        omk4_core_build_rot_matrix_order_a(angles, tbl, ours);
        g_orig_BuildRotOrderA(angles, out);
        if (memcmp(out, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_rota, "rotA mismatch");
        return;
    }
    omk4_core_build_rot_matrix_order_a(angles, tbl, out);
}

static void __cdecl hook_BuildRotOrderB(const int16_t *angles, int16_t *out)
{
    const int32_t *tbl = (const int32_t *)(uintptr_t)OMK4_VA_SIN_TABLE;
    omk4_rep_record_call(g_st_rotb);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        omk4_core_build_rot_matrix_order_b(angles, tbl, ours);
        g_orig_BuildRotOrderB(angles, out);
        if (memcmp(out, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_rotb, "rotB mismatch");
        return;
    }
    omk4_core_build_rot_matrix_order_b(angles, tbl, out);
}

static void __cdecl hook_MatrixScaleQ12(int16_t *mat, const int32_t *scale)
{
    omk4_rep_record_call(g_st_mscale);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        memcpy(ours, mat, sizeof(ours));
        omk4_core_matrix_scale_q12(ours, scale);
        g_orig_MatrixScaleQ12(mat, scale);
        if (memcmp(mat, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_mscale, "scale mismatch");
        return;
    }
    omk4_core_matrix_scale_q12(mat, scale);
}

static void __cdecl hook_MatrixTranspose(const int16_t *src, int16_t *dst)
{
    omk4_rep_record_call(g_st_mtrans);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        omk4_core_matrix_transpose_3x3(src, ours);
        g_orig_MatrixTranspose(src, dst);
        if (memcmp(dst, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_mtrans, "transpose mismatch");
        return;
    }
    omk4_core_matrix_transpose_3x3(src, dst);
}

static void __cdecl hook_MatrixTransformQ12(const int16_t *src, int16_t *dst)
{
    const int16_t *lhs = (const int16_t *)(uintptr_t)OMK4_VA_CUR_MATRIX_Q12;
    omk4_rep_record_call(g_st_mxform);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int16_t ours[9];
        omk4_core_matrix_mul_3x3_q12(lhs, src, ours);
        g_orig_MatrixTransformQ12(src, dst);
        if (memcmp(dst, ours, sizeof(ours)) != 0)
            omk4_rep_record_mismatch(g_st_mxform, "mat3x3 mul mismatch");
        return;
    }
    omk4_core_matrix_mul_3x3_q12(lhs, src, dst);
}

static int32_t __cdecl hook_Min3_Globals(void)
{
    int32_t a = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_A;
    int32_t b = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_B;
    int32_t c = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_C;
    int32_t ours = omk4_core_min3(a, b, c);
    omk4_rep_record_call(g_st_min3);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_Min3_Globals();
        if (ours != orig)
            omk4_rep_record_mismatch(g_st_min3, "ours=%d orig=%d", ours, orig);
    }
    return ours;
}

static int32_t __cdecl hook_Max3_Globals(void)
{
    int32_t a = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_A;
    int32_t b = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_B;
    int32_t c = *(const int32_t *)(uintptr_t)OMK4_VA_MINMAX_C;
    int32_t ours = omk4_core_max3(a, b, c);
    omk4_rep_record_call(g_st_max3);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t orig = g_orig_Max3_Globals();
        if (ours != orig)
            omk4_rep_record_mismatch(g_st_max3, "ours=%d orig=%d", ours, orig);
    }
    return ours;
}

static int32_t __cdecl hook_Renderer_SetReqMode(int32_t req_mode)
{
    int32_t *req_ptr = (int32_t *)(uintptr_t)OMK4_VA_RENDERER_REQ_MODE;
    int32_t cur_mode = *(const int32_t *)(uintptr_t)OMK4_VA_RENDERER_CUR_MODE;
    omk4_rep_record_call(g_st_setreq);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        int32_t o_req = 0;
        int32_t o_ret = omk4_core_renderer_set_req_mode(req_mode, &o_req, cur_mode);
        int32_t orig = g_orig_Renderer_SetReqMode(req_mode);
        if (orig != o_ret || *req_ptr != o_req)
            omk4_rep_record_mismatch(g_st_setreq, "req=%d ours=%d orig=%d", req_mode, o_req, *req_ptr);
        return orig;
    }
    return omk4_core_renderer_set_req_mode(req_mode, req_ptr, cur_mode);
}

static void __cdecl hook_Timer_Init(void)
{
    uint32_t flag = *(const uint32_t *)(uintptr_t)OMK4_VA_TIMER_INIT_FLAG;
    double *us_ptr = (double *)(uintptr_t)OMK4_VA_TIMER_US_PER_TICK;
    LARGE_INTEGER *start_ptr = (LARGE_INTEGER *)(uintptr_t)OMK4_VA_TIMER_START_QPC;

    omk4_rep_record_call(g_st_tinit);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        LARGE_INTEGER freq;
        double expected_us = 0.0;
        g_orig_Timer_Init();
        if (flag == 0u && QueryPerformanceFrequency(&freq) && freq.QuadPart > 1000LL)
            expected_us = 1000000.0 / (double)freq.QuadPart;
        if (flag == 0u && (*us_ptr != expected_us))
            omk4_rep_record_mismatch(g_st_tinit, "us_per_tick mismatch");
        return;
    }
    if (flag == 0u) {
        LARGE_INTEGER freq;
        (*(TimePeriod_fn *)(uintptr_t)OMK4_CD_IAT_TIMEBEGINPERIOD_VA)(1u);
        start_ptr->QuadPart = 0;
        *us_ptr = 0.0;
        if (QueryPerformanceFrequency(&freq)) {
            if (freq.QuadPart > 1000LL)
                *us_ptr = 1000000.0 / (double)freq.QuadPart;
            QueryPerformanceCounter(start_ptr);
        }
    }
}

static void __cdecl hook_Timer_Shutdown(void)
{
    uint32_t flag = *(const uint32_t *)(uintptr_t)OMK4_VA_TIMER_INIT_FLAG;
    omk4_rep_record_call(g_st_tshut);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        g_orig_Timer_Shutdown();
        return;
    }
    if (flag != 0u)
        (*(TimePeriod_fn *)(uintptr_t)OMK4_CD_IAT_TIMEENDPERIOD_VA)(1u);
}

static int32_t __cdecl hook_QueryMicroTimer(void)
{
    double us_per_tick = *(const double *)(uintptr_t)OMK4_VA_TIMER_US_PER_TICK;
    const LARGE_INTEGER *start_ptr = (const LARGE_INTEGER *)(uintptr_t)OMK4_VA_TIMER_START_QPC;

    omk4_rep_record_call(g_st_qmtimer);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        LARGE_INTEGER before_qpc, after_qpc;
        int32_t lo = 0, hi = 0, orig;
        int use_qpc;
        before_qpc.QuadPart = 0;
        after_qpc.QuadPart = 0;
        use_qpc = (us_per_tick != 0.0) && QueryPerformanceCounter(&before_qpc);
        if (use_qpc)
            lo = omk4_core_query_micro_timer_qpc(before_qpc.QuadPart, start_ptr->QuadPart, us_per_tick);
        orig = g_orig_QueryMicroTimer();
        if (use_qpc && QueryPerformanceCounter(&after_qpc)) {
            hi = omk4_core_query_micro_timer_qpc(after_qpc.QuadPart, start_ptr->QuadPart, us_per_tick);
            /* Bracket check modulo 2^31 (handles non-wrapping intervals tightly). */
            if (hi >= lo && (orig < lo - 1 || orig > hi + 1)) {
                omk4_rep_record_mismatch(g_st_qmtimer, "orig=%d outside [%d, %d]", orig, lo, hi);
            }
        }
        return orig;
    }
    if (us_per_tick != 0.0) {
        LARGE_INTEGER now;
        if (QueryPerformanceCounter(&now))
            return omk4_core_query_micro_timer_qpc(now.QuadPart, start_ptr->QuadPart, us_per_tick);
    }
    return (int32_t)((*(TimeGetTime_fn *)(uintptr_t)OMK4_CD_IAT_TIMEGETTIME_VA)() * 1000u);
}

static int32_t __cdecl hook_Crt_rand(void)
{
    uint8_t *ptd = ((GetPtd_fn)(uintptr_t)OMK4_CD_CRT_GETPTD_VA)();
    uint32_t *seed_ptr = (uint32_t *)(ptd + 0x14u);

    omk4_rep_record_call(g_st_crtrand);
    if (omk4_rep_get_mode() == OMK4_REP_SHADOW) {
        uint32_t sim_seed = *seed_ptr;
        int32_t ours = omk4_core_crt_rand_step(&sim_seed);
        int32_t orig = g_orig_Crt_rand();
        if (ours != orig || sim_seed != *seed_ptr)
            omk4_rep_record_mismatch(g_st_crtrand, "ours=%d orig=%d", ours, orig);
        return orig;
    }
    return omk4_core_crt_rand_step(seed_ptr);
}

void omk4_install_engine_replacements(void)
{
    static const uint8_t p_extbits[5]  = { 0xA1, 0xEC, 0xFF, 0x53, 0x00 };
    static const uint8_t p_zerotrip[7] = { 0x33, 0xC0, 0xA3, 0xEC, 0xFF, 0x53, 0x00 };
    static const uint8_t p_clampp1[5]  = { 0xA1, 0x5C, 0x86, 0x53, 0x00 };
    static const uint8_t p_clampp2[5]  = { 0xA1, 0xAC, 0x5E, 0x53, 0x00 };
    static const uint8_t p_idmat[5]    = { 0xA1, 0xC4, 0xFF, 0x53, 0x00 };
    static const uint8_t p_subvec[6]   = { 0x8B, 0x0D, 0xC8, 0xFF, 0x53, 0x00 };
    static const uint8_t p_addvec[6]   = { 0x8B, 0x0D, 0xC8, 0xFF, 0x53, 0x00 };
    static const uint8_t p_crtrand[5]  = { 0xE8, 0xAB, 0x40, 0x00, 0x00 };

    g_st_fmul16    = omk4_rep_register_stat("FixedMul16",            OMK4_CD_FIXED_MUL16_VA);
    g_st_extbits   = omk4_rep_register_stat("ExtractBitsToVec3",     OMK4_CD_EXTRACT_BITS_VEC3_VA);
    g_st_tcos      = omk4_rep_register_stat("Trig_Cos_Fixed",        OMK4_CD_TRIG_COS_FIXED_VA);
    g_st_tsin      = omk4_rep_register_stat("Trig_Sin_Fixed",        OMK4_CD_TRIG_SIN_FIXED_VA);
    g_st_unlink    = omk4_rep_register_stat("NodeUnlink",            OMK4_CD_NODE_UNLINK_VA);
    g_st_orlist    = omk4_rep_register_stat("OrListLoop",            OMK4_CD_OR_LIST_LOOP_VA);
    g_st_zerotrip  = omk4_rep_register_stat("ZeroTriple",            OMK4_CD_ZERO_TRIPLE_VA);
    g_st_clampp1   = omk4_rep_register_stat("ClampP1HealthRun",      OMK4_CD_CLAMP_P1_HR_VA);
    g_st_clampp2   = omk4_rep_register_stat("ClampP2HealthRun",      OMK4_CD_CLAMP_P2_HR_VA);
    g_st_idmat     = omk4_rep_register_stat("IdentityMatrix",        OMK4_CD_IDENTITY_MATRIX_VA);
    g_st_subvec    = omk4_rep_register_stat("TripleSubVec3",         OMK4_CD_TRIPLE_SUB_VEC3_VA);
    g_st_addvec    = omk4_rep_register_stat("TripleAddVec3",         OMK4_CD_TRIPLE_ADD_VEC3_VA);
    g_st_fightstep = omk4_rep_register_stat("FightFrameStep",        OMK4_CD_FIGHT_FRAME_STEP_VA);
    g_st_fdiv16    = omk4_rep_register_stat("FixedDiv16",            OMK4_CD_FIXED_DIV16_VA);
    g_st_intdiv    = omk4_rep_register_stat("IntDiv_Globals",        OMK4_CD_INT_DIV_GLOBALS_VA);
    g_st_frecip    = omk4_rep_register_stat("FixedRecip32_Globals",  OMK4_CD_FIXED_RECIP32_VA);
    g_st_fsqrt     = omk4_rep_register_stat("FpuSqrtMul",            OMK4_CD_FPU_SQRT_MUL_VA);
    g_st_mvmul6    = omk4_rep_register_stat("Mat3x3VecMul6Bit",      OMK4_CD_MAT3X3_VEC_MUL6_VA);
    g_st_mvmul     = omk4_rep_register_stat("Mat3x3VecMul",          OMK4_CD_MAT3X3_VEC_MUL_VA);
    g_st_rotc      = omk4_rep_register_stat("BuildRotMatrix_OrderC", OMK4_CD_BUILD_ROT_ORDER_C_VA);
    g_st_rota      = omk4_rep_register_stat("BuildRotMatrix_OrderA", OMK4_CD_BUILD_ROT_ORDER_A_VA);
    g_st_rotb      = omk4_rep_register_stat("BuildRotMatrix_OrderB", OMK4_CD_BUILD_ROT_ORDER_B_VA);
    g_st_mscale    = omk4_rep_register_stat("MatrixScale3x3Q12",     OMK4_CD_MATRIX_SCALE_Q12_VA);
    g_st_mtrans    = omk4_rep_register_stat("MatrixTranspose3x3",    OMK4_CD_MATRIX_TRANSPOSE_VA);
    g_st_mxform    = omk4_rep_register_stat("MatrixTransform3x3Q12", OMK4_CD_MATRIX_TRANSFORM_Q12_VA);
    g_st_min3      = omk4_rep_register_stat("Min3_Globals",          OMK4_CD_MIN3_GLOBALS_VA);
    g_st_max3      = omk4_rep_register_stat("Max3_Globals",          OMK4_CD_MAX3_GLOBALS_VA);
    g_st_setreq    = omk4_rep_register_stat("Renderer_SetReqMode",   OMK4_CD_RENDERER_SET_REQ_VA);
    g_st_tinit     = omk4_rep_register_stat("Timer_Init",            OMK4_CD_TIMER_INIT_VA);
    g_st_tshut     = omk4_rep_register_stat("Timer_Shutdown",        OMK4_CD_TIMER_SHUTDOWN_VA);
    g_st_qmtimer   = omk4_rep_register_stat("QueryMicroTimer",       OMK4_CD_QUERY_MICRO_TIMER_VA);
    g_st_crtrand   = omk4_rep_register_stat("Crt_rand",              OMK4_CD_CRT_RAND_VA);

    g_orig_FixedMul16 = (FixedMul16_fn)omk4_install_detour(
        OMK4_CD_FIXED_MUL16_VA, "FixedMul16", (void *)hook_FixedMul16, 9);

    /* Naked register-argument thunked detours (prologue-byte verified). */
    g_tramp_ExtractBitsToVec3 = omk4_install_detour_checked(
        OMK4_CD_EXTRACT_BITS_VEC3_VA, "ExtractBitsToVec3",
        (void *)thunk_ExtractBitsToVec3, 5, p_extbits, sizeof(p_extbits));
    g_tramp_ZeroTriple = omk4_install_detour_checked(
        OMK4_CD_ZERO_TRIPLE_VA, "ZeroTriple",
        (void *)thunk_ZeroTriple, 7, p_zerotrip, sizeof(p_zerotrip));
    g_tramp_ClampP1HealthRun = omk4_install_detour_checked(
        OMK4_CD_CLAMP_P1_HR_VA, "ClampP1HealthRun",
        (void *)thunk_ClampP1HealthRun, 5, p_clampp1, sizeof(p_clampp1));
    g_tramp_ClampP2HealthRun = omk4_install_detour_checked(
        OMK4_CD_CLAMP_P2_HR_VA, "ClampP2HealthRun",
        (void *)thunk_ClampP2HealthRun, 5, p_clampp2, sizeof(p_clampp2));
    g_tramp_IdentityMatrix = omk4_install_detour_checked(
        OMK4_CD_IDENTITY_MATRIX_VA, "IdentityMatrix",
        (void *)thunk_IdentityMatrix, 5, p_idmat, sizeof(p_idmat));
    g_tramp_TripleSubVec3 = omk4_install_detour_checked(
        OMK4_CD_TRIPLE_SUB_VEC3_VA, "TripleSubVec3",
        (void *)thunk_TripleSubVec3, 6, p_subvec, sizeof(p_subvec));
    g_tramp_TripleAddVec3 = omk4_install_detour_checked(
        OMK4_CD_TRIPLE_ADD_VEC3_VA, "TripleAddVec3",
        (void *)thunk_TripleAddVec3, 6, p_addvec, sizeof(p_addvec));

    g_orig_Trig_Cos_Fixed = (Void_fn)omk4_install_detour(
        OMK4_CD_TRIG_COS_FIXED_VA, "Trig_Cos_Fixed", (void *)hook_Trig_Cos_Fixed, 5);
    g_orig_Trig_Sin_Fixed = (Void_fn)omk4_install_detour(
        OMK4_CD_TRIG_SIN_FIXED_VA, "Trig_Sin_Fixed", (void *)hook_Trig_Sin_Fixed, 5);
    g_orig_NodeUnlink = (NodeUnlink_fn)omk4_install_detour(
        OMK4_CD_NODE_UNLINK_VA, "NodeUnlink", (void *)hook_NodeUnlink, 9);
    g_orig_OrListLoop = (OrListLoop_fn)omk4_install_detour(
        OMK4_CD_OR_LIST_LOOP_VA, "OrListLoop", (void *)hook_OrListLoop, 5);
    g_orig_FightFrameStep = (Void_fn)omk4_install_detour(
        OMK4_CD_FIGHT_FRAME_STEP_VA, "FightFrameStep", (void *)hook_FightFrameStep, 5);
    g_orig_FixedDiv16 = (Void_fn)omk4_install_detour(
        OMK4_CD_FIXED_DIV16_VA, "FixedDiv16", (void *)hook_FixedDiv16, 7);
    g_orig_IntDiv_Globals = (Void_fn)omk4_install_detour(
        OMK4_CD_INT_DIV_GLOBALS_VA, "IntDiv_Globals", (void *)hook_IntDiv_Globals, 6);
    g_orig_FixedRecip32 = (Void_fn)omk4_install_detour(
        OMK4_CD_FIXED_RECIP32_VA, "FixedRecip32_Globals", (void *)hook_FixedRecip32, 5);
    g_orig_FpuSqrtMul = (Void_fn)omk4_install_detour(
        OMK4_CD_FPU_SQRT_MUL_VA, "FpuSqrtMul", (void *)hook_FpuSqrtMul, 5);
    g_orig_Mat3x3VecMul6Bit = (MatVec_fn)omk4_install_detour(
        OMK4_CD_MAT3X3_VEC_MUL6_VA, "Mat3x3VecMul6Bit", (void *)hook_Mat3x3VecMul6Bit, 5);
    g_orig_Mat3x3VecMul = (MatVec_fn)omk4_install_detour(
        OMK4_CD_MAT3X3_VEC_MUL_VA, "Mat3x3VecMul", (void *)hook_Mat3x3VecMul, 5);
    g_orig_BuildRotOrderC = (RotMat_fn)omk4_install_detour(
        OMK4_CD_BUILD_ROT_ORDER_C_VA, "BuildRotMatrix_OrderC", (void *)hook_BuildRotOrderC, 5);
    g_orig_BuildRotOrderA = (RotMat_fn)omk4_install_detour(
        OMK4_CD_BUILD_ROT_ORDER_A_VA, "BuildRotMatrix_OrderA", (void *)hook_BuildRotOrderA, 5);
    g_orig_BuildRotOrderB = (RotMat_fn)omk4_install_detour(
        OMK4_CD_BUILD_ROT_ORDER_B_VA, "BuildRotMatrix_OrderB", (void *)hook_BuildRotOrderB, 5);
    g_orig_MatrixScaleQ12 = (MatScale_fn)omk4_install_detour(
        OMK4_CD_MATRIX_SCALE_Q12_VA, "MatrixScale3x3Q12", (void *)hook_MatrixScaleQ12, 8);
    g_orig_MatrixTranspose = (MatXform_fn)omk4_install_detour(
        OMK4_CD_MATRIX_TRANSPOSE_VA, "MatrixTranspose3x3", (void *)hook_MatrixTranspose, 8);
    g_orig_MatrixTransformQ12 = (MatXform_fn)omk4_install_detour(
        OMK4_CD_MATRIX_TRANSFORM_Q12_VA, "MatrixTransform3x3Q12", (void *)hook_MatrixTransformQ12, 7);
    g_orig_Min3_Globals = (Int32Void_fn)omk4_install_detour(
        OMK4_CD_MIN3_GLOBALS_VA, "Min3_Globals", (void *)hook_Min3_Globals, 5);
    g_orig_Max3_Globals = (Int32Void_fn)omk4_install_detour(
        OMK4_CD_MAX3_GLOBALS_VA, "Max3_Globals", (void *)hook_Max3_Globals, 5);
    g_orig_Renderer_SetReqMode = (Int32Int32_fn)omk4_install_detour(
        OMK4_CD_RENDERER_SET_REQ_VA, "Renderer_SetReqMode", (void *)hook_Renderer_SetReqMode, 7);
    g_orig_Timer_Init = (Void_fn)omk4_install_detour(
        OMK4_CD_TIMER_INIT_VA, "Timer_Init", (void *)hook_Timer_Init, 5);
    g_orig_Timer_Shutdown = (Void_fn)omk4_install_detour(
        OMK4_CD_TIMER_SHUTDOWN_VA, "Timer_Shutdown", (void *)hook_Timer_Shutdown, 5);
    g_orig_QueryMicroTimer = (Int32Void_fn)omk4_install_detour(
        OMK4_CD_QUERY_MICRO_TIMER_VA, "QueryMicroTimer", (void *)hook_QueryMicroTimer, 6);
    /* Crt_rand starts with 5-byte rel CALL 0x4C9250 (relocated in trampoline). */
    g_orig_Crt_rand = (Int32Void_fn)omk4_install_detour_checked(
        OMK4_CD_CRT_RAND_VA, "Crt_rand", (void *)hook_Crt_rand, 5, p_crtrand, sizeof(p_crtrand));
}
