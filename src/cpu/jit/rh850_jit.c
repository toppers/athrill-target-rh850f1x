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
#include "rh850_jit.h"
#include "athrill_jit.h"
#include "cpuemu_ops.h"
#include "cpu_dec/op_dec.h"
#include "cpu_dec/op_parse.h"
#include "cpu_exec/op_exec.h"
#include "bus.h"
#include <stddef.h>
#include <stdlib.h>

struct Rh850JitState {
    AthrillJitState *domain;
    AthrillJitCache *cache;
    const uint32 *links;
    uint64 runs;
    uint64 start, end, bias;
};

typedef struct {
    uint64 limit;
    uint64 *clock;
    uint64 now;
    uint32 scratch, discard;
    uint32 high;
    uint32 address, width;
    struct Rh850JitState *jit;
    Std_ReturnType error;
    std_bool stop, short_block;
} Context;

#define CTX(field) athrill_jit_ctx(offsetof(Context, field), sizeof(((Context *)0)->field))
#define CORE(field) athrill_jit_core(offsetof(CpuCoreType, field), sizeof(((CpuCoreType *)0)->field))

static struct Rh850JitState *create(const CpuType *cpu)
{
    struct Rh850JitState *jit = calloc(1, sizeof *jit);
    uint32 enabled = 0;
    if (jit) jit->links = &cpu->target_state.link_count;
    if (jit && cpuemu_get_devcfg_value("DEVICE_CONFIG_RH850_JIT", &enabled) == STD_E_OK && enabled == 1) {
        jit->domain = athrill_jit_state_create();
        if (jit->domain) jit->cache = athrill_jit_cache_create(4096);
    }
    return jit;
}

void rh850_jit_destroy(CpuType *cpu, CoreIdType id)
{
    struct Rh850JitState *jit = cpu->target_state.jit[id];
    if (!jit) return;
    athrill_jit_cache_destroy(jit->cache);
    if (jit->domain) athrill_jit_state_destroy(jit->domain);
    free(jit);
    cpu->target_state.jit[id] = NULL;
}

uint64 rh850_jit_runs(const CpuType *cpu, CoreIdType id)
{
    const struct Rh850JitState *jit = cpu->target_state.jit[id];
    return jit ? jit->runs : 0;
}

uint32 rh850_jit_blocks(const CpuType *cpu, CoreIdType id)
{
    const struct Rh850JitState *jit = cpu->target_state.jit[id];
    AthrillJitCacheStats stats;
    if (!jit || !jit->cache) return 0;
    athrill_jit_cache_get_stats(jit->cache, &stats);
    return stats.blocks;
}

static int execute(void *cpu, void *context, const void *arg)
{
    CpuCoreType *slot = cpu;
    TargetCoreType *core = &slot->core;
    Context *ctx = context;
    const CpuOperationCodeType *op = arg;
    *ctx->clock = ctx->now;
    int ret = op_exec_table[op->code_id].exec(core);
    if (core->current_code_exception.is_code_exception) {
        ctx->error = -1;
        return -1;
    }
    if (ret < 0) {
        ctx->error = STD_E_EXEC;
        return -1;
    }

    ctx->stop = virtual_cpu.target_state.devices_need_tick[core->core_id] || core->is_halt;
    return 0;
}

typedef AthrillJitOperand Operand;
typedef AthrillJitBuilder Builder;

#define PSW CORE(core.reg.sys.grp[SYS_GRP_CPU][SYS_GRP_CPU_BNK_0].r[SYS_REG_PSW])
#define PC CORE(core.reg.pc)
#define imm(value) athrill_jit_imm(value)
#define mov athrill_jit_mov
#define alu athrill_jit_alu

static Operand reg(unsigned index)
{
    return athrill_jit_core(offsetof(CpuCoreType, core.reg.r) + index * sizeof(sint32), 4);
}

static Operand destination(unsigned index)
{
    return index ? reg(index) : CTX(discard);
}

enum { LOGIC_FLAGS = CPU_PSW_Z | CPU_PSW_S | CPU_PSW_OV, ALL_FLAGS = LOGIC_FLAGS | CPU_PSW_CY };

