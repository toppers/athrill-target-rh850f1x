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

#include <stdio.h>
#include <string.h>
#include "insn_test.h"
#include "device.h"
#include "std_cpu_ops.h"

#define CHECK(expr) do { \
	if (!(expr)) { \
		fprintf(stderr, "line %d: %s\n", __LINE__, #expr); \
		exit(1); \
	} \
} while (0)

static uint8 *ram;

static uint32 word(uint32 addr)
{
	uint32 data;
	memcpy(&data, ram + addr, sizeof(data));
	return data;
}

static int step(TargetCoreType *cpu, OpCodeId id, uint16 first, uint16 second)
{
	uint16 code[OP_DECODE_MAX] = {first, second};
	OperationCodeType op;
	CHECK(cpu->reg.pc <= RAM_SIZE - sizeof(code));
	memcpy(ram + cpu->reg.pc, code, sizeof(code));
	cpu->current_code = (uint16 *)(ram + cpu->reg.pc);
	CHECK(op_parse(cpu->current_code, cpu->decoded_code, &op) == 0);
	CHECK(op.code_id == id && op_exec_table[id].exec);
	int status = op_exec_table[id].exec(cpu);
	cpu->reg.r[0] = 0;
	return status;
}

static void load(TargetCoreType *cpu, uint32 addr)
{
	cpu->reg.r[1] = addr;
	CHECK(step(cpu, OpCodeId_LDL_W_7, 0x07e1, 0x2378) == 0);
	CHECK((uint32)cpu->reg.r[4] == word(addr));
}

static void store(TargetCoreType *cpu, uint32 addr, bool success)
{
	uint32 before = word(addr);
	uint32 data = 0x12345678;
	cpu->reg.r[1] = addr;
	cpu->reg.r[4] = data;
	CHECK(step(cpu, OpCodeId_STC_W_7, 0x07e1, 0x237a) == 0);
	CHECK(cpu->reg.r[4] == success);
	CHECK(word(addr) == (success ? data : before));
}

static void byte_store(TargetCoreType *cpu, uint32 addr)
{
	cpu->reg.r[1] = addr;
	cpu->reg.r[4] = 0x55;
	CHECK(step(cpu, OpCodeId_ST_B_7, 0x2741, 0) == 0);
	CHECK(ram[addr] == 0x55);
}

static void links(TargetCoreType *a, TargetCoreType *b)
{
	load(a, 0x804);
	store(a, 0x804, TRUE);
	store(a, 0x804, FALSE);

	load(a, 0x804);
	store(a, 0x808, FALSE);
	store(a, 0x804, FALSE);

	load(a, 0x804);
	load(a, 0x820);
	store(a, 0x804, FALSE);
	store(a, 0x820, FALSE);
	load(a, 0x804);
	load(a, 0x820);
	store(a, 0x820, TRUE);

	load(a, 0x804);
	byte_store(a, 0x820);
	byte_store(a, 0x7ff);
	store(a, 0x804, TRUE);
	load(a, 0x804);
	byte_store(a, 0x81f);
	store(a, 0x804, FALSE);

	load(a, 0x804);
	load(b, 0x820);
	byte_store(b, 0x800);
	store(a, 0x804, FALSE);
	store(b, 0x820, TRUE);

	load(a, 0x804);
	load(b, 0x810);
	store(b, 0x810, TRUE);
	store(a, 0x804, FALSE);

	load(a, 0x804);
	load(b, 0x804);
	CHECK(step(a, OpCodeId_CLL_10, 0xffff, 0xf160) == 0);
	store(a, 0x804, FALSE);
	store(b, 0x804, TRUE);

	load(a, 0x804);
	CHECK(step(a, OpCodeId_TRAP_10, 0x07e0, 0x0100) == 0);
	store(a, 0x804, FALSE);
	load(a, 0x804);
	CHECK(step(a, OpCodeId_EIRET_10, 0x07e0, 0x0148) == 0);
	store(a, 0x804, FALSE);

	DeviceClockType clock = {0};
	clock.target_device = &virtual_cpu.target_state.device;
	clock.target_device->core_count = virtual_cpu.core_id_num;
	load(a, 0x804);
	load(b, 0x820);
	CHECK(intc_raise_exception(a->core_id, ExceptionId_PIE) == 0);
	device_supply_clock_intc(&clock);
	store(a, 0x804, FALSE);
	store(b, 0x820, TRUE);

	load(a, 0x804);
	CHECK(step(a, OpCodeId_FERET_10, 0x07e0, 0x014a) == 0);
	store(a, 0x804, FALSE);
	load(a, 0x804);
	cpu_reset(a->core_id);
	store(a, 0x804, FALSE);
}

