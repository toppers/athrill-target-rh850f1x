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
#include "cpu.h"
#include "bus.h"
#include "std_cpu_ops.h"
#include <stdio.h>
#include "cpu_common/cpu_ops.h"
#include "cpu_dec/op_parse.h"
#include "cpu_exec/op_exec.h"
#include "mpu_types.h"
#include <sys/time.h>
#include "std_device_ops.h"
#include "device.h"


#include "target_cpu.h"
#include "target_mpu_op.h"
#ifdef ATHRILL_ENABLE_JIT
#include "cpu/jit/rh850_jit.h"
#endif

ATHRILL_CPU_DEFINITION

void cpu_init(void)
{
	CoreIdType i;
	for (i = 0; i < cpu_config_get_core_id_num(); i++) {
		virtual_cpu.cores[i].core.core_id = i;
		cpu_reset(i);
	}
	return;
}
bool cpu_has_permission(CoreIdType core_id, MpuAddressRegionEnumType region_type, CpuMemoryAccessType access_type, uint32 addr, uint32 size)
{
	TargetMpuAccessType mpu_access_type;

	if (region_type == DEVICE) {
		virtual_cpu.target_state.devices_need_tick[core_id] = TRUE;
	}
	switch (access_type) {
	case CpuMemoryAccess_READ:
		mpu_access_type = MPU_TARGET_ACCESS_READ;
		break;
	case CpuMemoryAccess_WRITE:
		mpu_access_type = MPU_TARGET_ACCESS_WRITE;
		break;
	case CpuMemoryAccess_EXEC:
		mpu_access_type = MPU_TARGET_ACCESS_EXEC;
		break;
	case CpuMemoryAccess_NONE:
	default:
		mpu_access_type = MPU_TARGET_ACCESS_NONE;
		break;
	}

	return target_mpu_has_permission(&(virtual_cpu.cores[core_id].core), mpu_access_type, addr, size);
}

bool cpu_illegal_access(CoreIdType core_id)
{
	if (virtual_cpu.cores[core_id].core.current_code_exception.is_code_exception == FALSE) {
		return FALSE;
	}

	switch (virtual_cpu.cores[core_id].core.current_code_exception.exception_type) {
	case ExceptionId_FPP:
	case ExceptionId_UCPOP:
		intc_raise_exception(core_id, virtual_cpu.cores[core_id].core.current_code_exception.exception_type);
		break;
	case ExceptionId_PIE:
		intc_raise_exception(core_id, ExceptionId_PIE);
		break;
	case ExceptionId_MAE:
		intc_raise_exception(core_id, ExceptionId_MAE);
		break;
	case ExceptionId_MDP:
		intc_raise_exception(core_id, ExceptionId_MDP);
		target_mpu_set_error(&(virtual_cpu.cores[core_id].core));
		break;
	case ExceptionId_MIP:
		intc_raise_exception(core_id, ExceptionId_MIP);
		target_mpu_set_error(&(virtual_cpu.cores[core_id].core));
		break;
	default:
		break;
	}

	virtual_cpu.cores[core_id].core.current_code_exception.is_code_exception = FALSE;
	virtual_cpu.cores[core_id].core.current_code_exception.exception_type = ExceptionId_Num;
	virtual_cpu.cores[core_id].core.mpu.excption_error_info.is_error_occurred = FALSE;

	return TRUE;
}

static void private_sys_init(void)
{
	(void)bus_put_data32(0, (uint32)PLLS,  0x00000004);
	return;
}

void cpu_clear_link(TargetCoreType *cpu)
{
	if (cpu->link_valid) {
		cpu->link_valid = FALSE;
		virtual_cpu.target_state.link_count--;
	}
}

