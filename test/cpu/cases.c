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
#include "machine.h"
#include "encodings.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { CU0 = 1 << 16 };
static State reset;
static unsigned cases, steps, errors;
static unsigned successes[OP_EXEC_TABLE_NUM];

static void encode(uint16 *code, OpCodeId id, unsigned r1, unsigned r2, unsigned r3)
{
    const Encoding *op = &encodings[id];
    code[0] = op->first;
    code[1] = op->second;
    code[2] = 0;
    if (op->fields & R1) code[0] |= r1;
    if (op->fields & R2) code[0] |= r2 << 11;
    if (op->fields & R3) code[1] |= r3 << 11;
}

static uint16 *start(State *state, OpCodeId id)
{
    *state = reset;
    if (encodings[id].format == OP_CODE_FORMAT_F)
        sys_get_cpu_base(&state->cpu.core.reg)->r[SYS_REG_PSW] |= CU0;
    uint16 *code = &state->rom[ENTRY / 2];
    encode(code, id, 4, 6, 8);
    return code;
}

static void verify(uint16 *code, OpCodeId id)
{
    OpDecodedCodeType decoded = {0};
    OperationCodeType op;
    int ret = op_parse(code, &decoded, &op);
    if (id == OpCodeId_Num && ret < 0) return;
    if (ret == 0 && op.code_id == id && op.format_id == encodings[id].format) return;
    fprintf(stderr, "%04x %04x %04x expected id %d, decoded id %d format %d\n",
            code[0], code[1], code[2], id, ret < 0 ? -1 : (int)op.code_id,
            ret < 0 ? -1 : (int)op.format_id);
    exit(1);
}

static const struct {
    const char *name;
    Runner run;
} runners[] = {
    { "again", interpret }, { "cached", interpret_cached }, { "batch", batch },
#ifdef ATHRILL_ENABLE_JIT
    { "jit", jit },
#endif
};

/* Every runner has to do what the interpreter does. */
static Result compare(const State *state, unsigned limit)
{
    Result a, b;
    interpret(state, limit, &a);
    for (unsigned i = 0; i < sizeof runners / sizeof *runners; i++) {
        runners[i].run(state, limit, &b);
        const char *field = difference(&a, &b);
        if (field) {
            const uint16 *code = &state->rom[state->cpu.core.reg.pc / 2];
            fprintf(stderr, "Case %u, %04x %04x %04x, limit %u, %s: difference in %s\n",
                    cases, code[0], code[1], code[2], limit, runners[i].name, field);
            exit(1);
        }
    }
    cases++;
    steps += a.steps;
    errors += a.error != STD_E_OK;
    return a;
}

static Result single(State *state, OpCodeId id, Std_ReturnType expected)
{
    uint16 *code = &state->rom[ENTRY / 2];
    verify(code, id);
    Result result = compare(state, 1);
    if (result.steps != 1 || result.error != expected) {
        fprintf(stderr, "Case %u id %d %04x %04x %04x returned %u, expected %u\n",
                cases, id, code[0], code[1], code[2], result.error, expected);
        exit(1);
    }
    if (expected == STD_E_OK) successes[id]++;
    return result;
}

static bool stub(OpCodeId id)
{
    return id == OpCodeId_CEILF_DW_F || id == OpCodeId_FLOORF_DL_F ||
           id == OpCodeId_FLOORF_DUL_F || id == OpCodeId_FLOORF_DUW_F ||
           id == OpCodeId_FLOORF_DW_F;
}

static void coverage(void)
{
    unsigned covered = 0, successful = 0;
    bool missing = FALSE;
    for (OpCodeId id = 0; id < OP_EXEC_TABLE_NUM; id++) {
        const Encoding *op = &encodings[id];
        if (executions[id]) {
            covered++;
            successful += successes[id] != 0;
            if (!successes[id]) printf("Only errors for %s\n", op->name);
        } else {
            printf("Never ran %d %s (%s)\n", id, op->name ? op->name : "unknown",
                   op->reason ? op->reason : "missing");
        }
        if (op->reason ? op_exec_table[id].exec != NULL : !executions[id] || (!successes[id] && !stub(id)))
            missing = TRUE;
    }
    printf("%u of %u IDs executed, %u returned success\n", covered, OP_EXEC_TABLE_NUM, successful);
    if (missing) exit(1);
}

static void baseline(void)
{
    for (OpCodeId id = 0; id < OP_EXEC_TABLE_NUM; id++) {
        if (!op_exec_table[id].exec) continue;
        if (!encodings[id].name) {
            fprintf(stderr, "Missing encoding for id %d\n", id);
            exit(1);
        }
        State state;
        uint16 *code = start(&state, id);
        CpuRegisterType *reg = &state.cpu.core.reg;

        if (id == OpCodeId_CALLT_2) sys_get_cpu_base(reg)->r[SYS_REG_CTBP] = RAM_BASE;
        if (id == OpCodeId_SWITCH_1) {
            reg->r[4] = 1;
            code[2] = 3;
        }
        if (id == OpCodeId_Bcond_3) code[0] |= 0x25;
        if (id == OpCodeId_Bcond_7) code[0] |= 5;
        if (id == OpCodeId_LOOP_7) code[1] |= 4;
        if (id == OpCodeId_ROTL_7) code[0] |= 1;
        if (id == OpCodeId_JR_5 || id == OpCodeId_JARL_5 ||
            id == OpCodeId_JR_6 || id == OpCodeId_JARL_6 || id == OpCodeId_JMP_6)
            code[1] = 8;
        if (id == OpCodeId_JMP_1 || id == OpCodeId_JARL_11) reg->r[4] = ENTRY + 8;
        if (id == OpCodeId_MOV_6) {
            code[1] = 0x5678;
            code[2] = 0x1234;
        }
        single(&state, id, stub(id) ? STD_E_EXEC : STD_E_OK);
    }
}