static void flags(Builder *b, Operand result, unsigned live)
{
    Operand bit = athrill_jit_temp(1, 4);
    alu(b, ATHRILL_JIT_AND, PSW, PSW, imm(~live));
    athrill_jit_set_if(b, ATHRILL_JIT_EQ, bit, result, imm(0));
    alu(b, ATHRILL_JIT_OR, PSW, PSW, bit);
    alu(b, ATHRILL_JIT_SHR, bit, result, imm(31));
    alu(b, ATHRILL_JIT_SHL, bit, bit, imm(1));
    alu(b, ATHRILL_JIT_OR, PSW, PSW, bit);
}

static void arithmetic(Builder *b, Operand dst, Operand a, Operand rhs, bool cmp, unsigned live)
{
    Operand result = athrill_jit_temp(0, 4);
    Operand bit = athrill_jit_temp(1, 4);
    if (!live) {
        if (!cmp) alu(b, ATHRILL_JIT_ADD, dst, a, rhs);
        return;
    }
    alu(b, cmp ? ATHRILL_JIT_SUB : ATHRILL_JIT_ADD, result, a, rhs);
    alu(b, ATHRILL_JIT_AND, PSW, PSW, imm(~live));
    if (live & CPU_PSW_OV) {
        alu(b, ATHRILL_JIT_XOR, bit, a, result);
        alu(b, ATHRILL_JIT_XOR, CTX(scratch), rhs, cmp ? a : result);
        alu(b, ATHRILL_JIT_AND, bit, bit, CTX(scratch));
        alu(b, ATHRILL_JIT_SHR, bit, bit, imm(29));
        alu(b, ATHRILL_JIT_AND, bit, bit, imm(4));
        alu(b, ATHRILL_JIT_SHR, CTX(scratch), result, imm(31));
        alu(b, ATHRILL_JIT_SHL, CTX(scratch), CTX(scratch), imm(1));
        alu(b, ATHRILL_JIT_OR, bit, bit, CTX(scratch));
        athrill_jit_set_if(b, ATHRILL_JIT_EQ, CTX(scratch), result, imm(0));
        alu(b, ATHRILL_JIT_OR, bit, bit, CTX(scratch));
    } else {
        mov(b, bit, imm(0));
    }
    athrill_jit_set_if(b, ATHRILL_JIT_LTU, CTX(scratch), cmp ? a : result, cmp ? rhs : a);
    alu(b, ATHRILL_JIT_SHL, CTX(scratch), CTX(scratch), imm(3));
    alu(b, ATHRILL_JIT_OR, bit, bit, CTX(scratch));
    alu(b, ATHRILL_JIT_OR, PSW, PSW, bit);
    if (!cmp) mov(b, dst, result);
}

static void shift(Builder *b, unsigned index, Operand count, unsigned live)
{
    Operand result = athrill_jit_temp(0, 4);
    Operand bit = athrill_jit_temp(1, 4);
    Operand value = reg(index);
    if (!live) {
        alu(b, ATHRILL_JIT_SHL, destination(index), value, count);
        return;
    }
    AthrillJitLabel *done = athrill_jit_label_new(b);
    alu(b, ATHRILL_JIT_AND, CTX(scratch), count, imm(31));
    alu(b, ATHRILL_JIT_SHL, result, value, CTX(scratch));
    flags(b, result, live);
    athrill_jit_jump_if(b, ATHRILL_JIT_EQ, CTX(scratch), imm(0), done);
    alu(b, ATHRILL_JIT_SUB, bit, imm(32), CTX(scratch));
    alu(b, ATHRILL_JIT_SHR, bit, value, bit);
    alu(b, ATHRILL_JIT_AND, bit, bit, imm(1));
    alu(b, ATHRILL_JIT_SHL, bit, bit, imm(3));
    alu(b, ATHRILL_JIT_OR, PSW, PSW, bit);
    athrill_jit_label_place(b, done);
    mov(b, destination(index), result);
}

