/*
 *  TOPPERS athrill
 *     Athrill is a CPU emulator. Athrill was developed to easily
 *     execute and debug embedded programs on virtual microcomputer.
 *
 *  Copyright (C) 2019 by Center for Embedded Computing Systems
 *                          Graduate School of Informatics, Nagoya Univ., JAPAN
 *  Copyright (C) 2019 by ESM, Inc.
 *
 *
 *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
 *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
 *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
 *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
 *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
 *      スコード中に含まれていること．
 *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
 *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
 *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
 *      の無保証規定を掲載すること．
 *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
 *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
 *      と．
 *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
 *        作権表示，この利用条件および下記の無保証規定を掲載すること．
 *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
 *        報告すること．
 *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
 *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
 *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
 *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
 *      免責すること．
 *
 *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
 *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
 *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
 *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
 *  の責任を負わない．
 *
 *  $Id$
 */
#include "cpu_exec/op_exec.h"
#include "cpu_common/cpu_fpu_ops.h"
#include "device.h"
#include "soft_float.h"
#include <math.h>
#include <limits.h>
#include <fenv.h>
#include <float.h>

static void update_views(uint32 *sys)
{
    uint32 fpsr = sys[SYS_REG_FPSR];
    sys[SYS_REG_FPST] = ((fpsr >> 10) & 63) << 8 | ((fpsr >> 22) & 1) << 5 | (fpsr & 31);
    sys[SYS_REG_FPCC] = fpsr >> 24;
    sys[SYS_REG_FPCFG] = ((fpsr >> 18) & 3) << 8 | ((fpsr >> 5) & 31);
}

void fpu_sync_sysreg(TargetCoreType *cpu, uint32 regid, uint32 selid)
{
    if (selid != SYS_GRP_CPU || regid < SYS_REG_FPSR || regid > SYS_REG_FPEC)
        return;
    uint32 *sys = sys_get_cpu_base(&cpu->reg)->r;
    uint32 fpsr = sys[SYS_REG_FPSR];
    uint32 value = sys[regid];
    switch (regid) {
    case SYS_REG_FPST:
        fpsr = (fpsr & ~0x40fc1fu) | ((value & 0x3f00) << 2) |
               ((value & 32) << 17) | (value & 31);
        break;
    case SYS_REG_FPCC:
        fpsr = (fpsr & 0xffffff) | (value << 24);
        break;
    case SYS_REG_FPCFG:
        fpsr = (fpsr & ~0xc03e0u) | ((value & 0x300) << 10) | ((value & 31) << 5);
        break;
    case SYS_REG_FPEPC:
        sys[regid] &= ~1u;
        return;
    case SYS_REG_FPEC:
        return;
    }
    sys[SYS_REG_FPSR] = fpsr & ~0x110000u;
    update_views(sys);
}

std_bool fpu_check_cu0(TargetCoreType *cpu)
{
    if (sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] & 0x10000)
        return true;
    cpu->current_code_exception.is_code_exception = TRUE;
    cpu->current_code_exception.exception_type = ExceptionId_UCPOP;
    return false;
}

static bool pending(TargetCoreType *cpu)
{
    if (!sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FPEC]) return false;
    cpu->reg.pc += 4;
    return true;
}

/* Return true only when the instruction may commit its result. */
static bool finish(TargetCoreType *cpu, uint32 flags)
{
    if (!flags) return true;
    uint32 *sys = sys_get_cpu_base(&cpu->reg)->r;
    uint32 fpsr = sys[SYS_REG_FPSR] | (flags & SF_IF);
    uint32 causes = flags & 63;
    if (!(causes & (SF_E | (fpsr >> 5 & 31)))) {
        sys[SYS_REG_FPSR] = fpsr | causes;
        update_views(sys);
        return true;
    }
    sys[SYS_REG_FPSR] = (fpsr & ~0xfc00u) | (causes << 10);
    update_views(sys);
    sys[SYS_REG_FPEPC] = cpu->reg.pc;
    if (fpsr & (1u << 21)) {
        cpu->current_code_exception.is_code_exception = TRUE;
        cpu->current_code_exception.exception_type = ExceptionId_FPP;
    } else {
        sys[SYS_REG_FPEC] = 1;
        intc_raise_exception(cpu->core_id, ExceptionId_FPI);
        virtual_cpu.target_state.devices_need_tick[cpu->core_id] = TRUE;    /* they accept it */
        cpu->reg.pc += 4;
    }
    return false;
}

static int exception_status(TargetCoreType *cpu)
{
    return cpu->current_code_exception.is_code_exception ? -1 : 0;
}

static unsigned cc_bit(const TargetCoreType *cpu)
{
    return (cpu->decoded_code->type_f.subopcode >> 1) & 7;
}

int op_exec_trfsr_F(TargetCoreType *cpu)
{
    if (!fpu_check_cu0(cpu)) return -1;
    if (sys_get_fpsr_cc(&cpu->reg) & (1u << cc_bit(cpu))) {
        CPU_SET_Z(&cpu->reg);
    } else {
        CPU_CLR_Z(&cpu->reg);
    }
    cpu->reg.pc += 4;
    return 0;
}

