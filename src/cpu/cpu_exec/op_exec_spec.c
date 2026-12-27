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
#include "cpu_exec/op_exec_ops.h"
#include "cpu.h"
#include "bus.h"
#include "device.h"
#include <stdio.h> //TODO
#include <string.h>
#include "mpu_types.h"

#include "target_mpu_op.h"

int op_exec_snooze_10(TargetCoreType *cpu)
{
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_halt(TargetCoreType *cpu)
{
	if (CPU_ISSET_UM(&cpu->reg)) {
		return op_raise_pie(cpu);
	}
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: HALT:0x%x\n", cpu->reg.pc, cpu->reg.pc + 4));
	//printf("0x%x: HALT:0x%x\n", cpu->reg.pc, cpu->reg.pc + 4);
	//fflush(stdout);
	cpu->is_halt = TRUE;
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_switch(TargetCoreType *cpu)
{
	uint32 reg1 = cpu->decoded_code->type1.reg1;
	uint32 reg1_data;
	uint32 addr;
	sint32 tmp_pc;
	uint32 next_pc;
	sint16 data16;
	Std_ReturnType err;

	if (reg1 >= CPU_GREG_NUM) {
		return -1;
	}

	reg1_data = cpu->reg.r[reg1];

	addr = (cpu->reg.pc + 2U) + (reg1_data << 1U);
	/*
	 * Load-memory (adr, Half-word)
	 */
	err = bus_get_data16(cpu->core_id, addr, (uint16*)&data16);
	if (err != STD_E_OK) {
		printf("ERROR:SWITCH pc=0x%x reg1=%u(0x%x) addr=0x%x\n", cpu->reg.pc, reg1, reg1_data, addr);
		return -1;
	}
	/*
	 * (sign-extend (Load-memory (adr, Half-word) ))
	 */
	tmp_pc = (sint32)( data16 );
	/*
	 * (sign-extend (Load-memory (adr, Half-word) ) ) logically shift left by 1
	 */
	tmp_pc <<= 1U;

	/*
	 * (PC + 2) + (sign-extend (Load-memory (adr, Half-word) ) ) logically shift left by 1
	 */
	next_pc = (cpu->reg.pc + 2U) + ((uint32)tmp_pc);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SWITCH r%d(%d):%d\n", cpu->reg.pc, reg1, cpu->reg.r[reg1], next_pc));



	cpu->reg.pc = next_pc;
	return 0;
}

/* The core's wide RAM operations require aligned host pointers. Validate
 * the whole range before copying, and use byte operations for devices. */
Std_ReturnType op_unaligned_access(TargetCoreType *cpu, uint32 addr, uint32 size, void *data, bool write)
{
	uint8 *memory;
	Std_ReturnType err = mpu_get_host_memory(cpu->core_id, addr, size, write, &memory);
	if (err == STD_E_OK) {
		if (write) {
			memcpy(memory, data, size);
		}
		else {
			memcpy(data, memory, size);
		}
		uint32 value = 0;
		memcpy(&value, data, size);
		bus_access_set_log(write ? BUS_ACCESS_TYPE_WRITE : BUS_ACCESS_TYPE_READ, size, addr, value);
		return STD_E_OK;
	}
	if (cpu->mpu.excption_error_info.is_error_occurred || mpu_address_region_type_get(addr, NULL) != DEVICE) {
		return err;
	}
	TargetMpuAccessType access = write ? MPU_TARGET_ACCESS_WRITE : MPU_TARGET_ACCESS_READ;
	if (!target_mpu_has_permission(cpu, access, addr, size)) {
		return err;
	}
	uint8 *bytes = data;
	for (uint32 i = 0; i < size; i++) {
		err = write ? bus_put_data8(cpu->core_id, addr + i, bytes[i])
		            : bus_get_data8(cpu->core_id, addr + i, &bytes[i]);
		if (err != STD_E_OK) {
			return err;
		}
	}
	return STD_E_OK;
}

void op_invalidate_links(uint32 addr, uint32 size)
{
	/* A store of up to four bytes can touch the blocks of both endpoints. */
	uint32 first = addr & ~31U;
	uint32 last = (addr + size - 1U) & ~31U;
	for (CoreIdType i = 0; i < CPU_CONFIG_CORE_NUM; i++) {
		TargetCoreType *core = &virtual_cpu.cores[i].core;
		uint32 block = core->link_addr & ~31U;
		if (core->link_valid && (block == first || block == last)) {
			cpu_clear_link(core);
		}
	}
}

int op_exec_cll_10(TargetCoreType *cpu)
{
	cpu_clear_link(cpu);
	cpu->reg.pc += 4;
	return 0;
}

/* The CPU has no cache: CACHE and PREF do nothing, in user mode too. */
int op_exec_cache_10(TargetCoreType *cpu)
{
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_pref_10(TargetCoreType *cpu)
{
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_ldl_w_7(TargetCoreType *cpu)
{
	uint32 addr = cpu->reg.r[cpu->decoded_code->type7.reg1];
	if (op_alignment_fault(cpu, addr, 4U, MPU_TARGET_ACCESS_READ, OP_ALIGN_STRICT)) {
		return 0;
	}
	uint32 word = 0;
	if (bus_get_data32(cpu->core_id, addr, &word) != STD_E_OK) {
		return -1;
	}
	/* Format 7 puts reg3 in the upper five bits of the displacement. */
	cpu->reg.r[cpu->decoded_code->type7.disp >> 10U] = word;
	if (!cpu->link_valid) {
		virtual_cpu.target_state.link_count++;
		cpu->link_valid = TRUE;
	}
	cpu->link_addr = addr;
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_stc_w_7(TargetCoreType *cpu)
{
	uint32 addr = cpu->reg.r[cpu->decoded_code->type7.reg1];
	if (op_alignment_fault(cpu, addr, 4U, MPU_TARGET_ACCESS_WRITE, OP_ALIGN_STRICT)) {
		return 0;
	}
	uint32 reg3 = cpu->decoded_code->type7.disp >> 10U;
	bool store = cpu->link_valid && cpu->link_addr == addr;
	cpu_clear_link(cpu);
	if (store && op_store(cpu, addr, 4U, cpu->reg.r[reg3]) != STD_E_OK) {
		return -1;
	}
	cpu->reg.r[reg3] = store ? 1 : 0;
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_caxi(TargetCoreType *cpu)
{
	uint16 reg1 = cpu->decoded_code->type11.reg1;
	uint16 reg2 = cpu->decoded_code->type11.reg2;
	uint16 reg3 = cpu->decoded_code->type11.reg3;
	uint32 addr = cpu->reg.r[reg1];
	if (op_alignment_fault(cpu, addr, 4U, MPU_TARGET_ACCESS_READ, OP_ALIGN_RMW)) {
		return 0;
	}
	sint32 compare = cpu->reg.r[reg2];
	uint32 token = 0;
	if (bus_get_data32(cpu->core_id, addr, &token) != STD_E_OK) {
		return -1;
	}

	uint32 result = (uint32)compare - token;
	uint32 data = result == 0 ? (uint32)cpu->reg.r[reg3] : token;
	if (op_store(cpu, addr, 4U, data) != STD_E_OK) {
		return -1;
	}
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: CAXI r%d(0x%x),r%d(0x%x), r%d(0x%x):token=0x%x store=0x%x\n",
			cpu->reg.pc, reg1, addr, reg2, compare, reg3, cpu->reg.r[reg3], token, data));

	cpu->reg.r[reg3] = token;
	op_chk_and_set_borrow(&cpu->reg, compare, token);
	op_chk_and_set_overflow(&cpu->reg, compare, -(sint64)(sint32)token);
	op_chk_and_set_zero(&cpu->reg, result);
	op_chk_and_set_sign(&cpu->reg, result);
	cpu->reg.pc += 4;
	return 0;
}