static void private_cpu_reset(TargetCoreType *cpu)
{
	uint32 *sysreg;
	cpu_clear_link(cpu);
	cpu->reg.pc = 0x00;
	cpu->reg.r[0] = 0;

	cpu->reg.sys.current_grp = SYS_GRP_CPU;
	cpu->reg.sys.current_bnk = SYS_GRP_CPU_BNK_0;
	for (int regId = 0; regId < CPU_GREG_NUM; regId++) {
		sysreg = cpu_get_sysreg(&cpu->reg.sys, regId);
		*sysreg = 0;
	}
	sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = 0x20;
	CPU_MCTL(cpu) = CPU_MCTL_FIXED | CPU_MCTL_MA;

	sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FPSR] = (1U << 17); // FS bit on

	sysreg = cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_2, SYS_REG_HTCFG0);
	*sysreg = ( ((cpu->core_id + 1) << 16) | 0x8000 );

	private_sys_init();
	cpu->is_halt = FALSE;
	cpu->current_code_exception.is_code_exception = FALSE;
	cpu->current_code_exception.exception_type = ExceptionId_Num;
	return;
}

void cpu_reset(CoreIdType core_id)
{
	private_cpu_reset(&virtual_cpu.cores[core_id].core);
	rh850_core_mpu_init(&virtual_cpu.cores[core_id].core);
	virtual_cpu.cores[core_id].core.fatal_error = FALSE;
	virtual_cpu.cores[core_id].core.current_code_exception.exception_type = ExceptionId_Num;
	virtual_cpu.cores[core_id].core.current_code_exception.is_code_exception = FALSE;

	return;
}
bool cpu_is_halt(CoreIdType core_id)
{
	return virtual_cpu.cores[core_id].core.is_halt;
}
void cpu_set_current_core(CoreIdType core_id)
{
	virtual_cpu.current_core = &virtual_cpu.cores[core_id];
	return;
}

static Std_ReturnType cpu_supply_clock_not_cached(CpuType *cpu, CoreIdType core_id, CachedOperationCodeType *cached_code, uint32 inx)
{
	int ret;
	Std_ReturnType err;
	CpuCoreType *core = &cpu->cores[core_id];
	OpDecodedCodeType		*p_decoded_code;
	OperationCodeType optype;
	bool permission;

	if (cached_code != NULL) {
		p_decoded_code = &cached_code->codes[inx].decoded_code;
	}
	else {
		p_decoded_code = &cpu->target_state.decoded_code[core_id];
	}
	core->core.decoded_code = p_decoded_code;
	/*
	 * 命令取得する
	 */
	err = bus_get_pointer(core_id,
			core->core.reg.pc,
				(uint8**)&(core->core.current_code));
	if (err != STD_E_OK) {
		return err;
	}

	/*
	 * デコード
	 */
	ret = op_parse(core->core.current_code,
			p_decoded_code, &optype);
	if (ret < 0) {
		printf("Decode Error\n");
		return STD_E_DECODE;
	}

	permission = cpu_has_permission(core_id,
			READONLY_MEMORY,
			CpuMemoryAccess_EXEC,
			core->core.reg.pc,
			OpFormatSize[p_decoded_code->type_id]);
	if (permission == FALSE) {
		if (core->core.mpu.excption_error_info.is_error_occurred) {
			core->core.mpu.excption_error_info.op_codeid = optype.code_id;
			core->core.current_code_exception.is_code_exception = TRUE;
			core->core.current_code_exception.exception_type = ExceptionId_MIP;
			return -1;
		}
		return STD_E_SEGV;
	}

	if (op_exec_table[optype.code_id].exec == NULL) {
		printf("Not supported code(%d fmt=%d) Error code[0]=0x%x code[1]=0x%x type_id=0x%x\n",
				optype.code_id, optype.format_id,
				core->core.current_code[0],
				core->core.current_code[1],
				core->core.decoded_code->type_id);
		return STD_E_EXEC;
	}

	/*
	 * 命令実行
	 */
	core->core.real_elaps = (uint32)op_exec_table[optype.code_id].clocks;
	ret = op_exec_table[optype.code_id].exec(&core->core);

	if (core->core.mpu.excption_error_info.is_error_occurred) {
		core->core.mpu.excption_error_info.op_codeid = optype.code_id;
		core->core.current_code_exception.is_code_exception = TRUE;
		core->core.current_code_exception.exception_type = ExceptionId_MDP;
		return -1;
	}

	if (core->core.current_code_exception.is_code_exception) {
		return -1;
	}
	if (ret < 0) {
		printf("Exec Error code[0]=0x%x code[1]=0x%x type_id=0x%x code_id=%u\n",
				core->core.current_code[0],
				core->core.current_code[1],
				core->core.decoded_code->type_id,
				optype.code_id);
		return STD_E_EXEC;
	}
	core->elaps += (uint64)core->core.real_elaps;

	if (cached_code != NULL) {
		cached_code->codes[inx].code_id = optype.code_id;
		cached_code->codes[inx].op_exec = op_exec_table[optype.code_id].exec;
	}
	return STD_E_OK;
}