static void conditional(Builder *b, unsigned cond, uint32 target, uint32 next)
{
    const unsigned masks[] = {
        CPU_PSW_OV, CPU_PSW_CY, CPU_PSW_Z, CPU_PSW_CY | CPU_PSW_Z,
        CPU_PSW_S, CPU_PSW_SAT, CPU_PSW_S, CPU_PSW_S | CPU_PSW_Z
    };
    Operand test = athrill_jit_temp(0, 4);
    unsigned low = cond & 7;
    if (cond == 5) {
        mov(b, PC, imm(target));
        return;
    }
    if (low >= 6) {
        alu(b, ATHRILL_JIT_SHR, test, PSW, imm(1));
        alu(b, ATHRILL_JIT_XOR, test, test, PSW);
        alu(b, ATHRILL_JIT_AND, test, test, imm(CPU_PSW_S));
        if (low == 7) {
            alu(b, ATHRILL_JIT_AND, CTX(scratch), PSW, imm(CPU_PSW_Z));
            alu(b, ATHRILL_JIT_OR, test, test, CTX(scratch));
        }
    } else {
        alu(b, ATHRILL_JIT_AND, test, PSW, imm(masks[low]));
    }
    AthrillJitLabel *done = athrill_jit_label_new(b);
    mov(b, PC, imm(next));
    athrill_jit_jump_if(b, cond < 8 || cond == 13 ? ATHRILL_JIT_EQ : ATHRILL_JIT_NE,
                        test, imm(0), done);
    mov(b, PC, imm(target));
    athrill_jit_label_place(b, done);
}

typedef struct {
    const CpuOperationCodeType *op;
    uint32 pc;
    unsigned size, live;
    unsigned count, cycles;
} Step;

static void describe(Builder *b, const Step *step)
{
    mov(b, CORE(core.decoded_code), imm((uintptr_t)&step->op->decoded_code));
    mov(b, CORE(core.real_elaps), imm(op_exec_table[step->op->code_id].clocks));
}

static void account(Builder *b, unsigned count, unsigned cycles)
{
    athrill_jit_count(b, count);
    alu(b, ATHRILL_JIT_ADD, CTX(now), CTX(now), imm(count));
    if (cycles) alu(b, ATHRILL_JIT_ADD, CORE(elaps), CORE(elaps), imm(cycles));
}

static void before_call(Builder *b, const Step *step)
{
    account(b, step->count + 1, step->cycles);
    describe(b, step);
    mov(b, PC, imm(step->pc));
}

static void after_call(Builder *b)
{
    alu(b, ATHRILL_JIT_ADD, CORE(elaps), CORE(elaps), CORE(core.real_elaps));
    mov(b, reg(0), imm(0));
    athrill_jit_exit_if(b, ATHRILL_JIT_NE, CTX(stop), imm(0));
}

static int extension(void *cpu, void *context, const void *arg)
{
    TargetCoreType *core = &((CpuCoreType *)cpu)->core;
    Context *ctx = context;
    uint16 high;
    *ctx->clock = ctx->now;
    if (bus_get_data16(core->core_id, core->reg.pc + 4, &high) != STD_E_OK) {
        ctx->error = STD_E_EXEC;
        return -1;
    }
    ctx->high = (uint32)high << 16;
    ctx->stop = virtual_cpu.target_state.devices_need_tick[core->core_id];
    return 0;
}

static void wide(Builder *b, const Step *step)
{
    const CpuOperationCodeType *op = step->op;
    uint32 pc = step->pc;
    before_call(b, step);
    const OpCodeFormatType6 *d = &op->decoded_code.type6;
    Operand value = athrill_jit_temp(0, 4);
    athrill_jit_call(b, extension, NULL);
    athrill_jit_exit_if(b, ATHRILL_JIT_NE, athrill_jit_result(), imm(0));
    alu(b, ATHRILL_JIT_OR, value, CTX(high), imm(d->imm));
    if (op->code_id == OpCodeId_MOV_6) {
        mov(b, destination(d->reg1), value);
        mov(b, PC, imm(pc + 6));
    } else if (op->code_id == OpCodeId_JMP_6) {
        alu(b, ATHRILL_JIT_ADD, value, reg(d->reg1), value);
        alu(b, ATHRILL_JIT_AND, PC, value, imm(~1U));
    } else {
        if (op->code_id == OpCodeId_JARL_6) mov(b, destination(d->reg1), imm(pc + 6));
        alu(b, ATHRILL_JIT_ADD, PC, imm(pc), value);
    }
}

