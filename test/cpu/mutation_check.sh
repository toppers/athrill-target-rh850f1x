#!/bin/sh
# /*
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
#  *  $Id$
#  */
set -eu
exec python3 - "$0" <<'PY'
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

root = Path(sys.argv[1]).resolve().parents[2]
jit = "src/cpu/jit/rh850_jit.c"
batch = "src/cpu/config/cpu_config.c"
faults = [
    (batch, "batch clock", "(*clock)++;", "(*clock) += 2;"),
    (batch, "batch limit", "n < max_clocks", "n + 1 < max_clocks"),
    (batch, "device stop", "(*devices_need_tick == FALSE)", "(err == STD_E_OK)"),
    ("src/cpu/cpu_exec/op_exec_fpu.c", "FPI stop", "devices_need_tick[cpu->core_id] = TRUE", "devices_need_tick[cpu->core_id] = FALSE"),
    (batch, "interrupt stop", "|| may_accept_interrupt(", "|| !may_accept_interrupt("),
    (batch, "error stop", "(err != STD_E_OK) ||", ""),
    (batch, "JIT stop", "if (!go_on) *devices_need_tick = TRUE;", ""),
    (batch, "batch count", "*executed = n;", "*executed = n + 1;"),
    (jit, "JIT budget", "ATHRILL_JIT_LTU, CTX(limit), imm(n)", "ATHRILL_JIT_LTU, CTX(limit), imm(n > 1 ? n - 1 : n)"),
    (jit, "linked budget", "CTX(limit), CTX(limit), imm(n)", "CTX(limit), CTX(limit), imm(n > 1 ? n - 1 : n)"),
    (jit, "block count", "athrill_jit_count(b, count);", "athrill_jit_count(b, 1);"),
    (jit, "short block", "if (ctx.short_block) *try_jit = FALSE;", "if (ctx.short_block) *try_jit = TRUE;"),
    (jit, "device clock", "*ctx->clock = ctx->now;\n    int ret", "*ctx->clock = ctx->now - 1;\n    int ret"),
    (jit, "JIT clock", "CTX(now), CTX(now), imm(count)", "CTX(now), CTX(now), imm(1)"),
    (jit, "elapsed cycles", "CORE(elaps), CORE(elaps), CORE(core.real_elaps)", "CORE(elaps), CORE(elaps), imm(1)"),
    (jit, "zero register", "return index ? reg(index) : CTX(discard);", "return reg(index);"),
    (jit, "prefix cycles", "step->count + 1, step->cycles", "step->count + 1, step->count"),
    (jit, "call PC", "mov(b, PC, imm(step->pc));", "mov(b, PC, imm(step->pc + 2));"),
    (jit, "decoded instruction", "describe(b, last);", "describe(b, last);\n        mov(b, CORE(core.decoded_code), imm(0));"),
    (jit, "last cycles", "imm(op_exec_table[step->op->code_id].clocks)", "imm(1)"),
    (jit, "flags before call", "default:\n            live = ALL_FLAGS;", "default:\n            live = step->op->code_id == OpCodeId_SETF_9 ? 0 : ALL_FLAGS;"),
    (jit, "flags before access", "default:\n            live = ALL_FLAGS;",
     "default:\n            live = step->op->code_id == OpCodeId_LD_W_7 ? 0 : ALL_FLAGS;"),
    (jit, "carry through ANDI", "live &= CPU_PSW_CY;", "live = 0;"),
    (jit, "dead flags ADD result", "if (!cmp) alu(b, ATHRILL_JIT_ADD, dst, a, rhs);", "if (!cmp) mov(b, dst, a);"),
    (jit, "late device clock", "before_call(b, step);\n    mov(b, CTX(width), imm(size));",
     "before_call(b, step);\n    if (step->count > 4) alu(b, ATHRILL_JIT_SUB, CTX(now), CTX(now), imm(1));\n    mov(b, CTX(width), imm(size));"),
    (jit, "late device PC", "mov(b, CTX(width), imm(size));",
     "if (step->count > 4) mov(b, PC, imm(step->pc + 2));\n    mov(b, CTX(width), imm(size));"),
    (jit, "late error cycles", "before_call(b, step);\n    mov(b, CTX(width), imm(size));",
     "before_call(b, step);\n    if (step->count > 4) alu(b, ATHRILL_JIT_ADD, CORE(elaps), CORE(elaps), imm(1));\n    mov(b, CTX(width), imm(size));"),
    (jit, "carry", "cmp ? a : result, cmp ? rhs : a", "cmp ? a : result, cmp ? rhs : result"),
    (jit, "overflow", "bit, bit, imm(29)", "bit, bit, imm(30)"),
    (jit, "shift count", "CTX(scratch), count, imm(31)", "CTX(scratch), count, imm(15)"),
    (jit, "branch condition", "cond < 8 || cond == 13", "cond < 8"),
    (jit, "link register", "destination(d->type5.reg2), imm(pc + 4)", "destination(d->type5.reg2), imm(pc + 2)"),
    (jit, "jump target", "reg(d->type1.reg1), imm(~1U)", "reg(d->type1.reg1), imm(~0U)"),
    (jit, "wide jump target", "PC, value, imm(~1U)", "PC, value, imm(~0U)"),
    (jit, "register JARL target", "reg(d->type11.reg1), imm(~1U)", "reg(d->type11.reg1), imm(~0U)"),
    (jit, "wide immediate", "(uint32)high << 16", "(uint32)high << 15"),
    (jit, "chaining", "athrill_jit_chain_indirect(b, next);", "athrill_jit_exit(b);"),
    (jit, "RAM read", "end, addr, bias, size, FALSE", "end, addr, bias, 1, FALSE"),
    (jit, "RAM write", "reg(data), addr, bias, size);", "reg(data), addr, bias, 1);"),
    (jit, "RAM window", "writable && (uint64)ctx->address", "FALSE && (uint64)ctx->address"),
    (jit, "device exit", "virtual_cpu.target_state.devices_need_tick[core->core_id] || core->is_halt", "core->is_halt"),
    (jit, "access error", "ctx->error = STD_E_EXEC;\n        return -1;\n    }\n\n    ctx->stop",
     "ctx->error = STD_E_OK;\n        return -1;\n    }\n\n    ctx->stop"),
    (batch, "RIE short", "case OpCodeId_RIE_1:", ""),
    (batch, "RIE long", "case OpCodeId_RIE_10:", ""),
    (batch, "first exception cached", "if (core->core.current_code_exception.is_code_exception) {\n\t\treturn -1;",
     "if (core->core.current_code_exception.is_code_exception) {\n"
     "\t\tif (cached_code) cached_code->codes[inx].op_exec = op_exec_table[optype.code_id].exec;\n\t\treturn -1;"),
    (jit, "exception status", "ctx->error = -1;", "ctx->error = STD_E_EXEC;"),
    (jit, "PIE", "if (core->current_code_exception.is_code_exception) {",
     "if (core->current_code_exception.is_code_exception && core->current_code_exception.exception_type != ExceptionId_PIE) {"),
    (jit, "MAE", "if (core->current_code_exception.is_code_exception) {",
     "if (core->current_code_exception.is_code_exception && core->current_code_exception.exception_type != ExceptionId_MAE) {"),
    (jit, "UCPOP", "if (core->current_code_exception.is_code_exception) {",
     "if (core->current_code_exception.is_code_exception && core->current_code_exception.exception_type != ExceptionId_UCPOP) {"),
    (jit, "FPP", "if (core->current_code_exception.is_code_exception) {",
     "if (core->current_code_exception.is_code_exception && core->current_code_exception.exception_type != ExceptionId_FPP) {"),
    (jit, "exception cycles", "ctx->error = -1;", "slot->elaps += core->real_elaps; ctx->error = -1;"),
    (jit, "exception PC", "ctx->error = -1;", "core->reg.pc += 4; ctx->error = -1;"),
    (jit, "alignment guard", "if (size > 1) {", "if (FALSE) {"),
    (jit, "unaligned miss", "!(ctx->address & (ctx->width - 1)) && ", ""),
    (jit, "store link guard", "if (store) athrill_jit_jump_if", "if (FALSE) athrill_jit_jump_if"),
    (jit, "store link miss", "&& !*ctx->jit->links", ""),
    (jit, "BSW length", "case OpCodeId_MOV_6:\n        return 6;", "case OpCodeId_MOV_6:\n        return 6;\n    case OpCodeId_BSW_12: return 2;"),
    (jit, "BSH length", "case OpCodeId_MOV_6:\n        return 6;", "case OpCodeId_MOV_6:\n        return 6;\n    case OpCodeId_BSH_12: return 2;"),
    (jit, "HSW length", "case OpCodeId_MOV_6:\n        return 6;", "case OpCodeId_MOV_6:\n        return 6;\n    case OpCodeId_HSW_12: return 2;"),
    (jit, "HSH length", "case OpCodeId_MOV_6:\n        return 6;", "case OpCodeId_MOV_6:\n        return 6;\n    case OpCodeId_HSH_12: return 2;"),
    (jit, "MPU", "core->fatal_error || core->mpu.is_enable_mpu", "core->fatal_error"),
]