static Std_ReturnType cpu_step(CpuType *cpu, CoreIdType core_id, CachedOperationCodeType *cached_code)
{
	CpuCoreType *core = &cpu->cores[core_id];
	int ret;
	Std_ReturnType err;
	uint32 inx = 0U;

	if (core->core.fatal_error) {
		return STD_E_INVALID;
	}

	if (core->core.is_halt == TRUE) {
		return STD_E_OK;
	}
	core->core.reg.r[0] = 0U;

	if (cached_code != NULL) {
		inx = core->core.reg.pc - cached_code->code_start_addr;
	}
	if ((cached_code == NULL) || (cached_code->codes[inx].op_exec == NULL)) {
		err = cpu_supply_clock_not_cached(cpu, core_id, cached_code, inx);
		if (err != STD_E_OK) {
			return err;
		}
		core->core.reg.r[0] = 0U;
	}
	else {
		OpCodeId code_id = cached_code->codes[inx].code_id;
#ifdef CONFIG_STAT_PERF
		PROFSTAT_START(&op_exec_stat_table[code_id]);
#endif /* CONFIG_STAT_PERF */
		core->core.decoded_code = &cached_code->codes[inx].decoded_code;
#ifndef DISABLE_MEMPROTECT
		bool permission;
		permission = cpu_has_permission(core_id,
				READONLY_MEMORY,
				CpuMemoryAccess_EXEC,
				core->core.reg.pc,
				OpFormatSize[cached_code->codes[inx].decoded_code.type_id]);
		if (permission == FALSE) {
			if (core->core.mpu.excption_error_info.is_error_occurred) {
				core->core.mpu.excption_error_info.op_codeid = code_id;
				core->core.current_code_exception.is_code_exception = TRUE;
				core->core.current_code_exception.exception_type = ExceptionId_MIP;
				return -1;
			}
			return STD_E_SEGV;
		}
#endif /* DISABLE_MEMPROTECT */
		core->core.real_elaps = (uint32)op_exec_table[code_id].clocks;
		ret = cached_code->codes[inx].op_exec(&core->core);
#ifdef CONFIG_STAT_PERF
		PROFSTAT_END(&op_exec_stat_table[code_id]);
#endif /* CONFIG_STAT_PERF */

		if (core->core.mpu.excption_error_info.is_error_occurred) {
			core->core.mpu.excption_error_info.op_codeid = code_id;
			core->core.current_code_exception.is_code_exception = TRUE;
			core->core.current_code_exception.exception_type = ExceptionId_MDP;
			return -1;
		}

		if (core->core.current_code_exception.is_code_exception) {
			return -1;
		}
		if (ret < 0) {
			printf("Exec Error code[0]=0x%x code[1]=0x%x type_id=0x%x\n",
					core->core.current_code[0],
					core->core.current_code[1],
					core->core.decoded_code->type_id);
			return STD_E_EXEC;
		}
		core->elaps += (uint64)core->core.real_elaps;
		core->core.reg.r[0] = 0U;
	}
	return STD_E_OK;
}


/* After these, an interrupt may be accepted that was held before: the devices need a tick. */
static bool may_accept_interrupt(OpCodeId code_id)
{
	switch (code_id) {
	case OpCodeId_EI_10:
	case OpCodeId_DI_10:
	case OpCodeId_LDSR_9:
	case OpCodeId_EIRET_10:
	case OpCodeId_FERET_10:
	case OpCodeId_RETI_10:
	case OpCodeId_TRAP_10:
	case OpCodeId_FETRAP_1:
	case OpCodeId_SYSCALL_10:
	case OpCodeId_RIE_1:
	case OpCodeId_RIE_10:
		return TRUE;
	default:
		return FALSE;
	}
}

