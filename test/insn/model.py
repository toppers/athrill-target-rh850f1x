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

from fractions import Fraction
from itertools import product
from math import isqrt
from random import Random

WORD = 0xffffffff
LIMITS = (0, 1, WORD, 0x7fffffff, 0x80000000)
CC = "v c z nh n r lt le nv nc nz h p sa ge gt".split()


def signed(value, bits=32):
	sign = 1 << (bits - 1)
	return ((value & (sign * 2 - 1)) ^ sign) - sign


def condition(code, psw):
	z, s, ov, cy, sat = (bool(psw & (1 << bit)) for bit in range(5))
	lt = s != ov
	return (ov, cy, z, cy or z, s, True, lt, lt or z, not ov, not cy,
			not z, not (cy or z), not s, sat, not lt, not (lt or z))[code]


def flags(psw, result, carry=None, overflow=False, zero=None):
	word = result & WORD
	if zero is None:
		zero = not word
	if carry is None:
		carry = psw & 8
	return (psw & ~15) | (8 * bool(carry)) | (4 * overflow) | ((word >> 31) << 1) | zero


def arithmetic(psw, a, b, subtract=False, extra=0, saturate=False):
	if subtract:
		result = signed(b) - signed(a) - extra
		carry = b < a + extra
	else:
		result = signed(b) + signed(a) + extra
		carry = a + b + extra > WORD
	overflow = signed(result) != result
	if saturate and overflow:
		psw |= 16
		result = 0x7fffffff if result > 0 else -0x80000000
	return result, flags(psw, result, carry, overflow)


def case(name, operands, registers, updates, psw=0x3f, result_psw=None,
		pc=0x100, next_pc=None, mask=WORD, initial=None, changes=None):
	before = {f"r{i}": x for i, x in registers.items() if i}
	after = {f"r{i}": x for i, x in updates.items() if i}
	before["s5"] = psw
	if result_psw is not None:
		after["s5"] = result_psw
	before.update(initial or {})
	after.update(changes or {})
	asm = name.rsplit("_", 1)[0].lower().replace("_", ".") + " " + operands
	return name, (operands if operands.startswith(".short") else asm.strip()), pc, next_pc, mask, before, after


def integer():
	rng = Random(61)
	values = list(product(LIMITS, repeat=2))
	values.extend((rng.getrandbits(32), rng.getrandbits(32)) for _ in range(24))
	for op in "ADD CMP SUB SUBR AND OR XOR NOT TST MOV".split():
		for a, b in values:
			for i, j in ((1, 2), (1, 1), (0, 2), (1, 0)):
				if not j and op == "MOV":
					continue
				x = a if i else 0
				y = (a if i == j else b) if j else 0
				psw = rng.randrange(32)
				if op in ("ADD", "CMP", "SUB", "SUBR"):
					left, right = (y, x) if op == "SUBR" else (x, y)
					res, status = arithmetic(psw, left, right, op != "ADD")
				else:
					res = {"AND": x & y, "OR": x | y, "XOR": x ^ y,
							"NOT": ~x, "TST": x & y, "MOV": x}[op]
					status = psw if op == "MOV" else flags(psw, res)
				out = {} if op in ("CMP", "TST") else {j: res}
				yield case(op + "_1", f"r{i},r{j}", {i: x, j: y}, out, psw, status)
	for op in ("ADD", "CMP", "MOV"):
		for imm, value in product((-16, -1, 0, 1, 15), LIMITS):
			if op == "MOV":
				res, status = imm, 0x3f
			else:
				res, status = arithmetic(0x3f, imm & WORD, value, op == "CMP")
			yield case(op + "_2", f"{imm},r2", {2: value},
					{} if op == "CMP" else {2: res}, result_psw=status)
	for op in "ADDI MOVEA MOVHI ANDI ORI XORI".split():
		for imm, value in product((0, 1, 0x7fff, 0x8000, 0xffff), LIMITS):
			arg = signed(imm, 16) if op in ("ADDI", "MOVEA") else imm
			if op == "ADDI":
				res, status = arithmetic(0x3f, arg & WORD, value)
			elif op in ("MOVEA", "MOVHI"):
				res = value + (arg if op == "MOVEA" else arg << 16)
				status = 0x3f
			else:
				res = {"ANDI": value & arg, "ORI": value | arg, "XORI": value ^ arg}[op]
				status = flags(0x3f, res)
			yield case(op + "_6", f"{arg},r1,r2", {1: value}, {2: res}, result_psw=status)
	for value in LIMITS[2:] + (0x1234abcd,):
		yield case("MOV_6", f"0x{value:x},r1", {}, {1: value})
	for op in ("SXB", "SXH", "ZXB", "ZXH"):
		bits = 8 if op.endswith("B") else 16
		for value in LIMITS + (0x12348080, 0x12347f7f):
			res = signed(value, bits) if op[0] == "S" else value & ((1 << bits) - 1)
			yield case(op + "_1", "r1", {1: value}, {1: res})
	for cc, psw in product(range(16), range(32)):
		take = condition(cc, psw)
		for op in ("SETF", "SASF"):
			res = take if op == "SETF" else 0xabcdef00 | take
			yield case(op + "_9", f"{cc},r2", {2: 0x55e6f780}, {2: res}, psw)
		for op in ("CMOV", "ADF", "SBF"):
			if cc == 13 and op != "CMOV":
				continue
			for a, b in ((0x80000000, 0x7fffffff), (WORD, 0), (0, WORD)):
				if op == "CMOV":
					res, status = (a if take else b), psw
				else:
					res, status = arithmetic(psw, a, b, op == "SBF", take)
				yield case(op + "_11", f"{cc},r1,r2,r3", {1: a, 2: b}, {3: res}, psw, status)
		yield case("CMOV_12", f"{cc},-16,r2,r3", {2: 1}, {3: -16 if take else 1}, psw)