static int memory_miss(void *cpu, void *context, const void *arg)
{
    Context *ctx = context;
    *ctx->clock = ctx->now;

    AthrillAddrType start, size;
    uint8 *data;
    std_bool writable;
    CoreIdType id = ((CpuCoreType *)cpu)->core.core_id;
    if (!(ctx->address & (ctx->width - 1)) && !*ctx->jit->links &&
        mpu_get_memory_window(id, ctx->address, &start, &size, &data, &writable) == STD_E_OK &&
        writable && (uint64)ctx->address + ctx->width <= (uint64)start + size) {
        ctx->jit->start = start;
        ctx->jit->end = (uint64)start + size;
        ctx->jit->bias = (uintptr_t)data - (uint64)start;
        return 1;
    }
    return execute(cpu, context, arg);
}

static void direct_memory(Builder *b, struct Rh850JitState *jit, bool store, unsigned data, unsigned size)
{
    Operand addr = athrill_jit_temp(0, 8);
    Operand end = athrill_jit_temp(1, 8);
    Operand bias = athrill_jit_abs(&jit->bias, 8);
    if (store) {
        athrill_jit_store_host(b, reg(data), addr, bias, size);
    } else {
        athrill_jit_load_host(b, end, addr, bias, size, FALSE);
        mov(b, destination(data), end);
    }
}

static void memory(Builder *b, struct Rh850JitState *jit, const Step *step)
{
    const CpuOperationCodeType *op = step->op;
    const OpDecodedCodeType *d = &op->decoded_code;
    OpCodeId id = op->code_id;
    bool store = id == OpCodeId_ST_W_7 || id == OpCodeId_ST_W_14 ||
                 id == OpCodeId_ST_B_7 || id == OpCodeId_ST_B_14;
    unsigned size = id == OpCodeId_LD_W_7 || id == OpCodeId_LD_W_14 ||
                    id == OpCodeId_ST_W_7 || id == OpCodeId_ST_W_14 ? 4 : 1;
    unsigned base, data;
    sint32 disp;
    if (id == OpCodeId_LD_W_14 || id == OpCodeId_LD_BU_14 ||
        id == OpCodeId_ST_B_14 || id == OpCodeId_ST_W_14) {
        base = d->type14.reg1;
        data = d->type14.reg3;
        disp = op_sign_extend(22, (d->type14.disp_high << 7) | d->type14.disp_low);
    } else {
        base = d->type7.reg1;
        data = d->type7.reg2;
        unsigned low = store ? d->type7.gen : d->type7.opcode & 1;
        disp = op_sign_extend(15, (d->type7.disp << 1) | (size == 1 ? low : 0));
    }
    Operand addr = athrill_jit_temp(0, 8);
    Operand end = athrill_jit_temp(1, 8);
    AthrillJitLabel *miss = athrill_jit_label_new(b);
    AthrillJitLabel *done = athrill_jit_label_new(b);
    alu(b, ATHRILL_JIT_ADD, CTX(address), reg(base), imm(disp));
    if (store) athrill_jit_jump_if(b, ATHRILL_JIT_NE, athrill_jit_abs(jit->links, 4), imm(0), miss);
    if (size > 1) {
        alu(b, ATHRILL_JIT_AND, athrill_jit_temp(0, 4), CTX(address), imm(size - 1));
        athrill_jit_jump_if(b, ATHRILL_JIT_NE, athrill_jit_temp(0, 4), imm(0), miss);
    }
    mov(b, addr, CTX(address));
    athrill_jit_jump_if(b, ATHRILL_JIT_LTU, addr, athrill_jit_abs(&jit->start, 8), miss);
    alu(b, ATHRILL_JIT_ADD, end, addr, imm(size));
    athrill_jit_jump_if(b, ATHRILL_JIT_GTU, end, athrill_jit_abs(&jit->end, 8), miss);
    direct_memory(b, jit, store, data, size);
    athrill_jit_jump(b, done);

    /* Only the miss needs the instruction state. A new RAM window can
       serve this access too, but the prefix has already been counted. */
    athrill_jit_label_place(b, miss);
    before_call(b, step);
    mov(b, CTX(width), imm(size));
    athrill_jit_call(b, memory_miss, op);
    athrill_jit_exit_if(b, ATHRILL_JIT_LTS, athrill_jit_result(), imm(0));
    AthrillJitLabel *success = athrill_jit_label_new(b);
    athrill_jit_jump_if(b, ATHRILL_JIT_EQ, athrill_jit_result(), imm(0), success);
    direct_memory(b, jit, store, data, size);
    mov(b, PC, imm(step->pc + step->size));
    athrill_jit_label_place(b, success);
    after_call(b);
    athrill_jit_exit(b);
    athrill_jit_label_place(b, done);
}