static void other_writes(TargetCoreType *cpu)
{
	load(cpu, 0x804);
	cpu->reg.r[1] = 0x808;
	cpu->reg.r[2] = 1;
	cpu->reg.r[3] = 2;
	CHECK(step(cpu, OpCodeId_CAXI_11, 0x17e1, 0x18ee) == 0);
	CHECK(word(0x808) == 0 && cpu->reg.r[3] == 0);
	store(cpu, 0x804, FALSE);

	load(cpu, 0x804);
	cpu->reg.r[1] = 0x808;
	CHECK(step(cpu, OpCodeId_SET1_8, 0x07c1, 0) == 0);
	CHECK(ram[0x808] == 1);
	store(cpu, 0x804, FALSE);

	load(cpu, 0x804);
	cpu->reg.r[3] = 0x823;
	cpu->reg.r[20] = 0x1234;
	CHECK(step(cpu, OpCodeId_PREPARE_13, 0x0780, 0x0821) == 0);
	CHECK(word(0x81c) == 0x1234 && cpu->reg.r[3] == 0x81b);
	store(cpu, 0x804, FALSE);

	load(cpu, 0x804);
	cpu->reg.r[3] = 0x821;
	cpu->reg.r[4] = 0x5678;
	CHECK(step(cpu, OpCodeId_PUSHSP_11, 0x47e4, 0x2160) == 0);
	CHECK(word(0x81c) == 0x5678 && cpu->reg.r[3] == 0x81d);
	store(cpu, 0x804, FALSE);

	load(cpu, 0x804);
	cpu->reg.r[1] = 0x7fc;
	cpu->reg.r[5] = 0x9abc;
	CHECK(step(cpu, OpCodeId_ST_DW_14, 0x07a1, 0x200f) == 0);
	CHECK(word(0x800) == 0x9abc);
	store(cpu, 0x804, FALSE);

	load(cpu, 0x804);
	cpu->reg.r[30] = 0x810;
	CHECK(step(cpu, OpCodeId_SST_W_4, 0x2501, 0) == 0);
	store(cpu, 0x804, FALSE);
}

static void stack_failures(TargetCoreType *cpu)
{
	cpu->reg.r[3] = 0x805;
	CHECK(step(cpu, OpCodeId_POPSP_11, 0x67e3, 0x2160) == 0);
	CHECK(cpu->reg.r[3] == 0x80d && (uint32)cpu->reg.r[4] == word(0x804));

	/* The first access succeeds and the next falls outside RAM. */
	cpu->reg.r[3] = 5;
	CHECK(step(cpu, OpCodeId_PREPARE_13, 0x0780, 0x0821) < 0);
	CHECK(cpu->reg.r[3] == 5);
	CHECK(step(cpu, OpCodeId_PUSHSP_11, 0x47e4, 0x3960) < 0);
	CHECK(cpu->reg.r[3] == 5);

	cpu->reg.r[3] = RAM_SIZE - 1;
	CHECK(step(cpu, OpCodeId_DISPOSE_13, 0x0640, 0x0820) < 0);
	CHECK(cpu->reg.r[3] == RAM_SIZE - 1);
	CHECK(step(cpu, OpCodeId_POPSP_11, 0x67e3, 0x2160) < 0);
	CHECK(cpu->reg.r[3] == RAM_SIZE - 1);
}

int main(void)
{
	ram = init_insn_machine();
	CHECK(ram);
	TargetCoreType *a = &virtual_cpu.cores[0].core;
	TargetCoreType *b = &virtual_cpu.cores[1].core;
	a->reg.pc = 0x100;
	b->reg.pc = 0x200;
	links(a, b);
	other_writes(a);
	stack_failures(a);
	CHECK(virtual_cpu.target_state.link_count == 0);
	device_destroy_intc(&virtual_cpu.target_state.device.intc);
	return 0;
}