static const uint32 edges[] = {
    0, 1, 0xffffffff, 0x7fffffff, 0x80000000, 0xffff, 0x8000, 31, 32
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static void arithmetic(void)
{
    const OpCodeId ops[] = {
        OpCodeId_ADD_1, OpCodeId_SUB_1, OpCodeId_SUBR_1, OpCodeId_CMP_1,
        OpCodeId_AND_1, OpCodeId_OR_1, OpCodeId_XOR_1, OpCodeId_TST_1,
        OpCodeId_NOT_1, OpCodeId_MOV_1, OpCodeId_MULH_1, OpCodeId_DIVH_1,
        OpCodeId_SATADD_1, OpCodeId_SATSUB_1, OpCodeId_SATSUBR_1,
        OpCodeId_MUL_11, OpCodeId_MULU_11, OpCodeId_DIV_11, OpCodeId_DIVQ_11,
        OpCodeId_DIVU_11, OpCodeId_DIVQU_11, OpCodeId_DIVH_11, OpCodeId_DIVHU_11,
        OpCodeId_SATADD_11, OpCodeId_SATSUB_11, OpCodeId_MAC_11, OpCodeId_MACU_11
    };
    for (unsigned i = 0; i < COUNT(ops); i++) {
        OpCodeId id = ops[i];
        for (unsigned j = 0; j < COUNT(edges); j++) {
            State state;
            start(&state, id);
            sint32 *r = state.cpu.core.reg.r;
            r[4] = edges[j];
            r[6] = edges[(j + 3) % COUNT(edges)];
            r[8] = edges[j];
            r[9] = edges[j];
            if ((id == OpCodeId_DIVH_1 || id == OpCodeId_DIVH_11 || id == OpCodeId_DIVHU_11)
                && edges[j] == 0x80000000)
                r[4] = 0;
            single(&state, id, STD_E_OK);
        }
    }
}

static void register_cases(void)
{
    const unsigned regs[][3] = {{4, 4, 8}, {0, 6, 8}, {4, 0, 8}, {4, 6, 0}};
    const OpCodeId ids[] = {
        OpCodeId_ADD_1, OpCodeId_MOV_1, OpCodeId_XOR_1, OpCodeId_ADD_2,
        OpCodeId_ADDI_6, OpCodeId_MUL_11, OpCodeId_SHL_11, OpCodeId_ADDF_S_F
    };
    for (unsigned i = 0; i < COUNT(ids); i++) {
        for (unsigned j = 0; j < COUNT(regs); j++) {
            State state;
            uint16 *code = start(&state, ids[i]);
            encode(code, ids[i], regs[j][0], regs[j][1], regs[j][2]);
            state.cpu.core.reg.r[4] = 1;
            if (ids[i] == OpCodeId_ADD_2) code[0] |= 1;
            if (ids[i] == OpCodeId_ADDI_6) code[1] = 1;
            single(&state, ids[i], STD_E_OK);
        }
    }
}

static void immediates(void)
{
    for (OpCodeId id = 0; id < OP_EXEC_TABLE_NUM; id++) {
        const Encoding *op = &encodings[id];
        if (op->reason || (op->format != OP_CODE_FORMAT_2 &&
            (op->format != OP_CODE_FORMAT_6 || !(op->fields & R2)))) continue;
        for (unsigned j = 0; j < COUNT(edges); j++) {
            State state;
            uint16 *code = start(&state, id);
            if (op->format == OP_CODE_FORMAT_2) code[0] |= edges[j] & 31;
            else code[1] = edges[j];
            state.cpu.core.reg.r[6] = 0x80000001;
            single(&state, id, STD_E_OK);
        }
    }
}

static void shifts(void)
{
    const OpCodeId ids[] = {
        OpCodeId_SHL_9, OpCodeId_SHR_9, OpCodeId_SAR_9,
        OpCodeId_SHL_11, OpCodeId_SHR_11, OpCodeId_SAR_11, OpCodeId_ROTL_7
    };
    const unsigned counts[] = {0, 1, 31, 32};
    for (unsigned i = 0; i < COUNT(ids); i++) {
        for (unsigned j = 0; j < COUNT(counts); j++) {
            State state;
            uint16 *code = start(&state, ids[i]);
            state.cpu.core.reg.r[4] = counts[j];
            state.cpu.core.reg.r[6] = 0x80000001;
            if (ids[i] == OpCodeId_ROTL_7) {
                code[0] |= 4;
                code[1] |= 2;
            }
            single(&state, ids[i], STD_E_OK);
        }
    }
}
static void conditions(void)
{
    const OpCodeId ids[] = {
        OpCodeId_Bcond_3, OpCodeId_Bcond_7, OpCodeId_SETF_9, OpCodeId_SASF_9,
        OpCodeId_CMOV_11, OpCodeId_CMOV_12, OpCodeId_ADF_11, OpCodeId_SBF_11
    };
    for (unsigned i = 0; i < COUNT(ids); i++) {
        OpCodeId id = ids[i];
        for (unsigned cond = 0; cond < 16; cond++) {
            for (unsigned flags = 0; flags < 32; flags++) {
                State state;
                uint16 *code = start(&state, id);
                sys_get_cpu_base(&state.cpu.core.reg)->r[SYS_REG_PSW] = flags;
                if (id == OpCodeId_Bcond_3) {
                    code[0] |= cond | (flags & 1 ? 0xf840 : 0x40);
                } else if (id == OpCodeId_Bcond_7) {
                    code[0] |= cond | (flags & 1 ? 0x10 : 0);
                    code[1] |= flags & 1 ? 0xfff8 : 8;
                } else if (id == OpCodeId_SETF_9 || id == OpCodeId_SASF_9) {
                    code[0] |= cond;
                } else {
                    code[1] |= cond << 1;
                    if (cond == 13 && id == OpCodeId_ADF_11) id = OpCodeId_SATADD_11;
                    if (cond == 13 && id == OpCodeId_SBF_11) id = OpCodeId_SATSUB_11;
                }
                single(&state, id, STD_E_OK);
                id = ids[i];
            }
        }
    }
}

static void memory(void)
{
    const int displacements[] = {0, 8, -8};
    for (OpCodeId id = 0; id < OP_EXEC_TABLE_NUM; id++) {
        const Encoding *op = &encodings[id];
        if (op->reason) continue;
        if (op->format == OP_CODE_FORMAT_4) {
            State state;
            uint16 *code = start(&state, id);
            code[0] |= 4;
            single(&state, id, STD_E_OK);
            continue;
        }
        if (op->format != OP_CODE_FORMAT_8 && op->format != OP_CODE_FORMAT_14 &&
            (op->format != OP_CODE_FORMAT_7 || op->first >= 0x07e0 || op->first < 0x0700) &&
            id != OpCodeId_LD_HU_7) continue;
        for (unsigned j = 0; j < COUNT(displacements); j++) {
            State state;
            uint16 *code = start(&state, id);
            unsigned disp = displacements[j];
            state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE / 2;
            state.cpu.core.reg.r[6] = 0x8000ffff;
            state.cpu.core.reg.r[8] = 0x7fffffff;
            if (op->format == OP_CODE_FORMAT_14) {
                code[1] |= (disp & 0x7f) << 4;
                code[2] = disp >> 7;
            } else {
                code[1] |= disp;
                if (op->format == OP_CODE_FORMAT_8) code[0] |= 7 << 11;
            }
            single(&state, id, STD_E_OK);
        }
    }
    const OpCodeId byte_ops[] = {OpCodeId_LD_B_7, OpCodeId_ST_B_7, OpCodeId_LD_BU_7,
                                 OpCodeId_LD_B_14, OpCodeId_ST_B_14, OpCodeId_LD_BU_14};
    for (unsigned i = 0; i < COUNT(byte_ops); i++) {
        State state;
        start(&state, byte_ops[i]);
        state.cpu.core.reg.r[4] = RAM_BASE;
        single(&state, byte_ops[i], STD_E_OK);
        state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE - 1;
        single(&state, byte_ops[i], STD_E_OK);
    }
    State state;
    start(&state, OpCodeId_ST_W_7);
    state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE;
    single(&state, OpCodeId_ST_W_7, STD_E_EXEC);
    start(&state, OpCodeId_LD_B_7);
    state.cpu.core.reg.r[4] = RAM_BASE - 1;
    single(&state, OpCodeId_LD_B_7, STD_E_EXEC);
}

static void system_cases(void)
{
    State state;
    uint16 *code = start(&state, OpCodeId_NOP_1);
    code[0] = 0x8040;
    single(&state, OpCodeId_Num, STD_E_DECODE);
    const OpCodeId ids[] = {OpCodeId_EI_10, OpCodeId_DI_10, OpCodeId_LDSR_9, OpCodeId_STSR_9,
                            OpCodeId_EIRET_10, OpCodeId_FERET_10, OpCodeId_RETI_10,
                            OpCodeId_TRAP_10, OpCodeId_SYSCALL_10, OpCodeId_HALT_10};
    for (unsigned i = 0; i < COUNT(ids); i++) {
        for (unsigned bit = 0; bit < 2; bit++) {
            code = start(&state, ids[i]);
            CpuRegisterType *reg = &state.cpu.core.reg;
            uint32 *sys = sys_get_cpu_base(reg)->r;
            sys[SYS_REG_PSW] = bit ? CPU_PSW_NP | CPU_PSW_EP | CPU_PSW_ID | CPU_PSW_EBV : 0;
            sys[SYS_REG_EIPC] = 0x120;
            sys[SYS_REG_FEPC] = 0x140;
            sys[SYS_REG_EIPSW] = CPU_PSW_CY;
            sys[SYS_REG_FEPSW] = CPU_PSW_Z;
            if (ids[i] == OpCodeId_TRAP_10) code[0] |= bit << 4;
            if (ids[i] == OpCodeId_SYSCALL_10) {
                *cpu_get_sysreg2(&reg->sys, SYS_GRP_1, SYS_REG_SCBP) = RAM_BASE;
                *cpu_get_sysreg2(&reg->sys, SYS_GRP_1, SYS_REG_SCCFG) = bit;
            }
            single(&state, ids[i], STD_E_OK);
        }
    }
    for (unsigned i = 0; i < 4; i++) {
        code = start(&state, ids[i]);
        sys_get_cpu_base(&state.cpu.core.reg)->r[SYS_REG_PSW] = CPU_PSW_UM;
        if (i >= 2) code[1] |= 1 << 11;
        Result result = single(&state, ids[i], (Std_ReturnType)-1);
        CodeExceptionType exception = result.state.cpu.core.current_code_exception;
        if (!exception.is_code_exception || exception.exception_type != ExceptionId_PIE)
            exit(1);
    }
}

static void floating_point(void)
{
    const uint32 singles[] = {
        0, 0x80000000, 0x7fc00001, 0x7f800000, 0xff800000,
        1, 0x80000001, 0x3fc00000, 0xbf800000
    };
    const uint64 doubles[] = {
        0, 0x8000000000000000ULL, 0x7ff8000000000001ULL, 0x7ff0000000000000ULL,
        0xfff0000000000000ULL, 1, 0x8000000000000001ULL, 0x3ff8000000000000ULL,
        0xbff0000000000000ULL
    };
    for (OpCodeId id = 0; id < OP_EXEC_TABLE_NUM; id++) {
        const Encoding *op = &encodings[id];
        if (op->reason || op->format != OP_CODE_FORMAT_F || stub(id)) continue;
        for (unsigned j = 0; j < COUNT(singles); j++) {
            State state;
            start(&state, id);
            sint32 *r = state.cpu.core.reg.r;
            bool wide = (op->second & 0x10) && op->second < 0x480 && id != OpCodeId_CVTF_SD_F;
            for (unsigned n = 4; n <= 10; n += 2) {
                unsigned k = n == 6 ? j : (j + 1) % COUNT(singles);
                r[n] = wide ? (uint32)doubles[k] : singles[k];
                r[n + 1] = doubles[k] >> 32;
            }
            single(&state, id, STD_E_OK);
        }
    }
}

static uint32 random_word(void)
{
    static uint32 seed = 0x850f1a;
    seed = seed * 1664525U + 1013904223U;
    return seed;
}

static void sequences(void)
{
    const OpCodeId ops[] = {
        OpCodeId_ADD_1, OpCodeId_SUB_1, OpCodeId_AND_1, OpCodeId_OR_1, OpCodeId_XOR_1,
        OpCodeId_MOV_1, OpCodeId_SHL_9, OpCodeId_SAR_9, OpCodeId_ST_W_7, OpCodeId_LD_W_7
    };
    for (unsigned i = 0; i < 64; i++) {
        State state = reset;
        sint32 *r = state.cpu.core.reg.r;
        r[4] = random_word();
        r[6] = random_word();
        r[10] = 2 + random_word() % 5;
        uint16 *code = &state.rom[ENTRY / 2];
        unsigned words = 0;
        for (unsigned j = 0; j < 6; j++) {
            OpCodeId id = ops[random_word() % COUNT(ops)];
            bool access = id == OpCodeId_LD_W_7 || id == OpCodeId_ST_W_7;
            encode(code + words, id, access ? 3 : 4, 6, 8);
            verify(code + words, id);
            words += OpFormatSize[encodings[id].format] / 2;
        }
        encode(code + words, OpCodeId_Bcond_3, 0, 0, 0);
        code[words] |= 0x25;
        verify(code + words++, OpCodeId_Bcond_3);
        encode(code + words, OpCodeId_NOP_1, 0, 0, 0);
        verify(code + words++, OpCodeId_NOP_1);
        encode(code + words, OpCodeId_ADD_2, 0, 10, 0);
        code[words] |= 31;
        verify(code + words++, OpCodeId_ADD_2);
        unsigned disp = (0U - words) & 255;
        encode(code + words, OpCodeId_Bcond_3, 0, 0, 0);
        code[words] |= (disp >> 3) << 11 | (disp & 7) << 4 | 10;
        verify(code + words++, OpCodeId_Bcond_3);
        encode(code + words, OpCodeId_HALT_10, 0, 0, 0);
        verify(code + words, OpCodeId_HALT_10);
        Result result = compare(&state, 64);
        if (result.error || !result.state.cpu.core.is_halt ||
            result.steps != (unsigned)r[10] * 9 + 1 ||
            result.state.cpu.core.reg.pc != ENTRY + words * 2 + 4) {
            fprintf(stderr, "Sequence %u failed to reach HALT in %u steps\n", i, result.steps);
            exit(1);
        }
    }
}

#ifdef ATHRILL_ENABLE_JIT
static void check_batch(const Batch *reference, const Batch *actual)
{
    Result a = { .state = reference->state, .error = reference->error, .steps = reference->executed };
    Result b = { .state = actual->state, .error = actual->error, .steps = actual->executed };
    const char *field = difference(&a, &b);
    if (reference->decoded != actual->decoded) field = "decoded instruction";
    if (reference->executed != actual->executed) field = "executed";
    if (reference->clock != actual->clock) field = "batch clock";
    if (field) {
        fprintf(stderr, "JIT batch ending at %x differs in %s\n", reference->pc, field);
        exit(1);
    }
}
#endif

static void warm_batch(const State *warm, const State *state, unsigned limit, unsigned runs)
{
#ifdef ATHRILL_ENABLE_JIT
    Batch reference = one_batch(state, limit);
    Batch actual = jit_batch(warm, state, limit);
    check_batch(&reference, &actual);
    if (actual.runs != runs) {
        fprintf(stderr, "Expected %u JIT runs at %x, got %llu\n", runs, state->cpu.core.reg.pc,
                (unsigned long long)actual.runs);
        exit(1);
    }
#endif
}

static void expect_batch(const State *state, uint64 max_clocks, uint64 executed, Std_ReturnType error)
{
    Batch result = one_batch(state, max_clocks);
#ifdef ATHRILL_ENABLE_JIT
    Batch compiled = jit_batch(state, state, max_clocks);
    check_batch(&result, &compiled);
#endif
    if (result.executed == executed && result.clock == executed && result.error == error) return;
    fprintf(stderr, "Batch of %04x: %llu run, %llu clocks, error %u; expected %llu, error %u\n",
            state->rom[ENTRY / 2], (unsigned long long)result.executed, (unsigned long long)result.clock,
            result.error, (unsigned long long)executed, error);
    exit(1);
}

/* The first instruction after a tick can already need the next one. */
static void expect_after_first(const State *state, uint64 expected)
{
    uint64 executed = batch_after_first(state, 20);
    if (executed == expected) return;
    fprintf(stderr, "%llu instructions ran after the first one, %04x\n", (unsigned long long)executed,
            state->rom[ENTRY / 2]);
    exit(1);
}

/* Where a batch ends: at its limit, and after what the devices have to know. */
static void batch_ends(void)
{
    const OpCodeId ends[] = {
        OpCodeId_EI_10, OpCodeId_DI_10, OpCodeId_LDSR_9, OpCodeId_EIRET_10, OpCodeId_FERET_10, OpCodeId_RETI_10,
        OpCodeId_TRAP_10, OpCodeId_FETRAP_1, OpCodeId_SYSCALL_10, OpCodeId_HALT_10,
        OpCodeId_RIE_1, OpCodeId_RIE_10
    };
    State state;
    start(&state, OpCodeId_NOP_1);     /* only NOPs follow, in all cases */
    expect_batch(&state, 0, 0, STD_E_OK);
    expect_batch(&state, 1, 1, STD_E_OK);
    expect_batch(&state, 20, 20, STD_E_OK);
    for (unsigned i = 0; i < COUNT(ends); i++) {
        start(&state, ends[i]);
        *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_1, SYS_REG_SCBP) = RAM_BASE;
        expect_batch(&state, 20, 1, STD_E_OK);
        expect_after_first(&state, 0);
    }
    start(&state, OpCodeId_SNOOZE_10);
    expect_batch(&state, 20, 20, STD_E_OK);
    expect_after_first(&state, 20);
    start(&state, OpCodeId_STSR_9);
    expect_batch(&state, 20, 20, STD_E_OK);
    const OpCodeId accesses[] = { OpCodeId_LD_W_7, OpCodeId_ST_W_7 };
    for (unsigned i = 0; i < COUNT(accesses); i++) {
        start(&state, accesses[i]);
        expect_batch(&state, 20, 20, STD_E_OK);
        state.cpu.core.reg.r[4] = PLLS;
        expect_batch(&state, 20, 1, STD_E_OK);
        expect_after_first(&state, 0);
        state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE;
        expect_batch(&state, 20, 1, STD_E_EXEC);
        expect_after_first(&state, 0);
    }
    start(&state, OpCodeId_NOP_1);
    state.cpu.core.is_halt = TRUE;
    expect_batch(&state, 20, 0, STD_E_OK);
    state.cpu.core.is_halt = FALSE;
    state.cpu.core.fatal_error = TRUE;
    expect_batch(&state, 20, 1, STD_E_INVALID);
}