static int single(TargetCoreType *cpu, OpCodeId op)
{
    if (!fpu_check_cu0(cpu)) return -1;
    if (pending(cpu)) return 0;
    const OpCodeFormatType_f *code = &cpu->decoded_code->type_f;
    uint32_t fpsr = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FPSR];
    SfConfig cfg = {(fpsr >> 18) & 3, fpsr & (1u << 17), fpsr & (1u << 23)};
    uint32_t a = cpu->reg.r[code->reg1], b = cpu->reg.r[code->reg2];
    unsigned dest = code->reg3;
    SfResult result;
    switch (op) {
    case OpCodeId_ABSF_S_F:
        result = (SfResult){b & 0x7fffffff, 0};
        break;
    case OpCodeId_NEGF_S_F:
        result = (SfResult){b ^ 0x80000000u, 0};
        break;
    case OpCodeId_CMOVF_S_F:
        result = (SfResult){(fpsr >> (24 + cc_bit(cpu))) & 1 ? a : b, 0};
        break;
    case OpCodeId_CMPF_S_F:
        result = sf_compare(b, a, dest);
        break;
    case OpCodeId_MAXF_S_F:
    case OpCodeId_MINF_S_F:
        result = sf_minmax(a, b, op == OpCodeId_MAXF_S_F);
        break;
    case OpCodeId_ADDF_S_F:
    case OpCodeId_SUBF_S_F:
        result = sf_add(cfg, b, a, op == OpCodeId_SUBF_S_F);
        break;
    case OpCodeId_MULF_S_F:
        result = sf_mul(cfg, a, b);
        break;
    case OpCodeId_DIVF_S_F:
        result = sf_div(cfg, b, a);
        break;
    case OpCodeId_FMAF_S_F:
    case OpCodeId_FMSF_S_F:
    case OpCodeId_FNMAF_S_F:
    case OpCodeId_FNMSF_S_F:
        result = sf_fma(cfg, a, b, cpu->reg.r[dest],
                        op == OpCodeId_FMSF_S_F || op == OpCodeId_FNMSF_S_F);
        if ((op == OpCodeId_FNMAF_S_F || op == OpCodeId_FNMSF_S_F) &&
            result.bits != 0x7fc00000)
            result.bits ^= 0x80000000u;
        break;
    case OpCodeId_RECIPF_S_F:
        result = sf_recip(cfg, b);
        break;
    case OpCodeId_SQRTF_S_F:
    case OpCodeId_RSQRTF_S_F:
        result = sf_sqrt(cfg, b, op == OpCodeId_RSQRTF_S_F);
        break;
    case OpCodeId_CVTF_HS_F:
        result = sf_from_half(b);
        break;
    case OpCodeId_CVTF_SH_F:
        result = sf_to_half(cfg, b);
        break;
    case OpCodeId_CVTF_WS_F:
    case OpCodeId_CVTF_UWS_F:
    case OpCodeId_CVTF_LS_F:
    case OpCodeId_CVTF_ULS_F: {
        bool pair = op == OpCodeId_CVTF_LS_F || op == OpCodeId_CVTF_ULS_F;
        bool uns = op == OpCodeId_CVTF_UWS_F || op == OpCodeId_CVTF_ULS_F;
        uint64_t bits = b;
        if (pair) {
            if (code->reg2 + 1 >= CPU_GREG_NUM) return -1;
            bits |= (uint64_t)(uint32_t)cpu->reg.r[code->reg2 + 1] << 32;
        }
        result = sf_from_int(cfg, bits, pair, uns);
        break;
    }
    default:
        return -1;
    }
    if (!finish(cpu, result.flags)) return exception_status(cpu);
    if (op == OpCodeId_CMPF_S_F) {
        unsigned mask = 1u << cc_bit(cpu);
        sys_set_fpsr_cc(&cpu->reg, ((fpsr >> 24) & ~mask) | (result.bits ? mask : 0));
    } else {
        cpu->reg.r[dest] = (uint32_t)result.bits;
    }
    cpu->reg.pc += 4;
    return 0;
}

static int to_int(TargetCoreType *cpu, int mode, bool wide, bool uns)
{
    if (!fpu_check_cu0(cpu)) return -1;
    if (pending(cpu)) return 0;
    const OpCodeFormatType_f *code = &cpu->decoded_code->type_f;
    unsigned dest = code->reg3;
    if (wide && dest + 1 >= CPU_GREG_NUM) return -1;
    uint32_t fpsr = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FPSR];
    SfConfig cfg = {mode < 0 ? (fpsr >> 18) & 3 : (unsigned)mode, fpsr & (1u << 17), false};
    SfResult result = sf_to_int(cfg, cpu->reg.r[code->reg2], wide, uns);
    if (!finish(cpu, result.flags)) return exception_status(cpu);
    cpu->reg.r[dest] = (uint32_t)result.bits;
    if (wide) cpu->reg.r[dest + 1] = (uint32_t)(result.bits >> 32);
    cpu->reg.pc += 4;
    return 0;
}

#define SINGLE(name, id) \
    int op_exec_##name##_F(TargetCoreType *cpu) { return single(cpu, OpCodeId_##id##_F); }

