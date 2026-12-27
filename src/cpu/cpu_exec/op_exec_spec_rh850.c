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

#include "target_mpu_op.h"

#define PSW_FLAGS_MASK		0x0000001FU

static bool is_fp_register(uint32 regid, uint32 selid)
{
	return selid == SYS_GRP_CPU && regid >= SYS_REG_FPSR && regid <= SYS_REG_FPEC;
}

static bool sys_reg_access_has_permission(TargetCoreType *cpu, uint32 regid, uint32 selid)
{

	/* PSW and the three user-accessible FPSR views */
	if (selid == SYS_GRP_CPU && regid >= SYS_REG_FPST && regid <= SYS_REG_FPCFG) {
		return TRUE;
	}
	if (((selid == SYS_GRP_CPU) && (regid == SYS_REG_PSW))) {
		return TRUE;
	}
	else {
		/* SV Mode check */
		if (CPU_ISSET_UM(&(cpu->reg))) {
			return FALSE;
		}
		else {
			return TRUE;
		}
	}
}

static int get_sysreg2(CpuRegisterType *cpu, uint32 regid, uint32 selid, uint32 **regp)
{
	if (regid >= CPU_GREG_NUM) {
		return -1;
	}

	*regp = cpu_get_sysreg2(&cpu->sys, selid, regid);

	return 0;
}

/*
 * Format9
 */
int op_exec_ldsr(TargetCoreType *cpu)
{
	int ret;
	uint32 *sysreg;
	uint32 regid = cpu->decoded_code->type9.reg2;
	uint32 reg2 = cpu->decoded_code->type9.gen;
	uint32 selid = cpu->decoded_code->type9.rfu2;
	uint32 data;

	if (reg2 >= CPU_GREG_NUM) {
		printf("ERROR: ldsr reg=%d regID=%d\n", reg2, regid);
		return -1;
	}
	if (regid >= CPU_GREG_NUM) {
		printf("ERROR: ldsr reg=%d regID=%d\n", reg2, regid);
		return -1;
	}

	if (is_fp_register(regid, selid) && !fpu_check_cu0(cpu)) return -1;
	/* PIE check */
	if (!sys_reg_access_has_permission(cpu, regid, selid)) {
		return op_raise_pie(cpu);
	}

	ret = get_sysreg2(&cpu->reg, regid, selid, &sysreg);
	if (ret < 0) {
		printf("ERROR: ldsr reg=%d regID=%d\n", reg2, regid);
		return -1;
	}

	if (selid == SYS_GRP_CPU && regid == SYS_REG_FPEC) {
		if (*sysreg && !(cpu->reg.r[reg2] & 1)) {
			*sysreg = 0;
			intc_cancel_fpi(cpu->core_id);
		}
	}
	else if ((selid == SYS_GRP_2) && (regid == SYS_REG_ISPR)) {
		if (CPU_ISSET_INTCFG_ISPC(cpu)) {
			*sysreg = cpu->reg.r[reg2];
		}
	}
	else if ((selid == SYS_GRP_CPU) && (regid == SYS_REG_PSW)) {
		if (CPU_ISSET_UM(&(cpu->reg))){
			*sysreg = (*sysreg & ~PSW_FLAGS_MASK) | (cpu->reg.r[reg2] & PSW_FLAGS_MASK);
		}
		else {
			*sysreg = cpu->reg.r[reg2];
		}
	}
	else if (selid == SYS_GRP_1 && regid == SYS_REG_MCTL) {
		*sysreg = CPU_MCTL_FIXED | (cpu->reg.r[reg2] & (CPU_MCTL_MA | CPU_MCTL_UIC));
	}
	else if (((selid == SYS_GRP_5) && (regid == SYS_REG_MCC))) {
		target_mpu_check(cpu);
	}
	else if (((selid == SYS_GRP_5) || (selid == SYS_GRP_6) || (selid == SYS_GRP_7))) {
		data = cpu->reg.r[reg2];
		target_mpu_hook_access(cpu, &data, MPU_TARGET_ACCESS_WRITE, selid, regid);
		*sysreg = data;
		target_mpu_set_config(cpu);
	}
	else {
		*sysreg = cpu->reg.r[reg2];
	}
	fpu_sync_sysreg(cpu, regid, selid);

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: LDSR r%d(0x%x) regID(%d) selID(%d):0x%x\n",
		cpu->reg.pc, reg2, cpu->reg.r[reg2], regid, selid, *sysreg));

	cpu->reg.pc += 4;

	return 0;
}