def shifts():
	for op in ("SHL", "SHR", "SAR", "ROTL"):
		for count, value in product(range(32), LIMITS + (0x96af1a5b,)):
			if op == "ROTL":
				res = (value << count) | (value >> (32 - count))
				carry = count and res & 1
			elif op == "SHL":
				res = value << count
				carry = count and (value >> (32 - count)) & 1
			else:
				res = (signed(value) if op == "SAR" else value) >> count
				carry = count and (value >> (count - 1)) & 1
			status = flags(0x3f, res, carry)
			if op != "ROTL":
				yield case(op + "_2", f"{count},r2", {2: value}, {2: res}, result_psw=status)
				yield case(op + "_9", "r1,r2", {1: count | 0x20, 2: value},
						{2: res}, result_psw=status)
			for arg in (str(count), "r1") if op == "ROTL" else ("r1",):
				yield case(op + ("_7" if op == "ROTL" else "_11"), f"{arg},r2,r3",
						{1: count | 0x20, 2: value}, {3: res}, result_psw=status)
	for pos in range(32):
		for width in range(1, 33 - pos):
			mask = ((1 << width) - 1) << pos
			for a, b in ((0x96af1a5b, 0x55555555), (WORD, 0), (0, WORD)):
				res = (b & ~mask) | ((a << pos) & mask)
				yield case("BINS_9", f"r1,{pos},{width},r2", {1: a, 2: b}, {2: res},
						result_psw=flags(0x3f, res))
	for bit, direction in product((0, 1), "LR"):
		for position in range(33):
			value = 0 if bit else WORD
			if position:
				value ^= 1 << (32 - position if direction == "L" else position - 1)
			yield case(f"SCH{bit}{direction}_9", "r2,r3", {2: value}, {3: position},
					result_psw=flags(0x3f, position, position == 32))
	for op in ("BSW", "BSH", "HSW", "HSH"):
		for value in LIMITS + (0x12345678, 0x00ff01fe, 0xabc00000, 0x45670089):
			data = value.to_bytes(4, "little")
			if op == "BSW":
				data = data[::-1]
			elif op == "BSH":
				data = data[1::-1] + data[3:1:-1]
			elif op == "HSW":
				data = data[2:] + data[:2]
			res = int.from_bytes(data, "little")
			low = data if op.endswith("W") else data[:2]
			size = 1 if op.startswith("B") else 2
			carry = any(not any(low[i:i + size]) for i in range(0, len(low), size))
			yield case(op + "_12", "r2,r3", {2: value}, {3: res},
					result_psw=flags(0x3f, res, carry, zero=not any(low)))


def memory():
	data = 0x89abcdef
	high = 0xf1234567
	address = 0x800
	initial = {"m2048": data, "m2052": high}
	for op in ("LD", "ST", "SLD", "SST"):
		load = op.endswith("LD")
		short = op in ("SLD", "SST")
		for kind, size in (("B", 1), ("BU", 1), ("H", 2), ("HU", 2), ("W", 4), ("DW", 8)):
			if (not load and kind.endswith("U")) or (short and size == 8):
				continue
			for fmt in ((4,) if short else (14,) if size == 8 else (7, 14)):
				name = f"{op}_{kind}_{fmt}"
				align = min(2, size) if not short else size
				if short:
					limit = {"B": 127, "BU": 15, "H": 254, "HU": 30, "W": 252}[kind]
					disps = (0, align, limit - align, limit)
				else:
					limit = 1 << (15 if fmt == 7 else 22)
					disps = (-limit, -align, 0, align, limit - align)
					if fmt == 14 and size != 8:
						disps = (-limit, -32770, 32768, limit - align)
				for disp in disps:
					base = 30 if short else 1
					ref = f"{disp}[{'ep' if short else 'r1'}]"
					reg = {base: address - disp, 4: 0x12345678, 5: 0x87654321}
					if load:
						value = data & ((1 << (min(size, 4) * 8)) - 1)
						if kind in ("B", "H"):
							value = signed(value, size * 8)
						out = {4: value}
						if size == 8:
							out[5] = high
						yield case(name, ref + ",r4", reg, out, initial=initial)
					else:
						mask = (1 << (size * 8)) - 1
						out = {"m2048": (data & ~mask) | (reg[4] & mask)}
						if size == 8:
							out["m2052"] = reg[5]
						yield case(name, "r4," + ref, reg, {}, initial=initial, changes=out)
	for op in ("SET1", "CLR1", "NOT1", "TST1"):
		for bit, value in product(range(8), (0, 0xff, 0xa5)):
			flag = 1 << bit
			result = {"SET1": value | flag, "CLR1": value & ~flag,
					"NOT1": value ^ flag, "TST1": value}[op]
			status = 0x3e | (not value & flag)
			for disp in (-32768, -1, 0, 1, 32767):
				yield case(op + "_8", f"{bit},{disp}[r1]", {1: address - disp}, {},
						result_psw=status, initial={"m2048": value}, changes={"m2048": result})
			yield case(op + "_9", "r2,[r1]", {1: address, 2: bit + 8}, {},
					result_psw=status, initial={"m2048": value}, changes={"m2048": result})
	for token, compare in product(LIMITS, repeat=2):
		_, status = arithmetic(0x3f, token, compare, True)
		yield case("CAXI_11", "[r1],r2,r3", {1: address, 2: compare, 3: data}, {3: token},
				result_psw=status, initial={"m2048": token},
				changes={"m2048": data if token == compare else token})
	yield case("LDL_W_7", "[r1],r4", {1: address}, {4: data}, initial=initial)
	yield case("STC_W_7", "r4,[r1]", {1: address, 4: 1}, {4: 0}, initial=initial)


