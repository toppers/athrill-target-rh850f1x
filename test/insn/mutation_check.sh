#!/bin/sh
#  *  TOPPERS athrill
#  *     Athrill is a CPU emulator. Athrill was developed to easily
#  *     execute and debug embedded programs on virtual microcomputer.
#  *
#  *  Copyright (C) 2019 by Center for Embedded Computing Systems
#  *                          Graduate School of Informatics, Nagoya Univ., JAPAN
#  *  Copyright (C) 2019 by ESM, Inc.
#  *
#  *
#  *  上記著作権者は，以下の(1)〜(4)の条件を満たす場合に限り，本ソフトウェ
#  *  ア（本ソフトウェアを改変したものを含む．以下同じ）を使用・複製・改
#  *  変・再配布（以下，利用と呼ぶ）することを無償で許諾する．
#  *  (1) 本ソフトウェアをソースコードの形で利用する場合には，上記の著作
#  *      権表示，この利用条件および下記の無保証規定が，そのままの形でソー
#  *      スコード中に含まれていること．
#  *  (2) 本ソフトウェアを，ライブラリ形式など，他のソフトウェア開発に使
#  *      用できる形で再配布する場合には，再配布に伴うドキュメント（利用
#  *      者マニュアルなど）に，上記の著作権表示，この利用条件および下記
#  *      の無保証規定を掲載すること．
#  *  (3) 本ソフトウェアを，機器に組み込むなど，他のソフトウェア開発に使
#  *      用できない形で再配布する場合には，次のいずれかの条件を満たすこ
#  *      と．
#  *    (a) 再配布に伴うドキュメント（利用者マニュアルなど）に，上記の著
#  *        作権表示，この利用条件および下記の無保証規定を掲載すること．
#  *    (b) 再配布の形態を，別に定める方法によって，TOPPERSプロジェクトに
#  *        報告すること．
#  *  (4) 本ソフトウェアの利用により直接的または間接的に生じるいかなる損
#  *      害からも，上記著作権者およびTOPPERSプロジェクトを免責すること．
#  *      また，本ソフトウェアのユーザまたはエンドユーザからのいかなる理
#  *      由に基づく請求からも，上記著作権者およびTOPPERSプロジェクトを
#  *      免責すること．
#  *
#  *  本ソフトウェアは，無保証で提供されているものである．上記著作権者お
#  *  よびTOPPERSプロジェクトは，本ソフトウェアに関して，特定の使用目的
#  *  に対する適合性も含めて，いかなる保証も行わない．また，本ソフトウェ
#  *  アの利用により直接的または間接的に生じたいかなる損害に関しても，そ
#  *  の責任を負わない．
#  *

set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/../.." && pwd)
core=${ATHRILL_SOURCE_DIR:-"$root/../athrill"}
build=${1:-"$root/../b-insn-mutations"}
mkdir -p "$build"
build=$(CDPATH= cd -- "$build" && pwd)
work=$(mktemp -d "$build/check.XXXXXXXX")
src=$work/source
out=$work/build
mkdir "$src"
cp -R "$root/src" "$root/test" "$root/CMakeLists.txt" "$src"
cmake -S "$src" -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release \
	-DATHRILL_SOURCE_DIR="$core" > "$work/configure.log"

compile() {
	cmake --build "$out" --target rh850-insn -j3 > "$work/build.log" || {
		tail -30 "$work/build.log"
		exit 1
	}
}

run() {
	"$out/rh850-insn" "$src/test/insn/cases.txt" "$src/test/insn/known.txt"
}

detect() {
	compile
	status=0
	run > "$work/$1.log" 2>&1 || status=$?
	if [ "$status" != 1 ] || ! grep -Eq '[1-9][0-9]* unexpected' "$work/$1.log"; then
		echo "Failed to detect $1 (exit $status)"
		exit 1
	fi
	echo "$1 detected"
}