typedef enum { DEFERRED, CALLED, FALLBACK } Emission;

static Emission native(Builder *b, struct Rh850JitState *jit, const Step *step)
{
    const CpuOperationCodeType *op = step->op;
    uint32 pc = step->pc;
    unsigned live = step->live;
    const OpDecodedCodeType *d = &op->decoded_code;
    switch (op->code_id) {
    case OpCodeId_LD_W_7:
    case OpCodeId_LD_W_14:
    case OpCodeId_LD_BU_7:
    case OpCodeId_LD_BU_14:
    case OpCodeId_ST_W_7:
    case OpCodeId_ST_W_14:
    case OpCodeId_ST_B_7:
    case OpCodeId_ST_B_14:
        memory(b, jit, step);
        return DEFERRED;
    case OpCodeId_MOV_1:
        mov(b, destination(d->type1.reg2), reg(d->type1.reg1));
        break;
    case OpCodeId_MOV_2:
        mov(b, destination(d->type2.reg2), imm(OP_FORMAT2_IMM_SIGN_EXTEND(d->type2.imm)));
        break;
    case OpCodeId_ADD_1:
    case OpCodeId_CMP_1:
        arithmetic(b, destination(d->type1.reg2), reg(d->type1.reg2), reg(d->type1.reg1),
                   op->code_id == OpCodeId_CMP_1, live);
        break;
    case OpCodeId_ADD_2:
    case OpCodeId_CMP_2:
        arithmetic(b, destination(d->type2.reg2), reg(d->type2.reg2),
                   imm(OP_FORMAT2_IMM_SIGN_EXTEND(d->type2.imm)), op->code_id == OpCodeId_CMP_2, live);
        break;
    case OpCodeId_ADDI_6:
        arithmetic(b, destination(d->type6.reg2), reg(d->type6.reg1), imm((sint16)d->type6.imm), FALSE, live);
        break;
    case OpCodeId_MOVEA_6:
        alu(b, ATHRILL_JIT_ADD, destination(d->type6.reg2), reg(d->type6.reg1), imm((sint16)d->type6.imm));
        break;
    case OpCodeId_ANDI_6:
        alu(b, ATHRILL_JIT_AND, destination(d->type6.reg2), reg(d->type6.reg1), imm(d->type6.imm));
        if (live) flags(b, destination(d->type6.reg2), live);
        break;
    case OpCodeId_SHL_2:
        shift(b, d->type2.reg2, imm(d->type2.imm), live);
        break;
    case OpCodeId_SHL_9:
        shift(b, d->type9.reg2, reg(d->type9.gen), live);
        break;
    case OpCodeId_Bcond_3:
        conditional(b, d->type3.cond, pc + op_sign_extend(8, d->type3.disp << 1), pc + 2);
        return DEFERRED;
    case OpCodeId_Bcond_7:
        conditional(b, d->type7.reg1 & 15,
                    pc + op_sign_extend(16, (d->type7.disp << 1) | ((d->type7.reg1 & 16) << 12)), pc + 4);
        return DEFERRED;
    case OpCodeId_JR_5:
    case OpCodeId_JARL_5:
        if (d->type5.reg2) mov(b, destination(d->type5.reg2), imm(pc + 4));
        mov(b, PC, imm(pc + op_sign_extend(21, d->type5.disp)));
        return DEFERRED;
    case OpCodeId_JMP_1:
        alu(b, ATHRILL_JIT_AND, PC, reg(d->type1.reg1), imm(~1U));
        return DEFERRED;
    case OpCodeId_JARL_11:
        alu(b, ATHRILL_JIT_AND, PC, reg(d->type11.reg1), imm(~1U));
        mov(b, destination(d->type11.reg3), imm(pc + 4));
        return DEFERRED;
    case OpCodeId_MOV_6:
    case OpCodeId_JMP_6:
    case OpCodeId_JR_6:
    case OpCodeId_JARL_6:
        wide(b, step);
        return CALLED;
    default:
        return FALLBACK;
    }
    return DEFERRED;
}

