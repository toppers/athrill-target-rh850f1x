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

import sys
from pathlib import Path
import model
from instructions import FORMS, NO_OPCODE, ROOT

GROUPS = [model.integer, model.shifts, model.memory, model.branches, model.multiply,
		model.saturation, model.special, model.exceptions, model.floating, model.reserved,
		model.aliases, model.hints]


def fields(state):
	return ",".join(f"{name}={value & model.WORD:x}" for name, value in state.items()) or "-"


def assembly(cases):
	for index, asm in enumerate(dict.fromkeys(c[1] for c in cases)):
		print(f"case_{index}:")
		print("\t" + asm)


def encodings(cases, path):
	ops = list(dict.fromkeys(c[1] for c in cases))
	binary = path.with_suffix(".bin").read_bytes()
	labels = []
	for line in path.with_suffix(".dis").read_text().splitlines():
		if "<case_" in line and line.endswith(">:"):
			labels.append(int(line.split()[0], 16))
	if len(labels) != len(ops):
		raise ValueError("assembler label count")
	for asm, start, end in zip(ops, labels, labels[1:] + [len(binary)]):
		code = binary[start:end]
		if len(code) not in (2, 4, 6, 8):
			raise ValueError((asm, code.hex()))
		yield asm, code


def save_encodings(directory):
	for group in GROUPS:
		for asm, code in encodings(list(group()), directory / group.__name__):
			print(group.__name__, code.hex(), asm.replace("\n", "\\n"))


def load_encodings():
	words = {}
	for row in (ROOT / "encodings.txt").read_text().splitlines():
		if row.startswith("#") or not row:
			continue
		group, code, asm = row.split(" ", 2)
		words[group, asm.replace("\\n", "\n")] = bytes.fromhex(code)
	return words


def header():
	print(Path(__file__).read_text().split("import sys", 1)[0], end="")


def generate():
	header()
	words = load_encodings()
	ids = [name for name, (_, state, _, _) in FORMS.items() if state != "absent"]
	for group in GROUPS:
		cases = list(group())
		for name, asm, pc, next_pc, mask, before, after in cases:
			code = words[group.__name__, asm]
			if next_pc is None:
				next_pc = pc + len(code)
			number = ids.index(name) if name in ids else NO_OPCODE
			print(name, number, code.hex(), f"{pc:x}", f"{next_pc & model.WORD:x}",
					f"{mask:x}", fields(before), fields(after))


if __name__ == "__main__":
	if len(sys.argv) == 1:
		generate()
	elif sys.argv[1] == "--asm":
		assembly(getattr(model, sys.argv[2])())
	elif sys.argv[1] == "--encodings":
		header()
		save_encodings(Path(sys.argv[2]))
	else:
		raise SystemExit("Use --asm GROUP or --encodings DIRECTORY")