restore() {
	for file in "$root"/src/cpu/cpu_dec/*.c "$root"/src/cpu/cpu_exec/*.c; do
		copy=$src/${file#"$root"/}
		if ! cmp -s "$file" "$copy"; then
			cp "$file" "$copy"
		fi
	done
}

mutate() {
	label=$1
	file=$2
	old=$3
	new=$4
	python3 - "$src/src/cpu/$file.c" "$old" "$new" "${5:-}" <<'PY'
import sys
from pathlib import Path

path = Path(sys.argv[1])
source = path.read_text()
old, new, function = sys.argv[2:]
start, end = 0, len(source)
if function:
	start = source.index("int " + function + "(")
	end = source.index("\n}", start)
body = source[start:end]
if body.count(old) != 1:
	raise SystemExit("Expected exactly one mutation site in " + path.name)
path.write_text(source[:start] + body.replace(old, new) + source[end:])
PY
	detect "$label"
	restore
}

compile
run > "$work/baseline.log"
arith=cpu_exec/op_exec_arithm
logic=cpu_exec/op_exec_logic
special=cpu_exec/op_exec_spec_rh850
fpu=cpu_exec/op_exec_fpu
load=cpu_exec/op_exec_load
bit=cpu_exec/op_exec_bit
mutate issue22 cpu_exec/op_exec_branch '((imm_high << 16U) | disp)' '(disp)'
mutate issue23 "$logic" 'cpu->reg.pc += 4;' '' op_exec_bsw_12
mutate issue24 "$load" 'op_sign_extend(15' 'op_zero_extend(15' op_exec_ldhu
mutate issue25 "$load" 'op_zero_extend(4, disp)' 'op_zero_extend(3, disp)' op_exec_sldbu
mutate issue26 cpu_exec/op_exec_load_rh850 '(addr + 4U)' 'addr' op_exec_ld_dw_14
mutate issue27 "$arith" 'uint32 reg3 = ((cpu->decoded_code->type11.rfu << 1U) | cpu->decoded_code->type11.sub2) << 1U;' 'uint32 reg3 = ((cpu->decoded_code->type11.rfu << 1U) | cpu->decoded_code->type11.sub2);'
mutate issue28-mulu "$arith" 'uint64 reg1_data = (uint32)cpu->reg.r[reg1];' 'uint64 reg1_data = cpu->reg.r[reg1];' op_exec_mulu
mutate issue28-macu "$arith" 'return op_exec_mac_common(cpu, TRUE);' 'return op_exec_mac_common(cpu, FALSE);'
mutate issue29 "$bit" '== schlr_search_bitval[search_bitval][(31 - i)]' '== search_bitval'
mutate issue30-sub "$arith" '-((sint64)reg1_data)' '-reg1_data' op_exec_sub
mutate issue30-subr "$arith" '-((sint64)reg2_data)' '-reg2_data' op_exec_subr
mutate issue30-cmp "$arith" '-((sint64)reg1_data)' '-reg1_data' op_exec_cmp_1
mutate issue30-sbf "$arith" '-((sint64)reg1_data), -((sint64)add_data)' '-reg1_data, -add_data' op_exec_sbf_11
mutate issue30-caxi cpu_exec/op_exec_spec '-(sint64)(sint32)token' '-(sint32)token' op_exec_caxi
mutate issue32 cpu_exec/op_exec_arithm_rh850 '(1U << (i - lsb))' '(1U << i)' op_exec_bins_9
mutate add "$arith" 'result = reg2_data + reg1_data;' 'result = reg2_data - reg1_data;'
mutate subr "$arith" 'result = reg1_data - reg2_data;' 'result = reg2_data - reg1_data;'
mutate xor "$logic" 'result = cpu->reg.r[reg2] ^ cpu->reg.r[reg1];' 'result = cpu->reg.r[reg2] | cpu->reg.r[reg1];'
mutate sign "$arith" 'if (result < 0)' 'if (result > 0)'
mutate shift "$logic" 'result = reg2_data << reg1_data;' 'result = reg2_data >> reg1_data;' op_exec_shl_9
mutate load cpu_exec/op_exec_load 'cpu->reg.r[reg2] = data8;' 'cpu->reg.r[reg2] = (uint8)data8;'
mutate store cpu_exec/op_exec_store_rh850 'addr + 4U' 'addr + 8U'
mutate link cpu_exec/op_exec_branch_rh850 'cpu->reg.r[reg3] = cpu->reg.pc + 4;' 'cpu->reg.r[reg3] = cpu->reg.pc + 2;'
mutate mulh "$arith" 'result = (sint32)tmp1 * (sint32)tmp2;' 'result = (uint16)tmp1 * (sint32)tmp2;'
mutate div "$arith" 'cpu->r[reg3] = dividend % divisor;' 'cpu->r[reg3] = dividend / divisor;'
mutate saturation cpu_exec/op_exec_sat 'result = op_satadd(&cpu->reg, cpu->reg.r[reg2], imm_data);' 'result = cpu->reg.r[reg2] + imm_data;'
mutate stack "$special" 'sp -= 4U;' 'sp -= 8U;' op_exec_pushsp_11
mutate system "$special" 'cpu->reg.r[reg2] = *sysreg;' 'cpu->reg.r[reg2] = 0;'
mutate return "$special" 'cpu->reg.pc = SYS_REG_FEPC_GET();' 'cpu->reg.pc = SYS_REG_EIPC_GET();' op_exec_feret_10
mutate syscall "$special" '0x8000U + vector,' '0x8000U,' op_exec_syscall_10
mutate float "$fpu" 'SINGLE(addf_s, ADDF_S)' 'SINGLE(addf_s, SUBF_S)'
mutate maximum "$fpu" 'SINGLE(maxf_s, MAXF_S)' 'SINGLE(maxf_s, MINF_S)'
mutate decode cpu_dec/op_parse_private 'optype->code_id = OpCodeId_NOP_1;' 'optype->code_id = OpCodeId_MOV_1;'
compile
run > "$work/restored.log"
echo "All 33 mutations detected"