int op_exec_stsr(TargetCoreType *cpu)
{
	int ret;
	uint32 *sysreg;
	uint32 regid = cpu->decoded_code->type9.gen;
	uint32 reg2 = cpu->decoded_code->type9.reg2;
	uint32 selid = cpu->decoded_code->type9.rfu2;

	if (reg2 >= CPU_GREG_NUM) {
		return -1;
	}
	if (regid >= CPU_SYSREG_NUM) {
		return -1;
	}

	if (is_fp_register(regid, selid) && !fpu_check_cu0(cpu)) return -1;
	/* PIE check */
	if (!sys_reg_access_has_permission(cpu, regid, selid)) {
		return op_raise_pie(cpu);
	}

	ret = get_sysreg2(&cpu->reg, regid, selid, &sysreg);
	if (ret < 0) {
		return -1;
	}
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: STSR regID(%d) selID(%d) r%d(0x%x):0x%x\n",
		cpu->reg.pc, regid, selid, reg2, cpu->reg.r[reg2], *sysreg));

	cpu->reg.r[reg2] = *sysreg;

	cpu->reg.pc += 4;
	return 0;
}

/*
 * Format10
 */


int op_exec_diei(TargetCoreType *cpu)
{
	if (CPU_ISSET_UM(&cpu->reg) && !(CPU_MCTL(cpu) & CPU_MCTL_UIC)) {
		return op_raise_pie(cpu);
	}

	if (cpu->decoded_code->type10.gen1 == 0x04) {
		/* EI */
		CPU_CLR_ID(&cpu->reg);
		DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: EI\n", cpu->reg.pc));
	}
	else {
		/* DI */
		CPU_SET_ID(&cpu->reg);
		DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: DI\n", cpu->reg.pc));

	}
	cpu->reg.pc += 4;

	return 0;
}

int op_exec_nop(TargetCoreType *cpu)
{
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: NOP\n", cpu->reg.pc));

	cpu->reg.pc += 2;

	return 0;
}
int op_exec_reti(TargetCoreType *cpu)
{
	if (CPU_ISSET_NP(&cpu->reg)) {
		DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: RETI:0x%x\n", cpu->reg.pc, sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FEPC]));
		intc_clr_fe(cpu->core_id);
		cpu->reg.pc = SYS_REG_FEPC_GET();
		sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FEPSW];
	}
	else {
		DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: RETI:0x%x\n", cpu->reg.pc, sys_get_cpu_base(&cpu->reg)->r[SYS_REG_EIPC]));
		//printf("0x%x: RETI:0x%x\n", cpu->cpu.pc, cpu->cpu.eipc);
		//fflush(stdout);
		intc_clr_ei(cpu->core_id);
		cpu->reg.pc = SYS_REG_EIPC_GET();
		sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_EIPSW];
	}
	return 0;
}

int op_exec_feret_10(TargetCoreType *cpu)
{
	if (CPU_ISSET_UM(&cpu->reg)) {
		return op_raise_pie(cpu);
	}
	cpu_clear_link(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: FERET:0x%x\n", cpu->reg.pc, sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FEPC]));
	intc_clr_fe(cpu->core_id);
	cpu->reg.pc = SYS_REG_FEPC_GET();
	sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_FEPSW];
	return 0;
}
int op_exec_eiret_10(TargetCoreType *cpu)
{
	if (CPU_ISSET_UM(&cpu->reg)) {
		return op_raise_pie(cpu);
	}
	cpu_clear_link(cpu);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: EIRET:0x%x\n", cpu->reg.pc, sys_get_cpu_base(&cpu->reg)->r[SYS_REG_EIPC]));
	intc_clr_ei(cpu->core_id);
	cpu->reg.pc = SYS_REG_EIPC_GET();
	sys_get_cpu_base(&cpu->reg)->r[SYS_REG_PSW] = sys_get_cpu_base(&cpu->reg)->r[SYS_REG_EIPSW];
	return 0;
}


int op_exec_callt_2(TargetCoreType *cpu)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	uint32 base = regs[SYS_REG_CTBP];
	/* Format 2 puts the sixth immediate bit in the low bit of the opcode. */
	uint32 imm = cpu->decoded_code->type2.imm | ((cpu->decoded_code->type2.opcode & 1U) << 5U);
	uint16 offset = 0;
	if (op_load16(cpu, base + 2U * imm, &offset) != STD_E_OK) {
		return -1;
	}
	regs[SYS_REG_CTPC] = cpu->reg.pc + 2U;
	regs[SYS_REG_CTPSW] = regs[SYS_REG_PSW] & PSW_FLAGS_MASK;
	cpu->reg.pc = base + offset;
	return 0;
}