/* One instruction. Afterwards devices_need_tick says whether the next one has to wait for the devices. */
Std_ReturnType cpu_supply_clock_for(CpuType *cpu, CoreIdType core_id)
{
	const uint32 pc = cpu->cores[core_id].core.reg.pc;
	CachedOperationCodeType *cached_code = virtual_cpu_get_cached_code(pc);
	std_bool *devices_need_tick = &cpu->target_state.devices_need_tick[core_id];
	Std_ReturnType err;

	*devices_need_tick = FALSE;
	err = cpu_step(cpu, core_id, cached_code);
	/* without the cache the instruction is not known here */
	if ((err != STD_E_OK) || (cached_code == NULL)
		|| may_accept_interrupt(cached_code->codes[pc - cached_code->code_start_addr].code_id)) {
		*devices_need_tick = TRUE;
	}
	return err;
}

Std_ReturnType cpu_supply_clock(CoreIdType core_id)
{
	return cpu_supply_clock_for(&virtual_cpu, core_id);
}

/* Goes on after cpu_supply_clock_for(). It runs nothing when that instruction already needs the devices. */
Std_ReturnType cpu_supply_clocks_for(CpuType *cpu, CoreIdType core_id, uint64 max_clocks, uint64 *clock, uint64 *executed)
{
	const TargetCoreType *core = &cpu->cores[core_id].core;
	std_bool *devices_need_tick = &cpu->target_state.devices_need_tick[core_id];
	Std_ReturnType err = STD_E_OK;
	uint64 n = 0U;
#ifdef ATHRILL_ENABLE_JIT
	bool go_on = TRUE;
	bool try_jit = TRUE;
#endif

	while ((*devices_need_tick == FALSE) && (n < max_clocks) && (core->is_halt == FALSE)) {
#ifdef ATHRILL_ENABLE_JIT
		if (try_jit) {
			uint64 count = rh850_jit_run(cpu, core_id, max_clocks - n, clock, &err,
					&go_on, &try_jit, may_accept_interrupt);
			if (count) {
				n += count;
				if (!go_on) *devices_need_tick = TRUE;
				continue;
			}
		}
#endif
		(*clock)++;
		n++;
		err = cpu_supply_clock_for(cpu, core_id);
	}
	*executed = n;
	return err;
}

void cpu_illegal_opcode_trap(CoreIdType core_id)
{
	uint32 eicc;
	uint32 ecr;

	eicc = 0x60;
	cpu_clear_link(&virtual_cpu.cores[core_id].core);
	sys_get_cpu_base(&virtual_cpu.cores[core_id].core.reg)->r[SYS_REG_EIPC] = virtual_cpu.cores[core_id].core.reg.pc - 4;
	sys_get_cpu_base(&virtual_cpu.cores[core_id].core.reg)->r[SYS_REG_EIPSW] = sys_get_cpu_base(&virtual_cpu.cores[core_id].core.reg)->r[SYS_REG_PSW];

	ecr = sys_get_cpu_base(&virtual_cpu.cores[core_id].core.reg)->r[SYS_REG_ECR];
	ecr = ecr & 0x00FF;
	ecr |= (eicc << 16);
	sys_get_cpu_base(&virtual_cpu.cores[core_id].core.reg)->r[SYS_REG_ECR] = ecr;
	CPU_SET_NP(&virtual_cpu.cores[core_id].core.reg);
	CPU_SET_EP(&virtual_cpu.cores[core_id].core.reg);
	CPU_SET_ID(&virtual_cpu.cores[core_id].core.reg);
	virtual_cpu.cores[core_id].core.reg.pc = 0x60;

	return;
}


static Std_ReturnType cpu_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data);
static Std_ReturnType cpu_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data);