static void flag_cases(void)
{
    State state;
    uint16 *code = start(&state, OpCodeId_CMP_1);
    encode(code + 1, OpCodeId_ADD_1, 6, 9, 0);
    encode(code + 2, OpCodeId_ADD_2, 0, 8, 0);
    code[2] |= 1;
    encode(code + 3, OpCodeId_SETF_9, 0, 10, 0);
    code[3] |= 2;
    encode(code + 5, OpCodeId_ADD_1, 6, 8, 0);
    encode(code + 6, OpCodeId_HALT_10, 0, 0, 0);
    state.cpu.core.reg.r[8] = -1;
    state.cpu.core.reg.r[6] = state.cpu.core.reg.r[4];
    compare(&state, 1);
    compare(&state, 3);
    expect_batch(&state, 5, 5, STD_E_OK);
    Result result = compare(&state, 6);
    if (result.state.cpu.core.reg.r[10] != 1) {
        fprintf(stderr, "SETF lost the preceding ADD flags\n");
        exit(1);
    }
#ifdef ATHRILL_ENABLE_JIT
    Batch short_run = jit_batch(&state, &state, 1);
    if (short_run.runs != 1 || short_run.executed != 1 || short_run.pc != ENTRY + 2 ||
        short_run.state.cpu.core.reg.sys.grp[0][0].r[SYS_REG_PSW] != (CPU_PSW_Z | CPU_PSW_ID)) {
        fprintf(stderr, "Short block lost the first instruction's flags\n");
        exit(1);
    }
#endif

    code = start(&state, OpCodeId_SHL_2);
    code[0] |= 1;
    encode(code + 1, OpCodeId_ANDI_6, 8, 9, 0);
    code[2] = 1;
    encode(code + 3, OpCodeId_Bcond_3, 0, 0, 0);
    code[3] |= 0x21;
    state.cpu.core.reg.r[6] = 0x80000000;
    result = compare(&state, 3);
    if (result.state.cpu.core.reg.pc != ENTRY + 10) {
        fprintf(stderr, "ANDI lost the preceding shift carry\n");
        exit(1);
    }
}