SINGLE(absf_s, ABSF_S)
SINGLE(negf_s, NEGF_S)
SINGLE(cmovf_s, CMOVF_S)
SINGLE(cmpf_s, CMPF_S)
SINGLE(maxf_s, MAXF_S)
SINGLE(minf_s, MINF_S)
SINGLE(addf_s, ADDF_S)
SINGLE(subf_s, SUBF_S)
SINGLE(mulf_s, MULF_S)
SINGLE(divf_s, DIVF_S)
SINGLE(fmaf_s, FMAF_S)
SINGLE(fmsf_s, FMSF_S)
SINGLE(fnmaf_s, FNMAF_S)
SINGLE(fnmsf_s, FNMSF_S)
SINGLE(recipf_s, RECIPF_S)
SINGLE(sqrtf_s, SQRTF_S)
SINGLE(rsqrtf_s, RSQRTF_S)
SINGLE(cvtf_hs, CVTF_HS)
SINGLE(cvtf_sh, CVTF_SH)
SINGLE(cvtf_ws, CVTF_WS)
SINGLE(cvtf_uws, CVTF_UWS)
SINGLE(cvtf_ls, CVTF_LS)
SINGLE(cvtf_uls, CVTF_ULS)

#define TO_INT(name, mode) \
    int op_exec_##name##_sw_F(TargetCoreType *cpu) { return to_int(cpu, mode, false, false); } \
    int op_exec_##name##_suw_F(TargetCoreType *cpu) { return to_int(cpu, mode, false, true); } \
    int op_exec_##name##_sl_F(TargetCoreType *cpu) { return to_int(cpu, mode, true, false); } \
    int op_exec_##name##_sul_F(TargetCoreType *cpu) { return to_int(cpu, mode, true, true); }

TO_INT(cvtf, -1)
TO_INT(ceilf, SF_RP)
TO_INT(floorf, SF_RM)
TO_INT(roundf, SF_RN)
TO_INT(trncf, SF_RZ)

/* The double and legacy four-register instructions retain host arithmetic. */
typedef enum {
    FpuRounding_RN, FpuRounding_RU, FpuRounding_RD, FpuRounding_RZ
} FpuConfigRoundingType;

typedef struct {
    bool is_FPSR_FS;
    FpuConfigRoundingType round_type;
} FpuConfigSettingType;

static void prepare_float_op(TargetCoreType *cpu, FpuConfigSettingType *cp)
{
    cp->is_FPSR_FS = TRUE;
    /* Preserve the legacy host path's rounding selection. */
    bool truncate = ((sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FPSR] >> 18) & 3) == SF_RZ;
    cp->round_type = truncate ? FpuRounding_RZ : FpuRounding_RN;
    fesetround(truncate ? FE_TOWARDZERO : FE_TONEAREST);
}

static bool host_finish(TargetCoreType *cpu, uint32 flags)
{
    int raised = fetestexcept(FE_ALL_EXCEPT);
    if (raised & FE_INEXACT) flags |= SF_I;
    if (raised & FE_UNDERFLOW) flags |= SF_U;
    if (raised & FE_OVERFLOW) flags |= SF_O;
    if (raised & FE_DIVBYZERO) flags |= SF_Z;
    if (raised & FE_INVALID) flags |= SF_V;
    return finish(cpu, flags);
}

static int host_execute(TargetCoreType *cpu, int (*execute)(TargetCoreType *))
{
    if (!fpu_check_cu0(cpu)) return -1;
    if (pending(cpu)) return 0;
    fenv_t saved;
    if (feholdexcept(&saved) != 0) return -1;
    int status = execute(cpu);
    fesetenv(&saved);
    return status;
}

#define HOST_OP(name) \
    static int host_##name(TargetCoreType *cpu); \
    int op_exec_##name(TargetCoreType *cpu) { return host_execute(cpu, host_##name); } \
    static int host_##name(TargetCoreType *cpu)

static sint64 signed_result(double x, unsigned width, uint32 *flags)
{
    double limit = width == 64 ? 0x1p63 : 0x1p31;
    if (x >= -limit && x < limit) return (sint64)x;
    *flags |= SF_V;
    if (x > 0) return width == 64 ? INT64_MAX : INT32_MAX;
    return width == 64 ? INT64_MIN : INT32_MIN;
}

static uint64 unsigned_result(double x, unsigned width, uint32 *flags)
{
    if (x > -1 && x < (width == 64 ? 0x1p64 : 0x1p32)) return (uint64)x;
    *flags |= SF_V;
    if (x > 0) return width == 64 ? UINT64_MAX : UINT32_MAX;
    return 0;
}


static inline void set_subnormal_operand(TargetCoreType *cpu, FpuConfigSettingType *cp, FloatBinaryDataType *operand)
{
    if (!FLOAT_IS_SBNORM(*operand)) {
        return;
    }
    if (cp->is_FPSR_FS == FALSE) {
        // not supported.
        return;
    }
    // TODO FPSR レジスタの IF ビット
    if (FLOAT_IS_MINUS(*operand)) {
        operand->binary = 0;
        FLOAT_SIGN_BIT_SET(*operand);
    }
    else {
        operand->binary = 0;
    }
    return;
}