def branches():
	pc = 0x100
	for cc, psw in product(range(16), range(32)):
		for disp in (-256, -2, 0, 2, 254, -65536, -258, 256, 65534):
			wide = disp < -256 or disp > 254
			if wide and cc == 5:
				continue
			target = pc + disp if condition(cc, psw) else pc + (4 if wide else 2)
			yield branch(cc, disp, psw, target, wide)
	for op in ("JR", "JARL"):
		for disp in (-0x80000000, -0x200002, -0x200000, -2, 0, 2, 0x1ffffe, 0x200000, 0x7ffffffe):
			wide = disp < -0x200000 or disp > 0x1ffffe
			link = op == "JARL"
			args = f".{disp:+}" + (",r4" if link else "")
			if wide:
				args = f".short {0x2e0 + 4 * link}\n\t.long {disp}"
			out = {4: pc + (6 if wide else 4)} if link else {}
			yield case(op + ("_6" if wide else "_5"), args, {}, out, next_pc=pc + disp)
	for value in (0, 0x800, 0xfffffffe):
		yield case("JMP_1", "[r1]", {1: value}, {}, next_pc=value)
		yield case("JARL_11", "[r1],r4", {1: value}, {4: pc + 4}, next_pc=value)
	for disp in (-0x80000000, -65536, -2, 0, 2, 65536, 0x7ffffffe):
		yield case("JMP_6", f"{disp}[r1]", {1: 0x800}, {}, next_pc=0x800 + disp)
	for disp, value in product((0, 2, 0x8000, 0xfffe), LIMITS):
		res, status = arithmetic(0x3f, WORD, value)
		yield case("LOOP_7", f"r1,.-{disp}", {1: value}, {1: res}, result_psw=status,
				next_pc=pc - disp if res & WORD else pc + 4)
	for value in (0, 1, 0x7fff, 0x8000, 0xffff):
		yield case("SWITCH_1", "r1", {1: 3}, {}, initial={"m264": value},
				next_pc=pc + 2 + signed(value, 16) * 2)


def branch(cc, disp, psw, target, wide):
	row = case("Bcond_7" if wide else "Bcond_3", f".{disp:+}", {}, {}, psw, next_pc=target)
	return row[0], "b" + CC[cc] + " " + f".{disp:+}", *row[2:]


def multiply():
	values = LIMITS + (0x7fff, 0x8001, 0x1234fffd)
	for a, b in product(values, repeat=2):
		yield case("MULH_1", "r1,r2", {1: a, 2: b}, {2: signed(a, 16) * signed(b, 16)})
		for unsigned in (False, True):
			x, y = (a, b) if unsigned else (signed(a), signed(b))
			suffix = "U" if unsigned else ""
			res = x * y
			yield case("MUL" + suffix + "_11", "r1,r2,r3", {1: a, 2: b}, {2: res, 3: res >> 32})
			for dst in (4, 6, 10):
				reg = {1: a, 2: b, 4: 0xfffffffe, 5: 0x12345678}
				total = res + 0x12345678fffffffe
				yield case("MAC" + suffix + "_11", f"r1,r2,r4,r{dst}", reg,
						{dst: total, dst + 1: total >> 32})
	for value in values:
		for imm in (-16, -1, 0, 1, 15):
			yield case("MULH_2", f"{imm},r2", {2: value}, {2: imm * signed(value, 16)})
		for imm in (-32768, -1, 0, 1, 32767):
			yield case("MULHI_6", f"{imm},r1,r2", {1: value}, {2: imm * signed(value, 16)})
		for op in ("MUL", "MULU"):
			imms = (-256, -1, 0, 1, 255) if op == "MUL" else (0, 1, 255, 256, 511)
			for imm in imms:
				res = imm * (signed(value) if op == "MUL" else value)
				yield case(op + "_12", f"{imm},r2,r3", {2: value}, {2: res, 3: res >> 32})
	for op in ("DIV", "DIVH", "DIVHU", "DIVQ", "DIVQU", "DIVU"):
		for a, b in product(values, repeat=2):
			half = "H" in op
			x = a & (0xffff if half else WORD)
			y = b
			if not op.endswith("U"):
				x = signed(x, 16 if half else 32)
				y = signed(y)
			for dest in (3, 2, 0) if op == "DIVH" else (3, 2):
				name = op + ("_11" if dest else "_1")
				args = "r1,r2" + (f",r{dest}" if dest else "")
				if not x:
					ignored = {"x2": 0}
					if dest:
						ignored[f"x{dest}"] = 0
					yield case(name, args, {1: a, 2: b}, {}, result_psw=4, mask=4, changes=ignored)
					continue
				quotient = abs(y) // abs(x)
				if (x < 0) != (y < 0):
					quotient = -quotient
				out = {2: quotient}
				if dest:
					out[dest] = y - quotient * x
				status = flags(0x3f, quotient, overflow=quotient > 0x7fffffff and not op.endswith("U"))
				yield case(name, args, {1: a, 2: b}, out, result_psw=status, mask=0 if dest == 2 else WORD)