static void late_exit(void)
{
    State state;
    uint16 *code = start(&state, OpCodeId_ADD_1);
    encode(code + 1, OpCodeId_MOV_1, 6, 0, 0);
    encode(code + 2, OpCodeId_MOV_1, 0, 9, 0);
    encode(code + 3, OpCodeId_LD_W_7, 4, 10, 0);
    encode(code + 5, OpCodeId_ADD_2, 0, 11, 0);
    code[5] |= 1;
    encode(code + 6, OpCodeId_ANDI_6, 8, 12, 0);
    code[7] = 1;
    encode(code + 8, OpCodeId_LD_W_7, 5, 7, 0);
    encode(code + 10, OpCodeId_ADD_2, 0, 11, 0);
    code[10] |= 1;
    encode(code + 11, OpCodeId_HALT_10, 0, 0, 0);
    state.cpu.core.reg.r[11] = -1;
    state.clock = UINT64_MAX - 4;
    state.cpu.elaps = UINT64_MAX - 5;
    state.cpu.core.reg.r[5] = RAM_BASE;
#ifdef ATHRILL_ENABLE_JIT
    State warm = state;
#endif
    for (unsigned error = 0; error <= 1; error++) {
        state.cpu.core.reg.r[5] = error ? RAM_BASE + RAM_SIZE - 3 : PLLS;
        expect_batch(&state, 20, 7, error ? STD_E_EXEC : STD_E_OK);
#ifdef ATHRILL_ENABLE_JIT
        Batch actual = jit_batch(&warm, &state, 20);
        Batch reference = one_batch(&state, 20);
        check_batch(&reference, &actual);
        if (actual.runs != 1) {
            fprintf(stderr, "Late exit took more than one JIT run\n");
            exit(1);
        }
#endif
    }
}