static inline void set_subnormal_result(TargetCoreType *cpu, FpuConfigSettingType *cp, FloatBinaryDataType *result)
{
    if (!FLOAT_IS_SBNORM(*result)) {
        return;
    }
    if (cp->is_FPSR_FS == FALSE) {
        // not supported.
        return;
    }
    //TODO FN = 1 未サポート
    switch (cp->round_type) {
    case FpuRounding_RN:
    case FpuRounding_RZ:
        if (FLOAT_IS_MINUS(*result)) {
            FLOAT_SIGN_BIT_SET(*result);
            result->binary = 0;
        }
        else {
            result->binary = 0;
        }
        break;
    case FpuRounding_RU:
        if (FLOAT_IS_MINUS(*result)) {
            result->binary = 0;
            FLOAT_SIGN_BIT_SET(*result);
        }
        else {
            result->data = FLT_MIN;
        }
        break;
    case FpuRounding_RD:
        if (FLOAT_IS_MINUS(*result)) {
            result->data = FLT_MIN;
            FLOAT_SIGN_BIT_SET(*result);
        }
        else {
            result->binary = 0;
        }
        break;
    default:
        break;
    }

    return;
}
static inline void set_subnormal_operand_double(TargetCoreType *cpu, FpuConfigSettingType *cp, DoubleBinaryDataType *operand)
{
    if (!DOUBLE_IS_SBNORM(*operand)) {
        return;
    }
    if (cp->is_FPSR_FS == FALSE) {
        // not supported.
        return;
    }
    // TODO FPSR レジスタの IF ビット
    if (DOUBLE_IS_MINUS(*operand)) {
        operand->binary[0] = 0;
        operand->binary[1] = 0;
        DOUBLE_SIGN_BIT_SET(*operand);
    }
    else {
        operand->binary[0] = 0;
        operand->binary[1] = 0;
    }
    return;
}

static inline void set_subnormal_result_double(TargetCoreType *cpu, FpuConfigSettingType *cp, DoubleBinaryDataType *result)
{
    if (!DOUBLE_IS_SBNORM(*result)) {
        return;
    }
    if (cp->is_FPSR_FS == FALSE) {
        // not supported.
        return;
    }
    //TODO FN = 1 未サポート
    switch (cp->round_type) {
    case FpuRounding_RN:
    case FpuRounding_RZ:
        if (DOUBLE_IS_MINUS(*result)) {
            DOUBLE_SIGN_BIT_SET(*result);
            result->binary[0] = 0;
            result->binary[1] = 0;
        }
        else {
            result->binary[0] = 0;
            result->binary[1] = 0;
        }
        break;
    case FpuRounding_RU:
        if (DOUBLE_IS_MINUS(*result)) {
            result->binary[0] = 0;
            result->binary[1] = 0;
            DOUBLE_SIGN_BIT_SET(*result);
        }
        else {
            result->data = DBL_MIN;
        }
        break;
    case FpuRounding_RD:
        if (DOUBLE_IS_MINUS(*result)) {
            result->data = DBL_MIN;
            DOUBLE_SIGN_BIT_SET(*result);
        }
        else {
            result->binary[0] = 0;
            result->binary[1] = 0;
        }
        break;
    default:
        break;
    }

    return;
}

HOST_OP(mulf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = reg1_data.data * reg2_data.data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MULF_D r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));
	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(addf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = reg1_data.data + reg2_data.data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: ADDF_D r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));
	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}

