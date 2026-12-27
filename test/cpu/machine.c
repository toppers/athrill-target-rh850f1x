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
#include "mpu.h"
#include "std_cpu_ops.h"
#include "cpu_config_ops.h"
#include "device.h"
#include "symbol_ops.h"
#include "target_mpu_op.h"
#include <fenv.h>
#include <stdio.h>
#include <string.h>
#ifdef ATHRILL_ENABLE_JIT
#include "cpu/jit/rh850_jit.h"

static bool jit_enabled;

Std_ReturnType cpuemu_get_devcfg_value(const char *key, uint32 *value)
{
    if (!jit_enabled || strcmp(key, "DEVICE_CONFIG_RH850_JIT")) return STD_E_NOENT;
    *value = 1;
    return STD_E_OK;
}
#endif

MpuAddressMapType mpu_address_map;
static State live;

int intc_raise_exception(CoreIdType id, ExceptionIdType type)
{
    if (type != ExceptionId_FPI) abort();
    live.fpi_clock = live.clock;
    return 0;
}

static CpuCoreType *const cpu = &virtual_cpu.cores[0];
unsigned executions[OP_EXEC_TABLE_NUM];

int cpu_config_get_core_id_num(void) { return 1; }
BusAccessLog *athrill_bus_access_log(void) { return &mpu_address_map.log; }
void *athrill_mem_alloc(uint32 size) { return athrill_mem_alloc_from(&virtual_cpu.memory, size); }
int symbol_pc2funcid(AthrillAddrType pc, AthrillAddrType *addr) { return -1; }
char *symbol_funcid2funcname(int id) { return NULL; }
std_bool cpu_may_store_on_stack_overflow(uint32 addr, uint32 size) { return FALSE; }
void intc_clr_ei(CoreIdType id) {}
void intc_clr_fe(CoreIdType id) {}
void intc_cancel_fpi(CoreIdType id) {}
void intc_cpu_trigger_interrupt(CoreIdType id, int number) { abort(); }
void device_add_athrill_exdev(void *device, void *region, void *library) { abort(); }

static void map_region(unsigned index, MpuAddressRegionEnumType type,
                       uint32 address, void *data, size_t size)
{
    mpu_address_map.map[index] = (MpuAddressRegionType){
        .type = type, .permission = MPU_ADDRESS_REGION_PERM_ALL,
        .start = address, .size = size, .mask = MPU_ADDRESS_REGION_MASK_ALL,
        .data = data, .ops = &default_memory_operation
    };
}

static void save(State *state)
{
    live.cpu = *cpu;
    live.link_count = virtual_cpu.target_state.link_count;
    live.cpu.core.current_code = NULL;
    live.cpu.core.decoded_code = NULL;
    live.cpu.core.mpu.permission_region = NULL;
    *state = live;
}

static void restore(const State *state)
{
    ObjectContainerType *regions = cpu->core.mpu.permission_region;
    live = *state;
    *cpu = state->cpu;
    virtual_cpu.target_state.link_count = state->link_count;
    cpu->core.current_code = &live.rom[state->cpu.core.reg.pc / 2];  /* an error prints it */
    cpu->core.mpu.permission_region = regions;
    target_mpu_set_config(&cpu->core);
    mpu_address_map.log.size = 0;
}

static Std_ReturnType device_read(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType addr, uint32 *data)
{
    live.device_clock = live.clock;
    return default_memory_operation.get_data32(region, id, addr, data);
}

static Std_ReturnType device_write(MpuAddressRegionType *region, CoreIdType id, AthrillAddrType addr, uint32 data)
{
    live.device_clock = live.clock;
    return default_memory_operation.put_data32(region, id, addr, data);
}

void machine_init(State *reset)
{
    map_region(0, READONLY_MEMORY, 0, live.rom, sizeof live.rom);
    map_region(1, GLOBAL_MEMORY, RAM_BASE, live.ram, sizeof live.ram);
    map_region(2, DEVICE, PLLS, &live.pll, sizeof live.pll);
    static MpuAddressRegionOperationType device_ops;
    device_ops = default_memory_operation;
    device_ops.get_data32 = device_read;
    device_ops.put_data32 = device_write;
    mpu_address_map.map[2].ops = &device_ops;
    virtual_cpu.core_id_num = 1;
    cpu_init();
    cpu_set_current_core(0);
    cpu->core.reg.pc = ENTRY;
    cpu->elaps = 0x100000001ULL;
    live.clock = 0x200000002ULL;
    save(reset);
}

void use_insn_memory(void)
{
    mpu_address_map.map[0].type = GLOBAL_MEMORY;
}

void machine_destroy(void)
{
    object_container_delete(cpu->core.mpu.permission_region);
}

static void count_instruction(void)
{
    uint32 pc = cpu->core.reg.pc;
    if (pc > ROM_SIZE - 2 * OP_DECODE_MAX || pc % 2 != 0)
        abort();
    OperationCodeType op;
    OpDecodedCodeType decoded = {0};
    if (op_parse(&live.rom[pc / 2], &decoded, &op) == 0 && op_exec_table[op.code_id].exec)
        executions[op.code_id]++;
}

