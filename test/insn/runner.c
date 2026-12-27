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
#include <stdlib.h>
#include <string.h>
#include "cpu_dec/op_parse.h"
#include "cpu_exec/op_exec.h"
#include "mpu.h"
#include "mpu_ops.h"
#include "cpu.h"
#include "target_mpu_op.h"
#include "intc.h"

#define RAM_SIZE 4096
static uint8 *ram;
static uint8 expected_ram[RAM_SIZE];
#define cpu (virtual_cpu.cores[0].core)
static unsigned exception;
static CpuRegisterType expected;
static FILE *known;
static unsigned failures;
static unsigned differences;

static char *record(char *row, int size, FILE *file)
{
	while (fgets(row, size, file)) {
		if (*row != '#' && *row != '\n') {
			return row;
		}
	}
	return NULL;
}

static char saved[128];
static char *pending;

static void unexpected(const char *what, const char *text)
{
	failures++;
	if (failures <= 10) {
		fprintf(stderr, "%s %s", what, text);
	}
}

static void difference(unsigned line, const char *name, const char *field,
		unsigned index, uint32 want, uint32 got)
{
	char actual[128];
	if (want == got) {
		return;
	}
	snprintf(actual, sizeof(actual), "%u %s %s%u %08x %08x\n",
			line, name, field, index, want, got);
	differences++;
	if (!known) {
		printf("%s", actual);
		return;
	}
	if (pending && !strcmp(saved, actual)) {
		pending = record(saved, sizeof(saved), known);
		return;
	}
	unexpected("new", actual);
}

/* The known differences are in the order of the cases. One that a case before line did not show is gone. */
static void gone(unsigned line)
{
	while (pending && strtoul(saved, NULL, 10) < line) {
		unexpected("gone", saved);
		pending = record(saved, sizeof(saved), known);
	}
}

/*
 * The interpreter leaves these to the host, and known.txt holds what an Arm host does. An x86 host
 * stops at the divisions and gives other flags or another value for the conversions and 0 / 0.
 * When the interpreter decides them itself, take the form out of here.
 */
static bool host_decides(const char *name)
{
#if defined(__i386__) || defined(__x86_64__) || defined(_M_X64)
	static const char *const conversions[] = {
		"CVTF_SUW_F", "CVTF_SW_F", "FLOORF_SUL_F", "TRNCF_SUL_F", "TRNCF_SUW_F", "TRNCF_SW_F"
	};
	for (unsigned i = 0; i < sizeof(conversions) / sizeof(conversions[0]); i++) {
		if (!strcmp(name, conversions[i])) {
			return TRUE;
		}
	}
	uint32 divisor = cpu.reg.r[1];
	if (!strcmp(name, "DIVF_S_F")) {
		return !divisor && !cpu.reg.r[2];
	}
	bool overflow = cpu.reg.r[2] == 0x80000000U;
	if (!strncmp(name, "DIVH", 4)) {
		return divisor && (!(uint16)divisor || (name[4] != 'U' && (uint16)divisor == 0xffffU && overflow));
	}
	return (!strcmp(name, "DIV_11") || !strcmp(name, "DIVQ_11")) && divisor == 0xffffffffU && overflow;
#else
	return FALSE;
#endif
}

static void assign(char *list, CpuRegisterType *reg, uint8 *memory)
{
	while (*list != '-') {
		char kind = *list++;
		char *end;
		unsigned index = strtoul(list, &end, 10);
		if (*end != '=') {
			exit(2);
		}
		uint32 value = strtoul(end + 1, &end, 16);
		if (kind == 'q' && index < CPU_GREG_NUM) {
			uint32 bits = cpu.reg.r[index];
			reg->r[index] = (bits & 0x7fc00000) == 0x7fc00000 ? bits : value;
		} else if (kind == 'e') {
			exception = value;
		} else if (kind == 'x' && index < CPU_GREG_NUM) {
			reg->r[index] = cpu.reg.r[index];
		} else if (kind == 'r' && index < CPU_GREG_NUM) {
			reg->r[index] = value;
		} else if (kind == 's' && index < SYS_GRP_NUM * SYS_REG_NUM) {
			reg->sys.grp[index / SYS_REG_NUM][0].r[index % SYS_REG_NUM] = value;
		} else if (kind == 'm' && index + 4 <= RAM_SIZE) {
			memcpy(memory + index, &value, 4);
		} else {
			exit(2);
		}
		if (*end != ',') {
			break;
		}
		list = end + 1;
	}
}

static void compare(unsigned line, const char *name, uint32 mask)
{
	difference(line, name, "halt", 0, !exception && !strcmp(name, "HALT_10"), cpu.is_halt);
	difference(line, name, "pc", 0, expected.pc, cpu.reg.pc);
	for (unsigned i = 0; i < CPU_GREG_NUM; i++) {
		difference(line, name, "r", i, expected.r[i], cpu.reg.r[i]);
	}
	for (unsigned g = 0; g < SYS_GRP_NUM; g++) {
		for (unsigned i = 0; i < SYS_REG_NUM; i++) {
			uint32 want = expected.sys.grp[g][0].r[i];
			uint32 got = cpu.reg.sys.grp[g][0].r[i];
			if (!g && i == SYS_REG_PSW) {
				want &= mask;
				got &= mask;
			}
			difference(line, name, "s", g * SYS_REG_NUM + i, want, got);
		}
	}
	if (memcmp(expected_ram, ram, RAM_SIZE)) {
		for (unsigned i = 0; i < RAM_SIZE; i++) {
			difference(line, name, "m", i, expected_ram[i], ram[i]);
		}
	}
}