static void block_cases(void)
{
    State state;
    uint16 *code = start(&state, OpCodeId_ADD_1);
    encode(code + 1, OpCodeId_MOV_1, 6, 8, 0);
    encode(code + 2, OpCodeId_Bcond_3, 0, 0, 0);
    code[2] |= 0x25;
    encode(code + 3, OpCodeId_HALT_10, 0, 0, 0);
    encode(code + 4, OpCodeId_ADD_1, 6, 8, 0);
    encode(code + 5, OpCodeId_MOV_1, 8, 9, 0);
    encode(code + 6, OpCodeId_HALT_10, 0, 0, 0);
    state.clock = UINT64_MAX - 2;
    compare(&state, 1);
    compare(&state, 4);
    compare(&state, 6);
    expect_batch(&state, 1, 1, STD_E_OK);
    expect_batch(&state, 2, 2, STD_E_OK);
    expect_batch(&state, 4, 4, STD_E_OK);
    expect_batch(&state, 5, 5, STD_E_OK);
    expect_batch(&state, 20, 6, STD_E_OK);
#ifdef ATHRILL_ENABLE_JIT
    if (jit_batch(&state, &state, 4).runs != 1) {
        fprintf(stderr, "Linked blocks returned to the caller\n");
        exit(1);
    }
#endif

    code = start(&state, OpCodeId_Bcond_3);
    code[0] |= 5;
    compare(&state, 257);
    expect_batch(&state, 257, 257, STD_E_OK);
#ifdef ATHRILL_ENABLE_JIT
    if (jit_batch(&state, &state, 257).runs != 1) exit(1);
#endif

    const OpCodeId accesses[] = { OpCodeId_LD_W_7, OpCodeId_ST_W_7 };
    for (unsigned i = 0; i < COUNT(accesses); i++) {
        code = start(&state, OpCodeId_ADD_1);
        encode(code + 1, accesses[i], 4, 6, 0);
        encode(code + 3, OpCodeId_MOV_1, 6, 8, 0);
        encode(code + 4, OpCodeId_HALT_10, 0, 0, 0);
#ifdef ATHRILL_ENABLE_JIT
        State warm = state;
        Batch direct = jit_batch(&warm, &warm, 20);
        if (direct.runs != 1 || direct.bus_accesses != 0) {
            fprintf(stderr, "RAM access went through the bus\n");
            exit(1);
        }
#endif
        state.cpu.core.reg.r[4] = PLLS;
        expect_batch(&state, 20, 2, STD_E_OK);
#ifdef ATHRILL_ENABLE_JIT
        Batch device = jit_batch(&warm, &state, 20);
        if (device.executed != 2 || device.clock != 2 || device.error != STD_E_OK ||
            device.pc != ENTRY + 6 || device.bus_accesses != 1 || device.runs != 1) {
            fprintf(stderr, "Device access in a compiled block\n");
            exit(1);
        }
#endif
        Result result = compare(&state, 4);
        if (result.state.device_clock != state.clock + 2) exit(1);
        state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE - 3;
#ifdef ATHRILL_ENABLE_JIT
        Batch error = jit_batch(&warm, &state, 20);
        if (error.executed != 2 || error.clock != 2 || error.error != STD_E_EXEC ||
            error.pc != ENTRY + 2 || error.runs != 1) {
            fprintf(stderr, "Access error in a compiled block\n");
            exit(1);
        }
#endif
        expect_batch(&state, 20, 2, STD_E_EXEC);
        compare(&state, 4);
        state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE - 4;
        expect_batch(&state, 20, 4, STD_E_OK);
        compare(&state, 4);
        state.cpu.core.reg.r[4] = 0;
        expect_batch(&state, 20, i ? 2 : 4, i ? STD_E_EXEC : STD_E_OK);
        compare(&state, 4);
    }

    code = start(&state, OpCodeId_LD_W_7);
#ifdef ATHRILL_ENABLE_JIT
    State warm = state;
#endif
    *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_5, SYS_REG_MPM) = 3;
    *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_6, SYS_REG_MPUA0) = ROM_SIZE - 1;
    *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_6, SYS_REG_MPAT0) = 0xe0;