def saturation():
	for psw in (0, 0x3f):
		for a, b in product(LIMITS, repeat=2):
			for op in ("SATADD", "SATSUB", "SATSUBR"):
				x, y = (b, a) if op.endswith("R") else (a, b)
				result, status = arithmetic(psw, x, y, op != "SATADD", saturate=True)
				yield case(op + "_1", "r1,r2", {1: a, 2: b}, {2: result}, psw, status)
				if not op.endswith("R"):
					yield case(op + "_11", "r1,r2,r3", {1: a, 2: b}, {3: result}, psw, status)
		for imm, value in product((-16, -1, 0, 1, 15), LIMITS):
			result, status = arithmetic(psw, imm & WORD, value, saturate=True)
			yield case("SATADD_2", f"{imm},r2", {2: value}, {2: result}, psw, status)
		for imm, value in product((-32768, -1, 0, 1, 32767), LIMITS):
			result, status = arithmetic(psw, imm & WORD, value, True, saturate=True)
			yield case("SATSUBI_6", f"{imm},r1,r2", {1: value}, {2: result}, psw, status)


def special():
	for op in ("NOP", "SYNCE", "SYNCI", "SYNCM", "SYNCP"):
		yield case(op + "_1", "", {}, {})
	for op in ("HALT", "SNOOZE", "CLL"):
		yield case(op + "_10", ".short 0xffff,0xf160" if op == "CLL" else "", {}, {})
	for op in ("CACHE", "PREF"):
		yield case(op + "_10", "0,[r1]", {1: 0x800}, {})
	for psw in (0, 0x3f):
		yield case("DI_10", "", {}, {}, psw, psw | 0x20)
		yield case("EI_10", "", {}, {}, psw, psw & ~0x20)
	for group, index, value in ((0, 5, 0x1f), (0, 28, 0x12345678), (0, 29, WORD),
			(1, 3, 0x800), (1, 11, 0x7f), (1, 12, 0x400)):
		field = f"s{group * 32 + index}"
		yield case("LDSR_9", f"r2,{index},{group}", {2: value}, {}, changes={field: value})
		yield case("STSR_9", f"{index},r2,{group}", {}, {2: value}, initial={field: value})
	for imm in (0, 1, 63):
		yield case("CALLT_2", str(imm), {}, {}, next_pc=0x820,
				initial={"s20": 0x800, f"m{0x800 + 2 * imm}": 0x20},
				changes={"s16": 0x102, "s17": 0x1f})
	yield case("CTRET_10", "", {}, {}, result_psw=0x21, next_pc=0x302,
			initial={"s16": 0x302, "s17": 1})
	for sp in range(0x800, 0x804):
		for count in (0, 2, 31):
			reg = {3: sp, 20: 0x12345678, 31: 0x600}
			frame = {f"m{(sp - 4) & ~3}": reg[20], f"m{(sp - 8) & ~3}": reg[31]}
			new_sp = sp - 8 - count * 4
			for extra, ep in (("", None), (",sp", new_sp), (",-32768", -32768),
					(",0x12340000", 0x12340000), (",0x12345678", 0x12345678)):
				out = {3: new_sp}
				if ep is not None:
					out[30] = ep
				yield case("PREPARE_13", f"{{r20,r31}},{count}" + extra, reg, out, changes=frame)
			for suffix, target in (("", 0x104), (",[r31]", 0x600)):
				yield case("DISPOSE_13", f"{count},{{r20,r31}}" + suffix, {3: new_sp}, reg,
						next_pc=target, initial=frame)
		for first, last in ((4, 4), (4, 7), (20, 31)):
			values = {r: 0x12340000 + r for r in range(first, last + 1)}
			stack = {f"m{(sp - 4 * (r - first + 1)) & ~3}": x for r, x in values.items()}
			after = sp - 4 * len(values)
			args = f"r{first}-r{last}"
			yield case("PUSHSP_11", args, {3: sp, **values}, {3: after}, changes=stack)
			yield case("POPSP_11", args, {3: after}, {3: sp, **values}, initial=stack)


