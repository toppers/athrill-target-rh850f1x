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
#include "soft_float.h"
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__clang__)
#pragma STDC FENV_ACCESS ON
#endif

static float as_float(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint32_t normal(uint32_t *seed)
{
    do {
        *seed = *seed * 1664525u + 1013904223u;
    } while (!(*seed & 0x7f800000) || (*seed & 0x7f800000) == 0x7f800000);
    return *seed;
}

static void check(const char *op, SfConfig cfg, SfResult result, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    uint32_t magnitude = bits & 0x7fffffff;
    if (magnitude < 0x800000 || (magnitude == 0x800000 && (result.flags & SF_U))) {
        /* Host tininess detection can occur after rounding. */
        if (result.flags & SF_U) {
            bool negative = bits >> 31;
            bool away = cfg.mode == (negative ? SF_RM : SF_RP);
            bits = (bits & 0x80000000) | (away ? 0x800000 : 0);
        }
    }
    if (result.bits != bits) {
        fprintf(stderr, "%s mode %d expected %08x got %08x\n",
                op, cfg.mode, bits, (uint32_t)result.bits);
        exit(1);
    }
}

static void host_environment(void)
{
    TargetCoreType cpu = {0};
    OpDecodedCodeType code = {0};
    cpu.decoded_code = &code;
    code.type_f.reg1 = 2;
    code.type_f.reg2 = 4;
    code.type_f.reg3 = 6;
    uint32_t *sys = sys_get_cpu_base(&cpu.reg)->r;
    sys[SYS_REG_PSW] = 0x10000;
    sys[SYS_REG_FPSR] = 0x20000;
    cpu.reg.r[5] = 0x3ff00000;
    if (fesetround(FE_DOWNWARD) || feclearexcept(FE_ALL_EXCEPT) || feraiseexcept(FE_INEXACT))
        exit(1);
    int flags = fetestexcept(FE_ALL_EXCEPT);
    if (op_exec_divf_d_F(&cpu) || fegetround() != FE_DOWNWARD ||
        fetestexcept(FE_ALL_EXCEPT) != flags || !(sys[SYS_REG_FPSR] & SF_Z))
        exit(1);
    cpu.reg.r[5] = 0x7ff80000;
    if (op_exec_cvtf_dl_F(&cpu) || fegetround() != FE_DOWNWARD ||
        fetestexcept(FE_ALL_EXCEPT) != flags || !(sys[SYS_REG_FPSR] & SF_V))
        exit(1);
    if (op_exec_maddf_s_F(&cpu) || fegetround() != FE_DOWNWARD ||
        fetestexcept(FE_ALL_EXCEPT) != flags)
        exit(1);

    const OpCodeId conversions[] = {
        OpCodeId_CEILF_DL_F, OpCodeId_CEILF_DUL_F, OpCodeId_CEILF_DUW_F,
        OpCodeId_CVTF_DL_F, OpCodeId_CVTF_DUL_F, OpCodeId_CVTF_DW_F, OpCodeId_CVTF_DUW_F,
        OpCodeId_TRNCF_DL_F, OpCodeId_TRNCF_DUL_F, OpCodeId_TRNCF_DW_F, OpCodeId_TRNCF_DUW_F
    };
    const uint32_t high_words[] = {
        0x7ff80000, 0x7ff00000, 0xfff00000, 0x7fefffff, 0xffefffff, 0x43f00000
    };
    for (unsigned i = 0; i < sizeof(conversions) / sizeof(conversions[0]); ++i) {
        for (unsigned j = 0; j < sizeof(high_words) / sizeof(high_words[0]); ++j) {
            sys[SYS_REG_FPSR] = 0x20000;
            cpu.reg.r[4] = 0;
            cpu.reg.r[5] = high_words[j];
            if (op_exec_table[conversions[i]].exec(&cpu) || !(sys[SYS_REG_FPSR] & SF_V) ||
                fegetround() != FE_DOWNWARD || fetestexcept(FE_ALL_EXCEPT) != flags) {
                fprintf(stderr, "conversion %u input %08x failed\n", conversions[i], high_words[j]);
                exit(1);
            }
        }
    }
}

int main(void)
{
    const int modes[] = {FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD};
    fenv_t saved;
    if (feholdexcept(&saved)) return 1;
    for (int mode = SF_RN; mode <= SF_RM; ++mode) {
        if (fesetround(modes[mode])) return 1;
        SfConfig cfg = {mode, true, false};
        uint32_t seed = 0x850;
        for (unsigned i = 0; i < 100000; ++i) {
            uint32_t a = normal(&seed), b = normal(&seed), c = normal(&seed);
            volatile float x = as_float(a), y = as_float(b), z = as_float(c);
            check("add", cfg, sf_add(cfg, a, b, false), x + y);
            check("subtract", cfg, sf_add(cfg, a, b, true), x - y);
            check("multiply", cfg, sf_mul(cfg, a, b), x * y);
            check("divide", cfg, sf_div(cfg, a, b), x / y);
            check("sqrt", cfg, sf_sqrt(cfg, a & 0x7fffffff, false), sqrtf(fabsf(x)));
            check("fma", cfg, sf_fma(cfg, a, b, c, false), fmaf(x, y, z));
            check("reciprocal", cfg, sf_recip(cfg, a), 1.0f / x);
        }
    }
    host_environment();
    if (fesetenv(&saved)) return 1;
    puts("100000 normal triples in four modes and host environment checks passed");
    return 0;
}