HOST_OP(cvtf_ds_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    FloatBinaryDataType reg3_data;
    FloatBinaryDataType result_data;

	if (reg2_0 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary = cpu->reg.r[reg3];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = (float32)(reg2_data.data);
        set_subnormal_result(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF_DS r%d(%lf),r%d(%f):%f\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3, reg3_data.data, result_data.data));
	cpu->reg.r[reg3] = result_data.binary;

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cvtf_sd_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2 = cpu->decoded_code->type_f.reg2;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg3_data;
    FloatBinaryDataType reg2_data;
    DoubleBinaryDataType result_data;

	if (reg3_0 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];
	reg2_data.binary = cpu->reg.r[reg2];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand(cpu, &fpu_config, &reg2_data);
        result_data.data = (float64)(reg2_data.data);
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF_SD r%d(%f),r%d(%lf):%lf\n",
        cpu->reg.pc, reg2, reg2_data.data, reg3_0, reg3_data.data, result_data.data));
	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(maddf_s_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1 = cpu->decoded_code->type_f.reg1;
	uint32 reg2 = cpu->decoded_code->type_f.reg2;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    FloatBinaryDataType reg1_data;
    FloatBinaryDataType reg2_data;
    FloatBinaryDataType reg3_data;
    FloatBinaryDataType result_data;
    uint32 subopcode = cpu->decoded_code->type_f.subopcode;
    /* detect reg4 */
    uint32 reg4 = ((subopcode & 0x1e) | ((subopcode >> 7) & 1));

	if (reg1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    if ( reg4 >= CPU_GREG_NUM ) {
        return -1;
    }
	reg1_data.binary = cpu->reg.r[reg1];
	reg2_data.binary = cpu->reg.r[reg2];
	reg3_data.binary = cpu->reg.r[reg3];

    // TODO: Full NaN/finite operation
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand(cpu, &fpu_config, &reg2_data);
        set_subnormal_operand(cpu, &fpu_config, &reg3_data);
        result_data.data = reg2_data.data * reg1_data.data + reg3_data.data;
        set_subnormal_result(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MADD.S_F r%d(%f),r%d(%f),r%d(%f) r%d:%f\n",
        cpu->reg.pc, reg1, reg1_data.data, reg2, reg2_data.data, reg3, reg3_data.data, reg4, result_data.data));
	cpu->reg.r[reg4] = result_data.binary;

	cpu->reg.pc += 4;

    return 0;
}
HOST_OP(msubf_s_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1 = cpu->decoded_code->type_f.reg1;
	uint32 reg2 = cpu->decoded_code->type_f.reg2;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    FloatBinaryDataType reg1_data;
    FloatBinaryDataType reg2_data;
    FloatBinaryDataType reg3_data;
    FloatBinaryDataType result_data;
    uint32 subopcode = cpu->decoded_code->type_f.subopcode;
    /* detect reg4 */
    uint32 reg4 = ((subopcode & 0x1e) | ((subopcode >> 7) & 1));

	if (reg1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    if ( reg4 >= CPU_GREG_NUM ) {
        return -1;
    }
	reg1_data.binary = cpu->reg.r[reg1];
	reg2_data.binary = cpu->reg.r[reg2];
	reg3_data.binary = cpu->reg.r[reg3];

    // TODO: Full NaN/finite operation
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand(cpu, &fpu_config, &reg2_data);
        set_subnormal_operand(cpu, &fpu_config, &reg3_data);
        result_data.data = reg2_data.data * reg1_data.data - reg3_data.data;
        set_subnormal_result(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MSUB.S_F r%d(%f),r%d(%f),r%d(%f) r%d:%f\n",
        cpu->reg.pc, reg1, reg1_data.data, reg2, reg2_data.data, reg3, reg3_data.data, reg4, result_data.data));
	cpu->reg.r[reg4] = result_data.binary;

	cpu->reg.pc += 4;

    return 0;
}
HOST_OP(nmaddf_s_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1 = cpu->decoded_code->type_f.reg1;
	uint32 reg2 = cpu->decoded_code->type_f.reg2;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    FloatBinaryDataType reg1_data;
    FloatBinaryDataType reg2_data;
    FloatBinaryDataType reg3_data;
    FloatBinaryDataType result_data;
    uint32 subopcode = cpu->decoded_code->type_f.subopcode;
    /* detect reg4 */
    uint32 reg4 = ((subopcode & 0x1e) | ((subopcode >> 7) & 1));

	if (reg1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    if ( reg4 >= CPU_GREG_NUM ) {
        return -1;
    }
	reg1_data.binary = cpu->reg.r[reg1];
	reg2_data.binary = cpu->reg.r[reg2];
	reg3_data.binary = cpu->reg.r[reg3];

    // TODO: Full NaN/finite operation
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand(cpu, &fpu_config, &reg2_data);
        set_subnormal_operand(cpu, &fpu_config, &reg3_data);
        result_data.data = -(reg2_data.data * reg1_data.data + reg3_data.data);
        set_subnormal_result(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: NMADD.S_F r%d(%f),r%d(%f),r%d(%f) r%d:%f\n",
        cpu->reg.pc, reg1, reg1_data.data, reg2, reg2_data.data, reg3, reg3_data.data, reg4, result_data.data));

	cpu->reg.r[reg4] = result_data.binary;

	cpu->reg.pc += 4;

    return 0;

}
HOST_OP(nmsubf_s_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1 = cpu->decoded_code->type_f.reg1;
	uint32 reg2 = cpu->decoded_code->type_f.reg2;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    FloatBinaryDataType reg1_data;
    FloatBinaryDataType reg2_data;
    FloatBinaryDataType reg3_data;
    FloatBinaryDataType result_data;
    uint32 subopcode = cpu->decoded_code->type_f.subopcode;
    /* detect reg4 */
    uint32 reg4 = ((subopcode & 0x1e) | ((subopcode >> 7) & 1));

	if (reg1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    if ( reg4 >= CPU_GREG_NUM ) {
        return -1;
    }
	reg1_data.binary = cpu->reg.r[reg1];
	reg2_data.binary = cpu->reg.r[reg2];
	reg3_data.binary = cpu->reg.r[reg3];

    // TODO: Full NaN/finite operation
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand(cpu, &fpu_config, &reg2_data);
        set_subnormal_operand(cpu, &fpu_config, &reg3_data);
        result_data.data = -(reg2_data.data * reg1_data.data - reg3_data.data);
        set_subnormal_result(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MSUB.S_F r%d(%f),r%d(%f),r%d(%f) r%d:%f\n",
        cpu->reg.pc, reg1, reg1_data.data, reg2, reg2_data.data, reg3, reg3_data.data, reg4, result_data.data));
	cpu->reg.r[reg4] = result_data.binary;
	cpu->reg.pc += 4;

    return 0;

}

HOST_OP(absf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = reg2_data.data;
        DOUBLE_SIGN_BIT_CLR(result_data);
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: ABSF_D r%d(%lf) : r%d :%lf\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0,result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;

	return 0;
}
HOST_OP(ceilf_dl_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    sint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
    // TODO:Overflow
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = signed_result(reg2_data.data, 64, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CEILF.DL r%d(%lf) : r%d :%lld\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0,result_data));

	cpu->reg.r[reg3_0] = (uint32)(result_data & 0xffffffff);
	cpu->reg.r[reg3_1] = (uint32)(result_data>>32);
	cpu->reg.pc += 4;

	return 0;
}
HOST_OP(ceilf_dul_F)
{
    // double float -> unsigned 64
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    uint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {

        uint64 result;
        bool is_invalid = TRUE;
        if (!isfinite(reg2_data.data)) {
            if (reg2_data.data > 0) {
                result = (uint64)UINT64_MAX;
            }
            else {
                result = (uint64)0;
            }
        } else if ( trunc(reg2_data.data) < 0 ) {
            result = (uint64)0;
        } else if (trunc(reg2_data.data) >= 0x1p64) {
            result = (uint64)UINT64_MAX;
        } else {
            result = trunc(reg2_data.data);
            is_invalid = FALSE;
        }
        if (is_invalid) {
            flags |= SF_V;
        }
        result_data  = (uint64)result;

    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CEILF.DUL r%d(%lf) : r%d :%llu\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0,result_data));

	cpu->reg.r[reg3_0] = (uint32)(result_data & 0xffffffff);
	cpu->reg.r[reg3_1] = (uint32)(result_data>>32);
	cpu->reg.pc += 4;

	return 0;
}