def exceptions():
	for psw in (0x1f, 0x40000019, 0x40008011):
		base = 0x800 if psw & 0x8000 else 0x400
		initial = {"s34": 0x400, "s35": 0x800}
		for vector in range(32):
			yield case("TRAP_10", str(vector), {}, {}, psw, (psw & ~0x40000000) | 0x60,
					next_pc=base + 0x40 + (vector & 16), initial=initial,
					changes={"s0": 0x104, "s1": psw, "s13": 0x40 + vector})
		for vector in range(1, 16):
			yield case("FETRAP_1", str(vector), {}, {}, psw, (psw & ~0x40000000) | 0xe0,
					next_pc=base + 0x30, initial=initial,
					changes={"s2": 0x102, "s3": psw, "s14": 0x30 + vector})
		for vector, size in product((0, 1, 31, 32, 127, 255), (0, 31, 255)):
			entry = vector if vector <= size else 0
			yield case("SYSCALL_10", str(vector), {}, {}, psw, (psw & ~0x40000000) | 0x60,
					next_pc=0x810 + entry, initial={"s43": size, "s44": 0x800,
					f"m{0x800 + 4 * entry}": 0x10 + entry},
					changes={"s0": 0x104, "s1": psw, "s13": 0x8000 + vector})
		for op, index, pc, ret in (("EIRET", 0, 0x40, 0x104), ("EIRET", 0, 0x810, 0x104),
				("FERET", 2, 0x30, 0x102), ("FERET", 2, 0x60, 0x100)):
			yield case(op + "_10", "", {}, {}, 0xe0, psw, pc, ret,
					initial={f"s{index}": ret, f"s{index + 1}": psw})
	for op, args in (("DI_10", ""), ("EI_10", ""), ("LDSR_9", "r2,28,0"),
			("STSR_9", "28,r2,0"), ("HALT_10", ""), ("FERET_10", ""), ("EIRET_10", "")):
		yield case(op, args, {2: 1}, {}, 0x40000000, next_pc=0x100, changes={"e0": 0xa0})
	for op, args in (("LD_H_7", "0[r1],r4"), ("LD_W_7", "0[r1],r4"),
			("ST_H_7", "r4,0[r1]"), ("ST_W_7", "r4,0[r1]"),
			("LD_DW_14", "0[r1],r4"), ("ST_DW_14", "r4,0[r1]"),
			("CAXI_11", "[r1],r2,r3")):
		for offset in (1, 2, 3):
			if "_H_" in op and offset == 2:
				continue
			yield case(op, args, {1: 0x800 + offset, 4: 0x12345678}, {}, next_pc=0x100,
					initial={"s37": 0x80000000, "m2048": 0xabcd1234}, changes={"e0": 0xc0})
	for op, args in (("LD_W_7", "0[r1],r4"), ("ST_W_7", "r4,0[r1]")):
		yield case(op, args, {1: 0x800, 4: 1}, {}, 0x40000000, next_pc=0x100,
				initial={"s160": 1, "m2048": 0xabcd1234}, changes={"e0": 0x91})
	for form, args in ((1, ""), (10, "1,2")):
		yield case(f"RIE_{form}", args, {}, {}, result_psw=0xff, next_pc=0x60,
				changes={"s2": 0x100, "s3": 0x3f, "s14": 0x60})


SIGN = 0x80000000
INF = 0x7f800000
NAN = 0x7fc00000
MIN = 0x00800000
ONE = 0x3f800000
MAX = INF - 1
FS = 1 << 17
IF = 1 << 22
PEM = 1 << 21


def fraction(bits, precision=23, bias=127):
	exponent = (bits >> precision) & (2 * bias + 1)
	part = bits & ((1 << precision) - 1)
	if exponent:
		part |= 1 << precision
	value = Fraction(part) * Fraction(2) ** (max(1, exponent) - bias - precision)
	return -value if bits >> (precision + bias.bit_length() + 1) else value


def nearest(value, mode):
	low, remainder = divmod(value.numerator, value.denominator)
	if not remainder:
		return low
	if mode == 0:
		return low + (2 * remainder > value.denominator or
				(2 * remainder == value.denominator and low & 1))
	return low + (mode == 2 or (mode == 1 and value < 0))


