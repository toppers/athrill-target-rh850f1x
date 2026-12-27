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
#include "cpu.h"
#include "device.h"
#include "std_cpu_ops.h"
#include "soft_float.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(test) do { \
    if (!(test)) { \
        fprintf(stderr, "line %d: %s\n", __LINE__, #test); \
        exit(1); \
    } \
} while (0)

#define SIGN 0x80000000u
#define MIN 0x00800000u
#define INF 0x7f800000u
#define ONE 0x3f800000u

/* Signed multiples of 2^-300. Even twice the largest product fits in
 * 558 bits. The pseudo-value at INF is 2^128, the next binade. */
typedef struct {
    uint64_t word[9];
} Wide;

static void accumulate(Wide *sum, uint64_t magnitude, unsigned shift, bool negative)
{
    unsigned index = shift / 64;
    unsigned offset = shift % 64;
    uint64_t part = magnitude << offset;
    uint64_t carry = 0;
    for (unsigned i = index; i < 9; ++i) {
        uint64_t old = sum->word[i];
        uint64_t next = negative ? old - part - carry : old + part + carry;
        carry = negative ? (old < part || (old == part && carry))
                         : (next < old || (next == old && carry));
        sum->word[i] = next;
        part = i == index && offset ? magnitude >> (64 - offset) : 0;
        if (!carry && !part) break;
    }
}

static unsigned exponent(uint32_t x)
{
    return (x >> 23) & 255;
}

static uint64_t significand_of(uint32_t x)
{
    return (x & 0x7fffff) | (exponent(x) ? MIN : 0);
}

static void add(Wide *sum, uint32_t x)
{
    accumulate(sum, significand_of(x), exponent(x) + 150, x & SIGN);
}

static void multiply(Wide *sum, uint32_t a, uint32_t b)
{
    accumulate(sum, significand_of(a) * significand_of(b), exponent(a) + exponent(b), (a ^ b) & SIGN);
}

static int sign_of(Wide x)
{
    if (x.word[8] >> 63) return -1;
    for (unsigned i = 0; i < 9; ++i)
        if (x.word[i]) return 1;
    return 0;
}

typedef enum { ADD, MUL, DIV, ROOT, FMA } Operation;

/* Compare the exact value with (lo+hi)/2. Cross multiply for division
 * and square both sides for square root, retaining all the low bits. */
static int compare(Wide exact, Operation op, uint32_t divisor, uint32_t lo, uint32_t hi)
{
    if (op == ROOT) {
        multiply(&exact, lo | SIGN, lo);
        multiply(&exact, hi | SIGN, hi);
        multiply(&exact, lo | SIGN, hi);
        multiply(&exact, lo | SIGN, hi);
    } else if (op == DIV) {
        multiply(&exact, lo | SIGN, divisor);
        multiply(&exact, hi | SIGN, divisor);
    } else {
        add(&exact, lo | SIGN);
        add(&exact, hi | SIGN);
    }
    return sign_of(exact);
}

static void check_rounding(SfConfig cfg, Operation op, uint32_t a, uint32_t b,
                           uint32_t c, SfResult result)
{
    Wide exact = {{0}};
    bool negative;
    if (op == DIV) {
        negative = (a ^ b) & SIGN;
        add(&exact, a & ~SIGN);
        add(&exact, a & ~SIGN);
    } else if (op == ROOT) {
        negative = false;
        for (int i = 0; i < 4; ++i) add(&exact, a);
    } else {
        for (int i = 0; i < 2; ++i) {
            if (op == ADD) {
                add(&exact, a);
                add(&exact, b);
            } else {
                multiply(&exact, a, b);
                if (op == FMA) add(&exact, c);
            }
        }
        negative = sign_of(exact) < 0;
        if (negative) {
            Wide positive = {{0}};
            for (unsigned i = 0; i < 9; ++i)
                accumulate(&positive, exact.word[i], 64 * i, true);
            exact = positive;
        }
    }
    uint32_t bits = (uint32_t)result.bits;
    uint32_t r = bits & ~SIGN;
    if (!sign_of(exact)) {
        CHECK(!r && !result.flags);
        return;
    }
    CHECK(negative == ((bits & SIGN) != 0));
    uint32_t divisor = b & ~SIGN;
    bool away = cfg.mode == (negative ? SF_RM : SF_RP);
    if (compare(exact, op, divisor, MIN, MIN) < 0) {
        CHECK(r == (away ? MIN : 0) && result.flags == (SF_U | SF_I));
        return;
    }
    CHECK(r >= MIN && r <= INF);
    int relation = compare(exact, op, divisor, r, r);
    if (r == INF || (r == INF - 1 && !away && cfg.mode != SF_RN &&
                     compare(exact, op, divisor, INF, INF) >= 0)) {
        CHECK(result.flags == (SF_O | SF_I));
        CHECK(r == (cfg.mode == SF_RN || away ? INF : INF - 1));
        if (cfg.mode == SF_RN) CHECK(compare(exact, op, divisor, INF - 1, INF) >= 0);
        if (away) CHECK(compare(exact, op, divisor, INF - 1, INF - 1) > 0);
        return;
    }
    CHECK(result.flags == (relation ? SF_I : 0));
    if (!relation) return;
    if (cfg.mode == SF_RN) {
        uint32_t neighbor = relation < 0 ? r - 1 : r + 1;
        int midpoint = compare(exact, op, divisor, r, neighbor);
        CHECK(midpoint == 0 ? !(r & 1) : midpoint != relation);
    } else if (away) {
        CHECK(relation < 0 && compare(exact, op, divisor, r - 1, r - 1) > 0);
    } else {
        CHECK(relation > 0 && compare(exact, op, divisor, r + 1, r + 1) < 0);
    }
}