static bool branch(OpCodeId id)
{
    switch (id) {
    case OpCodeId_Bcond_3:
    case OpCodeId_Bcond_7:
    case OpCodeId_JR_5:
    case OpCodeId_JR_6:
    case OpCodeId_JARL_5:
    case OpCodeId_JARL_6:
    case OpCodeId_JARL_11:
    case OpCodeId_JMP_1:
    case OpCodeId_JMP_6:
    case OpCodeId_LOOP_7:
    case OpCodeId_CALLT_2:
    case OpCodeId_CTRET_10:
    case OpCodeId_SWITCH_1:
    case OpCodeId_DISPOSE_13:
    case OpCodeId_PREPARE_13:
        return TRUE;
    default:
        return FALSE;
    }
}

/* The decoder leaves type_id unset. Only the format is needed from the bytes. */
static unsigned length(CoreIdType id, uint32 pc, const CpuOperationCodeType *op)
{
    uint8 *data;
    OpDecodedCodeType decoded = {0};
    OperationCodeType info;
    if (mpu_get_host_memory(id, pc, OP_DECODE_MAX * sizeof(uint16), FALSE, &data) != STD_E_OK ||
        op_parse((uint16 *)data, &decoded, &info) < 0 || info.code_id != op->code_id)
        return 0;
    switch (op->code_id) {
    case OpCodeId_MOV_6:
        return 6;
    default:
        return OpFormatSize[info.format_id];
    }
}

static unsigned collect(Step *steps, CoreIdType id, uint32 pc, bool (*interrupt)(OpCodeId))
{
    unsigned n = 0;
    while (n < 32) {
        CachedOperationCodeType *cache = virtual_cpu_get_cached_code(pc);
        if (!cache) break;
        CpuOperationCodeType *op = &cache->codes[pc - cache->code_start_addr];
        if (!op->op_exec) break;
        unsigned size = length(id, pc, op);
        steps[n++] = (Step){ .op = op, .pc = pc, .size = size };
        if (!size || interrupt(op->code_id) || op->code_id == OpCodeId_HALT_10 || branch(op->code_id))
            break;
        pc += size;
    }
    return n;
}

/* A call or a possible memory fault can expose the entire PSW. */
static void live_flags(Step *steps, unsigned n)
{
    unsigned live = ALL_FLAGS;
    while (n) {
        Step *step = &steps[--n];
        switch (step->op->code_id) {
        case OpCodeId_ADD_1:
        case OpCodeId_ADD_2:
        case OpCodeId_ADDI_6:
        case OpCodeId_CMP_1:
        case OpCodeId_CMP_2:
        case OpCodeId_SHL_2:
        case OpCodeId_SHL_9:
            step->live = live;
            live = 0;
            break;
        case OpCodeId_ANDI_6:
            step->live = live & LOGIC_FLAGS;
            live &= CPU_PSW_CY;
            break;
        case OpCodeId_MOV_1:
        case OpCodeId_MOV_2:
        case OpCodeId_MOVEA_6:
            break;
        default:
            live = ALL_FLAGS;
        }
    }
}