#ifdef ATHRILL_ENABLE_JIT
    Batch protected = jit_batch(&warm, &state, 1);
    if (protected.runs || protected.error != (Std_ReturnType)-1) {
        fprintf(stderr, "JIT bypassed data protection\n");
        exit(1);
    }
#endif
    Result denied = compare(&state, 1);
    if (!denied.state.cpu.core.current_code_exception.is_code_exception ||
        denied.state.cpu.core.current_code_exception.exception_type != ExceptionId_MDP) {
        fprintf(stderr, "Missing data protection exception\n");
        exit(1);
    }

    code = start(&state, OpCodeId_LDSR_9);
    code[0] = 0x07e4;
    code[1] = (SYS_GRP_5 << 11) | 0x20;
    verify(code, OpCodeId_LDSR_9);
    encode(code + 2, OpCodeId_ST_W_7, 3, 6, 0);
    state.cpu.core.reg.r[4] = 3;
    *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_6, SYS_REG_MPUA0) = ROM_SIZE - 1;
    *cpu_get_sysreg2(&state.cpu.core.reg.sys, SYS_GRP_6, SYS_REG_MPAT0) = 0xe0;
    expect_batch(&state, 20, 1, STD_E_OK);
    denied = compare(&state, 2);
    if (denied.state.cpu.core.current_code_exception.exception_type != ExceptionId_MDP ||
        !denied.state.cpu.core.mpu.is_enable_mpu) {
        fprintf(stderr, "LDSR did not protect the next store\n");
        exit(1);
    }

    code = start(&state, OpCodeId_ST_B_7);
    code[1] = 1;
    encode(code + 2, OpCodeId_LD_BU_7, 4, 8, 0);
    code[2] |= 1 << 5;
    verify(code + 2, OpCodeId_LD_BU_7);
    state.cpu.core.reg.r[4] = RAM_BASE + RAM_SIZE - 2;
    state.cpu.core.reg.r[6] = 0x1234abcd;
    compare(&state, 2);

    code = start(&state, OpCodeId_SHL_11);
    encode(code, OpCodeId_SHL_11, 4, 6, 6);
    state.cpu.core.reg.r[4] = 1;
    state.cpu.core.reg.r[6] = 0x80000000;
    single(&state, OpCodeId_SHL_11, STD_E_OK);
    code = start(&state, OpCodeId_JARL_11);
    encode(code, OpCodeId_JARL_11, 4, 0, 4);
    state.cpu.core.reg.r[4] = ENTRY + 8;
    single(&state, OpCodeId_JARL_11, STD_E_OK);
}

static uint16 *prefix(State *state, OpCodeId id)
{
    uint16 *code = start(state, OpCodeId_LD_W_7);
    encode(code + 2, OpCodeId_MOV_1, 6, 9, 0);
    encode(code + 3, OpCodeId_ADD_1, 6, 8, 0);
    encode(code + 4, OpCodeId_MOV_1, 8, 10, 0);
    encode(code + 5, OpCodeId_CMP_1, 6, 6, 0);
    encode(code + 6, OpCodeId_MOV_1, 6, 11, 0);
    encode(code + 7, id, 5, 6, 12);
    verify(code + 7, id);
    state->cpu.core.reg.r[5] = RAM_BASE + 8;
    return code + 7;
}