void interpret(const State *initial, unsigned limit, Result *result)
{
    restore(initial);
    fesetenv(FE_DFL_ENV);
    result->steps = 0;
    result->error = STD_E_OK;
    while (result->steps < limit && !cpu->core.is_halt && result->error == STD_E_OK) {
        count_instruction();
        live.clock++;
        result->error = cpu_supply_clock(0);
        result->steps++;
    }
    save(&result->state);
}

static void use_cache(bool on)
{
#ifdef ATHRILL_ENABLE_JIT
    rh850_jit_destroy(&virtual_cpu, 0);
#endif
    static CpuOperationCodeType codes[ROM_SIZE];
    static CachedOperationCodeType cache = { .code_size = ROM_SIZE, .codes = codes };
    static CachedOperationCodeType *caches[] = { &cache };

    if (on) memset(codes, 0, sizeof codes);
    virtual_cpu.cached_code = caches;
    virtual_cpu.cached_code_num = on ? 1 : 0;
    virtual_cpu.last_cached_code = NULL;
}

/* The first run fills the cache, the second one uses it. */
void interpret_cached(const State *initial, unsigned limit, Result *result)
{
    use_cache(TRUE);
    interpret(initial, limit, result);
    interpret(initial, limit, result);
    use_cache(FALSE);
}

static void run_batches(const State *initial, unsigned limit, Result *result)
{
    restore(initial);
    fesetenv(FE_DFL_ENV);
    result->steps = 0;
    result->error = STD_E_OK;
    while (result->steps < limit && !cpu->core.is_halt && result->error == STD_E_OK) {
        uint64 executed = 0;
        virtual_cpu.target_state.devices_need_tick[0] = FALSE;
        result->error = cpu_supply_clocks_for(&virtual_cpu, 0, limit - result->steps, &live.clock, &executed);
        if (executed == 0 || executed > limit - result->steps) {
            fprintf(stderr, "Invalid batch count %llu with %u remaining\n",
                    (unsigned long long)executed, limit - result->steps);
            exit(1);
        }
        result->steps += executed;
    }
    save(&result->state);
}

void batch(const State *initial, unsigned limit, Result *result)
{
    use_cache(TRUE);
    run_batches(initial, limit, result);
    run_batches(initial, limit, result);
    use_cache(FALSE);
}

#ifdef ATHRILL_ENABLE_JIT
void jit(const State *initial, unsigned limit, Result *result)
{
    use_cache(TRUE);
    jit_enabled = TRUE;
    run_batches(initial, limit, result);
    run_batches(initial, limit, result);
    run_batches(initial, limit, result);
    if (result->error == STD_E_OK && result->steps && !cpu->core.mpu.is_enable_mpu &&
        !rh850_jit_blocks(&virtual_cpu, 0)) {
        fprintf(stderr, "JIT did not compile a block\n");
        exit(1);
    }
    jit_enabled = FALSE;
    use_cache(FALSE);
}
#endif

static Batch run_once(const State *initial, uint64 max_clocks)
{
    Batch result = {0};
    restore(initial);
    virtual_cpu.target_state.devices_need_tick[0] = FALSE;
    result.error = cpu_supply_clocks_for(&virtual_cpu, 0, max_clocks, &live.clock, &result.executed);
    result.clock = live.clock - initial->clock;
    result.pc = cpu->core.reg.pc;
    result.bus_accesses = mpu_address_map.log.size;
    result.decoded = cpu->core.decoded_code;
    save(&result.state);
    return result;
}

Batch one_batch(const State *initial, uint64 max_clocks)
{
    use_cache(TRUE);
    Batch result = run_once(initial, max_clocks);
    use_cache(FALSE);
    return result;
}

/* As the core does it: one instruction after the tick, then a batch. Returns the length of the batch. */
uint64 batch_after_first(const State *initial, uint64 max_clocks)
{
    uint64 executed = 0;
    use_cache(TRUE);
    restore(initial);
    live.clock++;
    cpu_supply_clock_for(&virtual_cpu, 0);
    cpu_supply_clocks_for(&virtual_cpu, 0, max_clocks, &live.clock, &executed);
    use_cache(FALSE);
    return executed;
}

#ifdef ATHRILL_ENABLE_JIT
Batch jit_batch(const State *warm, const State *initial, uint64 max_clocks)
{
    use_cache(TRUE);
    jit_enabled = TRUE;
    Batch first = run_once(warm, 20);
    if (first.error && first.executed == 1) {
        CachedOperationCodeType *cache = virtual_cpu_get_cached_code(warm->cpu.core.reg.pc);
        if (cache->codes[warm->cpu.core.reg.pc - cache->code_start_addr].op_exec) {
            fprintf(stderr, "Cached a failed first instruction\n");
            exit(1);
        }
    }
    run_once(warm, 20);
    uint64 before = rh850_jit_runs(&virtual_cpu, 0);
    Batch result = run_once(initial, max_clocks);
    result.runs = rh850_jit_runs(&virtual_cpu, 0) - before;
    result.blocks = rh850_jit_blocks(&virtual_cpu, 0);
    jit_enabled = FALSE;
    use_cache(FALSE);
    return result;
}
#endif