static AthrillJitCode *compile(struct Rh850JitState *jit, CoreIdType id, uint32 pc, bool (*interrupt)(OpCodeId))
{
    Step steps[32];
    unsigned n = collect(steps, id, pc, interrupt);
    if (!n) return NULL;
    live_flags(steps, n);
    Builder *b = athrill_jit_builder_create_in(jit->domain);
    if (!b) return NULL;
    AthrillJitLabel *short_block = athrill_jit_label_new(b);
    athrill_jit_jump_if(b, ATHRILL_JIT_LTU, CTX(limit), imm(n), short_block);
    alu(b, ATHRILL_JIT_SUB, CTX(limit), CTX(limit), imm(n));
    mov(b, reg(0), imm(0));

    unsigned count = 0, cycles = 0;
    for (unsigned i = 0; i < n; i++) {
        Step *step = &steps[i];
        OpCodeId id = step->op->code_id;
        step->count = count;
        step->cycles = cycles;
        Emission kind = step->size ? native(b, jit, step) : FALLBACK;
        if (kind == DEFERRED) {
            count++;
            cycles += op_exec_table[id].clocks;
            continue;
        }
        if (kind == FALLBACK) {
            before_call(b, step);
            athrill_jit_call(b, execute, step->op);
            athrill_jit_exit_if(b, ATHRILL_JIT_NE, athrill_jit_result(), imm(0));
        }
        after_call(b);
        count = cycles = 0;
        if (interrupt(id)) {
            mov(b, CTX(stop), imm(1));
            athrill_jit_exit(b);
        }
        if (kind == FALLBACK && i + 1 < n)
            athrill_jit_exit_if(b, ATHRILL_JIT_NE, PC, imm(steps[i + 1].pc));
    }

    if (count) {
        const Step *last = &steps[n - 1];
        account(b, count, cycles);
        describe(b, last);
        if (!branch(last->op->code_id)) mov(b, PC, imm(last->pc + last->size));
    }
    Operand next = athrill_jit_temp(0, 8);
    mov(b, next, PC);
    athrill_jit_chain_indirect(b, next);
    athrill_jit_exit(b);
    athrill_jit_label_place(b, short_block);
    mov(b, CTX(short_block), imm(1));
    return athrill_jit_builder_finish(b);
}

uint64 rh850_jit_run(CpuType *cpu, CoreIdType id, uint64 limit, uint64 *clock,
                     Std_ReturnType *error, bool *go_on, bool *try_jit, bool (*interrupt)(OpCodeId))
{
    CpuCoreType *slot = &cpu->cores[id];
    TargetCoreType *core = &slot->core;
    if (core->fatal_error || core->mpu.is_enable_mpu || core->mpu.excption_error_info.is_error_occurred ||
        core->current_code_exception.is_code_exception)
        return 0;
    struct Rh850JitState **state = &cpu->target_state.jit[id];
    if (!*state) *state = create(cpu);
    struct Rh850JitState *jit = *state;
    if (!jit || !jit->cache) {
        *try_jit = FALSE;
        return 0;
    }

    uint32 pc = core->reg.pc;
    const AthrillJitCode *code = athrill_jit_cache_lookup(jit->cache, pc, 0, 0);
    if (!code) {
        CachedOperationCodeType *cache = virtual_cpu_get_cached_code(pc);
        if (!cache || !cache->codes[pc - cache->code_start_addr].op_exec) return 0;
        AthrillJitCode *block = compile(jit, id, pc, interrupt);
        if (!block) return 0;
        athrill_jit_cache_insert(jit->cache, pc, 0, 0, block);
        code = block;
    }
    athrill_jit_chain_indirect_set(pc, code);
    Context ctx = { .limit = limit, .clock = clock, .now = *clock, .jit = jit };
    uint64 count = athrill_jit_code_run(code, slot, &ctx);
    jit->runs++;
    if (ctx.short_block) *try_jit = FALSE;
    *clock = ctx.now;
    *error = ctx.error;
    *go_on = !ctx.stop && ctx.error == STD_E_OK;
    return count;
}
