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

#include <string.h>
#include "insn_test.h"
#include "device.h"
#include "std_cpu_ops.h"
#include "std_device_ops.h"

static void put_code(uint8 *ram, uint32 pc, uint16 first, uint16 second)
{
	uint16 code[] = {first, second};
	CHECK(pc <= RAM_SIZE - sizeof(code));
	memcpy(ram + pc, code, sizeof(code));
}

static void step(TargetCoreType *cpu, uint8 *ram, uint16 first, uint16 second)
{
	put_code(ram, cpu->reg.pc, first, second);
	Std_ReturnType status = cpu_supply_clock(cpu->core_id);
	if (status != STD_E_OK) {
		fprintf(stderr, "pc=%x code=%04x %04x status=%d exception=%d\n",
			cpu->reg.pc, first, second, status, cpu->current_code_exception.exception_type);
	}
	CHECK(status == STD_E_OK);
}

static void fault(TargetCoreType *cpu, uint8 *ram, uint16 first, uint16 second, ExceptionIdType id)
{
	uint32 pc = cpu->reg.pc;
	put_code(ram, pc, first, second);
	CHECK(cpu_supply_clock(cpu->core_id) != STD_E_OK);
	CHECK(cpu->reg.pc == pc && cpu->current_code_exception.is_code_exception);
	CHECK(cpu->current_code_exception.exception_type == id);
	CHECK(cpu_illegal_access(cpu->core_id));
}

static void interrupt_return(TargetCoreType *cpu, uint8 *ram, DeviceClockType *clock)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	uint32 *ispr = cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_2, SYS_REG_ISPR);
	ExceptionControllerType *controller = clock->target_device->intc.control;
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_1, SYS_REG_RBASE) = 0x5ff;
	CHECK(bus_put_data16(cpu->core_id, IC_ADDRESS(3), 2) == STD_E_OK);
	cpu->reg.pc = 0x100;
	regs[SYS_REG_PSW] = CPU_PSW_UM;
	step(cpu, ram, 0x07e6, 0x0100); /* TRAP 6 */
	CHECK(cpu->reg.pc == 0x440 && regs[SYS_REG_EIIC] == 0x46);
	step(cpu, ram, 0x07e0, 0x0148); /* EIRET */
	CHECK(cpu->reg.pc == 0x104 && regs[SYS_REG_PSW] == CPU_PSW_UM);
	CHECK(regs[SYS_REG_EIIC] == 0x46);

	/* A stale high half must never reach the interrupt number. */
	regs[SYS_REG_EIIC] |= 0xabcd0000U;
	CHECK(intc_raise_intr(3) == 0);
	device_supply_clock_intc(clock);
	ExceptionRequestEntryType *active = controller->current_exception;
	CHECK(active && active->data.exno == ExceptionId_UserIntr);
	CHECK(regs[SYS_REG_EIIC] == 0x1003 && cpu->reg.pc == 0x500 && *ispr == 4);
	uint32 eipc = regs[SYS_REG_EIPC];
	uint32 eipsw = regs[SYS_REG_EIPSW];

	step(cpu, ram, 0x07f0, 0x0100); /* TRAP 16 */
	CHECK(cpu->reg.pc == 0x450 && CPU_ISSET_EP(&cpu->reg));
	step(cpu, ram, 0x07e0, 0x0148);
	CHECK(cpu->reg.pc == 0x504 && !CPU_ISSET_EP(&cpu->reg));
	CHECK(controller->current_exception == active && *ispr == 4);
	step(cpu, ram, 0x0840, 0); /* FETRAP 1 */
	step(cpu, ram, 0x07e0, 0x014a); /* FERET */
	CHECK(cpu->reg.pc == 0x506 && controller->current_exception == active && *ispr == 4);

	regs[SYS_REG_EIPC] = eipc;
	regs[SYS_REG_EIPSW] = eipsw;
	step(cpu, ram, 0x07e0, 0x0148);
	CHECK(cpu->reg.pc == 0x104 && *ispr == 0 && !controller->current_exception);
}