def run(args, cwd):
    subprocess.run(args, cwd=cwd, check=True, stdout=subprocess.DEVNULL)

def check(fault):
    path, name, old, new = fault
    source = (copy / path).read_text()
    if source.count(old) != 1:
        raise ValueError(f"{name}: expected exactly one mutation site")
    work = temp / name
    work.mkdir()
    mutant = work / Path(path).name
    mutant.write_text(source.replace(old, new))
    command = shlex.split(commands[path])
    command.extend(["-I", str((copy / path).parent)])
    command[command.index("-c") + 1] = str(mutant)
    command[command.index("-o") + 1] = str(work / "mutant.o")
    run(command, build)
    # The explicit object resolves its symbols before the original archive member.
    link = link_command.copy()
    link[link.index("-o") + 1] = str(work / "test")
    link.insert(link.index("libathrill_rh850_cpu.a"), str(work / "mutant.o"))
    run(link, build)
    result = subprocess.run([work / "test"], stdout=subprocess.DEVNULL,
                            stderr=subprocess.PIPE, text=True, timeout=10)
    if result.returncode != 1 or not result.stderr.strip():
        raise RuntimeError(f"{name}: unexpected exit {result.returncode}")
    print(f"Detected {name} - {result.stderr.strip()}", flush=True)