HOST_OP(ceilf_duw_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
   	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3 = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    sint32 result_data;
    sint32 reg3_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
    if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data = cpu->reg.r[reg3];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = signed_result(trunc(reg2_data.data), 32, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CEILF.DW r%d(%lf),r%d(%d):%d\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3, reg3_data, result_data));

    cpu->reg.r[reg3] = result_data;
	cpu->reg.pc += 4;
    return 0;

}
HOST_OP(ceilf_dw_F)
{
	printf("ERROR: not supported:%s\n", __FUNCTION__);
	return -1;
}
HOST_OP(cmovf_d_F)
{
    uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    uint32 fcbit = ( (cpu->decoded_code->type_f.subopcode & 0x0000000F) >> 1U );
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;
    uint8 data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    data = sys_get_fpsr_cc(&cpu->reg);
    if ((data & (1U << (uint8)fcbit)) != 0) {
        result_data.data = reg1_data.data;
    }
    else {
        result_data.data = reg2_data.data;
    }

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CMOVF_D fcbit(%u) r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, fcbit, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cmpf_d_F)
{
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
    uint32 flags = 0;
	uint32 fcond = cpu->decoded_code->type_f.reg3;
    uint32 fcbit = ( (cpu->decoded_code->type_f.subopcode & 0x0000000F) >> 1U );
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    bool result_less;
    bool result_equal;
    bool result_unordered;
    uint32 result_data;
    uint8 data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}

  	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    /*
    * if isNaN(reg1) or isNaN(reg2) then
    * result.less ← 0
    * result.equal ← 0
    * result.unordered ← 1
    * if fcond[3] == 1 then
    * 無効演算例外を検出
    * endif
    * else
    * result.less ← reg2 < reg1
    * result.equal ← reg2 == reg1
    * result.unordered ← 0
    * endif
    * FPSR.CCn ← (fcond[2] & result.less) | (fcond[1] & result.equal) |
    * (fcond[0] & result.unordered)
    */
    if (DOUBLE_IS_NAN(reg1_data) || DOUBLE_IS_NAN(reg2_data)) {
        result_less = FALSE;
        result_equal = FALSE;
        result_unordered = TRUE;
        if ((fcond & 0x00000008) != 0) {
            flags |= SF_V;
        }
    }
    else {
        result_less = (reg2_data.data < reg1_data.data);
        result_equal = (reg2_data.data == reg1_data.data);
        result_unordered = FALSE;
    }
    result_data =   (result_less << 2U) |
                    (result_equal << 1U) |
                    (result_unordered << 0U);
    data = sys_get_fpsr_cc(&cpu->reg);
    if ((result_data & (fcond & 0x00000007)) != 0) {
        data |= (1U << (uint8)fcbit);
    }
    else {
        data &= ~(1U << (uint8)fcbit);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
    sys_set_fpsr_cc(&cpu->reg,  data);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CMPF_D r%d(%lf),r%d(%lf),fcond(0x%x), fcbit(%d):0x%x\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, fcond, fcbit, data));

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cvtf_dl_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    sint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = signed_result(reg2_data.data, 64, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.DL r%d(%lf),r%d:%lld\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, result_data));

    cpu->reg.r[reg3_0] = (uint32)(result_data >> 32);
    cpu->reg.r[reg3_1] = (uint32)(result_data & 0xffffffff);
	cpu->reg.pc += 4;
    return 0;

}
HOST_OP(cvtf_dul_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    uint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = unsigned_result(reg2_data.data, 64, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.DUL r%d(%lf),r%d:%llu\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, result_data));

    cpu->reg.r[reg3_0] = (uint32)(result_data >> 32);
    cpu->reg.r[reg3_1] = (uint32)(result_data & 0xffffffff);
	cpu->reg.pc += 4;
    return 0;
}