static void privilege(TargetCoreType *cpu, uint8 *ram, DeviceClockType *clock)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	cpu->reg.pc = 0x200;
	CPU_CLR_UM(&cpu->reg);
	cpu->reg.r[2] = -1;
	step(cpu, ram, 0x2fe2, 0x0820); /* LDSR r2, MCTL */
	CHECK(CPU_MCTL(cpu) == 0x80000003U);
	regs[SYS_REG_PSW] = CPU_PSW_UM | CPU_PSW_EBV | CPU_PSW_ID | 0x1f;
	cpu->reg.r[2] = 0x02;
	step(cpu, ram, 0x2fe2, 0x0020); /* LDSR r2, PSW */
	CHECK(regs[SYS_REG_PSW] == (CPU_PSW_UM | CPU_PSW_EBV | CPU_PSW_ID | 2));
	step(cpu, ram, 0x87e0, 0x0160); /* EI */
	CHECK(!CPU_ISSET_ID(&cpu->reg));
	step(cpu, ram, 0x07e0, 0x0160); /* DI */
	CHECK(CPU_ISSET_ID(&cpu->reg));
	CPU_MCTL(cpu) = 0x80000002U;
	uint32 pc = cpu->reg.pc;
	fault(cpu, ram, 0x87e0, 0x0160, ExceptionId_PIE);
	CHECK(CPU_ISSET_ID(&cpu->reg));
	device_supply_clock_intc(clock);
	CHECK(regs[SYS_REG_FEPC] == pc && regs[SYS_REG_FEIC] == 0xa0);
	step(cpu, ram, 0x07e0, 0x014a);
	CHECK(cpu->reg.pc == pc && CPU_ISSET_UM(&cpu->reg));
	CHECK(!clock->target_device->intc.control->current_exception);
}

static void call_table(TargetCoreType *cpu, uint8 *ram)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	cpu->reg.pc = 0x240;
	cpu->reg.r[1] = 0x800;
	step(cpu, ram, 0x07e1, 0x2378); /* LDL.W */
	regs[SYS_REG_CTBP] = 0x800;
	regs[SYS_REG_PSW] = CPU_PSW_UM | 0x15;
	CHECK(bus_put_data16(cpu->core_id, 0x87e, 0x80fe) == STD_E_OK);
	step(cpu, ram, 0x023f, 0); /* CALLT 63 */
	CHECK(cpu->reg.pc == 0x88fe && regs[SYS_REG_CTPC] == 0x246);
	CHECK(regs[SYS_REG_CTPSW] == 0x15);
	cpu->reg.pc = 0x260;
	regs[SYS_REG_PSW] = CPU_PSW_UM | CPU_PSW_ID | 0x0a;
	step(cpu, ram, 0x07e0, 0x0144); /* CTRET */
	CHECK(cpu->reg.pc == 0x246 && cpu->link_valid);
	CHECK(regs[SYS_REG_PSW] == (CPU_PSW_UM | CPU_PSW_ID | 0x15));
	step(cpu, ram, 0x0fe0, 0x0120); /* SNOOZE */
	CHECK(cpu->reg.pc == 0x24a && !cpu->is_halt && cpu->real_elaps == 10);
}

/* Every CACHE and PREF in user mode with an address that no access could use */
static void cache_hints(TargetCoreType *cpu, uint8 *ram)
{
	static uint8 ram_before[RAM_SIZE];
	cpu->reg.pc = 0x240;
	cpu->reg.r[1] = 0x800;
	step(cpu, ram, 0x07e1, 0x2378); /* LDL.W */
	for (int i = 1; i < 32; i++) {
		cpu->reg.r[i] = -1;
	}
	sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = CPU_PSW_UM | 0x3f;
	for (unsigned op = 0; op < 160; op++) {
		for (unsigned reg1 = 0; reg1 < 32; reg1++) {
			uint16 first = (op < 128 ? 0xe7e0 | (op >> 5) << 11 : 0xdfe0) | reg1;
			uint16 second = (op & 31) << 11 | 0x160;
			if (first == 0xffff && second == 0xf160) {
				continue; /* CLL */
			}
			cpu->reg.pc = 0x260;
			put_code(ram, cpu->reg.pc, first, second);
			CpuRegisterType before = cpu->reg;
			memcpy(ram_before, ram, RAM_SIZE);
			step(cpu, ram, first, second);
			before.pc += 4;
			CHECK(!memcmp(&before, &cpu->reg, sizeof(before)));
			CHECK(!memcmp(ram_before, ram, RAM_SIZE));
			CHECK(cpu->link_valid && !cpu->is_halt);
			CHECK(!cpu->current_code_exception.is_code_exception);
		}
	}
	step(cpu, ram, 0xffff, 0xf160); /* CLL */
	CHECK(!cpu->link_valid);
}