static void exception_cases(void)
{
    const struct {
        OpCodeId id;
        ExceptionIdType type;
    } faults[] = {
        { OpCodeId_EI_10, ExceptionId_PIE },
        { OpCodeId_LD_W_7, ExceptionId_MAE },
        { OpCodeId_ST_W_7, ExceptionId_MAE },
        { OpCodeId_ADDF_S_F, ExceptionId_UCPOP },
        { OpCodeId_DIVF_S_F, ExceptionId_FPP }
    };
    for (unsigned i = 0; i < COUNT(faults); i++) {
        State warm;
        OpCodeId id = faults[i].id;
        uint16 *code = prefix(&warm, id);
        encode(code + 2, OpCodeId_ADD_1, 6, 13, 0);
        encode(code + 3, OpCodeId_HALT_10, 0, 0, 0);
        TargetCoreType *core = &warm.cpu.core;
        uint32 *sys = sys_get_cpu_base(&core->reg)->r;
        sys[SYS_REG_PSW] |= CU0;
        if (id == OpCodeId_DIVF_S_F) {
            core->reg.r[5] = 0x3f800000;
            core->reg.r[6] = 0x3f800000;
            sys[SYS_REG_FPSR] = 0x220100;
            sys[SYS_REG_FPCFG] = 8;
        }
        State state = warm;
        core = &state.cpu.core;
        sys = sys_get_cpu_base(&core->reg)->r;
        switch (faults[i].type) {
        case ExceptionId_PIE:
            sys[SYS_REG_PSW] |= CPU_PSW_UM;
            break;
        case ExceptionId_MAE:
            core->reg.r[5]++;
            CPU_MCTL(core) &= ~CPU_MCTL_MA;
            break;
        case ExceptionId_UCPOP:
            sys[SYS_REG_PSW] &= ~CU0;
            break;
        case ExceptionId_FPP:
            core->reg.r[5] = 0;
            break;
        default:
            abort();
        }
        Result expected = compare(&state, 6);
        core = &expected.state.cpu.core;
        core->current_code_exception = (CodeExceptionType){ TRUE, faults[i].type };
        core->real_elaps = op_exec_table[id].clocks;
        expected.state.clock++;
        expected.steps++;
        expected.error = (Std_ReturnType)-1;
        if (faults[i].type == ExceptionId_FPP) {
            sys = sys_get_cpu_base(&core->reg)->r;
            sys[SYS_REG_FPSR] = 0x222100;
            sys[SYS_REG_FPST] = 0x800;
            sys[SYS_REG_FPEPC] = ENTRY + 14;
        }
        Result actual = compare(&state, 20);
        const char *field = difference(&expected, &actual);
        if (field || core->reg.pc != ENTRY + 14 || expected.state.cpu.elaps != state.cpu.elaps + 8) {
            fprintf(stderr, "%s exception state differs in %s\n", encodings[id].name,
                    field ? field : "prefix");
            exit(1);
        }
        warm_batch(&warm, &state, 20, 1);
        state.cpu.core.reg.pc = warm.cpu.core.reg.pc = ENTRY + 14;
        warm_batch(&state, &state, 20, 0);
        warm_batch(&warm, &state, 20, 1);
    }
}

/* The interrupt controller accepts FPI at the next tick, so the batch ends there. */
static void fpi_case(void)
{
    State warm;
    uint16 *code = prefix(&warm, OpCodeId_DIVF_S_F);
    encode(code + 2, OpCodeId_ADD_1, 6, 13, 0);
    encode(code + 3, OpCodeId_HALT_10, 0, 0, 0);
    uint32 *sys = sys_get_cpu_base(&warm.cpu.core.reg)->r;
    sys[SYS_REG_PSW] |= CU0;
    sys[SYS_REG_FPSR] = 0x020100;
    sys[SYS_REG_FPCFG] = 8;
    warm.cpu.core.reg.r[5] = 0x3f800000;
    warm.cpu.core.reg.r[6] = 0x3f800000;
    State state = warm;
    state.cpu.core.reg.r[5] = 0;
    Result result = compare(&state, 20);
    sys = sys_get_cpu_base(&result.state.cpu.core.reg)->r;
    if (result.error || !result.state.cpu.core.is_halt || sys[SYS_REG_FPEC] != 1 ||
        sys[SYS_REG_FPEPC] != ENTRY + 14 || result.state.fpi_clock != state.clock + 7) {
        fprintf(stderr, "FPI was not raised at the division\n");
        exit(1);
    }
    expect_batch(&warm, 20, 9, STD_E_OK);
    expect_batch(&state, 20, 7, STD_E_OK);
    state.cpu.core.reg.pc = ENTRY + 14;
    expect_after_first(&state, 0);
    state.cpu.core.reg.pc = ENTRY;
    warm_batch(&warm, &state, 20, 1);
}

static void alignment_cases(void)
{
    const OpCodeId ids[] = { OpCodeId_LD_W_7, OpCodeId_ST_W_7, OpCodeId_LD_W_14, OpCodeId_ST_W_14 };
    for (unsigned i = 0; i < COUNT(ids); i++) {
        State warm;
        uint16 *code = prefix(&warm, ids[i]);
        unsigned size = OpFormatSize[encodings[ids[i]].format] / 2;
        encode(code + size, OpCodeId_HALT_10, 0, 0, 0);
        State state = warm;
        state.cpu.core.reg.r[5]++;
        Result result = compare(&state, 8);
        if (result.error || !result.state.cpu.core.is_halt) exit(1);
        warm_batch(&warm, &state, 20, 2);
        CPU_MCTL(&state.cpu.core) &= ~CPU_MCTL_MA;
        result = compare(&state, 8);
        if (result.error != (Std_ReturnType)-1 || result.steps != 7 ||
            result.state.cpu.core.current_code_exception.exception_type != ExceptionId_MAE) exit(1);
        warm_batch(&warm, &state, 20, 1);
    }
}

static void link_cases(void)
{
    const OpCodeId stores[] = { OpCodeId_ST_W_7, OpCodeId_ST_B_7, OpCodeId_ST_W_14, OpCodeId_ST_B_14 };
    for (unsigned i = 0; i < COUNT(stores); i++) {
        State state;
        uint16 *code = prefix(&state, OpCodeId_LDL_W_7);
        encode(code, OpCodeId_LDL_W_7, 4, 0, 12);
        encode(code + 2, stores[i], 5, 6, 6);
        uint16 *stc = code + 2 + OpFormatSize[encodings[stores[i]].format] / 2;
        encode(stc, OpCodeId_STC_W_7, 4, 0, 8);
        encode(stc + 2, OpCodeId_HALT_10, 0, 0, 0);
        for (unsigned other = 0; other < 2; other++) {
            state.cpu.core.reg.r[5] = RAM_BASE + (other ? 32 : 8);
            Result stored = compare(&state, 8);
            TargetCoreType *core = &stored.state.cpu.core;
            if (stored.error || core->link_addr != RAM_BASE + 4 ||
                core->link_valid != other || stored.state.link_count != other) exit(1);
            Result result = compare(&state, 10);
            core = &result.state.cpu.core;
            if (result.error || core->reg.r[8] != (sint32)other || core->link_valid ||
                result.state.link_count || !core->is_halt) exit(1);
            warm_batch(&state, &state, 20, 2);
        }
    }
    State state;
    uint16 *code = prefix(&state, OpCodeId_LDL_W_7);
    encode(code, OpCodeId_LDL_W_7, 4, 0, 12);
    encode(code + 2, OpCodeId_CLL_10, 0, 0, 0);
    encode(code + 4, OpCodeId_STC_W_7, 4, 0, 8);
    encode(code + 6, OpCodeId_HALT_10, 0, 0, 0);
    Result result = compare(&state, 10);
    if (result.error || result.state.cpu.core.reg.r[8] || result.state.link_count) {
        fprintf(stderr, "CLL failed\n");
        exit(1);
    }
    warm_batch(&state, &state, 20, 1);
}