int op_exec_ctret_10(TargetCoreType *cpu)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	cpu->reg.pc = regs[SYS_REG_CTPC];
	regs[SYS_REG_PSW] = (regs[SYS_REG_PSW] & ~PSW_FLAGS_MASK) | (regs[SYS_REG_CTPSW] & PSW_FLAGS_MASK);
	return 0;
}

static uint32 exception_base(TargetCoreType *cpu)
{
	return CPU_ISSET_EBV(&cpu->reg) ? CPU_EBASE_ADDR(cpu) : CPU_RBASE_ADDR(cpu);
}

static int enter_exception(TargetCoreType *cpu, bool fe, uint32 return_pc, uint32 cause, uint32 target)
{
	uint32 *regs = sys_get_cpu_base(&cpu->reg)->r;
	regs[fe ? SYS_REG_FEPC : SYS_REG_EIPC] = return_pc;
	regs[fe ? SYS_REG_FEPSW : SYS_REG_EIPSW] = regs[SYS_REG_PSW];
	regs[fe ? SYS_REG_FEIC : SYS_REG_EIIC] = cause;
	CPU_CLR_UM(&cpu->reg);
	CPU_SET_EP(&cpu->reg);
	CPU_SET_ID(&cpu->reg);
	if (fe) {
		CPU_SET_NP(&cpu->reg);
	}
	cpu_clear_link(cpu);
	cpu->reg.pc = target;
	return 0;
}

int op_exec_trap(TargetCoreType *cpu)
{
	uint32 vector = cpu->decoded_code->type10.gen2;
	uint32 target = exception_base(cpu) + (vector < 16U ? 0x40U : 0x50U);
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: TRAP vector(0x%x):0x%x\n", cpu->reg.pc, vector, target));
	return enter_exception(cpu, FALSE, cpu->reg.pc + 4U, 0x40U + vector, target);
}

int op_exec_fetrap_1(TargetCoreType *cpu)
{
	uint32 vector = cpu->decoded_code->type1.reg2;
	uint32 target = exception_base(cpu) + 0x30U;
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: FETRAP vector(0x%x):0x%x\n", cpu->reg.pc, vector, target));
	return enter_exception(cpu, TRUE, cpu->reg.pc + 2U, 0x30U + vector, target);
}

int op_exec_rie_1(TargetCoreType *cpu)
{
	return enter_exception(cpu, TRUE, cpu->reg.pc, 0x60U, exception_base(cpu) + 0x60U);
}

int op_exec_syscall_10(TargetCoreType *cpu)
{
	uint32 base = *cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_1, SYS_REG_SCBP);
	uint32 size = *cpu_get_sysreg2(&cpu->reg.sys, SYS_GRP_1, SYS_REG_SCCFG) & 0xffU;
	/* OpDecode10 puts instruction bits 31..27 in rfu2. */
	uint32 vector = ((cpu->decoded_code->type10.rfu2 & 7U) << 5U) | cpu->decoded_code->type10.gen2;
	uint32 addr = base + (vector <= size ? 4U * vector : 0U);
	uint32 offset = 0;

	/* The bus consults the core's MPU. Only this read uses supervisor rights. */
	cpu->mpu.supervisor_table_read = TRUE;
	Std_ReturnType err = op_load32(cpu, addr, &offset);
	cpu->mpu.supervisor_table_read = FALSE;
	if (err != STD_E_OK) {
		return -1;
	}
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SYSCALL vector8=%u addr=0x%x:0x%x\n",
		cpu->reg.pc, vector, addr, base + offset));
	return enter_exception(cpu, FALSE, cpu->reg.pc + 4U, 0x8000U + vector, base + offset);
}

/*
 * Format13
 */
int op_exec_prepare(TargetCoreType *cpu)
{
	uint16 subop = cpu->decoded_code->type13.gen & 0x0007;
	uint16 ff = cpu->decoded_code->type13.gen >> 3U;
	uint32 sp = cpu->reg.r[CPU_REG_SP];
	uint32 imm = cpu->decoded_code->type13.imm << 2U;

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: PREPARE sp=0x%x ", cpu->reg.pc, sp));
	for (uint16 i = 20; i < 32; i++) {
		if (cpu->decoded_code->type13.list[i] == 0) {
			continue;
		}
		sp -= 4U;
		uint32 addr = sp & ~3U;
		if (!target_mpu_has_permission(cpu, MPU_TARGET_ACCESS_WRITE, addr, 4U) ||
			op_store(cpu, addr, 4U, cpu->reg.r[i]) != STD_E_OK) {
			return -1;
		}
		cpu->real_elaps += 1U;
	}
	sp -= imm;

	uint32 length = 4U;
	if (subop != 1U) {
		uint32 ep = sp;
		if (ff != 0U) {
			/* The immediate is code: reading it needs no permission for data. */
			uint8 *code;
			uint16 immediate[2];
			if (bus_get_pointer(cpu->core_id, cpu->reg.pc + 4U, &code) != STD_E_OK) {
				return -1;
			}
			memcpy(immediate, code, ff == 3U ? sizeof(immediate) : sizeof(immediate[0]));
			length = 6U;
			if (ff == 1U) {
				ep = (sint16)immediate[0];
			}
			else if (ff == 2U) {
				ep = (uint32)immediate[0] << 16U;
			}
			else {
				ep = ((uint32)immediate[1] << 16U) | immediate[0];
				length = 8U;
			}
		}
		cpu->reg.r[CPU_REG_EP] = ep;
	}
	cpu->reg.r[CPU_REG_SP] = sp;
	cpu->reg.pc += length;
	return 0;
}