static void skip(unsigned line)
{
	while (pending && strtoul(saved, NULL, 10) == line) {
		pending = record(saved, sizeof(saved), known);
	}
}

static void run(unsigned line, char *row)
{
	char name[40], input[512], output[512], bytes[20];
	unsigned id, pc, next, mask;
	uint16 code[4] = {0};
	OpDecodedCodeType decoded = {0};
	OperationCodeType op = {0};
	if (sscanf(row, "%39s %u %19s %x %x %x %511s %511s",
			name, &id, bytes, &pc, &next, &mask, input, output) != 8) {
		exit(2);
	}
	for (unsigned i = 0; bytes[i]; i += 2) {
		unsigned byte;
		if (!bytes[i + 1] || i >= sizeof(code) * 2 || sscanf(bytes + i, "%2x", &byte) != 1) {
			exit(2);
		}
		((uint8 *)code)[i / 2] = byte;
	}
	TargetMpuType mpu = cpu.mpu;
	memset(&cpu, 0, sizeof(cpu));
	cpu.mpu = mpu;
	exception = 0;
	memset(ram, 0, RAM_SIZE);
	if ((pc & 1) || pc > RAM_SIZE - sizeof(code)) {
		exit(2);
	}
	memcpy(ram + pc, code, sizeof(code));
	cpu.current_code = (uint16 *)(ram + pc);
	cpu.decoded_code = &decoded;
	cpu.reg.pc = pc;
	assign(input, &cpu.reg, ram);
	if (host_decides(name)) {
		skip(line);
		return;
	}
	expected = cpu.reg;
	expected.pc = next;
	memcpy(expected_ram, ram, RAM_SIZE);

	int result = op_parse(cpu.current_code, &decoded, &op);
	unsigned actual = result ? OpCodeId_Num : op.code_id;
	difference(line, name, "id", 0, id, actual);
	if (actual != id) {
		return;
	}
	if (actual >= OpCodeId_Num) {
		if (strcmp(name, "reserved")) {
			difference(line, name, "exec", 0, 0, 1);
		}
		return;
	}
	const char *format = strrchr(name, '_') + 1;
	unsigned expected_format = *format == 'F' ? OP_CODE_FORMAT_F : strtoul(format, NULL, 10) - 1;
	difference(line, name, "format", 0, expected_format, op.format_id);
	if (!op_exec_table[id].exec) {
		difference(line, name, "exec", 0, 0, 1);
		return;
	}
	if (cpu.reg.sys.grp[5][0].r[0]) {
		target_mpu_set_config(&cpu);
	}
	result = op_exec_table[id].exec(&cpu);
	unsigned raised = 0;
	if (cpu.current_code_exception.is_code_exception) {
		switch (cpu.current_code_exception.exception_type) {
		case ExceptionId_FPP:
			raised = 0x71;
			break;
		case ExceptionId_PIE:
			raised = 0xa0;
			break;
		case ExceptionId_MAE:
			raised = 0xc0;
			break;
		case ExceptionId_UCPOP:
			raised = 0x80;
			break;
		default:
			raised = 1;
		}
	}
	if (cpu.mpu.excption_error_info.is_error_occurred) {
		raised = 0x91;
	}
	if (raised) {
		result = 0;
	}
	difference(line, name, "status", 0, 0, result);
	if (!result) {
		cpu.reg.r[0] = 0;
		assign(output, &expected, expected_ram);
		difference(line, name, "exception", 0, exception, raised);
		compare(line, name, mask);
	}
	if (cpu.reg.sys.grp[5][0].r[0]) {
		memset(&cpu.reg.sys, 0, sizeof(cpu.reg.sys));
		target_mpu_set_config(&cpu);
		cpu.mpu.excption_error_info.is_error_occurred = FALSE;
	}
}

int main(int argc, char **argv)
{
	char row[1200];
	unsigned count = 0;
	if (argc != 2 && argc != 3) {
		fprintf(stderr, "Usage: rh850-insn cases.txt [known.txt]\nWithout known.txt it prints every difference, in the form of that file.\n");
		return 2;
	}
	FILE *cases = fopen(argv[1], "r");
	known = argc == 3 ? fopen(argv[2], "r") : NULL;
	if (!cases || (argc == 3 && !known)) {
		return 2;
	}
	pending = known ? record(saved, sizeof(saved), known) : NULL;
	rh850_core_mpu_init(&cpu);
	/* EIRET and FERET look for a running exception. There is none. */
	virtual_cpu.target_state.device.intc.control = calloc(CPU_CONFIG_CORE_NUM, sizeof(ExceptionControllerType));
	if (!virtual_cpu.target_state.device.intc.control) {
		return 2;
	}
	ram = mpu_address_set_rom_ram(MpuAddressGetType_RAM, 0, RAM_SIZE, NULL);
	if (!ram) {
		return 2;
	}
	while (record(row, sizeof(row), cases)) {
		gone(++count);
		run(count, row);
	}
	gone(count + 1U);
	if (pending || ferror(cases) || (known && ferror(known))) {
		fprintf(stderr, "Read error\n");
		failures++;
	}
	fprintf(known ? stdout : stderr, "%u cases, %u differences, %u unexpected\n", count, differences, failures);
	return failures || !count;
}