static void control_cases(void)
{
    const OpCodeId jumps[] = { OpCodeId_JMP_1, OpCodeId_JMP_6, OpCodeId_JARL_11 };
    for (unsigned i = 0; i < COUNT(jumps); i++) {
        State state;
        uint16 *code = prefix(&state, jumps[i]);
        state.cpu.core.reg.r[5] = ENTRY + 33;
        if (jumps[i] == OpCodeId_JMP_6) {
            code[1] = 8;
            state.cpu.core.reg.r[5] -= 8;
        }
        encode(&state.rom[ENTRY / 2 + 16], OpCodeId_HALT_10, 0, 0, 0);
        Result result = compare(&state, 7);
        if (result.state.cpu.core.reg.pc != ENTRY + 32 ||
            (jumps[i] == OpCodeId_JARL_11 && result.state.cpu.core.reg.r[12] != ENTRY + 18)) exit(1);
        warm_batch(&state, &state, 20, 1);
    }
    State table;
    uint16 *call = start(&table, OpCodeId_CALLT_2);
    uint32 *sys = sys_get_cpu_base(&table.cpu.core.reg)->r;
    sys[SYS_REG_CTBP] = ENTRY;
    encode(call + 1, OpCodeId_HALT_10, 0, 0, 0);
    encode(call + 4, OpCodeId_CTRET_10, 0, 0, 0);
    call[0] |= 8;
    call[8] = 8;
    Result returned = compare(&table, 3);
    if (returned.error || !returned.state.cpu.core.is_halt ||
        returned.state.cpu.core.reg.pc != ENTRY + 6) {
        fprintf(stderr, "CALLT/CTRET ended at %x, error %u\n", returned.state.cpu.core.reg.pc, returned.error);
        exit(1);
    }
    warm_batch(&table, &table, 20, 1);

    const OpCodeId swaps[] = { OpCodeId_BSW_12, OpCodeId_BSH_12, OpCodeId_HSW_12, OpCodeId_HSH_12 };
    for (unsigned i = 0; i < COUNT(swaps); i++) {
        State state;
        uint16 *code = prefix(&state, swaps[i]);
        encode(code + 2, OpCodeId_ADD_1, 12, 13, 0);
        encode(code + 3, OpCodeId_HALT_10, 0, 0, 0);
        state.cpu.core.reg.r[6] = 0x12345678;
        state.cpu.core.reg.pc = ENTRY + 4;
        Result result = compare(&state, 8);
        CpuRegisterType *reg = &result.state.cpu.core.reg;
        if (reg->pc != ENTRY + 24 || reg->r[13] != reg->r[12] || !result.state.cpu.core.is_halt) exit(1);
#ifdef ATHRILL_ENABLE_JIT
        Batch actual = jit_batch(&state, &state, 20);
        Batch reference = one_batch(&state, 20);
        check_batch(&reference, &actual);
        if (actual.blocks != 1 || actual.runs != 1) {
            fprintf(stderr, "%s split the block\n", encodings[swaps[i]].name);
            exit(1);
        }
#endif
    }
}

static void insn_input(State *state, char *input)
{
    CpuRegisterType *reg = &state->cpu.core.reg;
    for (char *item = strtok(input, ","); item; item = strtok(NULL, ",")) {
        char kind;
        unsigned index, value;
        if (sscanf(item, "%c%u=%x", &kind, &index, &value) != 3) exit(1);
        if (kind == 'r' && index < CPU_GREG_NUM) {
            reg->r[index] = value;
        } else if (kind == 's' && index < SYS_GRP_NUM * SYS_REG_NUM) {
            reg->sys.grp[index / SYS_REG_NUM][0].r[index % SYS_REG_NUM] = value;
        } else if (kind == 'm' && index <= ROM_SIZE - 4) {
            if (index < reg->pc + 8 && index + 4 > reg->pc) exit(1);
            memcpy((uint8 *)state->rom + index, &value, 4);
        } else {
            exit(1);
        }
    }
}

/* The instruction suite uses one writable 4 KiB image for code and data. */
static void insn_cases(void)
{
    FILE *file = fopen(RH850_INSN_CASES, "r");
    if (!file) {
        perror("cases.txt");
        exit(1);
    }
    use_insn_memory();
    unsigned first = cases;
    char row[1200];
    while (fgets(row, sizeof row, file)) {
        if (row[0] == '#' || row[0] == '\n') continue;
        char bytes[17], input[512];
        unsigned pc;
        if (sscanf(row, "%*s %*u %16s %x %*x %*x %511s", bytes, &pc, input) != 3 ||
            pc & 1 || pc > ROM_SIZE - 8 || strlen(bytes) % 2) exit(1);
        State state = reset;
        memset(&state.cpu.core.reg, 0, sizeof state.cpu.core.reg);
        state.cpu.core.reg.pc = pc;
        uint8 *code = (uint8 *)state.rom + pc;
        for (unsigned i = 0; bytes[i]; i += 2) {
            unsigned value;
            if (sscanf(bytes + i, "%2x", &value) != 1) exit(1);
            code[i / 2] = value;
        }
        insn_input(&state, input);
        compare(&state, 1);
    }
    if (ferror(file) || cases == first) exit(1);
    fclose(file);
    printf("%u cases from cases.txt\n", cases - first);
}

int main(void)
{
    machine_init(&reset);
    sint32 *r = reset.cpu.core.reg.r;
    r[3] = RAM_BASE + RAM_SIZE / 2;
    r[4] = RAM_BASE + 4;
    r[6] = 3;
    r[8] = 7;
    r[30] = RAM_BASE;
    for (unsigned i = 0; i < RAM_SIZE; i++) reset.ram[i] = i ^ 0xa5;
    check_comparison(&reset);
    baseline();
    arithmetic();
    register_cases();
    immediates();
    shifts();
    conditions();
    memory();
    system_cases();
    floating_point();
    sequences();
    batch_ends();
    block_cases();
    flag_cases();
    late_exit();
    exception_cases();
    fpi_case();
    alignment_cases();
    link_cases();
    control_cases();
    coverage();
    insn_cases();
    printf("%u cases, %u steps, %u errors\n", cases, steps, errors);
    machine_destroy();
    return 0;
}