static uint32_t normal(uint32_t *state)
{
    do {
        *state = *state * 1664525u + 1013904223u;
    } while (!exponent(*state) || exponent(*state) == 255);
    return *state;
}

static void rounding(void)
{
    const uint32_t edges[] = {MIN, MIN + 1, 0x3f000000, 0x33800000, ONE, ONE + 1,
                             ONE - 2, 0x40000000, INF - 1, SIGN | MIN, SIGN | ONE,
                             SIGN | (INF - 1)};
    unsigned count = sizeof(edges) / sizeof(edges[0]);
    uint32_t seed = 0x850;
    for (unsigned i = 0; i < 100000 + count * count * count; ++i) {
        bool edge = i < count * count * count;
        uint32_t a = edge ? edges[i % count] : normal(&seed);
        uint32_t b = edge ? edges[i / count % count] : normal(&seed);
        uint32_t c = edge ? edges[i / count / count] : normal(&seed);
        for (int mode = SF_RN; mode <= SF_RM; ++mode) {
            SfConfig cfg = {mode, true, false};
            check_rounding(cfg, ADD, a, b, c, sf_add(cfg, a, b, false));
            check_rounding(cfg, MUL, a, b, c, sf_mul(cfg, a, b));
            check_rounding(cfg, DIV, a, b, c, sf_div(cfg, a, b));
            check_rounding(cfg, ROOT, a & ~SIGN, b, c, sf_sqrt(cfg, a & ~SIGN, false));
            check_rounding(cfg, FMA, a, b, c, sf_fma(cfg, a, b, c, false));
        }
    }
}

static void special_values(void)
{
    SfConfig cfg = {SF_RN, true, true};
    CHECK(sf_add(cfg, MIN + 0x200000, MIN, true).bits == MIN);
    CHECK(sf_add(cfg, MIN + 0x200000, SIGN | MIN, false).bits == MIN);
    CHECK(sf_fma(cfg, MIN, 0x3fa00000, MIN, true).bits == MIN);
    CHECK(sf_mul(cfg, MIN, 0x3e800000).bits == 0);
    CHECK(sf_mul(cfg, MIN, 0x3f000000).bits == MIN);
    CHECK(sf_mul(cfg, MIN, ONE - 1).flags == (SF_U | SF_I));
    CHECK(sf_div(cfg, ONE, 1).flags == (SF_Z | SF_IF));
    CHECK(sf_mul(cfg, INF, 1).flags == (SF_V | SF_IF));
    CHECK(sf_add(cfg, 1, 0x7fc00001, false).flags == SF_IF);
    CHECK(sf_fma(cfg, 0, INF, 0x7fc00001, false).flags == 0);
    CHECK(sf_sqrt(cfg, SIGN, true).bits == (SIGN | INF));
    CHECK(sf_sqrt(cfg, 0x40800000, true).bits == 0x3f000000);
    CHECK(sf_recip(cfg, ONE).flags == SF_I);
    CHECK(sf_from_int(cfg, UINT64_MAX, true, true).bits == 0x5f800000);
    CHECK(sf_to_int(cfg, 0xdf000000, true, false).bits == (UINT64_C(1) << 63));
    CHECK(sf_to_int(cfg, 0x5f800000, true, true).flags == SF_V);
    CHECK(sf_to_int(cfg, 0xbf000000, false, true).flags == SF_V);
    cfg.mode = SF_RP;
    CHECK(sf_sqrt(cfg, ONE, true).bits == ONE);
    CHECK(sf_sqrt(cfg, 0x40000000, true).bits == 0x3f3504f4);
    CHECK(sf_recip(cfg, ONE).bits == ONE);
    cfg.fs = false;
    CHECK(sf_mul(cfg, MIN, ONE - 1).flags == SF_E);
    CHECK(sf_add(cfg, 1, ONE, false).flags == SF_E);
    CHECK(sf_compare(1, 0, 4).bits == 0);
    CHECK(sf_minmax(1, 0, true).bits == 1);
    CHECK(sf_minmax(1, 0x7fc12345, false).bits == 1);
    CHECK(sf_compare(SIGN, 0, 2).bits == 1);
    for (uint32_t h = 0; h <= 0xffff; ++h) {
        SfResult single = sf_from_half(h);
        if ((h & 0x7fff) > 0x7c00) {
            CHECK(single.bits == 0x7fc00000 && single.flags == (h & 512 ? 0 : SF_V));
        } else if ((h & 0x7fff) >= 0x400 || !(h & 0x7fff)) {
            SfResult back = sf_to_half(cfg, (uint32_t)single.bits);
            CHECK(!back.flags && back.bits == h);
        } else {
            CHECK(!single.flags && single.bits && sf_to_half(cfg, (uint32_t)single.bits).flags == SF_E);
        }
    }
}