const MpuAddressRegionOperationType cpu_register_operation = {
		.get_data8 = NULL,
		.get_data16 = NULL,
		.get_data32 = cpu_get_data32,
		.put_data8 = NULL,
		.put_data16 = NULL,
		.put_data32 = cpu_put_data32,
};
static uint32 *get_cpu_register_addr(MpuAddressRegionType *region, TargetCoreType *core, uint32 addr)
{
	uint32 inx = (addr - CPU_CONFIG_DEBUG_REGISTER_ADDR) / sizeof(uint32);

	//printf("get_cpu_register_addr:inx=%u\n", inx);
	if (inx >= 0 && inx <= 31) {
		return (uint32*)&core->reg.r[inx];
	}
	else if (addr == CPU_CONFIG_ADDR_PEID) {
		inx = (addr - CPU_CONFIG_DEBUG_REGISTER_ADDR) * core->core_id;
		return (uint32*)&region->data[inx];
	}
	else if ((addr >= CPU_CONFIG_ADDR_MEV_0) && (addr <= CPU_CONFIG_ADDR_MEV_7)) {
		inx = (addr - CPU_CONFIG_DEBUG_REGISTER_ADDR);
		return (uint32*)&region->data[inx];
	}
	else if ((addr >= CPU_CONFIG_ADDR_MIR_0) && (addr <= CPU_CONFIG_ADDR_MIR_1)) {
		inx = (addr - CPU_CONFIG_DEBUG_REGISTER_ADDR);
		return (uint32*)&region->data[inx];
	}
	return NULL;
}
static Std_ReturnType cpu_get_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 *data)
{
	uint32 *registerp = get_cpu_register_addr(region, &virtual_cpu.current_core->core, addr);
	if (registerp == NULL) {
		return STD_E_SEGV;
	}
	else if (addr == CPU_CONFIG_ADDR_PEID) {
		*registerp = (core_id + 1);
	}
	*data = *registerp;
	return STD_E_OK;
}

static Std_ReturnType cpu_put_data32(MpuAddressRegionType *region, CoreIdType core_id, uint32 addr, uint32 data)
{
	uint32 *registerp = get_cpu_register_addr(region, &virtual_cpu.current_core->core, addr);
	if (registerp == NULL) {
		return STD_E_SEGV;
	}
	else if (addr == CPU_CONFIG_ADDR_PEID) {
		return STD_E_SEGV;
	}
	else if ((addr == CPU_CONFIG_ADDR_MIR_0)) {
		intc_cpu_trigger_interrupt(core_id, CPU_CONFIG_ADDR_MIR_0_INTNO);
		return STD_E_OK;
	}
	else if ((addr == CPU_CONFIG_ADDR_MIR_1)) {
		intc_cpu_trigger_interrupt(core_id, CPU_CONFIG_ADDR_MIR_1_INTNO);
		return STD_E_OK;
	}
	*registerp = data;
	return STD_E_OK;
}


uint32 cpu_get_pc(const TargetCoreType *core)
{
	return core->reg.pc;
}
uint32 cpu_get_ep(const TargetCoreType *core)
{
	return core->reg.r[30];
}
uint32 cpu_get_current_core_id(void)
{
	return ((const TargetCoreType *)virtual_cpu.current_core)->core_id;
}
uint32 cpu_get_current_core_pc(void)
{
	return cpu_get_pc((const TargetCoreType *)virtual_cpu.current_core);
}
void cpu_set_core_pc(CoreIdType core_id, uint32 pc)
{
	virtual_cpu.cores[core_id].core.reg.pc = pc;
	return;
}
uint32 cpu_get_current_core_register(uint32 inx)
{
	return ((TargetCoreType *)virtual_cpu.current_core)->reg.r[inx];
}

uint32 cpu_get_sp(const TargetCoreType *core)
{
	return core->reg.r[3];
}
uint32 cpu_get_current_core_sp(void)
{
	return cpu_get_sp((const TargetCoreType *)virtual_cpu.current_core);
}
uint32 cpu_get_current_core_ep(void)
{
	return cpu_get_ep((const TargetCoreType *)virtual_cpu.current_core);
}


uint32 cpu_get_return_addr(const TargetCoreType *core)
{
	return core->reg.r[31];
}
CoreIdType cpu_get_core_id(const TargetCoreType *core)
{
	return core->core_id;
}