static void syscall_table(TargetCoreType *cpu, uint8 *ram)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	uint32 *scbp = cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_1, SYS_REG_SCBP);
	cpu->reg.pc = 0x220;
	cpu->reg.r[1] = 0x800;
	step(cpu, ram, 0x07e1, 0x2378); /* LDL.W */
	regs[SYS_REG_PSW] = CPU_PSW_UM | 0x15;
	*scbp = RAM_SIZE;
	CpuRegisterType before = cpu->reg;
	put_code(ram, cpu->reg.pc, 0xd7e0, 0x0160);
	CHECK(cpu_supply_clock(cpu->core_id) == STD_E_EXEC);
	CHECK(memcmp(&before, &cpu->reg, sizeof(before)) == 0 && cpu->link_valid);
	CHECK(!cpu->mpu.supervisor_table_read);

	/* With user reads blocked, supervisor access to the table still works. */
	*scbp = 0x800;
	CHECK(bus_put_data32(cpu->core_id, *scbp, 0x40) == STD_E_OK);
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_5, SYS_REG_MPM) = 1;
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_6, SYS_REG_MPLA0) = 0x200;
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_6, SYS_REG_MPUA0) = 0x3fc;
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_6, SYS_REG_MPAT0) = 0xc4; /* User execute only */
	target_mpu_set_config(cpu);
	CHECK(cpu_supply_clock(cpu->core_id) == STD_E_OK);
	CHECK(cpu->reg.pc == 0x840 && !cpu->link_valid);
	CHECK(regs[SYS_REG_EIPSW] == (CPU_PSW_UM | 0x15) && regs[SYS_REG_EIIC] == 0x8000);
	step(cpu, ram, 0x07e0, 0x0148);
}

static void alignment(TargetCoreType *cpu, uint8 *ram, DeviceClockType *clock)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	cpu->reg.pc = 0x300;
	cpu->reg.r[1] = 0x801;
	cpu->reg.r[4] = 0x12345678;
	CPU_MCTL(cpu) = 0x80000000U;
	fault(cpu, ram, 0x2721, 0x0001, ExceptionId_MDP); /* LD.W */
	device_supply_clock_intc(clock);
	CHECK((regs[SYS_REG_FEIC] & 0xffU) == 0x91 && regs[SYS_REG_FEPC] == 0x300);
	step(cpu, ram, 0x07e0, 0x014a);
	CHECK(!clock->target_device->intc.control->current_exception);
	*cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_5, SYS_REG_MPM) = 0;
	target_mpu_set_config(cpu);

	fault(cpu, ram, 0x2721, 0x0001, ExceptionId_MAE);
	CHECK(cpu->reg.r[4] == 0x12345678);
	device_supply_clock_intc(clock);
	CHECK(regs[SYS_REG_FEPC] == 0x300 && regs[SYS_REG_FEIC] == 0xc0);
	step(cpu, ram, 0x07e0, 0x014a);
	CHECK(cpu->reg.pc == 0x300 && !clock->target_device->intc.control->current_exception);

	CPU_MCTL(cpu) = 0x80000002U;
	step(cpu, ram, 0x2761, 0x0001); /* ST.W */
	CHECK(memcmp(ram + 0x801, "\x78\x56\x34\x12", 4) == 0);
	cpu->reg.r[4] = 0;
	step(cpu, ram, 0x2721, 0x0001);
	CHECK(cpu->reg.r[4] == 0x12345678);
	step(cpu, ram, 0x2761, 0x0000); /* ST.H */
	step(cpu, ram, 0x2721, 0x0000); /* LD.H */
	CHECK(cpu->reg.r[4] == 0x5678);
	fault(cpu, ram, 0x07e1, 0x2378, ExceptionId_MAE);
	CHECK(!cpu->link_valid && cpu->reg.r[4] == 0x5678);
}

int main(void)
{
	uint8 *ram = init_insn_machine();
	CHECK(ram);
	virtual_cpu.core_id_num = 1;
	TargetCoreType *cpu = &virtual_cpu.cores[0].core;
	cpu_reset(cpu->core_id);
	CHECK(CPU_MCTL(cpu) == 0x80000002U);
	DeviceClockType clock = {0};
	clock.target_device = &virtual_cpu.target_state.device;
	clock.target_device->core_count = 1;
	interrupt_return(cpu, ram, &clock);
	privilege(cpu, ram, &clock);
	call_table(cpu, ram);
	cache_hints(cpu, ram);
	syscall_table(cpu, ram);
	alignment(cpu, ram, &clock);
	device_destroy_intc(&clock.target_device->intc);
	return 0;
}