int op_exec_dispose(TargetCoreType *cpu)
{
	uint16 reg1 = cpu->decoded_code->type13.gen;
	uint32 imm = cpu->decoded_code->type13.imm << 2U;
	uint32 sp = (uint32)cpu->reg.r[CPU_REG_SP] + imm;
	cpu->real_elaps = 0U;

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: DISPOSE imm=0x%x sp=0x%x ", cpu->reg.pc, imm, sp));
	for (int i = 31; i >= 20; i--) {
		if (cpu->decoded_code->type13.list[i] == 0) {
			continue;
		}
		uint32 addr = sp & ~3U;
		uint32 word = 0;
		if (!target_mpu_has_permission(cpu, MPU_TARGET_ACCESS_READ, addr, 4U) ||
			bus_get_data32(cpu->core_id, addr, &word) != STD_E_OK) {
			return -1;
		}
		cpu->reg.r[i] = word;
		sp += 4U;
		cpu->real_elaps += 1U;
	}

	cpu->reg.r[CPU_REG_SP] = sp;
	if (reg1 != 0U) {
		cpu->real_elaps += 6U;
		cpu->reg.pc = cpu->reg.r[reg1] & ~1U;
	}
	else {
		cpu->real_elaps += 2U;
		cpu->reg.pc += 4;
	}
	return 0;
}

int op_exec_pushsp_11(TargetCoreType *cpu)
{
	uint16 rh = cpu->decoded_code->type11.reg1;
	uint16 rt = cpu->decoded_code->type11.reg3;
	uint32 sp = cpu->reg.r[CPU_REG_SP];

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: PUSHSP rh=%u rt=%u sp=0x%x ", cpu->reg.pc, rh, rt, sp));
	for (uint16 cur = rh; cur <= rt; cur++) {
		sp -= 4U;
		if (op_store(cpu, sp & ~3U, 4U, cpu->reg.r[cur]) != STD_E_OK) {
			return -1;
		}
		cpu->real_elaps += 1U;
	}
	cpu->reg.r[CPU_REG_SP] = sp;
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_popsp_11(TargetCoreType *cpu)
{
	uint16 rh = cpu->decoded_code->type11.reg1;
	uint16 rt = cpu->decoded_code->type11.reg3;
	uint32 sp = cpu->reg.r[CPU_REG_SP];

	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: POPSP rh=%u rt=%u sp=0x%x ", cpu->reg.pc, rh, rt, sp));
	for (int cur = rt; cur >= rh; cur--) {
		uint32 word = 0;
		if (bus_get_data32(cpu->core_id, sp & ~3U, &word) != STD_E_OK) {
			return -1;
		}
		if (cur != CPU_REG_SP) {
			cpu->reg.r[cur] = word;
		}
		sp += 4U;
		cpu->real_elaps += 1U;
	}
	cpu->reg.r[CPU_REG_SP] = sp;
	cpu->reg.pc += 4;
	return 0;
}

int op_exec_synce_1(TargetCoreType *cpu)
{
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SYNCE\n", cpu->reg.pc));
	cpu->reg.pc += 2;
	return 0;
}
int op_exec_synci_1(TargetCoreType *cpu)
{
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SYNCI\n", cpu->reg.pc));
	cpu->reg.pc += 2;
	return 0;
}
int op_exec_syncm_1(TargetCoreType *cpu)
{
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SYNCM\n", cpu->reg.pc));
	cpu->reg.pc += 2;
	return 0;
}
int op_exec_syncp_1(TargetCoreType *cpu)
{
	DBG_PRINT((DBG_EXEC_OP_BUF(), DBG_EXEC_OP_BUF_LEN(), "0x%x: SYNCP\n", cpu->reg.pc));
	cpu->reg.pc += 2;
	return 0;
}