def pack(value, mode, precision=23, bias=127, root=False):
	if not value:
		return 0, 0
	negative = value < 0
	sign = int(negative) << (precision + bias.bit_length() + 1)
	magnitude = abs(value)
	exponent = magnitude.numerator.bit_length() - magnitude.denominator.bit_length()
	if magnitude < Fraction(2) ** exponent:
		exponent -= 1
	if root:
		exponent //= 2
	if exponent < 1 - bias:
		away = mode == (3 if negative else 2)
		return sign | (away << precision), 3
	scale = Fraction(2) ** (precision - exponent)
	if root:
		square = magnitude * scale * scale
		floor = isqrt(square.numerator // square.denominator)
		inexact = floor * floor != square
		up = mode == 2 and inexact or mode == 0 and 4 * square > (2 * floor + 1) ** 2
		mantissa = floor + up
	else:
		scaled = value * scale
		mantissa = abs(nearest(scaled, mode))
		inexact = mantissa != abs(scaled)
	if mantissa == 2 << precision:
		exponent += 1
		mantissa >>= 1
	if exponent > bias:
		infinity = (2 * bias + 1) << precision
		overflow = mode in (0, 3 if negative else 2)
		return sign | (infinity if overflow else infinity - 1), 5
	return sign | (((exponent + bias - 1) << precision) + mantissa), int(inexact)


def fpu_state(fpsr):
	return {"s6": fpsr, "s8": ((fpsr >> 10) & 63) << 8 | ((fpsr >> 22) & 1) << 5 | fpsr & 31,
			"s9": fpsr >> 24, "s10": ((fpsr >> 18) & 3) << 8 | (fpsr >> 5) & 31}


def fp_case(name, args, reg, result, fpsr, flags=0, cc=None, high=None):
	status = fpsr | (flags & IF)
	out = {}
	updates = {}
	if cc is not None:
		status = status & 0xffffff | cc << 24
	if flags & 32 or flags & (fpsr >> 5) & 31:
		status = status & ~0xfc00 | (flags & 63) << 10
		updates = {"s7": 0x100, "e0": 0x71}
		next_pc = 0x100
	else:
		status |= flags & 31
		next_pc = 0x104
		if result is not None:
			if result == NAN:
				updates["q4"] = NAN
			else:
				out[4] = result
		if high is not None:
			out[5] = high
	updates.update(fpu_state(status))
	return case(name + "_F", args, reg, out, 0x10000, next_pc=next_pc,
			initial=fpu_state(fpsr), changes=updates)


def fp_binary(op, a, b, mode):
	x, y = a & ~SIGN, b & ~SIGN
	if x > INF or y > INF:
		if any(INF < v < NAN for v in (x, y)):
			return NAN, 16
		if op in ("MAXF", "MINF") and (x <= INF or y <= INF):
			return (a if x <= INF else b), 0
		return NAN, 0
	if op in ("MAXF", "MINF"):
		order = lambda v: (~v if v & SIGN else v | SIGN)
		return (max if op == "MAXF" else min)(a, b, key=order), 0
	if op == "SUBF":
		a ^= SIGN
	sign = (a ^ b) & SIGN
	if op in ("ADDF", "SUBF"):
		if x == y == INF and sign:
			return NAN, 16
		if x == INF or y == INF:
			return (a if x == INF else b), 0
		value = fraction(a) + fraction(b)
		if not value:
			return (a & SIGN if not sign else SIGN if mode == 3 else 0), 0
	elif op == "MULF":
		if (x == INF and not y) or (y == INF and not x):
			return NAN, 16
		if x == INF or y == INF:
			return sign | INF, 0
		if not x or not y:
			return sign, 0
		value = fraction(a) * fraction(b)
	else:
		if x == y == INF or not x and not y:
			return NAN, 16
		if y == INF:
			return sign | INF, 0
		if not x:
			return sign | INF, 8
		if x == INF or not y:
			return sign, 0
		value = fraction(b) / fraction(a)
	return pack(value, mode)


def fp_convert(op, dest, bits, mode):
	if op != "CVTF":
		mode = {"CEILF": 2, "FLOORF": 3, "ROUNDF": 0, "TRNCF": 1}[op]
	unsigned = dest.startswith("U")
	size = 64 if dest.endswith("L") else 32
	limit = 1 << (size - int(not unsigned))
	minimum = 0 if unsigned else -limit
	if bits & ~SIGN > INF:
		return minimum, 16
	if bits & ~SIGN == INF:
		return (minimum if bits & SIGN else limit - 1), 16
	value = fraction(bits)
	rounded = nearest(value, mode)
	if value < 0 and unsigned or rounded < minimum:
		return minimum, 16
	if rounded >= limit:
		return limit - 1, 16
	return rounded, int(rounded != value)



def floating():
	values = (0, SIGN, ONE, 0xbf800000, 0x3fc00000, 0xbfc00000, 0x40200000,
			0x4f000000, 0xcf000000, 0x3f800001, MIN, MAX, INF, SIGN | INF, NAN, 0x7f800001)
	for op in ("ABSF", "NEGF"):
		for bits in values + (1, SIGN | 1):
			result = bits & ~SIGN if op == "ABSF" else bits ^ SIGN
			yield fp_case(op + "_S", "r2,r4", {2: bits}, result, FS)
	for mode in range(4):
		fpsr = FS | mode << 18
		for op in ("ADDF", "SUBF", "MULF", "DIVF", "MAXF", "MINF"):
			pairs = [(ONE, 0x33800000), (0xbf800000, 0xb3800000), (0x3f800001, 0x3f800001),
					(0x40400000, ONE), (MAX, MAX), (MIN, 0x3f000000), (0x40000000, MIN),
					(0x7f000000, MAX), (ONE, ONE), (0xbf800000, ONE), (0, SIGN)]
			if mode == 0:
				pairs.extend(product((0, ONE, INF, SIGN | INF, NAN, 0x7f800001), repeat=2))
			for a, b in pairs:
				if op in ("MAXF", "MINF") and not ((a | b) & ~SIGN):
					continue
				result, flag = fp_binary(op, a, b, mode)
				yield fp_case(op + "_S", "r1,r2,r4", {1: a, 2: b}, result, fpsr, flag)
		for op in ("FMAF", "FMSF", "FNMAF", "FNMSF"):
			for a, b, c in ((0x3f800001, 0x3f7ffffe, ONE), (0x40000000, 0x40400000, ONE),
					(ONE, ONE, 0x33800000), (MAX, 0x40000000, MAX), (MIN, 0x3f000000, 0)):
				value = fraction(a) * fraction(b)
				value += fraction(c) if "MA" in op else -fraction(c)
				result, flag = pack(value, mode)
				if op.startswith("FN"):
					result ^= SIGN
				yield fp_case(op + "_S", "r1,r2,r4", {1: a, 2: b, 4: c}, result, fpsr, flag)
		for kind in ("W", "UW", "L", "UL"):
			long = kind.endswith("L")
			for bits in LIMITS + (0x01000001, 0x01000003, 0xfeffffff):
				reg = {2: bits}
				if long:
					reg[3] = 0x12345678 if bits & 1 else WORD
					bits |= reg[3] << 32
				value = bits if kind.startswith("U") else signed(bits, 64 if long else 32)
				result, flag = pack(Fraction(value), mode)
				yield fp_case("CVTF_" + kind + "S", "r2,r4", reg, result, fpsr, flag)
			for op in ("CVTF", "CEILF", "FLOORF", "ROUNDF", "TRNCF"):
				args = "r2,r4"
				if op == "ROUNDF":
					sub = 0x444 if long else 0x440
					args = f".short {0x17e0 + (16 if kind.startswith('U') else 0)},{0x2000 + sub}"
				for bits in values:
					result, flag = fp_convert(op, kind, bits, mode)
					yield fp_case(op + "_S" + kind, args, {2: bits}, result, fpsr, flag,
							high=result >> 32 if long else None)
		for bits in (ONE, 0x40000000, 0x40800000, SIGN, 0xbf800000, INF, NAN):
			if bits == SIGN or bits == INF:
				result, flag = bits, 0
			elif bits == NAN or bits & SIGN:
				result, flag = NAN, 16 if bits & SIGN else 0
			else:
				result, flag = pack(fraction(bits), mode, root=True)
			yield fp_case("SQRTF_S", "r2,r4", {2: bits}, result, fpsr, flag)
		for bits in (0, SIGN, ONE, 0x3f801000, 0x3f803000, 0x477fe000, 0x47800000, MIN):
			result, flag = pack(fraction(bits), mode, 10, 15)
			yield fp_case("CVTF_SH", "r2,r4", {2: bits}, result | (bits >> 16 & 0x8000), fpsr, flag)
	for bits in (0, 1, 0x3c00, 0x7bff, 0x8000, 0xbc00, 0x7c00, 0xfc00):
		result = pack(fraction(bits, 10, 15), 0)[0] if bits & 0x7fff != 0x7c00 else INF
		yield fp_case("CVTF_HS", "r2,r4", {2: bits}, result | (bits & 0x8000) << 16, FS)
	for op in ("RECIPF", "RSQRTF"):
		for bits, result, flag in ((0, INF, 8), (SIGN, SIGN | INF, 8), (INF, 0, 0), (NAN, NAN, 0)):
			yield fp_case(op + "_S", "r2,r4", {2: bits}, result, FS, flag)
	for bit in range(8):
		for cc in (0, 255):
			fpsr = FS | cc << 24
			yield fp_case("CMOVF_S", f"{bit},r1,r2,r4", {1: 1, 2: 2}, 1 if cc else 2, fpsr)
			yield case("TRFSR_F", str(bit), {}, {}, 0x10000, 0x10000 | bool(cc), initial=fpu_state(fpsr))
		for cond in range(16):
			for a, b in ((ONE, ONE), (ONE, 0), (0, ONE), (NAN, ONE), (ONE, 0x7f800001)):
				unordered = max(a, b) > INF
				relation = 1 if unordered else 2 if a == b else 4 if a < b else 0
				cc = bool(cond & relation) << bit
				flag = 16 if unordered and (cond & 8 or max(a, b) < NAN) else 0
				yield fp_case("CMPF_S", f"{cond},r2,r1,{bit}", {1: b, 2: a}, None, FS, flag, cc)
	for bits in (1, SIGN | 1, MIN - 1):
		yield fp_case("ADDF_S", "r1,r2,r4", {1: bits, 2: ONE}, ONE, FS, IF | 1)
		yield fp_case("ADDF_S", "r1,r2,r4", {1: bits, 2: ONE}, None, PEM, 32)
	for mode in range(4):
		for bits in (MIN, SIGN | MIN):
			result, flag = pack(fraction(bits) / 2, mode)
			yield fp_case("MULF_S", "r1,r2,r4", {1: bits, 2: 0x3f000000}, result, FS | mode << 18, flag)
			yield fp_case("MULF_S", "r1,r2,r4", {1: bits, 2: 0x3f000000}, None, PEM | mode << 18, 32)
	yield fp_case("DIVF_S", "r1,r2,r4", {1: 0, 2: ONE}, None, FS | PEM | 0x100, 8)
	yield fp_case("DIVF_S", "r1,r2,r4", {1: 0, 2: 0}, None, FS | PEM | 0x200, 16)
	yield case("ADDF_S_F", "r1,r2,r4", {1: ONE, 2: ONE}, {}, psw=0, next_pc=0x100,
			changes={"e0": 0x80})


def reserved():
	from instructions import FORMS

	for name, (page, _, _, _) in FORMS.items():
		if page or name in ("MADDF_S_F", "MSUBF_S_F", "NMADDF_S_F", "NMSUBF_S_F"):
			continue
		op = name.rsplit("_", 1)[0].lower().replace("_", ".")
		if op in ("dbtrap", "reti"):
			args = ""
		elif op == "cmovf.d":
			args = "0,r2,r4,r6"
		elif op == "cmpf.d":
			args = "2,r2,r4,0"
		elif op.startswith(("addf", "divf", "maxf", "minf", "mulf", "subf")):
			args = "r2,r4,r6"
		else:
			args = "r2,r4"
		row = case(name, args, {}, {})
		yield "reserved", *row[1:]
	# Format F:I, categories outside the G3KH single-precision set.
	for category in (2, 3, 4, 5, 6, 7):
		for kind in range(4):
			for sub in range(16):
				upper = 0x2400 | category << 7 | kind << 5 | sub << 1
				yield case("reserved", f".short 0x17e1,{upper}", {}, {})
	# ADF and SBF exclude condition 13. CMOVF.S excludes destination zero.
	for upper in (0x1b9a, 0x1bba, 0x0402):
		yield case("reserved", f".short 0x17e1,{upper}", {}, {})
	for bits in (0xffff, 0x07ff, 0x07e0, 0x17e1):
		yield case("reserved", f".short {bits},0xfffe", {}, {})


def aliases():
	for dst in (0, 1, 2):
		for op in ("SHL", "SHR", "SAR"):
			value = 0x80000001
			result = value << 1 if op == "SHL" else (signed(value) if op == "SAR" else value) >> 1
			yield case(op + "_11", f"r1,r2,r{dst}", {1: 1, 2: value}, {dst: result},
					result_psw=flags(0x3f, result, True))
		for op in ("ADF", "SBF", "CMOV"):
			a, b = 0x7fffffff, 0x80000000
			res, status = (a, 0x3f) if op == "CMOV" else arithmetic(0x3f, a, b, op == "SBF", 1)
			yield case(op + "_11", f"5,r1,r2,r{dst}", {1: a, 2: b}, {dst: res}, result_psw=status)
	for op in ("MUL", "MULU"):
		for dst in (0, 1, 2):
			a, b = 0x80000001, 0xfffffffd
			res = a * b if op == "MULU" else signed(a) * signed(b)
			yield case(op + "_11", f"r1,r2,r{dst}", {1: a, 2: b}, {2: res, dst: res >> 32})
	for op in ("LD_B", "LD_H", "LD_W"):
		for dst in (0, 1):
			size = {"LD_B": 8, "LD_H": 16, "LD_W": 32}[op]
			yield case(op + "_7", f"0[r1],r{dst}", {1: 0x800}, {dst: signed(0xfedcba98, size)},
					initial={"m2048": 0xfedcba98})
	for op in ("ST_B", "ST_H", "ST_W"):
		for src in (0, 1):
			size = {"ST_B": 8, "ST_H": 16, "ST_W": 32}[op]
			mask = (1 << size) - 1
			value = 0x800 if src else 0
			yield case(op + "_7", f"r{src},0[r1]", {1: 0x800}, {}, initial={"m2048": WORD},
					changes={"m2048": (WORD & ~mask) | (value & mask)})
	for value in (1, 0x801, WORD):
		yield case("JMP_1", "[r1]", {1: value}, {}, next_pc=value & ~1)
		yield case("JMP_6", "65536[r1]", {1: value}, {}, next_pc=(value + 65536) & ~1)
	yield case("JARL_11", "[r1],r1", {1: 0x800}, {1: 0x104}, next_pc=0x800)
	yield case("BINS_9", "r1,8,16,r1", {1: 0x12345678}, {1: 0x12567878}, result_psw=0x38)
	for op, args in (("LD_W_7", "0[r1],r4"), ("LD_H_7", "0[r1],r4")):
		value = 0xabcd12 if op == "LD_W_7" else 0xffffcd12
		yield case(op, args, {1: 0x801}, {4: value}, initial={"s37": 0x80000002, "m2048": 0xabcd1234})
	for op in ("ADDF", "MULF", "SUBF", "DIVF"):
		for dst in (1, 2):
			result, flag = fp_binary(op, ONE, 0x40000000, 0)
			row = fp_case(op + "_S", f"r1,r2,r{dst}", {1: ONE, 2: 0x40000000}, result, FS, flag)
			row[-1][f"r{dst}"] = row[-1].pop("r4")
			yield row


def hints():
	for psw in (0x3f, 0x4000003f):
		for op in (0, 1, 32, 64, 125, 126, 127):
			yield case("CACHE_10", f"{op},[r1]", {1: WORD}, {}, psw, psw)
		for op in (0, 1, 31):
			yield case("PREF_10", f"{op},[r1]", {1: WORD}, {}, psw, psw)