start = time.monotonic()
with tempfile.TemporaryDirectory() as directory:
    temp = Path(directory)
    copy = temp / "source"
    build = temp / "build"
    copy.mkdir()
    shutil.copy(root / "CMakeLists.txt", copy)
    for folder in ("src", "test"):
        shutil.copytree(root / folder, copy / folder)
    run(["cmake", "-S", copy, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
         "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", "-DATHRILL_ENABLE_MROS=OFF",
         "-DATHRILL_ENABLE_LTO=OFF", f"-DATHRILL_SOURCE_DIR={root.parent / 'athrill'}",
         f"-DATHRILL_SLJIT_DIR={root.parent / 'sljit'}"], temp)
    run(["cmake", "--build", build, "-j", "6", "--target", "rh850-differential"], temp)
    run([build / "rh850-differential"], build)
    entries = json.loads((build / "compile_commands.json").read_text())
    commands = {str(Path(row["file"]).relative_to(copy)): row["command"]
                for row in entries if Path(row["file"]).is_relative_to(copy)}
    lines = subprocess.check_output(["ninja", "-t", "commands", "rh850-differential"],
                                    cwd=build, text=True).splitlines()
    link_command = shlex.split(lines[-1].split(" && ")[1])
    with ThreadPoolExecutor(max_workers=6) as pool:
        list(pool.map(check, faults))
print(f"Detected all {len(faults)} faults in {time.monotonic() - start:.1f}s")
PY