const char *difference(const Result *a, const Result *b)
{
    const State *x = &a->state, *y = &b->state;
    const TargetCoreType *p = &x->cpu.core, *q = &y->cpu.core;
    if (memcmp(p->reg.r, q->reg.r, sizeof p->reg.r)) return "register";
    if (p->reg.pc != q->reg.pc) return "pc";
    if (p->reg.sys.grp[0][0].r[SYS_REG_PSW] != q->reg.sys.grp[0][0].r[SYS_REG_PSW])
        return "PSW";
    if (memcmp(&p->reg.sys, &q->reg.sys, sizeof p->reg.sys)) return "system register";
    if (p->mpu.is_enable_mpu != q->mpu.is_enable_mpu ||
        p->mpu.is_enable_sv != q->mpu.is_enable_sv ||
        memcmp(&p->mpu.is_enable_outside_protection_region,
               &q->mpu.is_enable_outside_protection_region,
               sizeof p->mpu.is_enable_outside_protection_region)) return "MPU configuration";
    if (x->link_count != y->link_count) return "link_count";
    if (p->link_addr != q->link_addr) return "link_addr";
    if (p->link_valid != q->link_valid) return "link_valid";
    if (p->is_halt != q->is_halt) return "halt";
    if (p->fatal_error != q->fatal_error ||
        p->current_code_exception.is_code_exception != q->current_code_exception.is_code_exception ||
        p->current_code_exception.exception_type != q->current_code_exception.exception_type)
        return "exception";
    if (memcmp(&p->mpu.excption_error_info, &q->mpu.excption_error_info,
               sizeof p->mpu.excption_error_info)) return "MPU exception";
    if (p->real_elaps != q->real_elaps) return "real_elaps";
    if (x->cpu.elaps != y->cpu.elaps) return "elaps";
    if (x->clock != y->clock) return "clock";
    if (x->device_clock != y->device_clock) return "device clock";
    if (x->fpi_clock != y->fpi_clock) return "FPI clock";
    if (memcmp(x->ram, y->ram, sizeof x->ram)) return "RAM";
    if (memcmp(x->rom, y->rom, sizeof x->rom)) return "ROM";
    if (x->pll != y->pll) return "PLLS";
    if (a->error != b->error) return "error";
    if (a->steps != b->steps) return "steps";
    return NULL;
}

static unsigned fault;

static void wrong(const State *initial, unsigned limit, Result *result)
{
    interpret(initial, limit, result);
    State *s = &result->state;
    TargetCoreType *core = &s->cpu.core;
    switch (fault) {
    case 0: core->reg.r[31] ^= 1; break;
    case 1: core->reg.sys.grp[7][2].r[31] ^= 1; break;
    case 2: sys_get_cpu_base(&core->reg)->r[SYS_REG_PSW] ^= 1; break;
    case 3: core->reg.pc ^= 2; break;
    case 4: s->ram[RAM_SIZE - 1] ^= 1; break;
    case 5: s->cpu.elaps ^= 1; break;
    case 6: s->clock ^= 1; break;
    case 7: core->is_halt = !core->is_halt; break;
    case 8: result->error = STD_E_EXEC; break;
    case 9: core->real_elaps ^= 1; break;
    case 10: core->current_code_exception.is_code_exception ^= 1; break;
    case 11: core->current_code_exception.exception_type = ExceptionId_PIE; break;
    case 12: core->mpu.excption_error_info.error_addr ^= 1; break;
    case 13: core->fatal_error = TRUE; break;
    case 14: core->reg.sys.current_bnk ^= 1; break;
    case 15: core->reg.sys.current_grp ^= 1; break;
    case 16: s->rom[0] ^= 1; break;
    case 17: s->pll ^= 1; break;
    case 18: result->steps++; break;
    case 19: core->mpu.is_enable_mpu ^= 1; break;
    case 20: core->link_addr ^= 1; break;
    case 21: core->link_valid ^= 1; break;
    case 22: s->link_count ^= 1; break;
    }
}

void check_comparison(const State *initial)
{
    const char *expected[] = {
        "register", "system register", "PSW", "pc", "RAM", "elaps", "clock",
        "halt", "error", "real_elaps", "exception", "exception", "MPU exception",
        "exception", "system register", "system register", "ROM", "PLLS", "steps",
        "MPU configuration", "link_addr", "link_valid", "link_count"
    };
    Result reference, changed;
    interpret(initial, 1, &reference);
    for (fault = 0; fault < sizeof expected / sizeof *expected; fault++) {
        wrong(initial, 1, &changed);
        const char *field = difference(&reference, &changed);
        if (!field || strcmp(field, expected[fault])) {
            fprintf(stderr, "Failed to detect %s\n", expected[fault]);
            exit(1);
        }
    }
    printf("Detected %u injected differences\n", fault);
}