HOST_OP(cvtf_duw_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3   = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    uint32 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    // TODO:Overflow / Nan
    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = unsigned_result(reg2_data.data, 32, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.DUW r%d(%lf),r%d:%u\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3, result_data));

    cpu->reg.r[reg3] = (uint32)result_data;
	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cvtf_dw_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3   = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    sint32 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = signed_result(reg2_data.data, 32, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.DUW r%d(%lf),r%d:%d\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3, result_data));

    cpu->reg.r[reg3] = (sint32)result_data;
	cpu->reg.pc += 4;
    return 0;

}
HOST_OP(cvtf_ld_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    sint64 reg2_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data = (uint64)(cpu->reg.r[reg2_0] | (uint64)(cpu->reg.r[reg2_1])<<32);

    prepare_float_op(cpu, &fpu_config);
    {
        result_data.data = (double)reg2_data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.LD r%d(%lld),r%d:%lf\n",
        cpu->reg.pc, reg2_0, reg2_data, reg3_0, result_data.data));

    cpu->reg.r[reg3_0] = (uint32)result_data.binary[0];
    cpu->reg.r[reg3_1] = (uint32)result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cvtf_uld_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    uint64 reg2_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data = (uint64)(cpu->reg.r[reg2_0] | (uint64)(cpu->reg.r[reg2_1])<<32);

    prepare_float_op(cpu, &fpu_config);
    {
        result_data.data = (double)reg2_data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.ULD r%d(%llu),r%d:%lf\n",
        cpu->reg.pc, reg2_0, reg2_data, reg3_0, result_data.data));

    cpu->reg.r[reg3_0] = (uint32)result_data.binary[0];
    cpu->reg.r[reg3_1] = (uint32)result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;

}
HOST_OP(cvtf_uwd_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2   = cpu->decoded_code->type_f.reg2;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    uint32  reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data          = (uint32)cpu->reg.r[reg2];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        result_data.data = (double)reg2_data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.UWD r%d(%u),r%d(%lf):%lf\n",
        cpu->reg.pc, reg2,reg2_data, reg3_0, reg3_data.data,result_data.data));

	cpu->reg.r[reg3_0] = (uint32)result_data.binary[0];
	cpu->reg.r[reg3_1] = (uint32)result_data.binary[1];
	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(cvtf_wd_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2   = cpu->decoded_code->type_f.reg2;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    sint32  reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data          = cpu->reg.r[reg2];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        result_data.data = (double)reg2_data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CVTF.WD r%d(%d),r%d(%lf):%lf\n",
        cpu->reg.pc, reg2,reg2_data, reg3_0, reg3_data.data,result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(divf_d_F)
{
        FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = reg2_data.data / reg1_data.data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: DIVF_D r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(floorf_dl_F)
{
	printf("ERROR: not supported:%s\n", __FUNCTION__);
	return -1;
}
HOST_OP(floorf_dul_F)
{
	printf("ERROR: not supported:%s\n", __FUNCTION__);
	return -1;
}
HOST_OP(floorf_duw_F)
{
	printf("ERROR: not supported:%s\n", __FUNCTION__);
	return -1;
}
HOST_OP(floorf_dw_F)
{
	printf("ERROR: not supported:%s\n", __FUNCTION__);
	return -1;
}
HOST_OP(maxf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;

    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        DoubleBinaryDataType result;
        bool is_invalid = FALSE;
        if ( double_is_snan(reg1_data) || double_is_snan(reg2_data)){
            double_get_qnan(&result);
            is_invalid = TRUE;
        } else if ( double_is_qnan(reg1_data) || double_is_qnan(reg2_data)) {
            double_get_qnan(&result);
        } else {
            if ( reg1_data.data > reg2_data.data ) {
                result = reg1_data;
            } else {
                result = reg2_data;
            }
        }
        if (is_invalid) {
            flags |= SF_V;
        }
        result_data = result;
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MAXF.D r%d(%lf),r%d(%ff) r%d:%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
    cpu->reg.pc += 4;
    return 0;

}
HOST_OP(minf_d_F)
{
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    uint32 flags = 0;
    if (double_is_snan(reg1_data) || double_is_snan(reg2_data)) {
        flags |= SF_V;
        double_get_qnan(&result_data);
    }
    else {
        if (reg1_data.data < reg2_data.data) {
            result_data.data = reg1_data.data;
        }
        else {
            result_data.data = reg2_data.data;
        }
    }

    if (!host_finish(cpu, flags)) return exception_status(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: MIN_D r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(negf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        if ( double_is_qnan(reg2_data) ) {
            double_get_qnan(&result_data);
        } else if ( double_is_snan(reg2_data) ) {
            double_get_snan(&result_data);
            flags |= SF_V;
        } else {
            result_data = reg2_data;
            DOUBLE_SET_SIGN_REVERSE(result_data);
        }
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
    DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: NEGF.D r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

    cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;
    return 0;
}
HOST_OP(recipf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
    uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}

	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        if ( double_is_qnan(reg2_data)) {
            double_get_qnan(&result_data);
        } else if ( double_is_snan(reg2_data)) {
            double_get_snan(&result_data);
            flags |= SF_V;
        } else if ( DOUBLE_IS_INF(reg2_data) ) {
            result_data.data = 0;
            if ( DOUBLE_IS_MINUS(reg2_data)){
                // returns minus 0
                DOUBLE_SIGN_BIT_SET(reg2_data);
            }
        } else if ( DOUBLE_IS_ZERO(reg2_data) ) {
            result_data.data = (double)INFINITY;
            if ( DOUBLE_IS_MINUS(reg2_data)){
                // returns minus inifite
                DOUBLE_SIGN_BIT_SET(reg2_data);
            }
            flags |= SF_Z;
        } else {
            result_data.data = (double)1/reg2_data.data;
        }
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: RECIPF.D r%d(%lf),r%d(%fl):%lf\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;

    return 0;

}
HOST_OP(rsqrtf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
    uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}

	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = 1/sqrt(reg2_data.data);
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: RSQRTF.D r%d(%lf),r%d(%fl):%lf\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;

    return 0;

}
HOST_OP(sqrtf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
    uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}

	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = sqrt(reg2_data.data);
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SQRTF.D r%d(%lf),r%d(%fl):%lf\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];
	cpu->reg.pc += 4;

    return 0;
}
HOST_OP(subf_d_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg1_0 = cpu->decoded_code->type_f.reg1;
	uint32 reg1_1 = cpu->decoded_code->type_f.reg1 + 1;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg1_data;
    DoubleBinaryDataType reg2_data;
    DoubleBinaryDataType reg3_data;
    DoubleBinaryDataType result_data;

	if (reg1_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
	reg1_data.binary[0] = cpu->reg.r[reg1_0];
	reg1_data.binary[1] = cpu->reg.r[reg1_1];
	reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
	reg3_data.binary[0] = cpu->reg.r[reg3_0];
	reg3_data.binary[1] = cpu->reg.r[reg3_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg1_data);
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data.data = reg2_data.data - reg1_data.data;
        set_subnormal_result_double(cpu, &fpu_config, &result_data);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SUBF_D r%d(%lf),r%d(%lf),r%d(%lf):%lf\n",
        cpu->reg.pc, reg1_0, reg1_data.data, reg2_0, reg2_data.data, reg3_0, reg3_data.data, result_data.data));

	cpu->reg.r[reg3_0] = result_data.binary[0];
	cpu->reg.r[reg3_1] = result_data.binary[1];

	cpu->reg.pc += 4;
    return 0;

}
HOST_OP(trncf_dl_F)
{
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    sint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];
    // TODO:Overflow
    prepare_float_op(cpu, &fpu_config);
    {
        sint64 result;
        bool is_invalid = FALSE;
        if (!isfinite(reg2_data.data)) {
            if (DOUBLE_IS_PLUS(reg2_data)) {
                result = (sint64)INT64_MAX;
            }
            else {
                result = (sint64)( -((sint64)INT64_MAX) );
            }
            is_invalid = TRUE;
        }
        else {
            result = signed_result(trunc(reg2_data.data), 64, &flags);
            if ( result < ((sint64)( -((sint64)INT64_MAX))) ) {
                result = (sint64)( -((sint64)INT64_MAX) );
                is_invalid = TRUE;
            }
            else if (result > ((sint64)INT64_MAX)) {
                result = (sint64)INT64_MAX;
                is_invalid = TRUE;
            }
        }
        if (is_invalid) {
            flags |= SF_V;
        }
        result_data = (sint64)result;
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: TRNCF.DL r%d(%lf) : r%d :%lld\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0,result_data));

	cpu->reg.r[reg3_0] = (uint32)(result_data & 0xffffffff);
	cpu->reg.r[reg3_1] = (uint32)(result_data>>32);
	cpu->reg.pc += 4;

	return 0;

}
HOST_OP(trncf_dul_F)
{
    // Double floating to unsingned long word
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3_0 = cpu->decoded_code->type_f.reg3;
	uint32 reg3_1 = cpu->decoded_code->type_f.reg3 + 1;
    DoubleBinaryDataType reg2_data;
    uint64 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3_1 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        uint64 result;
        bool is_invalid = TRUE;
        if (isnan(reg2_data.data)) {
            result = 0;
        } else if (isinf(reg2_data.data)) {
            if (DOUBLE_IS_PLUS(reg2_data)) {
                result = (uint64)UINT64_MAX;
            } else {
                result = 0;
            }
        } else if ( reg2_data.data < 0 ) {
            result = 0;
        } else if (reg2_data.data >= 0x1p64) {
            result = (uint64)UINT64_MAX;
        } else {
            result = unsigned_result(trunc(reg2_data.data), 64, &flags);
            is_invalid = FALSE;
        }
        if (is_invalid) {
            flags |= SF_V;
        }
        result_data = (uint64)result;
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: TRNCF.DUL r%d(%lf) : r%d :%llu\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3_0,result_data));

	cpu->reg.r[reg3_0] = (uint32)(result_data & 0xffffffff);
	cpu->reg.r[reg3_1] = (uint32)(result_data>>32);
	cpu->reg.pc += 4;

	return 0;
}
HOST_OP(trncf_duw_F)
{
    // Double floating to unsingned long word
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3   = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    uint32 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = unsigned_result(reg2_data.data, 32, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: TRNCF.DUW r%d(%lf) : r%d :%u\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3,result_data));

	cpu->reg.r[reg3] = (uint32)(result_data);
	cpu->reg.pc += 4;

	return 0;

}
HOST_OP(trncf_dw_F)
{
    // Double floating to unsingned long word
    FpuConfigSettingType fpu_config;
    uint32 flags = 0;
	uint32 reg2_0 = cpu->decoded_code->type_f.reg2;
	uint32 reg2_1 = cpu->decoded_code->type_f.reg2 + 1;
	uint32 reg3   = cpu->decoded_code->type_f.reg3;
    DoubleBinaryDataType reg2_data;
    sint32 result_data;

	if (reg2_1 >= CPU_GREG_NUM) {
		return -1;
	}
	if (reg3 >= CPU_GREG_NUM) {
		return -1;
	}
    reg2_data.binary[0] = cpu->reg.r[reg2_0];
	reg2_data.binary[1] = cpu->reg.r[reg2_1];

    prepare_float_op(cpu, &fpu_config);
    {
        set_subnormal_operand_double(cpu, &fpu_config, &reg2_data);
        result_data = signed_result(reg2_data.data, 32, &flags);
    }
    if (!host_finish(cpu, flags)) return exception_status(cpu);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: TRNCF.DW r%d(%lf) : r%d :%d\n",
        cpu->reg.pc, reg2_0, reg2_data.data, reg3,result_data));

	cpu->reg.r[reg3] = (uint32)(result_data);
	cpu->reg.pc += 4;

	return 0;
}