static void write_sys(TargetCoreType *cpu, unsigned reg, uint32_t value)
{
    cpu->decoded_code->type9.gen = 2;
    cpu->decoded_code->type9.reg2 = reg;
    cpu->decoded_code->type9.rfu2 = 0;
    cpu->reg.r[2] = value;
    CHECK(op_exec_ldsr(cpu) == 0);
}

static void interrupts(void)
{
    virtual_cpu.core_id_num = 1;
    TargetCoreType *cpu = &virtual_cpu.cores[0].core;
    DeviceClockType clock = {0};
    clock.target_device = &virtual_cpu.target_state.device;
    device_init_intc(&virtual_cpu, &mpu_address_map.map[MPU_ADDRESS_REGION_INX_INTC1]);
    CHECK(clock.target_device->intc.control);
    OpDecodedCodeType decoded = {0};
    cpu->decoded_code = &decoded;
    uint32_t *sys = sys_get_cpu_base(&cpu->reg)->r;
    sys[SYS_REG_PSW] = 0x10000 | CPU_PSW_ID;
    write_sys(cpu, SYS_REG_FPSR, 0xa5021001);
    CHECK(sys[SYS_REG_FPST] == 0x401 && sys[SYS_REG_FPCC] == 0xa5);
    write_sys(cpu, SYS_REG_FPCFG, 0x208);
    CHECK(sys[SYS_REG_FPSR] == 0xa50a1101);
    write_sys(cpu, SYS_REG_FPST, 0x323);
    CHECK(sys[SYS_REG_FPSR] == 0xa54a0d03);
    write_sys(cpu, SYS_REG_FPCC, 0x81);
    CHECK(sys[SYS_REG_FPSR] == 0x814a0d03);
    write_sys(cpu, SYS_REG_FPEC, 1);
    CHECK(!sys[SYS_REG_FPEC]);
    write_sys(cpu, SYS_REG_FPST, 0x401);
    decoded.type_f.reg1 = 1;
    decoded.type_f.reg2 = 2;
    decoded.type_f.reg3 = 4;
    cpu->reg.r[1] = 1;
    cpu->reg.r[2] = ONE;
    CHECK(!op_exec_addf_s_F(cpu) && cpu->reg.r[4] == ONE);
    CHECK(sys[SYS_REG_FPST] == 0x421);
    CHECK(!op_exec_addf_s_F(cpu) && sys[SYS_REG_FPST] == 0x421);
    write_sys(cpu, SYS_REG_FPST, 0x323);

    cpu->reg.pc = 0x100;
    decoded.type_f.reg1 = 1;
    decoded.type_f.reg2 = 2;
    decoded.type_f.reg3 = 4;
    decoded.type_f.subopcode = 0;
    cpu->reg.r[1] = 0;
    cpu->reg.r[2] = ONE;
    cpu->reg.r[4] = 42;
    CHECK(!op_exec_divf_s_F(cpu));
    CHECK(cpu->reg.pc == 0x104 && cpu->reg.r[4] == 42);
    CHECK(sys[SYS_REG_FPEPC] == 0x100 && sys[SYS_REG_FPEC] == 1);
    CHECK(sys[SYS_REG_FPSR] == 0x814a2103 && sys[SYS_REG_FPST] == 0x823);
    CHECK(clock.target_device->intc.pending == 1);
    device_supply_clock_intc(&clock);
    CHECK(cpu->reg.pc == 0x104 && sys[SYS_REG_FPEC] == 1);
    CHECK(!op_exec_addf_s_F(cpu) && !op_exec_divf_s_F(cpu));
    CHECK(cpu->reg.pc == 0x10c && cpu->reg.r[4] == 42);
    CHECK(sys[SYS_REG_FPSR] == 0x814a2103 && sys[SYS_REG_FPEPC] == 0x100);
    CHECK(clock.target_device->intc.pending == 1);
    CHECK(!op_exec_trfsr_F(cpu) && CPU_ISSET_Z(&cpu->reg));
    decoded.type10.gen1 = 4;
    CHECK(!op_exec_ei_10(cpu) && !CPU_ISSET_ID(&cpu->reg));
    CPU_SET_NP(&cpu->reg);
    device_supply_clock_intc(&clock);
    CHECK(sys[SYS_REG_FPEC] == 1 && cpu->reg.pc == 0x114);
    CPU_CLR_NP(&cpu->reg);
    device_supply_clock_intc(&clock);
    CHECK(!sys[SYS_REG_FPEC] && cpu->reg.pc == 0x70);
    CHECK(sys[SYS_REG_EIPC] == 0x114 && sys[SYS_REG_EIIC] == 0x72);
    CHECK(CPU_ISSET_ID(&cpu->reg));
    intc_clr_ei(0);
    decoded.type_f.reg1 = 1;
    decoded.type_f.reg2 = 2;
    decoded.type_f.reg3 = 4;
    CHECK(!op_exec_divf_s_F(cpu) && sys[SYS_REG_FPEC] == 1);
    write_sys(cpu, SYS_REG_FPEC, 0);
    CHECK(!sys[SYS_REG_FPEC] && !clock.target_device->intc.pending);
    CPU_CLR_ID(&cpu->reg);
    device_supply_clock_intc(&clock);
    CHECK(cpu->reg.pc == 0x78);

    write_sys(cpu, SYS_REG_FPSR, 0x220100);
    CPU_SET_ID(&cpu->reg);
    CPU_SET_NP(&cpu->reg);
    decoded.type_f.reg1 = 1;
    decoded.type_f.reg2 = 2;
    decoded.type_f.reg3 = 4;
    cpu->reg.r[2] = ONE;
    CHECK(op_exec_divf_s_F(cpu) < 0);
    CHECK(cpu->reg.pc == 0x7c && cpu->reg.r[4] == 42);
    CHECK(cpu_illegal_access(0) && cpu->reg.pc == 0x70);
    CHECK(sys[SYS_REG_EIIC] == 0x71 && sys[SYS_REG_EIPC] == 0x7c);
    CHECK(sys[SYS_REG_FPEPC] == 0x7c && !sys[SYS_REG_FPEC]);
    intc_clr_ei(0);
    write_sys(cpu, SYS_REG_FPSR, 0x220044);
    decoded.type_f.reg1 = 1;
    decoded.type_f.reg2 = 2;
    decoded.type_f.reg3 = 4;
    cpu->reg.r[1] = MIN;
    cpu->reg.r[2] = 0x3f000000;
    CHECK(op_exec_mulf_s_F(cpu) < 0 && cpu->reg.r[4] == 42);
    CHECK(sys[SYS_REG_FPST] == 0x304 && sys[SYS_REG_FPSR] == 0x220c44);
    CHECK(cpu_illegal_access(0) && cpu->reg.pc == 0x70);
    intc_clr_ei(0);
    sys[SYS_REG_PSW] = 0;
    CHECK(op_exec_trfsr_F(cpu) < 0 && cpu_illegal_access(0));
    CHECK(cpu->reg.pc == 0x80 && sys[SYS_REG_FEIC] == 0x80 && sys[SYS_REG_FEPC] == 0x70);
    intc_clr_fe(0);
    decoded.type9.gen = SYS_REG_FPCC;
    decoded.type9.reg2 = 2;
    decoded.type9.rfu2 = 0;
    CHECK(op_exec_stsr(cpu) < 0 && cpu_illegal_access(0));
    CHECK(sys[SYS_REG_FEIC] == 0x80 && sys[SYS_REG_FEPC] == 0x80);
    intc_clr_fe(0);
    sys[SYS_REG_PSW] = CPU_PSW_UM | 0x10000;
    CHECK(!op_exec_stsr(cpu) && cpu->reg.r[2] == 0);
    decoded.type9.gen = SYS_REG_FPSR;
    CHECK(op_exec_stsr(cpu) == 0 && cpu->current_code_exception.exception_type == ExceptionId_PIE);
    device_destroy_intc(&clock.target_device->intc);
}

int main(void)
{
    special_values();
    rounding();
    interrupts();
    puts("100000 random triples, 1728 edge triples, four rounding modes, all half encodings, FP exceptions passed");
    return 0;
}
